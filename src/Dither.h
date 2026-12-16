#pragma once

// Output dithering: noise added right before a float image is rounded to the integers of the output,
// so the rounding error does not form bands. Not the creative grain (FinishingSettings) and not the
// debanding filter: it is the last pixel operation of a display output, at the depth of that output.
// Never applied to float outputs (EXR), never to alpha. The pattern is a function of the output
// pixel, the seed and (animated) the source frame number only.
enum class DitherMethod : int { Triangular = 0, Ordered = 1 };
struct DitherSettings {
    bool operator==(const DitherSettings&) const = default;
    bool enabled = false;
    int method = 0;             // DitherMethod: triangular-PDF noise, or 8x8 Bayer ordered pattern
    float intensity = 1.0f;     // amplitude in LSB of the output depth (1 = the usual strength of the method)
    bool animated = false;      // false: the same pattern on every frame; true: it changes with the source frame
    int seed = 1;
    bool active() const { return enabled && intensity > 0; }
};
