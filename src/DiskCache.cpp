#include "DiskCache.h"
#include "Platform.h"

#include <zstd.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <mutex>
#include <new>
#include <thread>
#include <windows.h>

namespace DiskCache {
namespace {

// Entry file: Header, key, meta, stored data. The hash covers meta and stored data, so a file of
// the right size with lost content (power cut after the rename) is rejected too.
#pragma pack(push, 1)
struct Header {
    char magic[8];
    uint32_t version;
    uint8_t codec;        // 0 raw, 1 zstd
    uint8_t elementSize;  // byte grouping applied before compression (1 = none)
    uint16_t reserved;
    uint32_t keySize, metaSize;
    uint64_t dataSize;    // decoded
    uint64_t storedSize;  // in the file
    uint64_t hash;
};
#pragma pack(pop)
constexpr char kMagic[8] = { 'L', 'B', 'S', 'P', 'C', 'A', 'C', 'H' };
constexpr size_t kChunk = size_t(8) << 20;
constexpr uint32_t kMaxKey = 1 << 20, kMaxMeta = 1 << 20;

// Fast streaming hash (4 lanes of 64-bit multiply / rotate), for corruption checks only.
class Hasher {
public:
    void update(const void* p, size_t n)
    {
        auto* b = static_cast<const uint8_t*>(p);
        m_total += n;
        if (m_fill) {
            const size_t take = std::min(n, sizeof(m_buf) - m_fill);
            memcpy(m_buf + m_fill, b, take);
            m_fill += take; b += take; n -= take;
            if (m_fill < sizeof(m_buf)) return;
            block(m_buf);
            m_fill = 0;
        }
        for (; n >= 32; b += 32, n -= 32) block(b);
        memcpy(m_buf, b, n);
        m_fill = n;
    }
    uint64_t final()
    {
        uint8_t tail[32] = {};
        memcpy(tail, m_buf, m_fill);
        block(tail);
        uint64_t h = m_total * kP1;
        for (uint64_t l : m_lane) h = (h ^ Mix(l)) * kP2 + kP3;
        return Mix(h);
    }

private:
    static constexpr uint64_t kP1 = 0x9E3779B185EBCA87ull, kP2 = 0xC2B2AE3D27D4EB4Full, kP3 = 0x165667B19E3779F9ull;
    static uint64_t Mix(uint64_t h) { h ^= h >> 33; h *= kP2; h ^= h >> 29; h *= kP3; return h ^ (h >> 32); }
    void block(const uint8_t* b)
    {
        for (int i = 0; i < 4; ++i) {
            uint64_t w;
            memcpy(&w, b + i * 8, 8);
            m_lane[i] = _rotl64(m_lane[i] + w * kP2, 31) * kP1;
        }
    }
    uint64_t m_lane[4] = { kP1 + kP2, kP2, 0, 0 - kP1 };
    uint8_t m_buf[32];
    size_t m_fill = 0;
    uint64_t m_total = 0;
};

uint64_t Fnv(const std::string& s, uint64_t seed)
{
    uint64_t h = seed;
    for (unsigned char c : s) h = (h ^ c) * 0x100000001B3ull;
    return h;
}

void Shuffle(const uint8_t* src, uint8_t* dst, size_t n, int e)
{
    const size_t count = n / e;
    for (int b = 0; b < e; ++b)
        for (size_t i = 0; i < count; ++i) dst[b * count + i] = src[i * e + b];
    memcpy(dst + count * e, src + count * e, n - count * e);
}

void Unshuffle(const uint8_t* src, uint8_t* dst, size_t n, int e)
{
    const size_t count = n / e;
    for (int b = 0; b < e; ++b)
        for (size_t i = 0; i < count; ++i) dst[i * e + b] = src[b * count + i];
    memcpy(dst + count * e, src + count * e, n - count * e);
}

struct Task {
    enum Kind { Write, Sweep, Clear, Measure } kind = Write;
    std::string key;
    std::vector<uint8_t> meta, data;   // Write of a blob
    ImagePtr image;                    // Write of an image (its pixels are written as they are)
    int elementSize = 1;
    size_t bytes = 0;
};

std::atomic<bool> g_abort{ false };

struct State {
    // An exit that skipped Shutdown() still stops the thread before the process state goes.
    ~State()
    {
        if (!thread.joinable()) return;
        {
            std::lock_guard lock(mutex);
            quit = true;
            queue.clear();
            g_abort = true;
        }
        cv.notify_all();
        thread.join();
    }
    std::mutex mutex;
    std::condition_variable cv;
    Config config;
    std::wstring folder;       // resolved
    bool folderBad = false;    // could not be created or written: stop trying until reconfigured
    int failures = 0;          // consecutive failed writes
    std::deque<Task> queue;
    size_t queuedBytes = 0;
    bool busy = false, quit = false, exporting = false, paused = false;
    std::thread thread;
    // Approximate size of the folder: measured by the first sweep, then grown by our writes.
    bool totalKnown = false;
    uint64_t total = 0;
    Usage usage;
} g;

std::atomic<int> g_codec{ -1 };
std::atomic<uint64_t> g_hits, g_misses, g_rejected, g_stored, g_dropped, g_bytesRead, g_bytesWritten;

std::wstring ResolvedFolder()
{
    std::lock_guard lock(g.mutex);
    if (g.folder.empty()) g.folder = g.config.dir.empty() ? DefaultDir() : g.config.dir;
    return g.folder;
}

// Writes `data` to the open file in chunks, stopping when the cache shuts down.
bool WriteAll(HANDLE h, const void* p, size_t n)
{
    auto* b = static_cast<const uint8_t*>(p);
    while (n) {
        if (g_abort) return false;
        const DWORD take = (DWORD)std::min(n, kChunk);
        DWORD done = 0;
        if (!WriteFile(h, b, take, &done, nullptr) || done != take) return false;
        b += take; n -= take;
    }
    return true;
}

bool ReadAll(HANDLE h, void* p, size_t n)
{
    auto* b = static_cast<uint8_t*>(p);
    while (n) {
        const DWORD take = (DWORD)std::min(n, kChunk);
        DWORD done = 0;
        if (!ReadFile(h, b, take, &done, nullptr) || done != take) return false;
        b += take; n -= take;
    }
    return true;
}

// Images are stored raw: on an SSD reading the raw pixels is about 4x faster than reading half the
// bytes and decompressing them (zstd level 1 on grouped half floats; tools/bench_disk_cache.cpp),
// and rendered images with grain compress poorly anyway. Other blobs use zstd level 1 when it
// saves at least a quarter.
bool WriteEntry(const std::wstring& folder, const std::string& key, const uint8_t* meta, size_t metaSize,
                const uint8_t* data, size_t dataSize, int elementSize, bool compress, uint64_t& written)
{
    if (key.size() > kMaxKey || metaSize > kMaxMeta) return false;
    std::vector<uint8_t> packed;   // compressed data, when it pays
    const int codec = g_codec.load() >= 0 ? g_codec.load() : compress ? -1 : 0;
    if (codec != 0 && dataSize >= 4096) {
        std::vector<uint8_t> grouped;
        const uint8_t* src = data;
        if (elementSize > 1) {
            grouped.resize(dataSize);
            Shuffle(data, grouped.data(), dataSize, elementSize);
            src = grouped.data();
        }
        packed.resize(ZSTD_compressBound(dataSize));
        ZSTD_CCtx* cctx = ZSTD_createCCtx();
        ZSTD_CCtx_setParameter(cctx, ZSTD_c_compressionLevel, 1);
        // Compressed in slices so a shutdown does not wait for a whole frame.
        ZSTD_outBuffer out{ packed.data(), packed.size(), 0 };
        size_t pos = 0;
        bool ok = true;
        while (ok) {
            if (g_abort) { ok = false; break; }
            const size_t take = std::min(kChunk / 2, dataSize - pos);
            ZSTD_inBuffer in{ src + pos, take, 0 };
            const bool last = pos + take == dataSize;
            size_t r;
            do r = ZSTD_compressStream2(cctx, &out, &in, last ? ZSTD_e_end : ZSTD_e_continue);
            while (!ZSTD_isError(r) && (in.pos < in.size || (last && r != 0)));
            if (ZSTD_isError(r)) ok = false;
            pos += take;
            if (last) break;
        }
        ZSTD_freeCCtx(cctx);
        if (!ok) return false;
        packed.resize(out.pos);
        if (codec < 0 && packed.size() > dataSize / 4 * 3) packed.clear();   // not worth decompressing
    }
    Header hd{};
    memcpy(hd.magic, kMagic, 8);
    hd.version = kFormatVersion;
    const bool zstd = !packed.empty();
    hd.codec = zstd ? 1 : 0;
    hd.elementSize = uint8_t(zstd ? std::max(1, elementSize) : 1);
    hd.keySize = (uint32_t)key.size();
    hd.metaSize = (uint32_t)metaSize;
    hd.dataSize = dataSize;
    const uint8_t* stored = zstd ? packed.data() : data;
    hd.storedSize = zstd ? packed.size() : dataSize;
    Hasher hash;
    hash.update(meta, metaSize);
    hash.update(stored, size_t(hd.storedSize));
    hd.hash = hash.final();

    const std::wstring final = folder + L"\\" + FromUtf8(EntryName(key));
    static std::atomic<uint32_t> serial{ 0 };
    const std::wstring tmp = final + L"." + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(++serial) + L".tmp";
    HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    bool ok = WriteAll(h, &hd, sizeof(hd)) && WriteAll(h, key.data(), key.size()) && WriteAll(h, meta, metaSize) &&
              WriteAll(h, stored, size_t(hd.storedSize));
    CloseHandle(h);
    // Only a complete file gets the entry's name.
    ok = ok && MoveFileExW(tmp.c_str(), final.c_str(), MOVEFILE_REPLACE_EXISTING);
    if (!ok) { DeleteFileW(tmp.c_str()); return false; }
    written = sizeof(hd) + key.size() + metaSize + hd.storedSize;
    return true;
}

// Opens an entry and checks its header; the reader then takes the meta and the data.
class Reader {
public:
    enum Result { Missing, Rejected, Ok };
    Result open(const std::wstring& path, const std::string& key)
    {
        m_h = CreateFileW(path.c_str(), GENERIC_READ | FILE_WRITE_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr,
                          OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
        if (m_h == INVALID_HANDLE_VALUE && GetLastError() == ERROR_ACCESS_DENIED)
            m_h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                              FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
        if (m_h == INVALID_HANDLE_VALUE) return Missing;
        LARGE_INTEGER size{};
        if (!GetFileSizeEx(m_h, &size) || !ReadAll(m_h, &m_hd, sizeof(m_hd))) return Rejected;
        if (memcmp(m_hd.magic, kMagic, 8) || m_hd.version != kFormatVersion || m_hd.keySize != key.size() ||
            m_hd.metaSize > kMaxMeta || m_hd.codec > 1 || (m_hd.codec == 0 && m_hd.storedSize != m_hd.dataSize) ||
            !(m_hd.elementSize == 1 || m_hd.elementSize == 2 || m_hd.elementSize == 4) ||
            uint64_t(size.QuadPart) != sizeof(m_hd) + m_hd.keySize + m_hd.metaSize + m_hd.storedSize)
            return Rejected;
        std::string stored(key.size(), '\0');
        if (!ReadAll(m_h, stored.data(), stored.size()) || stored != key) return Rejected;
        m_meta.resize(m_hd.metaSize);
        if (!ReadAll(m_h, m_meta.data(), m_meta.size())) return Rejected;
        m_bytes = uint64_t(size.QuadPart);
        return Ok;
    }
    const std::vector<uint8_t>& meta() const { return m_meta; }
    uint64_t dataSize() const { return m_hd.dataSize; }
    uint64_t fileSize() const { return m_bytes; }
    // Reads and checks the data into `dst` (dataSize() bytes).
    bool data(uint8_t* dst)
    {
        Hasher hash;
        hash.update(m_meta.data(), m_meta.size());
        if (m_hd.codec == 0) {
            if (!ReadAll(m_h, dst, size_t(m_hd.dataSize))) return false;
            hash.update(dst, size_t(m_hd.dataSize));
            return hash.final() == m_hd.hash;
        }
        std::vector<uint8_t> packed(size_t(m_hd.storedSize));
        if (!ReadAll(m_h, packed.data(), packed.size())) return false;
        hash.update(packed.data(), packed.size());
        if (hash.final() != m_hd.hash) return false;
        std::vector<uint8_t> grouped;
        uint8_t* out = dst;
        if (m_hd.elementSize > 1) { grouped.resize(size_t(m_hd.dataSize)); out = grouped.data(); }
        const size_t n = ZSTD_decompress(out, size_t(m_hd.dataSize), packed.data(), packed.size());
        if (ZSTD_isError(n) || n != m_hd.dataSize) return false;
        if (m_hd.elementSize > 1) Unshuffle(grouped.data(), dst, size_t(m_hd.dataSize), m_hd.elementSize);
        return true;
    }
    // Marks the entry as just used (the size limit removes the least recently used first).
    void touch()
    {
        FILETIME written{}, now{};
        GetSystemTimeAsFileTime(&now);
        if (!GetFileTime(m_h, nullptr, nullptr, &written)) return;
        const uint64_t age = ((uint64_t(now.dwHighDateTime) << 32 | now.dwLowDateTime) -
                              (uint64_t(written.dwHighDateTime) << 32 | written.dwLowDateTime)) / 10000000ull;
        if (age > 600) SetFileTime(m_h, nullptr, nullptr, &now);
    }
    ~Reader() { if (m_h != INVALID_HANDLE_VALUE) CloseHandle(m_h); }

private:
    HANDLE m_h = INVALID_HANDLE_VALUE;
    Header m_hd{};
    std::vector<uint8_t> m_meta;
    uint64_t m_bytes = 0;
};

// Image meta: dimensions, layout and the fields an Image carries besides its pixels.
#pragma pack(push, 1)
struct ImageMeta {
    uint32_t width, height;
    uint8_t type, hasAlpha, straightAlpha, reserved;
    int32_t fullW, fullH;
};
#pragma pack(pop)

void Count(Reader::Result r, uint64_t bytes)
{
    if (r == Reader::Ok) { ++g_hits; g_bytesRead += bytes; }
    else if (r == Reader::Missing) ++g_misses;
    else { ++g_rejected; ++g_misses; }
}

void Reject(const std::wstring& path, const char* why)
{
    Log("disk cache: rejected %s (%s)", ToUtf8(GetFileName(path)).c_str(), why);
    DeleteFileW(path.c_str());   // stale or damaged: the next store writes it again
}

ImagePtr ReadImage(const std::wstring& path, const std::string& key, Reader::Result& result, uint64_t& bytes)
{
    Reader r;
    result = r.open(path, key);
    if (result != Reader::Ok) {
        if (result == Reader::Rejected) Reject(path, "header");
        return nullptr;
    }
    result = Reader::Rejected;
    const auto& m = r.meta();
    ImageMeta im{};
    if (m.size() < sizeof(im)) { Reject(path, "meta"); return nullptr; }
    memcpy(&im, m.data(), sizeof(im));
    if (im.type > uint8_t(PixelType::F32) || !im.width || !im.height || im.width > 1u << 17 || im.height > 1u << 17 ||
        r.dataSize() != uint64_t(im.width) * im.height * 4 * BytesPerChannel(PixelType(im.type))) {
        Reject(path, "layout");
        return nullptr;
    }
    auto img = std::make_shared<Image>();
    img->width = (int)im.width;
    img->height = (int)im.height;
    img->type = PixelType(im.type);
    img->hasAlpha = im.hasAlpha != 0;
    img->straightAlpha = im.straightAlpha != 0;
    img->fullW = im.fullW;
    img->fullH = im.fullH;
    img->description.assign(m.begin() + sizeof(im), m.end());
    img->data.resize(size_t(r.dataSize()));
    if (!r.data(img->data.data())) { Reject(path, "data"); return nullptr; }
    r.touch();
    result = Reader::Ok;
    bytes = r.fileSize();
    return img;
}

void SweepFolder(const std::wstring& folder, uint64_t limit, bool clearAll, Usage* usage)
{
    struct Entry { uint64_t time, size; std::wstring name; };
    std::vector<Entry> entries;
    uint64_t total = 0;
    FILETIME nowFt{};
    GetSystemTimeAsFileTime(&nowFt);
    const uint64_t now = uint64_t(nowFt.dwHighDateTime) << 32 | nowFt.dwLowDateTime;
    WIN32_FIND_DATAW fd;
    HANDLE f = FindFirstFileExW((folder + L"\\*").c_str(), FindExInfoBasic, &fd, FindExSearchNameMatch, nullptr, FIND_FIRST_EX_LARGE_FETCH);
    if (f == INVALID_HANDLE_VALUE) {
        if (usage) *usage = Usage{ true, false, 0, 0 };
        return;
    }
    do {
        if (g_abort) break;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        const std::wstring name = fd.cFileName;
        const uint64_t size = uint64_t(fd.nFileSizeHigh) << 32 | fd.nFileSizeLow;
        const uint64_t time = uint64_t(fd.ftLastWriteTime.dwHighDateTime) << 32 | fd.ftLastWriteTime.dwLowDateTime;
        const bool entry = name.size() > 4 && name.compare(name.size() - 4, 4, L".lbc") == 0;
        const bool tmp = name.size() > 4 && name.compare(name.size() - 4, 4, L".tmp") == 0 && name.find(L".lbc.") != std::wstring::npos;
        // Leftovers of an interrupted write (another process may still be writing a recent one).
        if (tmp && (clearAll || now - time > 3600ull * 10000000ull)) { DeleteFileW((folder + L"\\" + name).c_str()); continue; }
        if (!entry) continue;
        if (clearAll) { DeleteFileW((folder + L"\\" + name).c_str()); continue; }
        entries.push_back({ time, size, name });
        total += size;
    } while (FindNextFileW(f, &fd));
    FindClose(f);
    if (usage) {
        *usage = Usage{ true, false, total, entries.size() };
        return;
    }
    if (clearAll) {
        std::lock_guard lock(g.mutex);
        g.total = 0;
        g.totalKnown = true;
        return;
    }
    size_t removed = 0;
    if (total > limit) {
        std::sort(entries.begin(), entries.end(), [](const Entry& a, const Entry& b) { return a.time < b.time; });
        const uint64_t target = limit / 10 * 9;   // some room, so the next writes do not sweep again at once
        for (const Entry& e : entries) {
            if (total <= target || g_abort) break;
            if (DeleteFileW((folder + L"\\" + e.name).c_str()) || GetLastError() == ERROR_FILE_NOT_FOUND) { total -= e.size; ++removed; }
        }
    }
    Log("disk cache: sweep %zu entries, %.1f MB, %zu removed (limit %.0f MB)", entries.size(), total / 1048576.0, removed,
        limit / 1048576.0);
    std::lock_guard lock(g.mutex);
    g.total = total;
    g.totalKnown = true;
}

bool EnsureFolder(const std::wstring& folder)
{
    if (folder.empty()) return false;
    if (IsDirectory(folder)) return true;
    // Create missing parents too (a chosen folder may not exist yet).
    for (size_t i = folder.find(L'\\', 3); i != std::wstring::npos; i = folder.find(L'\\', i + 1))
        CreateDirectoryW(folder.substr(0, i).c_str(), nullptr);
    CreateDirectoryW(folder.c_str(), nullptr);
    return IsDirectory(folder);
}

void WorkerLoop()
{
    SetThreadPriority(GetCurrentThread(), THREAD_MODE_BACKGROUND_BEGIN);   // lowest CPU and I/O priority
    std::unique_lock lock(g.mutex);
    while (true) {
        // A pause that lasts (a frame that never arrives) does not hold the writes forever.
        if (!g.cv.wait_for(lock, std::chrono::seconds(3), [] { return g.quit || (!g.queue.empty() && !g.paused); }) && g.queue.empty())
            continue;
        if (g.quit && (g.queue.empty() || g_abort)) break;
        Task t = std::move(g.queue.front());
        g.queue.pop_front();
        g.queuedBytes -= t.bytes;
        g.busy = true;
        const Config config = g.config;
        const bool folderBad = g.folderBad;
        lock.unlock();
        const std::wstring folder = ResolvedFolder();

        bool sweep = false;
        // A frame decoded twice (the plan changed meanwhile) is written once.
        const bool exists = t.kind == Task::Write &&
                            GetFileAttributesW((folder + L"\\" + FromUtf8(EntryName(t.key))).c_str()) != INVALID_FILE_ATTRIBUTES;
        if (t.kind == Task::Write && !exists && !folderBad && config.enabled && config.limitBytes) {
            uint64_t written = 0;
            bool ok = EnsureFolder(folder);
            if (ok && t.image) {
                ImageMeta im{ (uint32_t)t.image->width, (uint32_t)t.image->height, uint8_t(t.image->type), t.image->hasAlpha,
                              t.image->straightAlpha, 0, t.image->fullW, t.image->fullH };
                std::vector<uint8_t> meta(sizeof(im));
                memcpy(meta.data(), &im, sizeof(im));
                meta.insert(meta.end(), t.image->description.begin(), t.image->description.end());
                ok = WriteEntry(folder, t.key, meta.data(), meta.size(), t.image->data.data(), t.image->data.size(),
                                (int)BytesPerChannel(t.image->type), false, written);
            } else if (ok) {
                ok = WriteEntry(folder, t.key, t.meta.data(), t.meta.size(), t.data.data(), t.data.size(), t.elementSize, true, written);
            }
            lock.lock();
            if (ok) {
                ++g_stored;
                g_bytesWritten += written;
                g.total += written;
                // The first write of a session measures the folder once; afterwards only when over the limit.
                sweep = !g.totalKnown || g.total > config.limitBytes;
                if (!g.totalKnown) g.totalKnown = true;   // the sweep below sets the real figure
            } else if (!g_abort) {
                ++g_dropped;
                // A folder that cannot be written (or a full disk) is not retried for every frame.
                if (++g.failures >= 3 || !IsDirectory(folder)) {
                    if (!g.folderBad) Log("disk cache: cannot write to %s: off until the settings change", ToUtf8(folder).c_str());
                    g.folderBad = true;
                }
            }
            if (ok) g.failures = 0;
            lock.unlock();
        } else if (t.kind == Task::Write && !exists) {
            ++g_dropped;
        }
        if (t.kind == Task::Sweep || sweep) SweepFolder(folder, config.limitBytes, false, nullptr);
        if (t.kind == Task::Clear) {
            SweepFolder(folder, 0, true, nullptr);
            Log("disk cache: cleared %s", ToUtf8(folder).c_str());
        }
        if (t.kind == Task::Measure) {
            Usage u;
            SweepFolder(folder, 0, false, &u);
            std::lock_guard l(g.mutex);
            g.usage = u;
        }
        lock.lock();
        g.busy = false;
        if (t.kind == Task::Measure) g.usage.measuring = false;
    }
}

// Caller holds the mutex.
void Enqueue(Task t)
{
    if (g.quit) return;
    if (!g.thread.joinable()) g.thread = std::thread(WorkerLoop);
    g.queuedBytes += t.bytes;
    g.queue.push_back(std::move(t));
    g.cv.notify_one();
}

bool AcceptWrite(size_t bytes)
{
    if (!g.config.enabled || !g.config.limitBytes || g.folderBad || g.quit) return false;
    if (bytes > g.config.limitBytes / 4) return false;   // would push out most of the cache
    // Bounded backlog: at most a few frames wait, fewer while exporting (measured: an export of
    // filtered 4K frames takes the same time with these writes as with the cache off).
    const size_t maxItems = g.exporting ? 2 : 8;
    const size_t maxBytes = size_t(1) << 30;
    const size_t writes = (size_t)std::count_if(g.queue.begin(), g.queue.end(), [](const Task& t) { return t.kind == Task::Write; });
    if (writes >= maxItems || g.queuedBytes + bytes > maxBytes) {
        ++g_dropped;
        return false;
    }
    return true;
}

}  // namespace

void Configure(const Config& config)
{
    std::lock_guard lock(g.mutex);
    if (g.config == config) return;
    if (g.config.dir != config.dir) {
        g.folder.clear();
        g.totalKnown = false;
        g.total = 0;
        g.usage = Usage{};
    }
    g.config = config;
    g.folderBad = false;
    g.failures = 0;
}

bool Active()
{
    std::lock_guard lock(g.mutex);
    return g.config.enabled && g.config.limitBytes && !g.folderBad;
}

std::wstring DefaultDir() { return GetLocalDataDir() + L"\\cache"; }

std::wstring Folder() { return ResolvedFolder(); }

std::string FileIdentity(const std::wstring& path, bool* recent)
{
    WIN32_FILE_ATTRIBUTE_DATA a;
    if (path.empty() || !GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &a) || (a.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
        if (recent) *recent = false;
        return std::string();
    }
    const uint64_t size = uint64_t(a.nFileSizeHigh) << 32 | a.nFileSizeLow;
    const uint64_t time = uint64_t(a.ftLastWriteTime.dwHighDateTime) << 32 | a.ftLastWriteTime.dwLowDateTime;
    if (recent) {
        FILETIME nowFt;
        GetSystemTimeAsFileTime(&nowFt);
        const uint64_t now = uint64_t(nowFt.dwHighDateTime) << 32 | nowFt.dwLowDateTime;
        *recent = now < time + 3 * 10000000ull;
    }
    return ToUtf8(ToLower(path)) + "|" + std::to_string(size) + "|" + std::to_string(time);
}

std::string EntryName(const std::string& key)
{
    char name[48];
    snprintf(name, sizeof(name), "%016llx%016llx.lbc", (unsigned long long)Fnv(key, 0xCBF29CE484222325ull),
             (unsigned long long)Fnv(key, 0x84222325CBF29CE4ull ^ key.size()));
    return name;
}

bool LoadBlob(const std::string& key, std::vector<uint8_t>* meta, std::vector<uint8_t>& data)
{
    if (!Active()) return false;
    const std::wstring path = ResolvedFolder() + L"\\" + FromUtf8(EntryName(key));
    Reader r;
    Reader::Result result = r.open(path, key);
    if (result == Reader::Ok) {
        bool ok = false;
        try {
            data.resize(size_t(r.dataSize()));
            ok = r.data(data.data());
        } catch (const std::bad_alloc&) {
        }
        if (ok) {
            if (meta) *meta = r.meta();
            r.touch();
        } else {
            result = Reader::Rejected;
        }
    }
    if (result == Reader::Rejected) Reject(path, "blob");
    Count(result, r.fileSize());
    return result == Reader::Ok;
}

void StoreBlob(const std::string& key, std::vector<uint8_t> meta, std::vector<uint8_t> data, int elementSize)
{
    std::lock_guard lock(g.mutex);
    const size_t bytes = meta.size() + data.size();
    if (!AcceptWrite(bytes)) return;
    Task t;
    t.key = key;
    t.meta = std::move(meta);
    t.data = std::move(data);
    t.elementSize = std::clamp(elementSize, 1, 4);
    if (t.elementSize == 3) t.elementSize = 1;
    t.bytes = bytes;
    Enqueue(std::move(t));
}

ImagePtr LoadImageEntry(const std::string& key)
{
    if (!Active()) return nullptr;
    const std::wstring path = ResolvedFolder() + L"\\" + FromUtf8(EntryName(key));
    Reader::Result result = Reader::Rejected;
    uint64_t bytes = 0;
    ImagePtr img;
    try {
        img = ReadImage(path, key, result, bytes);
    } catch (const std::bad_alloc&) {   // out of memory for a big frame: decode it instead
        result = Reader::Rejected;
    }
    Count(result, bytes);
    return img;
}

void StoreImageEntry(const std::string& key, ImagePtr image)
{
    if (!image || !image->valid() || image->data.size() != image->rowBytes() * image->height) return;
    std::lock_guard lock(g.mutex);
    if (!AcceptWrite(image->data.size())) return;
    Task t;
    t.key = key;
    t.bytes = image->data.size();
    t.image = std::move(image);
    Enqueue(std::move(t));
}

void SetExporting(bool exporting)
{
    std::lock_guard lock(g.mutex);
    g.exporting = exporting;
}

void SetPaused(bool paused)
{
    {
        std::lock_guard lock(g.mutex);
        if (g.paused == paused) return;
        g.paused = paused;
    }
    if (!paused) g.cv.notify_one();
}

Stats GetStats()
{
    return Stats{ g_hits, g_misses, g_rejected, g_stored, g_dropped, g_bytesRead, g_bytesWritten };
}

void RequestUsage()
{
    std::lock_guard lock(g.mutex);
    if (g.usage.measuring) return;
    g.usage.measuring = true;
    Task t;
    t.kind = Task::Measure;
    Enqueue(std::move(t));
}

Usage GetUsage()
{
    std::lock_guard lock(g.mutex);
    return g.usage;
}

void RequestClear()
{
    std::lock_guard lock(g.mutex);
    // Pending writes would refill what is being cleared.
    for (auto it = g.queue.begin(); it != g.queue.end();)
        if (it->kind == Task::Write) { g.queuedBytes -= it->bytes; it = g.queue.erase(it); } else ++it;
    g.usage.measuring = true;
    Task t;
    t.kind = Task::Clear;
    Enqueue(std::move(t));
    Task m;
    m.kind = Task::Measure;
    Enqueue(std::move(m));
}

void RequestSweep()
{
    std::lock_guard lock(g.mutex);
    Task t;
    t.kind = Task::Sweep;
    Enqueue(std::move(t));
}

void Shutdown()
{
    const bool drain = _wgetenv(L"SP_TEST_DISK_CACHE_DRAIN") != nullptr;
    std::thread thread;
    {
        std::lock_guard lock(g.mutex);
        if (!drain) {
            const size_t dropped = (size_t)std::count_if(g.queue.begin(), g.queue.end(), [](const Task& t) { return t.kind == Task::Write; });
            g_dropped += dropped;
            g.queue.clear();
            g.queuedBytes = 0;
            g_abort = true;
        }
        g.quit = true;
        thread = std::move(g.thread);
    }
    g.cv.notify_all();
    if (thread.joinable()) thread.join();
    const Stats s = GetStats();
    if (s.hits || s.misses || s.stored)
        Log("disk cache: %llu hits, %llu misses (%llu rejected), %llu stored, %llu dropped, %.1f MB read, %.1f MB written",
            s.hits, s.misses, s.rejected, s.stored, s.dropped, s.bytesRead / 1048576.0, s.bytesWritten / 1048576.0);
}

bool WriteEntryNow(const std::string& key, const std::vector<uint8_t>& meta, const std::vector<uint8_t>& data, int elementSize)
{
    const std::wstring folder = ResolvedFolder();
    uint64_t written = 0;
    return EnsureFolder(folder) && WriteEntry(folder, key, meta.data(), meta.size(), data.data(), data.size(), elementSize, true, written);
}

bool StoreImageNow(const std::string& key, const ImagePtr& image)
{
    if (!image || !image->valid()) return false;
    ImageMeta im{ (uint32_t)image->width, (uint32_t)image->height, uint8_t(image->type), image->hasAlpha, image->straightAlpha, 0,
                  image->fullW, image->fullH };
    std::vector<uint8_t> meta(sizeof(im));
    memcpy(meta.data(), &im, sizeof(im));
    meta.insert(meta.end(), image->description.begin(), image->description.end());
    const std::wstring folder = ResolvedFolder();
    uint64_t written = 0;
    return EnsureFolder(folder) && WriteEntry(folder, key, meta.data(), meta.size(), image->data.data(), image->data.size(),
                                              (int)BytesPerChannel(image->type), false, written);
}

ImagePtr DecodeImageEntry(const std::wstring& path, const std::string& key)
{
    Reader::Result result;
    uint64_t bytes = 0;
    return ReadImage(path, key, result, bytes);
}

void SweepNow(uint64_t limitBytes) { SweepFolder(ResolvedFolder(), limitBytes, false, nullptr); }

void SetCodecForTests(int codec) { g_codec = codec; }

}  // namespace DiskCache
