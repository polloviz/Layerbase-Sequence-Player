#include "SceneCutsIO.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <stdexcept>

namespace cuts {

namespace {
void Require(bool ok, const char* message)
{
    if (!ok) throw std::runtime_error(message);
}

template <class E>
E Enum(const std::string& s, std::initializer_list<const char*> names, const char* what)
{
    int i = 0;
    for (const char* n : names) {
        if (s == n) return E(i);
        ++i;
    }
    throw std::runtime_error(std::string("Invalid shot ") + what + ": " + s);
}
}  // namespace

YAML::Node ToYaml(const Set& set)
{
    YAML::Node n;
    n["algorithm"] = 1;
    n["sensitivity"] = set.params.sensitivity;
    n["first"] = set.params.first;
    n["last"] = set.params.last;
    auto src = n["source"];
    src["count"] = set.source.count;
    src["first"] = set.source.first;
    src["last"] = set.source.last;
    char stamp[24];
    std::snprintf(stamp, sizeof(stamp), "%016llx", (unsigned long long)set.source.stamp);
    src["stamp"] = std::string(stamp);
    n["boundaries"] = YAML::Node(YAML::NodeType::Sequence);
    for (const Boundary& b : set.list) {
        YAML::Node e;
        e["frame"] = b.frame;
        e["kind"] = KindName(b.kind);
        e["origin"] = OriginName(b.origin);
        e["state"] = StateName(b.state);
        e["confidence"] = b.confidence;
        e.SetStyle(YAML::EmitterStyle::Flow);
        n["boundaries"].push_back(e);
    }
    return n;
}

Set FromYaml(const YAML::Node& n)
{
    Set set;
    Require(n.IsMap(), "Invalid shots section");
    auto num = [&](const YAML::Node& m, const char* key, double fallback, double lo, double hi) {
        const double v = m[key] ? m[key].as<double>() : fallback;
        Require(std::isfinite(v) && v >= lo && v <= hi, "Invalid shot parameter");
        return v;
    };
    set.params.sensitivity = float(num(n, "sensitivity", 0.5, 0.0, 1.0));
    set.params.first = int(num(n, "first", 0, -1e9, 1e9));
    set.params.last = int(num(n, "last", 0, -1e9, 1e9));
    if (n["source"]) {
        const auto s = n["source"];
        Require(s.IsMap(), "Invalid shot source");
        set.source.count = int(num(s, "count", 0, 0, 1e9));
        set.source.first = int(num(s, "first", 0, -1e9, 1e9));
        set.source.last = int(num(s, "last", 0, -1e9, 1e9));
        if (s["stamp"]) {
            const std::string t = s["stamp"].as<std::string>();
            Require(!t.empty() && t.size() <= 16 && t.find_first_not_of("0123456789abcdefABCDEF") == std::string::npos, "Invalid shot source stamp");
            set.source.stamp = std::stoull(t, nullptr, 16);
        }
    }
    if (n["boundaries"]) {
        Require(n["boundaries"].IsSequence() && n["boundaries"].size() <= 1000000, "Invalid shot boundaries");
        for (const auto& e : n["boundaries"]) {
            Require(e.IsMap() && e["frame"], "Invalid shot boundary");
            Boundary b;
            b.frame = int(num(e, "frame", 0, -1e9, 1e9));
            b.kind = Enum<Kind>(e["kind"] ? e["kind"].as<std::string>() : "cut", { "cut", "gradual", "gap" }, "kind");
            b.origin = Enum<Origin>(e["origin"] ? e["origin"].as<std::string>() : "auto", { "auto", "manual" }, "origin");
            b.state = Enum<State>(e["state"] ? e["state"].as<std::string>() : "proposed", { "proposed", "confirmed", "rejected" }, "state");
            b.confidence = float(num(e, "confidence", 0.0, 0.0, 1.0));
            set.list.push_back(b);
        }
        std::stable_sort(set.list.begin(), set.list.end(), [](const Boundary& a, const Boundary& b) { return a.frame < b.frame; });
        for (size_t i = 1; i < set.list.size(); ++i) Require(set.list[i].frame != set.list[i - 1].frame, "Duplicate shot boundary");
    }
    return set;
}

}  // namespace cuts
