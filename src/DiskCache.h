#pragma once
// Persistent cache on disk: a general store of blobs by key (one file per entry, written in the
// background and renamed when complete) with a typed image layer on top. Nothing is read, scanned
// or started until the first entry is looked up or stored. Problems are logged, never shown as
// errors: a miss or an unusable folder leaves the normal path working.
#include "Image.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace DiskCache {

constexpr uint32_t kFormatVersion = 1;   // file layout; entries of another version are rejected

struct Config {
    bool enabled = true;
    std::wstring dir;          // "" = DefaultDir()
    uint64_t limitBytes = 0;   // 0 = disabled
    bool operator==(const Config&) const = default;
};
// Cheap: no file access. Called at startup and when the settings change.
void Configure(const Config& config);
bool Active();                           // enabled with a limit; the folder may still turn out unusable
std::wstring DefaultDir();               // <local data folder>\cache (resolves the data folder)
std::wstring Folder();                   // the folder in use

// Identity of a source file without reading it: full path, size and last-write time ("" = missing).
// `recent`: written in the last seconds, so it may still be growing (results are then not stored).
std::string FileIdentity(const std::wstring& path, bool* recent = nullptr);

// --- Blobs: `meta` is small and stored as it is; `data` may be compressed. `elementSize` (1, 2, 4)
// groups the bytes of numbers before compression (half / float / 16-bit pixels compress better).
bool LoadBlob(const std::string& key, std::vector<uint8_t>* meta, std::vector<uint8_t>& data);
// Asynchronous and low priority; dropped when the writer is behind, while exporting or at exit.
void StoreBlob(const std::string& key, std::vector<uint8_t> meta, std::vector<uint8_t> data, int elementSize = 1);

// --- Images (valid images only; bit-exact round trip).
ImagePtr LoadImageEntry(const std::string& key);
void StoreImageEntry(const std::string& key, ImagePtr image);

// While exporting fewer writes may wait.
void SetExporting(bool exporting);
// While the frame at the playhead is still being decoded the background work waits, so it never
// slows down the frame that was asked for.
void SetPaused(bool paused);

struct Stats {
    uint64_t hits = 0, misses = 0, rejected = 0, stored = 0, dropped = 0, bytesRead = 0, bytesWritten = 0;
};
Stats GetStats();

// Size of the folder, measured on request in the background (`ready` false while it runs).
struct Usage {
    bool ready = false, measuring = false;
    uint64_t bytes = 0, entries = 0;
};
void RequestUsage();
Usage GetUsage();
void RequestClear();                     // deletes every entry, in the background
void RequestSweep();                     // enforces the size limit, oldest entries first

// Drops pending writes and stops the background thread (a write in progress stops at its next
// chunk). SP_TEST_DISK_CACHE_DRAIN=1 waits for the queue instead (tests).
void Shutdown();

// Internal pieces, exposed for the unit tests.
std::string EntryName(const std::string& key);   // file name of the entry of `key`
bool WriteEntryNow(const std::string& key, const std::vector<uint8_t>& meta, const std::vector<uint8_t>& data, int elementSize);
ImagePtr DecodeImageEntry(const std::wstring& path, const std::string& key);   // null = rejected
bool StoreImageNow(const std::string& key, const ImagePtr& image);
void SweepNow(uint64_t limitBytes);
void SetCodecForTests(int codec);        // 0 raw, 1 zstd, -1 automatic

}  // namespace DiskCache
