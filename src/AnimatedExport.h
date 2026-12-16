#pragma once
// Options and helpers of the animated image outputs (GIF, APNG, animated WebP). They are written by the movie
// exporter (Export.h): same dialog, frame pump and command line, with FFmpeg as the encoder.
#include <cstdint>
#include <string>
#include <vector>

struct ViewerBackground;

enum class AnimFormat : int { Gif = 0, Apng, WebP };
enum class AnimBackground : int { Black = 0, White, Custom, Viewer };
enum class PaletteDither : int { None = 0, Bayer, Sierra, Floyd };

// Plain serializable options (a later delivery queue snapshots them).
struct AnimatedOptions {
    bool operator==(const AnimatedOptions&) const = default;
    int loops = 0;                    // 0 = loop forever, 1 = play once, N = play N times in all
    int maxWidth = 0;                 // 0 = off; otherwise the output is never wider (downscale only)
    // GIF
    int colors = 256;                 // palette size 2..256
    bool globalPalette = true;        // one palette for the whole clip (two passes) / one per frame
    int paletteDither = (int)PaletteDither::Bayer;
    int bayerScale = 3;               // 0..5, higher = finer pattern, less visible but less accurate
    // WebP
    bool lossless = false;
    int quality = 80;                 // lossy 0..100
    int effort = 4;                   // 0 (fast) .. 6 (small)
    // Transparency (all formats): keep it, or fill it with a background
    bool transparent = false;
    int background = (int)AnimBackground::White;
    int bg[3] = { 255, 255, 255 };    // custom background, display values
    int alphaThreshold = 128;         // GIF: alpha at or above this is opaque, below is transparent
};

// Command line / settings text: "loops=3,colors=128,palette=frame,dither=bayer:2,alpha=keep,background=#202020,...".
// Also accepted: fps=<n> and scale=<percent>, returned separately (they live in ExportOptions). Empty text = defaults.
bool ParseAnimated(const std::string& text, AnimatedOptions& o, double& fps, int& scalePercent, std::string& error);
std::string SerializeAnimated(const AnimatedOptions& o);
AnimatedOptions LoadAnimatedOptions(const std::string& text);   // defaults when the text is empty or invalid

// Playback rate that results from the requested one, and which source frames are used.
struct AnimatedPlan {
    double fps = 25.0;     // real playback rate
    int delayCs = 4;       // GIF: delay of every frame in 1/100 s
    double ratio = 1.0;    // source frames per output frame (>1: frames are skipped)
    int count(int sourceFrames) const;   // output frames for a range of that many source frames
    int source(int k) const;             // offset in the range of output frame k
};
AnimatedPlan PlanAnimated(AnimFormat format, double outFps, double shotFps);

// Size limits that keep the encode finite and the memory bounded. 0 = fine.
enum class AnimLimit : int { Ok = 0, Dimension, Frames, FramePixels, TotalPixels };
AnimLimit CheckAnimatedLimits(AnimFormat format, int width, int height, int frames, int64_t& limit);

// Output size: crop done by the caller, then the percent scale, then the max width. Never upscales, never below 1.
void AnimatedSize(int cropW, int cropH, int scalePercent, int maxWidth, int& outW, int& outH);

// The color the transparent areas are filled with; false when the choice has no color (viewer background that is a
// checkerboard or a reference image).
bool AnimatedBackgroundRgb(const AnimatedOptions& o, const ViewerBackground& viewer, uint8_t rgb[3]);

// Straight RGBA8 over a color -> RGB8.
void CompositeOverBackground(const uint8_t* rgba, size_t pixels, const uint8_t bg[3], std::vector<uint8_t>& rgb);
// GIF has 1-bit transparency: alpha becomes 0 or 255 (in place).
void BinarizeAlpha(uint8_t* rgba, size_t pixels, int threshold);
