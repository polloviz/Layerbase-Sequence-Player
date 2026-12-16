// Unit tests of the scene cut detection and the boundary list (src/SceneCuts.*, src/SceneCutsIO.*):
// signatures of generated images, hard cuts at the exact frame, flashes / fades / pans / brightness
// ramps / fast motion that must not be cuts, numbering gaps, sensitivity, manual edits,
// serialization and the snapshot query.
#include "SceneCuts.h"
#include "SceneCutsIO.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <set>
#include <sstream>

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); ++g_fail; } } while (0)
#define CHECKM(c, ...) do { if (!(c)) { std::printf("FAIL line %d: %s  ", __LINE__, #c); std::printf(__VA_ARGS__); std::printf("\n"); ++g_fail; } } while (0)

using namespace cuts;

namespace {
constexpr int W = 128, H = 72;

struct Rgb { float r, g, b; };

uint32_t Hash(uint32_t x)
{
    x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16;
    return x;
}
float Rand(uint32_t seed, int k) { return (Hash(seed * 7919u + uint32_t(k) * 104729u) & 0xffff) / 65535.0f; }

// A made-up picture: a coloured gradient with a dozen rectangles on a canvas twice as wide as the
// frame, seen through a window moved by (sx, sy) pixels. Different ids are different pictures.
Rgb Scene(int id, int sx, int sy, int x, int y)
{
    const int cx = x + sx + W / 2, cy = y + sy;   // canvas coordinates
    const float u = float(cx) / (2.0f * W), v = float(cy) / H;
    auto sgn = [&](int k) { return Rand(id, k) < 0.5f ? -1.0f : 1.0f; };
    Rgb c{ 0.45f + sgn(0) * 0.3f * Rand(id, 0) * (u - 0.5f) * 2 + sgn(1) * 0.2f * Rand(id, 1) * (v - 0.5f) * 2,
           0.45f + sgn(2) * 0.3f * Rand(id, 2) * (v - 0.5f) * 2 + sgn(3) * 0.2f * Rand(id, 3) * (u - 0.5f) * 2,
           0.45f + sgn(4) * 0.3f * Rand(id, 4) * (u - 0.5f) * 2 + sgn(5) * 0.2f * Rand(id, 5) * (v - 0.5f) * 2 };
    for (int k = 0; k < 22; ++k) {
        const int rx = int(Rand(id, 10 + k * 5) * 2 * W), ry = int(Rand(id, 11 + k * 5) * H);
        const int rw = 8 + int(Rand(id, 12 + k * 5) * 30), rh = 6 + int(Rand(id, 13 + k * 5) * 20);
        if (cx >= rx && cx < rx + rw && cy >= ry && cy < ry + rh) {
            const float a = 0.2f + 0.7f * Rand(id, 14 + k * 5);
            c = { Rand(id, 100 + k) * a + 0.05f, Rand(id, 200 + k) * a + 0.05f, Rand(id, 300 + k) * a + 0.05f };
        }
    }
    return c;
}

using PixelFn = std::function<Rgb(int x, int y)>;

Image MakeImage(const PixelFn& fn, PixelType type, uint32_t noiseSeed)
{
    Image img;
    img.width = W; img.height = H; img.type = type;
    img.data.assign(size_t(W) * H * 4 * BytesPerChannel(type), 0);
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            Rgb c = fn(x, y);
            const float n = (Rand(noiseSeed, x + y * W) - 0.5f) * 2.0f / 255.0f;   // +-1 level of noise
            float v[4] = { c.r + n, c.g + n, c.b + n, 1.0f };
            const size_t i = (size_t(y) * W + x) * 4;
            for (int k = 0; k < 4; ++k) {
                if (type == PixelType::U8) img.data[i + k] = uint8_t(std::clamp(v[k], 0.0f, 1.0f) * 255.0f + 0.5f);
                else if (type == PixelType::F32) {
                    // scene-linear: the picture values are display-referred, so linearize (and let some go above 1)
                    const float lin = k == 3 ? v[k] : std::pow(std::max(v[k], 0.0f), 2.2f) * 3.0f;
                    reinterpret_cast<float*>(img.data.data())[i + k] = lin;
                }
            }
        }
    return img;
}

struct Seq { std::vector<Signature> sigs; std::vector<int> numbers; };

// frame(i) gives the picture of frame i; numbers start at 1001 unless `numberOf` says otherwise.
Seq Build(int n, const std::function<PixelFn(int)>& frame, PixelType type = PixelType::U8, const std::function<int(int)>& numberOf = nullptr)
{
    Seq s;
    for (int i = 0; i < n; ++i) {
        s.sigs.push_back(ComputeSignature(MakeImage(frame(i), type, 1000 + i)));
        s.numbers.push_back(numberOf ? numberOf(i) : 1001 + i);
    }
    return s;
}

PixelFn Still(int id, int sx = 0, int sy = 0) { return [=](int x, int y) { return Scene(id, sx, sy, x, y); }; }
PixelFn Mix(PixelFn a, PixelFn b, float t)
{
    return [=](int x, int y) { Rgb p = a(x, y), q = b(x, y); return Rgb{ p.r + (q.r - p.r) * t, p.g + (q.g - p.g) * t, p.b + (q.b - p.b) * t }; };
}
PixelFn Gain(PixelFn a, float g) { return [=](int x, int y) { Rgb p = a(x, y); return Rgb{ p.r * g, p.g * g, p.b * g }; }; }

std::vector<int> Frames(const std::vector<Boundary>& v, Kind k)
{
    std::vector<int> r;
    for (const Boundary& b : v) if (b.kind == k) r.push_back(b.frame);
    return r;
}

void Dump(const char* name, const Seq& s, float sens = 0.5f)
{
    if (!std::getenv("SCENECUTS_DUMP")) return;
    const auto d = NeighbourDistances(s.sigs, s.numbers);
    std::printf("%s distances:", name);
    for (size_t i = 1; i < d.size(); ++i) std::printf(" %.2f", d[i]);
    std::printf("\n  parts:");
    for (size_t i = 1; i < d.size(); ++i) if (d[i] > 0.15f) { const Distance q = Compare(s.sigs[i - 1], s.sigs[i]); std::printf(" [%zu h%.2f s%.2f]", i, q.hist, q.structure); }
    std::printf("\n  found:");
    for (const Boundary& b : Detect(s.sigs, s.numbers, sens)) std::printf(" %d(%s %.2f)", b.frame, KindName(b.kind), b.confidence);
    std::printf("\n");
}
}  // namespace

int main()
{
    // --- hard cut at the exact frame ---
    for (PixelType type : { PixelType::U8, PixelType::F32 }) {
        const Seq s = Build(30, [](int i) { return i < 15 ? Still(1, i) : Still(2, i - 15); }, type);   // small drift in both shots
        Dump("hard cut", s);
        const auto found = Detect(s.sigs, s.numbers, 0.5f);
        const auto c = Frames(found, Kind::Cut);
        CHECKM(c.size() == 1 && c[0] == 1016, "cut frames: %d first %d (type %d)", (int)c.size(), c.empty() ? 0 : c[0], (int)type);
        CHECK(Frames(found, Kind::Gradual).empty() && Frames(found, Kind::Gap).empty());
        if (!c.empty()) {
            CHECK(found[0].state == State::Proposed && found[0].origin == Origin::Auto);
            CHECK(found[0].confidence > 0.5f);
        }
    }
    // two cuts, three shots; cuts one frame after the start / before the end of the range
    {
        const Seq s = Build(40, [](int i) { return i < 1 ? Still(5) : i < 20 ? Still(6, i) : i < 39 ? Still(7, i - 20) : Still(8); });
        Dump("two cuts", s);
        const auto c = Frames(Detect(s.sigs, s.numbers, 0.5f), Kind::Cut);
        CHECKM(c.size() == 3 && c[0] == 1002 && c[1] == 1021 && c[2] == 1040, "cuts: %d", (int)c.size());
    }
    // a still shot: nothing at all (noise only)
    {
        const Seq s = Build(30, [](int) { return Still(3); });
        CHECK(Detect(s.sigs, s.numbers, 1.0f).empty());
    }

    // --- not cuts ---
    {   // one-frame flash and a three-frame flash
        for (int len : { 1, 3 }) {
            const Seq s = Build(30, [len](int i) { return i >= 12 && i < 12 + len ? Mix(Still(1, i), [](int, int) { return Rgb{ 1, 1, 1 }; }, 0.85f) : Still(1, i); });
            Dump(len == 1 ? "flash1" : "flash3", s);
            CHECKM(Frames(Detect(s.sigs, s.numbers, 0.5f), Kind::Cut).empty(), "flash of %d frames reported as a cut", len);
            CHECKM(Frames(Detect(s.sigs, s.numbers, 1.0f), Kind::Cut).empty(), "flash of %d frames at full sensitivity", len);
        }
        // a flash that is another picture (a one-frame cutaway) is not a cut either
        const Seq s = Build(30, [](int i) { return i == 12 ? Still(9) : Still(1, i); });
        CHECK(Frames(Detect(s.sigs, s.numbers, 0.5f), Kind::Cut).empty());
    }
    {   // cross dissolve of 8 frames: no cut, at most a low confidence fade
        const Seq s = Build(40, [](int i) {
            const float t = std::clamp((i - 14) / 8.0f, 0.0f, 1.0f);
            return Mix(Still(1, i), Still(2, i), t);
        });
        Dump("dissolve", s);
        for (float sens : { 0.5f, 1.0f }) {
            const auto found = Detect(s.sigs, s.numbers, sens);
            CHECKM(Frames(found, Kind::Cut).empty(), "dissolve reported as a cut (sensitivity %.1f)", sens);
            for (const Boundary& b : found) CHECK(b.kind != Kind::Gradual || b.confidence <= 0.5f);
        }
        const auto g = Frames(Detect(s.sigs, s.numbers, 0.8f), Kind::Gradual);
        CHECKM(g.size() == 1 && g[0] >= 1014 && g[0] <= 1023, "dissolve candidate count %d at %d", (int)g.size(), g.empty() ? 0 : g[0]);
    }
    {   // fade to black over 12 frames and back
        const Seq s = Build(48, [](int i) {
            const float g = i < 12 ? 1.0f : i < 24 ? 1.0f - (i - 12) / 12.0f : i < 36 ? (i - 24) / 12.0f : 1.0f;
            return Gain(Still(1, i % 4), g);
        });
        Dump("fade", s);
        CHECKM(Frames(Detect(s.sigs, s.numbers, 0.5f), Kind::Cut).empty(), "fade reported as a cut");
    }
    {   // slow pan: 1 pixel per frame
        const Seq s = Build(60, [](int i) { return Still(1, i); });
        Dump("slow pan", s);
        const auto found = Detect(s.sigs, s.numbers, 0.5f);
        CHECKM(found.empty(), "slow pan gave %d boundaries", (int)found.size());
    }
    {   // fast pan: 5 pixels (more than a grid cell) per frame
        const Seq s = Build(24, [](int i) { return Still(1, i * 5); });
        Dump("fast pan", s);
        CHECK(Frames(Detect(s.sigs, s.numbers, 0.5f), Kind::Cut).empty());
    }
    {   // brightness ramp: exposure goes from 0.4 to 1.3 over 30 frames; and a sudden light change of the same picture
        const Seq s = Build(30, [](int i) { return Gain(Still(1, i / 3), 0.4f + 0.9f * i / 29.0f); });
        Dump("ramp", s);
        CHECK(Frames(Detect(s.sigs, s.numbers, 0.5f), Kind::Cut).empty());
        const Seq t = Build(30, [](int i) { return i < 15 ? Still(1, i) : Gain(Still(1, i), 1.5f); });
        Dump("light jump", t);
        CHECK(Frames(Detect(t.sigs, t.numbers, 0.5f), Kind::Cut).empty());
    }

    // --- gaps in the numbering ---
    {
        // the picture changes across the gap too: only the gap is reported, no cut is analysed across it
        const Seq s = Build(30, [](int i) { return i < 14 ? Still(1, i) : Still(2, i); }, PixelType::U8,
                            [](int i) { return i < 14 ? 1001 + i : 1011 + i; });   // numbers 1001..1014, then 1025..
        const auto found = Detect(s.sigs, s.numbers, 1.0f);
        CHECK(found.size() == 1 && found[0].kind == Kind::Gap && found[0].frame == 1025);
        // a cut right after the gap resumes normally
        const Seq t = Build(30, [](int i) { return i < 15 ? Still(1, i) : Still(2, i); }, PixelType::U8,
                            [](int i) { return i < 10 ? 1001 + i : 1011 + i; });
        const auto f2 = Detect(t.sigs, t.numbers, 0.5f);
        CHECK(Frames(f2, Kind::Gap) == std::vector<int>({ 1021 }));
        CHECK(Frames(f2, Kind::Cut) == std::vector<int>({ 1026 }));
        // a sequence that counts by 2 has no gaps
        const Seq e = Build(20, [](int i) { return Still(1, i); }, PixelType::U8, [](int i) { return 100 + i * 2; });
        CHECK(Detect(e.sigs, e.numbers, 1.0f).empty());
    }
    {   // unreadable frames are skipped, not compared
        Seq s = Build(20, [](int i) { return i < 10 ? Still(1, i) : Still(2, i); });
        s.sigs[5] = Signature();
        const auto c = Frames(Detect(s.sigs, s.numbers, 0.5f), Kind::Cut);
        CHECK(c == std::vector<int>({ 1011 }));
    }

    // --- sensitivity: a higher value never loses a boundary ---
    {
        const Seq seqs[] = {
            Build(60, [](int i) { return i < 20 ? Still(1, i) : i < 40 ? Mix(Still(1, i), Still(2, i), 0.5f + 0.4f * Rand(7, i)) : Still(2, i); }),
            Build(60, [](int i) { return i < 15 ? Still(1, i) : i < 30 ? Gain(Still(1, i), 1.8f) : i < 45 ? Still(3, i) : Mix(Still(3, i), Still(4, i), (i - 45) / 15.0f); }),
            Build(40, [](int i) { return i == 10 || i == 25 ? Still(6) : Still(1, i); }),
        };
        for (const Seq& s : seqs) {
            std::set<std::pair<int, int>> previous;
            size_t last = 0;
            for (int k = 0; k <= 10; ++k) {
                std::set<std::pair<int, int>> now;
                for (const Boundary& b : Detect(s.sigs, s.numbers, k / 10.0f)) now.insert({ b.frame, (int)b.kind });
                for (const auto& p : previous) CHECKM(now.count(p), "sensitivity %.1f lost boundary %d", k / 10.0f, p.first);
                CHECK(now.size() >= last);
                last = now.size();
                previous = now;
            }
        }
        // and the default finds the cut of a plain sequence at every higher value
        const Seq s = Build(30, [](int i) { return i < 15 ? Still(1, i) : Still(2, i - 15); });
        for (int k = 5; k <= 10; ++k) CHECK(Frames(Detect(s.sigs, s.numbers, k / 10.0f), Kind::Cut) == std::vector<int>({ 1016 }));
    }

    // --- the list: manual edits, confirm, merge of a new analysis ---
    {
        Set set;
        CHECK(set.empty());
        set.add(1030); set.add(1010); set.add(1020);
        CHECK(set.list.size() == 3 && set.list[0].frame == 1010 && set.list[2].frame == 1030);
        CHECK(set.list[0].origin == Origin::Manual && set.list[0].state == State::Confirmed && set.list[0].confidence == 1.0f);
        CHECK(set.remove(1020) && !set.remove(1020) && set.list.size() == 2);
        std::vector<Boundary> found;
        for (int f : { 1005, 1010, 1040 }) { Boundary b; b.frame = f; b.confidence = 0.9f; found.push_back(b); }
        { Boundary g; g.frame = 1050; g.kind = Kind::Gradual; g.confidence = 0.3f; found.push_back(g); }
        set.merge(found, 1001, 1060);
        CHECK(set.list.size() == 5);                                       // 1005, 1010 (the manual one stays), 1030, 1040, 1050
        CHECK(set.find(1010)->origin == Origin::Manual && set.find(1005)->state == State::Proposed);
        CHECK(set.confirmAll() == 2 && set.find(1005)->state == State::Confirmed && set.find(1050)->state == State::Proposed);
        CHECK(set.setState(1040, State::Rejected) && !set.setState(1040, State::Rejected));
        // a new analysis keeps what the user decided: confirmed stays, rejected stays rejected, proposals are replaced
        std::vector<Boundary> again;
        for (int f : { 1040, 1045 }) { Boundary b; b.frame = f; again.push_back(b); }
        set.merge(again, 1001, 1060);
        CHECK(set.find(1040)->state == State::Rejected && set.find(1045) != nullptr && set.find(1050) == nullptr && set.find(1005)->state == State::Confirmed);
        // analysing a part of the sequence leaves the proposals outside it alone
        Boundary far; far.frame = 1100;
        set.merge({ far }, 1001, 1200);
        set.merge({}, 1001, 1060);
        CHECK(set.find(1100) != nullptr && set.find(1045) == nullptr);
        // navigation skips rejected boundaries
        int out = 0;
        CHECK(set.step(1010, 1, out) && out == 1030);        // 1040 is rejected
        CHECK(set.step(1030, -1, out) && out == 1010);
        CHECK(!set.step(1005, -1, out) && set.step(1005, 1, out) && out == 1010);
        int first = 0, next = 0;
        set.shotOf(1035, 1001, first, next);
        CHECK(first == 1030 && next == 1100);
        set.shotOf(1002, 1001, first, next);
        CHECK(first == 1001 && next == 1005);
        set.shotOf(1200, 1001, first, next);
        CHECK(first == 1100 && next == 0);
    }

    // --- serialization ---
    {
        Set set;
        set.params.sensitivity = 0.7f; set.params.first = 1001; set.params.last = 1100;
        set.source.count = 100; set.source.first = 1001; set.source.last = 1100; set.source.stamp = 0xfedcba9876543210ull;
        set.add(1020);
        Boundary a; a.frame = 1050; a.kind = Kind::Gradual; a.confidence = 0.25f; set.list.push_back(a);
        Boundary g; g.frame = 1070; g.kind = Kind::Gap; g.state = State::Rejected; g.confidence = 1.0f; set.list.push_back(g);
        YAML::Emitter e; e << ToYaml(set);
        const Set back = FromYaml(YAML::Load(e.c_str()));
        CHECK(back.params == set.params && back.source == set.source && back.list == set.list);
        YAML::Emitter e2; e2 << ToYaml(back);
        CHECK(std::string(e.c_str()) == e2.c_str());
        // invalid input is refused
        for (const char* bad : { "boundaries: [{frame: 5, kind: nope}]", "sensitivity: 3", "boundaries: [{frame: 5}, {frame: 5}]", "boundaries: [{state: confirmed}]",
                                 "source: {stamp: zz}", "boundaries: [{frame: 5, confidence: .nan}]" }) {
            bool threw = false;
            try { FromYaml(YAML::Load(bad)); } catch (const std::exception&) { threw = true; }
            CHECKM(threw, "accepted: %s", bad);
        }
        CHECK(FromYaml(YAML::Load("{}")).empty());
    }

    // --- identity of the source ---
    {
        struct F { int number; uint64_t size, stamp; };
        struct Q { std::vector<F> frames; };
        Q q{ { { 1, 100, 5 }, { 2, 120, 6 }, { 3, 110, 7 } } };
        const SourceId a = IdentityOf(q);
        CHECK(a.count == 3 && a.first == 1 && a.last == 3 && a.stamp != 0 && IdentityOf(q) == a);
        q.frames[1].stamp = 99;
        CHECK(!(IdentityOf(q) == a));
        q.frames[1].stamp = 6; q.frames.push_back({ 4, 1, 1 });
        CHECK(!(IdentityOf(q) == a));
        CHECK(IdentityOf(Q{}).empty());
    }

    // --- snapshot query ---
    {
        Set set;
        set.add(1020); set.add(1050);
        Boundary p; p.frame = 1035; set.list.insert(set.list.begin() + 1, p);      // proposed: not in the snapshot
        const SnapshotPtr snap = set.snapshot();
        CHECK(snap->frames() == std::vector<int>({ 1020, 1050 }));
        CHECK(snap->differs(1019, 1020) && snap->differs(1020, 1019) && snap->differs(1010, 1060));
        CHECK(!snap->differs(1020, 1021) && !snap->differs(1021, 1049) && !snap->differs(1050, 1060) && !snap->differs(1000, 1019) && !snap->differs(5, 5));
        CHECK(snap->differs(1049, 1050));
        CHECK(!Differs(nullptr, 1, 100));
        CHECK(!Set().snapshot()->differs(1, 100) && Set().snapshot()->hash() == 0 && Set().snapshot()->key().empty());
        const SnapshotPtr same = set.snapshot();
        CHECK(same->hash() == snap->hash() && snap->hash() != 0 && snap->key() == same->key());
        set.add(1060);
        CHECK(set.snapshot()->hash() != snap->hash());
        CHECK(snap->frames().size() == 2);   // a snapshot never changes
        SnapshotHolder holder;
        CHECK(holder.get() == nullptr);
        holder.set(snap);
        CHECK(holder.get() == snap);
        holder.set(set.snapshot());
        CHECK(holder.get() != snap && holder.get()->frames().size() == 3);
    }

    if (g_fail == 0) std::printf("PASS: scene cuts\n");
    return g_fail == 0 ? 0 : 1;
}
