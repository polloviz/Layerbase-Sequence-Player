#include "ImageExportResume.h"
#include "Platform.h"
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <cwctype>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>

namespace fs = std::filesystem;

std::wstring ImageExportSidecarPath(const std::wstring& directory, const std::string& prefix)
{
    return (fs::path(directory) / (FromUtf8(prefix) + L".sp-export.txt")).wstring();
}

static std::string Escape(const std::string& v)
{
    std::string out;
    for (char c : v) { if (c == '\\') out += "\\\\"; else if (c == '\n') out += "\\n"; else if (c == '\r') out += "\\r"; else out += c; }
    return out;
}
static std::string Unescape(const std::string& v)
{
    std::string out;
    for (size_t i = 0; i < v.size(); ++i) {
        if (v[i] == '\\' && i + 1 < v.size()) { ++i; out += v[i] == 'n' ? '\n' : v[i] == 'r' ? '\r' : v[i]; }
        else out += v[i];
    }
    return out;
}

bool WriteImageExportSidecar(const std::wstring& path, const ExportDescription& description, std::string& error)
{
    wchar_t name[MAX_PATH];
    const auto dir = fs::path(path).parent_path().wstring();
    if (!GetTempFileNameW(dir.c_str(), L"lbs", 0, name)) { error = "Cannot create the export description"; return false; }
    {
        std::ofstream f(fs::path(name), std::ios::binary | std::ios::trunc);
        f << "LayerbaseSequencePlayer image export 1\n";
        for (const auto& [key, value] : description) f << key << '=' << Escape(value) << '\n';
        f.close();
        if (f.fail()) { error = "Cannot write the export description"; DeleteFileW(name); return false; }
    }
    // The description belongs to the last export started in this folder: it replaces the previous one.
    if (!MoveFileExW(name, path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        error = "Cannot publish the export description";
        DeleteFileW(name);
        return false;
    }
    return true;
}

SidecarMatch CompareImageExportSidecar(const std::wstring& path, const ExportDescription& description, std::string& differences)
{
    std::error_code ec;
    if (!fs::exists(path, ec)) return SidecarMatch::Missing;
    std::ifstream f(fs::path(path), std::ios::binary);
    std::string line;
    if (!f || !std::getline(f, line) || line != "LayerbaseSequencePlayer image export 1") return SidecarMatch::Unreadable;
    std::map<std::string, std::string> stored;
    while (std::getline(f, line)) {
        const auto eq = line.find('=');
        if (eq != std::string::npos) stored[line.substr(0, eq)] = Unescape(line.substr(eq + 1));
    }
    differences.clear();
    for (const auto& [key, value] : description) {
        const auto it = stored.find(key);
        if (it == stored.end() || it->second != value) differences += (differences.empty() ? "" : ", ") + key;
    }
    return differences.empty() ? SidecarMatch::Same : SidecarMatch::Different;
}

bool IsFinishedImageFile(const std::wstring& path)
{
    std::error_code ec;
    return fs::is_regular_file(path, ec) && fs::file_size(path, ec) > 0 && !ec;
}

static bool OursByName(const std::wstring& name)
{
    // GetTempFileName: "lbi" + up to 4 hexadecimal digits + ".tmp"
    if (name.size() < 8 || name.size() > 11 || name.compare(0, 3, L"lbi") != 0 || name.compare(name.size() - 4, 4, L".tmp") != 0) return false;
    for (size_t i = 3; i + 4 < name.size(); ++i)
        if (!iswxdigit(name[i])) return false;
    return true;
}

int RemoveStaleImageTemporaries(const std::wstring& directory)
{
    int removed = 0;
    std::error_code ec;
    FILETIME now;
    GetSystemTimeAsFileTime(&now);
    const unsigned long long nowTicks = (unsigned long long(now.dwHighDateTime) << 32) | now.dwLowDateTime;
    for (const auto& entry : fs::directory_iterator(directory, ec)) {
        const auto path = entry.path();
        if (!entry.is_regular_file(ec) || !OursByName(path.filename().wstring())) continue;
        WIN32_FILE_ATTRIBUTE_DATA data{};
        if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &data)) continue;
        const unsigned long long written = (unsigned long long(data.ftLastWriteTime.dwHighDateTime) << 32) | data.ftLastWriteTime.dwLowDateTime;
        if (nowTicks < written || nowTicks - written < 600000000ull) continue;   // written during the last minute: maybe in use
        std::ifstream f(path, std::ios::binary);
        char head[4] = {};
        f.read(head, 4);
        const auto got = f.gcount();
        const bool header = got == 0 || (got == 4 && (!memcmp(head, "\x89PNG", 4) || !memcmp(head, "II*\0", 4) || !memcmp(head, "MM\0*", 4) ||
                                                      !memcmp(head, "v/1\x01", 4)));
        f.close();
        if (!header) continue;
        if (DeleteFileW(path.c_str())) ++removed;   // fails while another process holds it open
    }
    return removed;
}
