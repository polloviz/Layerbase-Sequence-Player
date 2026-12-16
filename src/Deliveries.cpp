#include "Deliveries.h"

#include <algorithm>
#include <cwctype>
#include <filesystem>
#include <unordered_map>

namespace deliveries {

static const char* kStates[] = { "prepared", "running", "done", "cancelled", "failed", "skipped" };

const char* StateKey(JobState s) { return kStates[std::clamp((int)s, 0, 5)]; }

bool ParseState(const std::string& key, JobState& s)
{
    for (int i = 0; i < 6; ++i)
        if (key == kStates[i]) { s = (JobState)i; return true; }
    return false;
}

std::wstring SanitizeName(const std::wstring& text)
{
    std::wstring out = text;
    for (auto& c : out)
        if (c < 32 || c == L'\\' || c == L'/' || c == L':' || c == L'*' || c == L'?' || c == L'"' || c == L'<' || c == L'>' || c == L'|') c = L'_';
    return out;
}

bool ExpandTemplate(const std::wstring& tpl, const NameContext& ctx, std::wstring& out, std::wstring& bad)
{
    out.clear();
    bad.clear();
    for (size_t i = 0; i < tpl.size(); ++i) {
        if (tpl[i] == L'}') { bad = L"}"; return false; }
        if (tpl[i] != L'{') { out += tpl[i]; continue; }
        const size_t close = tpl.find(L'}', i);
        if (close == std::wstring::npos) { bad = tpl.substr(i); return false; }
        std::wstring token = tpl.substr(i + 1, close - i - 1);
        for (auto& c : token) c = (wchar_t)std::towlower(c);
        if (token == L"shot") out += SanitizeName(ctx.shot);
        else if (token == L"version") out += SanitizeName(ctx.version);
        else if (token == L"job") out += SanitizeName(ctx.job);
        else if (token == L"codec" || token == L"format") out += SanitizeName(ctx.codec);
        else if (token == L"width") out += std::to_wstring(ctx.width);
        else if (token == L"height") out += std::to_wstring(ctx.height);
        else if (token == L"date") out += ctx.date;
        else { bad = tpl.substr(i, close - i + 1); return false; }
        i = close;
    }
    return true;
}

std::wstring NormalizePath(const std::wstring& path)
{
    if (path.empty()) return {};
    // Already absolute and clean (the usual case for the frames of a sequence): no file system call.
    if (path.size() > 3 && path[1] == L':' && path[2] == L'\\' && path.find(L'/') == std::wstring::npos && path.find(L"\\.") == std::wstring::npos &&
        path.find(L"\\\\") == std::wstring::npos && path.back() != L'\\') {
        std::wstring s = path;
        for (auto& c : s) c = (wchar_t)std::towlower(c);
        return s;
    }
    std::error_code ec;
    std::filesystem::path p = std::filesystem::absolute(std::filesystem::path(path), ec);
    p = (ec ? std::filesystem::path(path) : p).lexically_normal();
    std::wstring s = p.make_preferred().wstring();
    while (s.size() > 3 && (s.back() == L'\\' || s.back() == L'/')) s.pop_back();
    for (auto& c : s) c = (wchar_t)std::towlower(c);
    return s;
}

static std::wstring Lower(std::wstring s)
{
    for (auto& c : s) c = (wchar_t)std::towlower(c);
    return s;
}

std::wstring UniqueName(const std::wstring& wanted, const std::vector<std::wstring>& used)
{
    auto taken = [&](const std::wstring& n) {
        const std::wstring l = Lower(n);
        return std::any_of(used.begin(), used.end(), [&](const std::wstring& u) { return Lower(u) == l; });
    };
    if (!taken(wanted)) return wanted;
    for (int n = 2;; ++n) {
        const std::wstring candidate = wanted + L" " + std::to_wstring(n);
        if (!taken(candidate)) return candidate;
    }
}

std::vector<std::vector<Collision>> FindCollisions(const std::vector<JobOutputs>& jobs, const std::unordered_set<std::wstring>& sources,
                                                   const std::function<bool(const std::wstring&)>& exists)
{
    std::vector<std::vector<Collision>> result(jobs.size());
    std::unordered_map<std::wstring, std::vector<int>> owners;   // file -> jobs (positions) writing it
    for (size_t j = 0; j < jobs.size(); ++j)
        for (const auto& f : jobs[j].files) {
            auto& v = owners[f];
            if (v.empty() || v.back() != (int)j) v.push_back((int)j);
        }
    for (size_t j = 0; j < jobs.size(); ++j) {
        bool existsReported = false, sourceReported = false;
        std::vector<int> reportedJobs;
        for (const auto& f : jobs[j].files) {
            if (!sourceReported && sources.count(f)) {
                result[j].push_back({ CollisionKind::SourceImage, -1, f });
                sourceReported = true;
            }
            const auto& v = owners[f];
            for (int other : v)
                if (other != (int)j && std::find(reportedJobs.begin(), reportedJobs.end(), other) == reportedJobs.end()) {
                    reportedJobs.push_back(other);
                    result[j].push_back({ CollisionKind::OtherJob, jobs[other].id, f });
                }
            if (!existsReported && !jobs[j].allowExisting && exists && exists(f)) {
                result[j].push_back({ CollisionKind::ExistsOnDisk, -1, f });
                existsReported = true;   // the first one stands for the others
            }
        }
    }
    return result;
}

SnapshotPtr InternSnapshot(std::vector<SnapshotPtr>& pool, const std::string& text)
{
    for (const auto& p : pool)
        if (*p == text) return p;
    pool.push_back(std::make_shared<const std::string>(text));
    return pool.back();
}

std::vector<int> IndexSnapshots(const std::vector<SnapshotPtr>& perJob, std::vector<SnapshotPtr>& distinct)
{
    distinct.clear();
    std::vector<int> index;
    for (const auto& s : perJob) {
        int found = -1;
        for (size_t i = 0; i < distinct.size(); ++i)
            if (distinct[i] == s || *distinct[i] == *s) { found = (int)i; break; }
        if (found < 0) { distinct.push_back(s); found = (int)distinct.size() - 1; }
        index.push_back(found);
    }
    return index;
}

}  // namespace deliveries
