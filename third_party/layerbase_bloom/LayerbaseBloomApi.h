// Layerbase Bloom&Glare plugin interface (LayerbaseBloom.dll), C ABI.
//
// The host loads the DLL at run time and resolves these functions with GetProcAddress. Nothing
// allocated on one side is freed on the other: every buffer belongs to the caller. The functions
// are thread-safe; the host may process several frames at once.
//
// Compatibility: a host built against LBG_API_VERSION N accepts a DLL whose lbgApiVersion()
// returns N. LbgParams starts with its own size, so fields are only ever appended.
#pragma once
#include <stdint.h>

#ifdef LBG_BUILDING_DLL
#define LBG_API __declspec(dllexport)
#else
#define LBG_API __declspec(dllimport)
#endif

#ifdef __cplusplus
extern "C" {
#endif

#define LBG_API_VERSION 1

typedef struct LbgParams {
    uint32_t structSize;      // sizeof(LbgParams)
    // Bloom
    float intensity;          // final multiplier
    float kernelGain;         // second multiplier (Auralith presets)
    float threshold;          // brightness where the bright pass starts (scene-linear)
    float softKnee;           // 0..1
    float kernelScale;        // size of bloom and rays
    float coreStrength;       // narrow gaussian
    float haloStrength;       // wide gaussian
    // Glare
    int32_t glare;            // 0 / 1
    int32_t starRays;         // 1..20
    float glareStrength;
    float starSharpness;
    float rayTaper;
    float starRotationDeg;
    // Quality
    int32_t proxySize;        // power of two, 256..4096
    float padding;            // 0..0.75: empty margin around the image in the proxy grid
    int32_t output;           // 0 image + bloom, 1 bloom only
    // Appended fields: a shorter struct from an older host gets the defaults for them.
    float glareThreshold;     // where the rays start; < 0 = the bloom threshold
    int32_t maskTarget;       // LBG_MASK_*: what the mask of lbgProcessMasked limits
} LbgParams;

enum { LBG_MASK_BOTH = 1, LBG_MASK_BLOOM = 2, LBG_MASK_GLARE = 3 };

enum { LBG_BACKEND_AUTO = 0, LBG_BACKEND_CPU = 1, LBG_BACKEND_GPU = 2 };

typedef struct LbgStatus {
    char device[128];         // where the last frame ran: "NVIDIA GeForce RTX 4090 (Direct3D 11)"
    char gpuError[256];       // why the GPU is not used ("" = it is, or was not asked)
    double lastMs;            // time of the last frame
    int32_t frames;           // frames processed since load
} LbgStatus;

LBG_API int32_t lbgApiVersion(void);
LBG_API void lbgDefaults(LbgParams* p);
// Applies the effect to interleaved float pixels (scene-linear RGB or RGBA; alpha passes through).
// `out` may equal `in`. Returns 1, or 0 with the reason in `err`.
LBG_API int32_t lbgProcess(const float* in, float* out, int32_t width, int32_t height, int32_t channels,
                           const LbgParams* p, char* err, int32_t errSize);
// The same, with a mask: one float per pixel, 0..1, of any size (stretched over the image). It
// scales the light before the threshold for the bloom and / or the rays (p->maskTarget).
LBG_API int32_t lbgProcessMasked(const float* in, float* out, int32_t width, int32_t height, int32_t channels,
                                 const float* mask, int32_t maskWidth, int32_t maskHeight,
                                 const LbgParams* p, char* err, int32_t errSize);
LBG_API void lbgSetBackend(int32_t backend);
LBG_API void lbgGetStatus(LbgStatus* s);
// Prepares the GPU and the kernel for these settings on a background thread, so the first frame
// does not pay for it. Returns at once.
LBG_API void lbgWarmup(const LbgParams* p);
// Frees the GPU device and its memory; recreated on the next frame.
LBG_API void lbgRelease(void);

#ifdef __cplusplus
}
#endif
