// Disk cache: bit-exact round trips, rejection of damaged files, keys, size limit.
#include "DiskCache.h"
#include "Platform.h"

#include <windows.h>
#include <shellapi.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <vector>

namespace {

int g_failures = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++g_failures; } } while (0)

std::wstring g_dir;

ImagePtr MakeImage(PixelType type, bool alpha, int w, int h, unsigned seed, bool smooth)
{
    auto img = std::make_shared<Image>();
    img->width = w;
    img->height = h;
    img->type = type;
    img->hasAlpha = alpha;
    img->straightAlpha = alpha && seed % 2;
    img->fullW = w * 2;
    img->fullH = h * 2;
    img->description = "EXR \xC2\xB7 test " + std::to_string(seed);
    img->data.resize(size_t(w) * h * 4 * BytesPerChannel(type));
    std::mt19937 rng(seed);
    for (size_t i = 0; i < img->data.size(); ++i)
        img->data[i] = smooth ? uint8_t((i / 64) & 0xFF) ^ uint8_t(rng() & 1) : uint8_t(rng());
    return img;
}

bool Same(const ImagePtr& a, const ImagePtr& b)
{
    return a && b && a->width == b->width && a->height == b->height && a->type == b->type && a->hasAlpha == b->hasAlpha &&
           a->straightAlpha == b->straightAlpha && a->fullW == b->fullW && a->fullH == b->fullH &&
           a->description == b->description && a->data == b->data && b->error.empty();
}

std::wstring EntryPath(const std::string& key) { return g_dir + L"\\" + FromUtf8(DiskCache::EntryName(key)); }

uint64_t Size(const std::wstring& p)
{
    WIN32_FILE_ATTRIBUTE_DATA a{};
    if (!GetFileAttributesExW(p.c_str(), GetFileExInfoStandard, &a)) return 0;
    return uint64_t(a.nFileSizeHigh) << 32 | a.nFileSizeLow;
}

void SetAge(const std::wstring& p, int secondsAgo)
{
    HANDLE h = CreateFileW(p.c_str(), FILE_WRITE_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    FILETIME now;
    GetSystemTimeAsFileTime(&now);
    ULARGE_INTEGER t{ now.dwLowDateTime, now.dwHighDateTime };
    t.QuadPart -= uint64_t(secondsAgo) * 10000000ull;
    FILETIME ft{ t.LowPart, t.HighPart };
    SetFileTime(h, nullptr, nullptr, &ft);
    CloseHandle(h);
}

void RoundTrips()
{
    int n = 0;
    for (int codec : { 0, 1, -1 })
        for (PixelType type : { PixelType::U8, PixelType::U16, PixelType::F16, PixelType::F32 })
            for (bool alpha : { false, true })
                for (bool smooth : { false, true }) {
                    DiskCache::SetCodecForTests(codec);
                    const std::string key = "roundtrip|" + std::to_string(n);
                    ImagePtr img = MakeImage(type, alpha, 67, 33, ++n, smooth);
                    CHECK(DiskCache::StoreImageNow(key, img));
                    CHECK(Same(img, DiskCache::LoadImageEntry(key)));
                    CHECK(Same(img, DiskCache::DecodeImageEntry(EntryPath(key), key)));
                }
    DiskCache::SetCodecForTests(-1);
    // Another key never reads this entry, even with the same file name forced.
    const std::string key = "roundtrip|1";
    CHECK(DiskCache::LoadImageEntry("roundtrip|1 ") == nullptr);
    CHECK(DiskCache::DecodeImageEntry(EntryPath(key), "roundtrip|2") == nullptr);
    // Blobs with meta.
    std::vector<uint8_t> meta = { 1, 2, 3 }, data(100000), m2, d2;
    for (size_t i = 0; i < data.size(); ++i) data[i] = uint8_t(i * 7 / 1000);
    CHECK(DiskCache::WriteEntryNow("blob|a", meta, data, 4));
    CHECK(DiskCache::LoadBlob("blob|a", &m2, d2) && m2 == meta && d2 == data);
    CHECK(DiskCache::WriteEntryNow("blob|empty", {}, {}, 1));
    CHECK(DiskCache::LoadBlob("blob|empty", nullptr, d2) && d2.empty());
}

void Damaged()
{
    for (int codec : { 0, 1 }) {
        DiskCache::SetCodecForTests(codec);
        const std::string key = "damaged|" + std::to_string(codec);
        ImagePtr img = MakeImage(PixelType::F16, true, 128, 64, 99, true);
        const std::wstring path = EntryPath(key);
        // Truncated.
        CHECK(DiskCache::StoreImageNow(key, img));
        const uint64_t size = Size(path);
        HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
        LARGE_INTEGER at{};
        at.QuadPart = LONGLONG(size - 5);
        SetFilePointerEx(h, at, nullptr, FILE_BEGIN);
        SetEndOfFile(h);
        CloseHandle(h);
        CHECK(DiskCache::LoadImageEntry(key) == nullptr);
        CHECK(Size(path) == 0);   // removed, so it is written again
        // Right size, changed content (lost data after a power cut).
        CHECK(DiskCache::StoreImageNow(key, img));
        h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
        at.QuadPart = LONGLONG(Size(path) - 100);
        SetFilePointerEx(h, at, nullptr, FILE_BEGIN);
        const uint32_t zero = 0x12345678;
        DWORD done;
        WriteFile(h, &zero, 4, &done, nullptr);
        CloseHandle(h);
        CHECK(DiskCache::LoadImageEntry(key) == nullptr);
    }
    DiskCache::SetCodecForTests(-1);
    // A foreign file under an entry name.
    const std::string key = "foreign";
    HANDLE h = CreateFileW(EntryPath(key).c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    const char junk[] = "not a cache entry at all, just some bytes";
    DWORD done;
    WriteFile(h, junk, sizeof(junk), &done, nullptr);
    CloseHandle(h);
    CHECK(DiskCache::LoadImageEntry(key) == nullptr);
    // Missing: a plain miss.
    CHECK(DiskCache::LoadImageEntry("never stored") == nullptr);
    CHECK(DiskCache::GetStats().rejected >= 5);
}

void Identity()
{
    const std::wstring file = g_dir + L"\\source.bin";
    auto write = [&](const char* text) {
        HANDLE h = CreateFileW(file.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
        DWORD done;
        WriteFile(h, text, (DWORD)strlen(text), &done, nullptr);
        CloseHandle(h);
    };
    write("first render");
    bool recent = false;
    const std::string a = DiskCache::FileIdentity(file, &recent);
    CHECK(!a.empty() && recent);
    SetAge(file, 60);
    const std::string b = DiskCache::FileIdentity(file, &recent);
    CHECK(a != b && !recent);                           // last-write time
    write("second render, longer");
    SetAge(file, 60);
    CHECK(DiskCache::FileIdentity(file) != b);          // size (and time)
    write("same size render");                          // 16 bytes, like a 16-byte rewrite
    SetAge(file, 60);
    const std::string c = DiskCache::FileIdentity(file);
    write("same size RENDER");
    SetAge(file, 30);
    CHECK(DiskCache::FileIdentity(file) != c);          // same name and size, newer time
    CHECK(DiskCache::FileIdentity(g_dir + L"\\missing.bin").empty());
    CHECK(DiskCache::EntryName("a|b") != DiskCache::EntryName("a|c"));
    DeleteFileW(file.c_str());
}

void Sweep()
{
    const std::wstring dir = g_dir + L"\\sweep";
    CreateDirectoryW(dir.c_str(), nullptr);
    DiskCache::Configure({ true, dir, uint64_t(1) << 30 });
    DiskCache::SetCodecForTests(0);
    std::vector<std::wstring> paths;
    uint64_t each = 0;
    for (int i = 0; i < 10; ++i) {
        const std::string key = "sweep|" + std::to_string(i);
        CHECK(DiskCache::StoreImageNow(key, MakeImage(PixelType::U8, true, 100, 100, i, false)));
        paths.push_back(dir + L"\\" + FromUtf8(DiskCache::EntryName(key)));
        each = Size(paths.back());
        SetAge(paths.back(), 1000 - i * 10);   // entry 0 is the oldest
    }
    // A recently used old entry survives: reading it marks it as used.
    SetAge(paths[1], 5000);
    CHECK(DiskCache::LoadImageEntry("sweep|1") != nullptr);
    DiskCache::SweepNow(each * 6);
    uint64_t total = 0;
    for (auto& p : paths) total += Size(p);
    CHECK(total <= each * 6);
    CHECK(Size(paths[0]) == 0 && Size(paths[2]) == 0);   // oldest first
    CHECK(Size(paths[1]) > 0 && Size(paths[9]) > 0 && Size(paths[8]) > 0);
    DiskCache::SetCodecForTests(-1);
}

void Background()
{
    const std::wstring dir = g_dir + L"\\async";
    DiskCache::Configure({ true, dir, uint64_t(1) << 30 });
    std::vector<ImagePtr> imgs;
    for (int i = 0; i < 3; ++i) imgs.push_back(MakeImage(PixelType::F32, i == 1, 300, 200, 50 + i, true));
    auto storeAll = [&] { for (int i = 0; i < 3; ++i) DiskCache::StoreImageEntry("async|" + std::to_string(i), imgs[i]); };
    auto usage = [] {
        for (int i = 0; i < 500; ++i) {
            const DiskCache::Usage u = DiskCache::GetUsage();
            if (u.ready && !u.measuring) return u;
            Sleep(10);
        }
        return DiskCache::Usage{};
    };
    // Size on request and clearing run on the background thread, after the queued writes.
    storeAll();
    DiskCache::RequestUsage();
    DiskCache::Usage u = usage();
    CHECK(u.ready && u.entries == 3 && u.bytes > 3 * 300 * 200 * 16);
    DiskCache::RequestClear();
    u = usage();
    CHECK(u.ready && u.entries == 0 && u.bytes == 0);
    storeAll();
    SetEnvironmentVariableW(L"SP_TEST_DISK_CACHE_DRAIN", L"1");
    DiskCache::Shutdown();
    for (int i = 0; i < 3; ++i) CHECK(Same(imgs[i], DiskCache::LoadImageEntry("async|" + std::to_string(i))));
    // Switched off: nothing is read.
    DiskCache::Configure({ false, dir, uint64_t(1) << 30 });
    CHECK(DiskCache::LoadImageEntry("async|0") == nullptr);
}

}  // namespace

int main()
{
    wchar_t tmp[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    g_dir = std::wstring(tmp) + L"sp-disk-cache-test-" + std::to_wstring(GetCurrentProcessId());
    CreateDirectoryW(g_dir.c_str(), nullptr);
    DiskCache::Configure({ true, g_dir, uint64_t(1) << 30 });
    RoundTrips();
    Damaged();
    Identity();
    Sweep();
    Background();
    SHFILEOPSTRUCTW op{};
    const std::wstring from = g_dir + L'\0';
    op.wFunc = FO_DELETE;
    op.pFrom = from.c_str();
    op.fFlags = FOF_NO_UI;
    SHFileOperationW(&op);
    printf(g_failures ? "disk cache: %d FAILED\n" : "disk cache: all passed\n", g_failures);
    return g_failures ? 1 : 0;
}
