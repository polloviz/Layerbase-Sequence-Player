#pragma once
// Scene cut (shot boundary) detection and the list of boundaries. Pure logic: no OS, GL or UI, so it
// is unit-tested on its own (tools/test_scene_cuts.cpp).
//
// A boundary is anchored to a SOURCE FRAME NUMBER: the first frame of the new shot. Automatic
// detection only ever proposes; the user confirms, rejects, adds or removes boundaries.
//
// QUERY FOR TEMPORAL FILTERS (denoise now; deflicker and motion blur later). Take the immutable
// snapshot once when the filter's plan / spec is built and keep it in the spec:
//     cuts::SnapshotPtr snap = holder.get();                 // any thread, a pointer copy under a tiny lock
//     if (cuts::Differs(snap, numberOfFrameA, numberOfFrameB)) restart the temporal chain here;
// "Differs" is true when a CONFIRMED boundary lies between two source frame numbers (they belong to
// different shots). Proposed and rejected boundaries are never in a snapshot. A snapshot never
// changes; the holder is swapped when the confirmed boundaries change. Put snap->hash() in the
// key of the filter's spec, so frames cached with the old boundaries are decoded again. No lock of
// the UI is taken and nothing is analysed by the query.
#include "Image.h"

#include <array>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace cuts {

enum class Kind : uint8_t { Cut = 0, Gradual = 1, Gap = 2 };           // gradual = fade or dissolve (low confidence)
enum class Origin : uint8_t { Auto = 0, Manual = 1 };
enum class State : uint8_t { Proposed = 0, Confirmed = 1, Rejected = 2 };

struct Boundary {
    int frame = 0;               // source frame number of the first frame of the new shot
    Kind kind = Kind::Cut;
    Origin origin = Origin::Auto;
    State state = State::Proposed;
    float confidence = 0.0f;     // 0..1; manual boundaries are 1
    bool operator==(const Boundary&) const = default;
};

// What the detection was asked: the range is in source frame numbers (0, 0 = not set).
struct Params {
    float sensitivity = 0.5f;    // 0..1: higher finds more (never fewer) boundaries
    int first = 0, last = 0;
    bool operator==(const Params&) const = default;
};

// Identity of the analysed source: a cheap summary of the file list (names, sizes, times); no file is read.
struct SourceId {
    int count = 0, first = 0, last = 0;
    uint64_t stamp = 0;
    bool empty() const { return count == 0; }
    bool operator==(const SourceId&) const = default;
};
template <class Seq>
SourceId IdentityOf(const Seq& seq)
{
    SourceId id;
    id.count = (int)seq.frames.size();
    if (id.count == 0) return id;
    id.first = seq.frames.front().number;
    id.last = seq.frames.back().number;
    uint64_t h = 1469598103934665603ull;
    auto mix = [&](uint64_t v) { for (int i = 0; i < 8; ++i) { h ^= (v >> (i * 8)) & 0xff; h *= 1099511628211ull; } };
    for (const auto& f : seq.frames) { mix((uint64_t)(uint32_t)f.number); mix(f.size); mix(f.stamp); }
    id.stamp = h;
    return id;
}

// ---------------------------------------------------------------------------
// Signature of a frame: small, in an analysis encoding that does not depend on grade, display
// transform or filters. Integer sources are used as stored; float (scene-linear) sources go through
// a fixed log-like curve.
constexpr int kGridW = 32, kGridH = 18;     // luma grid
constexpr int kChromaW = 16, kChromaH = 9;  // chroma grids (Cb, Cr)
constexpr int kLumaBins = 32, kChromaBins = 8;

struct Signature {
    bool valid = false;                                     // false: frame missing or unreadable
    std::array<uint8_t, kGridW * kGridH> luma{};
    std::array<uint8_t, kChromaW * kChromaH * 2> chroma{};  // Cb then Cr, 128 = neutral
    std::array<float, kLumaBins> lumaHist{};                // sums to 1
    std::array<float, kChromaBins * kChromaBins> chromaHist{};
};

Signature ComputeSignature(const Image& img);
// Same from a box-averaged float RGBA grid (any size, `isFloat` = scene-referred values).
Signature ComputeSignature(const float* rgba, int w, int h, bool isFloat);

struct Distance {
    float hist = 0, structure = 0, combined = 0;   // 0 = same picture; about 0.3 and up = a different one
};
Distance Compare(const Signature& a, const Signature& b);

// ---------------------------------------------------------------------------
// Detection over a range: `sigs[i]` belongs to the file numbered `numbers[i]` (ascending). Pairs of
// frames that are not neighbours in the numbering are never compared: a jump in the numbers is
// reported as a Gap boundary on its own. Results are Proposed boundaries sorted by frame number.
std::vector<Boundary> Detect(const std::vector<Signature>& sigs, const std::vector<int>& numbers, float sensitivity);
// Distances between neighbouring frames (index i = frame i-1 to i; negative = not compared). For tests and tuning.
std::vector<float> NeighbourDistances(const std::vector<Signature>& sigs, const std::vector<int>& numbers);

// ---------------------------------------------------------------------------
// Immutable view of the confirmed boundaries, safe to read from any thread.
class Snapshot {
public:
    explicit Snapshot(std::vector<int> confirmedFrames);
    // True when a confirmed boundary lies between the two source frame numbers (in either order).
    bool differs(int a, int b) const;
    bool empty() const { return m_frames.empty(); }
    uint64_t hash() const { return m_hash; }               // 0 = no boundaries
    const std::vector<int>& frames() const { return m_frames; }
    std::string key() const;                               // "cuts<hash>" for a filter spec key; "" when empty

private:
    std::vector<int> m_frames;   // sorted, unique
    uint64_t m_hash = 0;
};
using SnapshotPtr = std::shared_ptr<const Snapshot>;
inline bool Differs(const SnapshotPtr& s, int a, int b) { return s && s->differs(a, b); }

// The place the current snapshot is published; swapped whenever the confirmed boundaries change.
class SnapshotHolder {
public:
    SnapshotPtr get() const { std::lock_guard l(m_mutex); return m_snap; }
    void set(SnapshotPtr s) { std::lock_guard l(m_mutex); m_snap = std::move(s); }

private:
    mutable std::mutex m_mutex;
    SnapshotPtr m_snap;
};

// ---------------------------------------------------------------------------
// The list of boundaries of a shot, with the parameters and the source it was made for.
struct Set {
    Params params;
    SourceId source;                 // what was analysed or edited; empty = nothing yet
    std::vector<Boundary> list;      // sorted by frame, one entry per frame number

    bool empty() const { return list.empty() && source.empty(); }
    const Boundary* find(int frame) const;
    // Manual boundary (confirmed). An existing entry at that frame is confirmed instead.
    void add(int frame);
    bool remove(int frame);
    bool setState(int frame, State s);
    // Confirms the proposed cuts and gaps; fades and dissolves (low confidence) stay as proposals.
    int confirmAll();
    // Results of an analysis of [first, last]: automatic proposals of that range are replaced;
    // confirmed, rejected and manual entries are kept as they are.
    void merge(const std::vector<Boundary>& found, int first, int last);
    SnapshotPtr snapshot() const;
    // Navigation: the nearest boundary (not rejected) before / after `number`; false = none.
    bool step(int number, int direction, int& out) const;
    // The shot that contains `number`: first frame number (or `fallbackFirst`) and the first frame
    // of the next shot (or 0 when it runs to the end).
    void shotOf(int number, int fallbackFirst, int& first, int& nextStart) const;
    int count(State s) const;
};

const char* KindName(Kind k);          // "cut" | "gradual" | "gap"
const char* OriginName(Origin o);      // "auto" | "manual"
const char* StateName(State s);        // "proposed" | "confirmed" | "rejected"

}  // namespace cuts
