#pragma once
// Dense motion estimation between two frames on the CPU, and the motion blur that integrates a
// frame along such a motion. Pure numeric code: no OS, GL, file or UI access, so it is unit-tested
// on its own (tools/test_motion.cpp). The motion service (Motion.h) decides what to estimate and
// keeps the results.
//
// CONVENTIONS
// - A Flow is the displacement of every pixel of a frame to where the same point is in another
//   frame, in pixels of the flow grid: uv[2*(y*w+x)] = (dx, dy), x to the right, y down.
// - Estimation works on an analysis image: Rec.709 luminance of the scene-linear frame, box-averaged
//   in linear light down to the analysis size, then through a fixed log curve. It does not depend on
//   grade, display transform or filters.
// - Flows are quantized to 1/32 pixel of the grid (range +-1023 px) right after estimation, so a flow
//   read back from the disk cache gives the same pixels as one just computed.
#include <cstdint>
#include <functional>
#include <vector>

namespace motion {

struct Plane {
    int w = 0, h = 0;
    std::vector<float> v;
};

struct Flow {
    int w = 0, h = 0;
    std::vector<float> uv;
    bool empty() const { return w <= 0 || h <= 0; }
};

// Analysis size and effort: 0 fast, 1 balanced, 2 high.
enum class Quality : int { Fast = 0, Balanced = 1, High = 2 };
constexpr int kEngineVersion = 1;            // bump when the estimate changes for the same input
int AnalysisMaxSide(Quality q);              // longest side of the analysis image: 640, 1024, 1920
// Integer box factor that brings the longest side of w x h to at most AnalysisMaxSide(q).
int AnalysisFactor(int w, int h, Quality q);

float AnalysisCurve(float linearLuma);       // fixed log-like curve, 0 at black, about 0.67 at 1.0
// From packed linear RGBA floats (premultiplied or not: alpha is not used).
Plane AnalysisPlane(const float* rgba, int w, int h, Quality q);

// Where each pixel of `from` is in `to` (planes of the same size; else an empty flow).
Flow Estimate(const Plane& from, const Plane& to, Quality q);
// Forward-backward consistency: 1 where following `fwd` and then `bwd` (the flow estimated the other
// way) returns to the start, falling to 0 where it does not (occlusions, wrong matches).
std::vector<float> Confidence(const Flow& fwd, const Flow& bwd);

void Quantize(Flow& f);
constexpr float kFlowStep = 1.0f / 32.0f;
// Compact form for the disk cache: int16 per component, kFlowStep units.
std::vector<uint8_t> PackFlow(const Flow& f);
bool UnpackFlow(int w, int h, const std::vector<uint8_t>& data, Flow& out);

// ---------------------------------------------------------------------------
// Motion blur on packed linear premultiplied RGBA floats.
struct BlurMotion {
    int w = 0, h = 0;                       // grid of the vectors (any size: mapped onto the image)
    const float* fwd = nullptr;             // displacement to the next frame, grid px; null = unknown
    const float* bwd = nullptr;             // displacement to the previous frame; null = unknown
    const float* confFwd = nullptr;         // 0..1 per grid px; null = trusted
    const float* confBwd = nullptr;
};
// One side unknown: the other one, reversed (constant velocity). Both unknown: no blur.
struct BlurParams {
    float open = -0.25f, close = 0.25f;     // shutter interval, in frames from the frame time
    float intensity = 1.0f;                 // 0 = the original frame
    float density = 1.0f;                   // samples per pixel of streak
    float maxRadius = 64.0f;                // image px: farthest a pixel moves within the shutter
};
// Each pixel spreads its color along the path it covers while the shutter is open. Faster paths pass
// in front of slower ones; where a pixel's own surface leaves (disocclusion) the slower surface
// around it fills in. Low-confidence vectors shrink towards no motion. Static input and zero
// intensity or shutter give back `src` exactly. `dst` may not alias `src`.
void BlurRgba(const float* src, int width, int height, const BlurMotion& m, const BlurParams& p, float* dst);

// Runs fn(begin, end) over [0, n) in chunks of about `grain`, on a shared pool of threads (started on
// first use, below normal priority) and on the calling thread. Results must not depend on the split.
void ParallelFor(int n, int grain, const std::function<void(int, int)>& fn);
int PoolThreads();

}  // namespace motion
