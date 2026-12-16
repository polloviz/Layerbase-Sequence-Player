#include "DeflickerIO.h"

#include <algorithm>
#include <cstdio>
#include <stdexcept>

namespace flicker {

namespace {
constexpr size_t kRecord = 26;   // 4 x 4 hex (y, r, g, b), 2 hex (coverage), 8 hex (stamp)

void Require(bool ok, const char* message)
{
    if (!ok) throw std::runtime_error(message);
}

int16_t Fixed(float v) { return int16_t(std::clamp(std::lround(v * 1024.0f), -32768l, 32767l)); }

unsigned Hex(const std::string& s, size_t at, size_t digits)
{
    unsigned v = 0;
    for (size_t i = 0; i < digits; ++i) {
        const char c = s[at + i];
        const int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
        Require(d >= 0, "Invalid deflicker data");
        v = v * 16 + unsigned(d);
    }
    return v;
}
}  // namespace

YAML::Node ToYaml(const Measurements& m)
{
    YAML::Node n;
    n["version"] = 1;
    n["layer"] = m.layer;
    n["count"] = (int)m.samples.size();
    std::string ranges, data;
    data.reserve(m.samples.size() * kRecord);
    for (size_t i = 0; i < m.samples.size();) {
        size_t j = i;
        while (j + 1 < m.samples.size() && m.samples[j + 1].number == m.samples[j].number + 1) ++j;
        if (!ranges.empty()) ranges += ',';
        ranges += std::to_string(m.samples[i].number);
        if (j > i) ranges += "-" + std::to_string(m.samples[j].number);
        i = j + 1;
    }
    char rec[40];
    for (const Sample& s : m.samples) {
        std::snprintf(rec, sizeof(rec), "%04x%04x%04x%04x%02x%08x", unsigned(uint16_t(Fixed(s.y))), unsigned(uint16_t(Fixed(s.r))),
                      unsigned(uint16_t(Fixed(s.g))), unsigned(uint16_t(Fixed(s.b))), unsigned(std::lround(std::clamp(s.coverage, 0.0f, 1.0f) * 255.0f)), unsigned(s.stamp));
        data += rec;
    }
    n["frames"] = ranges;
    n["data"] = data;
    return n;
}

Measurements FromYaml(const YAML::Node& n)
{
    Measurements m;
    Require(n.IsMap(), "Invalid deflicker section");
    Require(!n["version"] || n["version"].as<int>(0) == 1, "Unsupported deflicker data version");
    m.layer = n["layer"] ? n["layer"].as<std::string>() : std::string();
    Require(m.layer.size() < 4096, "Invalid deflicker layer");
    const int count = n["count"] ? n["count"].as<int>(0) : 0;
    Require(count >= 0 && count <= 4000000, "Invalid deflicker frame count");
    if (count == 0) return m;
    const std::string frames = n["frames"] ? n["frames"].as<std::string>() : std::string();
    const std::string data = n["data"] ? n["data"].as<std::string>() : std::string();
    Require(data.size() == size_t(count) * kRecord, "Deflicker data does not match its frame count");
    std::vector<int> numbers;
    numbers.reserve(count);
    size_t at = 0;
    while (at < frames.size()) {
        size_t end = frames.find(',', at);
        if (end == std::string::npos) end = frames.size();
        const std::string item = frames.substr(at, end - at);
        at = end + 1;
        Require(!item.empty() && item.size() < 24, "Invalid deflicker frame list");
        const size_t dash = item.find('-', 1);   // a leading '-' is a negative number
        try {
            size_t used = 0;
            const long a = std::stol(item, &used);
            long b = a;
            if (dash != std::string::npos) { Require(used == dash, "Invalid deflicker frame list"); b = std::stol(item.substr(dash + 1), &used); Require(used == item.size() - dash - 1, "Invalid deflicker frame list"); }
            else Require(used == item.size(), "Invalid deflicker frame list");
            Require(b >= a && b - a < 4000000 && int64_t(numbers.size()) + (b - a + 1) <= count && a >= -1000000000l && b <= 1000000000l, "Invalid deflicker frame list");
            for (long v = a; v <= b; ++v) numbers.push_back(int(v));
        } catch (const std::logic_error&) {
            throw std::runtime_error("Invalid deflicker frame list");
        }
    }
    Require(int(numbers.size()) == count, "Deflicker frame list does not match its frame count");
    for (int i = 1; i < count; ++i) Require(numbers[i] > numbers[i - 1], "Deflicker frames are not in order");
    m.samples.resize(count);
    for (int i = 0; i < count; ++i) {
        const size_t p = size_t(i) * kRecord;
        Sample& s = m.samples[i];
        s.number = numbers[i];
        s.y = float(int16_t(Hex(data, p, 4))) / 1024.0f;
        s.r = float(int16_t(Hex(data, p + 4, 4))) / 1024.0f;
        s.g = float(int16_t(Hex(data, p + 8, 4))) / 1024.0f;
        s.b = float(int16_t(Hex(data, p + 12, 4))) / 1024.0f;
        s.coverage = float(Hex(data, p + 16, 2)) / 255.0f;
        s.stamp = Hex(data, p + 18, 8);
    }
    return m;
}

}  // namespace flicker
