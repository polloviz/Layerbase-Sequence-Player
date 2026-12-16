#pragma once
// Deflicker: removes unwanted exposure changes from frame to frame. Pure logic (no OS, GL or UI), so it
// is unit-tested on its own (tools/test_deflicker.cpp).
//
// Two stages.
//  1. MEASURE (explicit command only, in the background, see DeflickerRun.h): for every frame of the
//     chosen range, a Sample from a small box-downscaled copy of the SOURCE pixels in scene-linear
//     light: the log-average luminance and the log-average of each channel over the mid-tone pixels
//     (near-black, clipped, transparent and non-finite pixels are ignored, and the darkest and the
//     brightest fifth of what is left, so a few outliers cannot move the value).
//  2. SOLVE (instant, from the stored samples, no file is read): the reference of a frame is a robust
//     local linear fit of the measurements of the frames around it. It follows slow changes (fades,
//     intended light animation) and ignores fast ones. The gain is reference / measured, scaled by the
//     strength and limited in stops. A smoothing window never crosses a confirmed shot boundary or a
//     gap in the numbering, and frames whose measurement is unreliable get no gain.
//
// The result is a table of gains keyed by SOURCE FRAME NUMBER. Applying it is one multiplication of
// the scene-linear color by that frame's gain (GLViewer::setDeflicker): the same for seek, reverse
// playback and every export, and nothing but the table lookup is done at display time.
#include "DeflickerSettings.h"
#include "Image.h"
#include "SceneCuts.h"

#include <cmath>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace flicker {

constexpr int kGridW = 96, kGridH = 54;   // the measured grid: 5184 cells
constexpr float kMinCoverage = 0.08f;     // fraction of the cells that must be measurable
constexpr float kBlackFloor = 0.002f;     // scene-linear: cells darker than this are ignored

struct Sample {
    int number = 0;
    float y = 0, r = 0, g = 0, b = 0;   // log2 of the mid-tone log-average: luminance, R, G, B (scene-linear)
    float coverage = 0;                 // 0..1: the share of the picture that could be measured
    uint32_t stamp = 0;                 // size and time of the file when it was measured (see FrameStamp)
    bool reliable() const { return coverage >= kMinCoverage && std::isfinite(y); }
    bool operator==(const Sample&) const = default;
};

// Rounds a sample to what a project file keeps (1/1024 stop, 1/255 of coverage), so a measurement in memory
// and the same one read back from a project give exactly the same gains.
void Quantize(Sample& s);

// What identifies one file of a sequence without reading it.
uint32_t FrameStamp(uint64_t size, uint64_t time);

// Scene-linear RGB of a picture reduced to a grid: area averages in linear light, plus what must be left out.
struct Grid {
    int w = 0, h = 0;
    std::vector<float> rgb;       // w * h * 3
    std::vector<uint8_t> skip;    // w * h: 1 = non-finite, clipped or transparent samples in the cell
};
// Integer formats hold sRGB values and are linearized (as the denoise does); float formats are used as they are.
// Straight alpha below one half, clipped integer values (all codes at the top) and non-finite values mark a cell as skipped.
void ReduceToGrid(const Image& img, int gridW, int gridH, Grid& out);
// The measurement of a grid. `number` and `stamp` are left for the caller.
Sample MeasureGrid(const Grid& grid);
Sample MeasureImage(const Image& img);

// The samples of the analysed frames, sorted by number, and what they were measured on.
struct Measurements {
    std::vector<Sample> samples;
    std::string layer;            // the layer that was measured ("" = the default one)
    bool empty() const { return samples.empty(); }
    // Takes the samples of an analysis of the frames first..last: those of that range are replaced.
    void merge(const std::vector<Sample>& found, int first, int last);
    const Sample* find(int number) const;
};

// The gain of one frame.
struct Entry {
    int number = 0;
    float gain[3] = { 1, 1, 1 };   // linear multipliers for R, G, B
    float measured = 0;            // luminance of the frame, log2 (for the plot)
    float corrected = 0;           // and after the gain
    enum class State : uint8_t { Corrected = 0, Unreliable = 1, Alone = 2 } state = State::Corrected;
};

class GainTable {
public:
    std::vector<Entry> entries;    // sorted by number
    int unreliable = 0;            // measured, but too little of the picture to trust: no gain
    int alone = 0;                 // too few reliable neighbours inside the shot: no gain
    bool empty() const { return entries.empty(); }
    const Entry* find(int number) const;
    // Stable summary of every gain: a changed table changes the key of what depends on it (resume of an export).
    uint64_t hash() const;
};
using GainTablePtr = std::shared_ptr<const GainTable>;

// Gains from measurements. `cuts` (may be null): confirmed boundaries, never smoothed across.
GainTablePtr Solve(const std::vector<Sample>& samples, const DeflickerSettings& settings, const cuts::SnapshotPtr& cuts);

uint64_t HashSettings(const DeflickerSettings& s);

}  // namespace flicker
