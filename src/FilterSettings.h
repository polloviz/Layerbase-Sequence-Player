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
    // Layerbase Bloom&Glare plugin (the on/off state is not saved). The defaults are its first look
    // (LBG_LOOK_NATURAL). Files written before the glow and the rays had an amount each do not have
    // bloomModel and are read as 0: they render as they did, from the fields marked "model 0", until a
    // control is touched (App::bloomShown).
    int bloomModel = 1;                      // LBG_MODEL_*
    float bloomGlow = 0.4f;                  // amount of glow
    float bloomThreshold = 1.0f, bloomSoftKnee = 0.47f;
    float bloomSize = 0.5f;                  // model 0: of the rays too
    float bloomSoftness = 0.85f;             // 0 tight .. 1 wide
    float bloomRayAmount = 0.35f;            // 0 = no rays
    int bloomRays = 6;
    float bloomRayLength = 0.5f, bloomSharpness = 10.3f, bloomTaper = 4.0f, bloomRotation = 51.0f;
    float bloomRayLights = 4.0f;             // threshold of the rays, in thresholds of the glow
    bool bloomGridAuto = true;               // the grid follows the image; else bloomGrid
    int bloomView = 0;                       // LBG_OUTPUT_*
    float bloomIntensity = 2.0f, bloomCore = 17.95f, bloomHalo = 1.6f;   // model 0
    bool bloomGlare = true;                                              // model 0
    float bloomGlareStrength = 12.0f;                                    // model 0
    bool bloomGlareOwn = false;                                          // model 0
    float bloomGlareThreshold = 4.0f;                                    // model 0
    int bloomOutput = 0;                                                 // model 0
    int bloomGrid = 1024;                    // proxy grid: 512 .. 4096
    float bloomPadding = 0.1f;               // empty margin around the image in the grid
    int bloomBackend = 0;                    // LBG_BACKEND_*: 0 auto, 1 CPU, 2 GPU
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
