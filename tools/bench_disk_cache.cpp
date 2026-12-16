// Decode time versus disk cache read time, to decide what the cache stores.
// usage: DiskCacheBench <cache folder> <image files...>
// Every time is the median of several runs with the files in the OS file cache (warm); the cold
// figures add the bytes read at the measured uncached throughput of the drive.
#include "DiskCache.h"
#include "ExrLayers.h"
#include "ImageIO.h"
#include "Platform.h"

#include <windows.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <functional>
#include <vector>

namespace {

double Ms(const std::function<void()>& f, int runs = 5)
{
    std::vector<double> t;
    for (int i = 0; i < runs; ++i) {
        const auto a = std::chrono::steady_clock::now();
        f();
        t.push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - a).count());
    }
    std::sort(t.begin(), t.end());
    return t[t.size() / 2];
}

uint64_t FileSize(const std::wstring& p)
{
    WIN32_FILE_ATTRIBUTE_DATA a{};
    GetFileAttributesExW(p.c_str(), GetFileExInfoStandard, &a);
    return uint64_t(a.nFileSizeHigh) << 32 | a.nFileSizeLow;
}

// Uncached sequential read throughput of the drive holding `path`, in MB/s.
double DriveMBs(const std::wstring& path)
{
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_FLAG_NO_BUFFERING, nullptr);
    if (h == INVALID_HANDLE_VALUE) return 0;
    const size_t chunk = size_t(8) << 20;
    void* buf = VirtualAlloc(nullptr, chunk, MEM_COMMIT, PAGE_READWRITE);
    uint64_t total = 0;
    DWORD n = 0;
    const auto a = std::chrono::steady_clock::now();
    while (ReadFile(h, buf, (DWORD)chunk, &n, nullptr) && n) total += n;
    const double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - a).count();
    VirtualFree(buf, 0, MEM_RELEASE);
    CloseHandle(h);
    return total / 1048576.0 / s;
}

}  // namespace

int wmain(int argc, wchar_t** argv)
{
    if (argc < 3) return 1;
    InitImageIO();
    const std::wstring folder = argv[1];
    DiskCache::Configure({ true, folder, uint64_t(64) << 30 });
    printf("%-22s %-7s %9s %9s | %9s %8s | %9s %8s %6s\n", "file", "variant", "decode", "srcMB", "raw read", "rawMB", "zstd read",
           "zstdMB", "zstd%");
    double drive = 0;
    for (int i = 2; i < argc; ++i) {
        const std::wstring path = argv[i];
        if (!drive) drive = DriveMBs(path);
        const bool exr = GetFileExtension(path) == L".exr";
        // Every layer of a multi-layer EXR (what a stack of all its AOVs decodes), else the image.
        std::vector<LoadOptions> layers;
        if (exr) {
            const ExrInfo info = ReadExrInfo(path);
            for (const ExrLayer& l : info.layers) {
                LoadOptions o;
                if (!l.isRootColor) { o.part = l.part; o.channels = l.channels; }
                layers.push_back(o);
            }
        }
        if (layers.size() < 2) layers.assign(1, LoadOptions());
        std::vector<const LoadOptions*> opts;
        for (auto& o : layers) opts.push_back(&o);
        auto decode = [&] { return layers.size() > 1 ? LoadExrLayers(path, opts) : std::vector<ImagePtr>{ LoadImageFile(path) }; };
        std::vector<ImagePtr> full = decode();
        const double srcMB = FileSize(path) / 1048576.0;
        for (int proxy : { 1, 2, 4 }) {
            std::vector<ImagePtr> imgs = full;
            for (auto& im : imgs) im = Downscale(im, proxy);
            const double dec = Ms([&] { auto v = decode(); for (auto& im : v) im = Downscale(im, proxy); });
            double readMs[2] = {}, mb[2] = {};
            for (int codec : { 0, 1 }) {
                DiskCache::SetCodecForTests(codec);
                std::vector<std::wstring> paths;
                std::vector<std::string> keys;
                for (size_t k = 0; k < imgs.size(); ++k) {
                    keys.push_back("bench|" + ToUtf8(path) + "|" + std::to_string(proxy) + "|" + std::to_string(k) + "|" + std::to_string(codec));
                    DiskCache::StoreImageNow(keys.back(), imgs[k]);
                    paths.push_back(folder + L"\\" + FromUtf8(DiskCache::EntryName(keys.back())));
                    mb[codec] += FileSize(paths.back()) / 1048576.0;
                }
                for (size_t k = 0; k < imgs.size(); ++k) {
                    ImagePtr r = DiskCache::DecodeImageEntry(paths[k], keys[k]);
                    if (!r || r->data != imgs[k]->data) { printf("MISMATCH\n"); exit(2); }
                }
                readMs[codec] = Ms([&] {
                    for (size_t k = 0; k < imgs.size(); ++k) DiskCache::DecodeImageEntry(paths[k], keys[k]);
                });
                for (auto& p : paths) DeleteFileW(p.c_str());
            }
            char name[64];
            snprintf(name, sizeof(name), "%s", ToUtf8(GetFileName(path)).c_str());
            printf("%-22s proxy%d %7.1fms %7.1fMB | %7.1fms %6.1fMB | %7.1fms %6.1fMB %5.0f%%\n", name, proxy, dec, srcMB, readMs[0], mb[0],
                   readMs[1], mb[1], 100 * mb[1] / mb[0]);
        }
    }
    printf("drive uncached read: %.0f MB/s (cold time ~ warm time + MB / this)\n", drive);
    return 0;
}
