#pragma once
// The pure parts of the delivery queue (no UI, no export code): file name templates, collision detection between the
// outputs of the jobs, with existing files and with source images, and sharing of identical look snapshots.
#include <functional>
#include <memory>
#include <string>
#include <unordered_set>
#include <vector>

namespace deliveries {

enum class JobState : int { Prepared = 0, Running, Done, Cancelled, Failed, Skipped };
const char* StateKey(JobState s);                       // "prepared" ... as written in projects
bool ParseState(const std::string& key, JobState& s);

// Values the tokens of a destination template stand for.
struct NameContext {
    std::wstring shot;       // base name of the sequence
    std::wstring version;    // "v003" when the sequence name has one, else empty
    std::wstring job;        // name of the job
    std::wstring codec;      // codec / image format
    int width = 0, height = 0;   // size of the delivered picture
    std::wstring date;       // YYYY-MM-DD
};
// {shot} {version} {job} {codec} {format} {width} {height} {date}; text outside the braces is kept as it is.
// Values lose the characters a file name cannot hold. False with the offending text in `bad` for an unknown token or an
// unclosed brace.
bool ExpandTemplate(const std::wstring& tpl, const NameContext& ctx, std::wstring& out, std::wstring& bad);
std::wstring SanitizeName(const std::wstring& text);

// Absolute, normalized, lowercase: two names for the same file compare equal.
std::wstring NormalizePath(const std::wstring& path);
// `wanted`, or `wanted 2`, `wanted 3`... when taken (case-insensitive).
std::wstring UniqueName(const std::wstring& wanted, const std::vector<std::wstring>& used);

enum class CollisionKind : int { OtherJob = 0, ExistsOnDisk, SourceImage };
struct Collision {
    CollisionKind kind = CollisionKind::OtherJob;
    int other = -1;          // OtherJob: the id of the other job
    std::wstring path;       // the file concerned (normalized)
};
struct JobOutputs {
    int id = 0;
    std::vector<std::wstring> files;   // every file the job writes, NormalizePath'ed
    bool allowExisting = false;        // movie: replace the file; image sequence: resume (existing frames are kept)
};
// One list per job, same order. Only the jobs passed in are compared with each other (the caller leaves out disabled ones).
std::vector<std::vector<Collision>> FindCollisions(const std::vector<JobOutputs>& jobs, const std::unordered_set<std::wstring>& sources,
                                                   const std::function<bool(const std::wstring&)>& exists);

// Look snapshots are kept as text. Identical ones are stored once.
using SnapshotPtr = std::shared_ptr<const std::string>;
SnapshotPtr InternSnapshot(std::vector<SnapshotPtr>& pool, const std::string& text);
// The distinct snapshots among `perJob` (in order of first use) and, for each job, the index of its one.
std::vector<int> IndexSnapshots(const std::vector<SnapshotPtr>& perJob, std::vector<SnapshotPtr>& distinct);

}  // namespace deliveries
