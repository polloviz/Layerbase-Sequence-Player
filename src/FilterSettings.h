#pragma once
#include "Finishing.h"
#include "Dither.h"
#include "Defirefly.h"
#include "DeflickerSettings.h"
#include "Grade.h"
#include "FilterMask.h"
#include "Reframe.h"

// Serializable filter parameters, shared by preferences, edit history and projects.
struct FilterSettings {
    ReframeSettings reframe;
    GradeSettings grade;
    std::array<FilterMask,FilterMaskCount> masks;
    FinishingSettings finishing;
    DitherSettings dither;
    DefireflySettings defirefly;
    DeflickerSettings deflicker;
    // Denoise filter (the on/off state is not saved)
    int denoiseEngine = 0;                   // DenoiseEngine: 0 Open Image Denoise, 1 OptiX
    int oidnDevice = 0;                      // OidnDevice: 0 auto, 1 CPU, 2 GPU
    int oidnQuality = 0;                     // OidnQuality: 0 high, 1 balanced, 2 fast
    bool optixTemporal = false;              // OptiX: chain frames (less flicker)
    bool flowInvert = false, flowFlipY = false;   // motion vector convention of the renderer
    bool denoiseAntiGhost = true;            // temporal: no trails where the previous frame does not match
    int denoiseStrength = 100;               // percent: 0 = the original frame
    bool batchDenoise = false;               // batch conversion denoises every sequence
    // Layerbase Bloom&Glare plugin (the on/off state is not saved)
    float bloomIntensity = 2.0f, bloomThreshold = 1.0f, bloomSoftKnee = 0.47f;
    float bloomSize = 0.5f, bloomCore = 17.95f, bloomHalo = 1.6f;
    bool bloomGlare = true;
    int bloomRays = 6;
    float bloomGlareStrength = 12.0f, bloomSharpness = 10.3f, bloomTaper = 4.0f, bloomRotation = 51.0f;
    bool bloomGlareOwn = false;              // the rays have a threshold of their own
    float bloomGlareThreshold = 4.0f;
    int bloomGrid = 1024;                    // proxy grid: 512 .. 4096
    float bloomPadding = 0.1f;               // empty margin around the image in the grid
    int bloomBackend = 0;                    // LBG_BACKEND_*: 0 auto, 1 CPU, 2 GPU
    int bloomOutput = 0;                     // 0 image + bloom, 1 bloom only
    // Motion blur (the on/off state is not saved, like the denoise). Its motion source and vector
    // conventions are the denoise's (guide "flow", flowInvert, flowFlipY).
    float motionBlurShutter = 180.0f;        // degrees of the source frame interval
    int motionBlurPhase = 0;                 // 0 centered on the frame, 1 opens at the frame, 2 closes at it
    float motionBlurIntensity = 1.0f;        // 0 = the original frame
    int motionBlurSamples = 1;               // 0 draft, 1 normal, 2 high
    float motionBlurMaxRadius = 64.0f;       // full-resolution pixels
    int motionFlowQuality = 1;               // estimation: 0 fast, 1 balanced, 2 high
    float motionVectorScale = 1.0f;          // AOV: multiplier of the stored vectors
    float motionVectorShutter = 360.0f;      // AOV: degrees the stored vectors span (360 = one frame)

    bool operator==(const FilterSettings&) const = default;
};
