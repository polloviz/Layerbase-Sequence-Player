#pragma once
#include <cstdint>

// Display-referred float finishing, after OCIO/LUT and before output quantization.
// Radii and grain size are in full-resolution source pixels, independent of zoom/proxy.
struct FinishingSettings {
    bool operator==(const FinishingSettings&) const = default;
    bool sharpen = false, deband = false, vignette = false, grain = false;
    bool bypass = false;                       // session only
    float sharpenAmount = 0.5f, sharpenRadius = 1.5f, sharpenThreshold = 0.01f, sharpenProtect = 0.8f;
    float debandAmount = 1.0f, debandRadius = 8.0f, debandThreshold = 0.02f, debandProtect = 0.8f;
    float vignetteAmount = -1.0f, vignetteRadius = 0.65f, vignetteSoftness = 0.5f, vignetteRoundness = 0.0f;
    // Roundness: 0 rectangle, 1 ellipse; intermediate values round the corners.
    float vignetteX = 0.5f, vignetteY = 0.5f;
    float grainAmount = 0.025f, grainSize = 1.0f, grainRoughness = 0.5f, grainChroma = 0.0f;
    float grainShadows = 1.0f, grainHighlights = 0.3f;
    int grainSeed = 1;
    bool grainAnimated = true;
    int preview = 0;                           // viewer only: 1 sharpen detail, 2 deband difference
    bool active() const {
        return !bypass && ((sharpen && sharpenAmount > 0) || (deband && debandAmount > 0) ||
                          (vignette && vignetteAmount != 0) || (grain && grainAmount > 0));
    }
};

struct ViewerBackground {
    bool operator==(const ViewerBackground&) const = default;
    int mode = 0;                              // black, white, color, checker, reference image
    float color[3] = {0.18f, 0.18f, 0.18f};    // display values; never graded
    float checkerSize = 16.0f, checkerDark = 0.15f, checkerLight = 0.35f;
};
