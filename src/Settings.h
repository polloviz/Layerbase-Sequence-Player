#pragma once
#include "Finishing.h"
#include "Defirefly.h"
#include <map>
#include <string>
#include <vector>

// Persisted in %APPDATA%\SequencePlayer\settings.ini (UTF-8, key=value).
struct Settings {
    std::string language = "auto";          // auto | en | it
    double defaultFps = 30.0;
    int cacheMB = 0;                         // 0 = automatic (40% of RAM, max 16 GB)
    int loopMode = 0;                        // 0 loop, 1 once, 2 ping-pong

    std::string configSource;                // "" = default built-in ACES 2.0
    std::vector<std::string> recentConfigs;  // custom .ocio paths
    std::string display, view, look;
    // Last input chosen per (config source, format class), key "source|float" / "source|int".
    std::map<std::string, std::string> inputMemory;
    std::vector<std::string> recentFiles;
    std::vector<std::string> recentLuts;     // LUT files, most recent first (none is loaded at startup)
    int lutPosition = 0;                     // LutPosition
    bool confirmReplace = true;              // ask before another sequence replaces the open one
    std::string frameSaveDir;                // last folder of "Save frame as"
    std::string frameSaveExt = ".png";
    bool liveRefresh = true;                 // follow the folder of the open sequence while it renders
    // Viewer guides
    int guideAspect = 0;                     // AspectRatio index; 0 = none
    bool guideSafe = false, guideCenter = false, guideThirds = false;
    FinishingSettings finishing;               // parameters only; effects start disabled
    DefireflySettings defirefly;                // parameters saved; enabled/preview session only
    ViewerBackground background;
    std::string backgroundPath;                // reference is loaded on explicit request only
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

    // Movie export
    int exportCodec = 0, exportQuality = 0, exportScale = 100;
    bool exportHardware = false;
    bool exportPremultiplied = false;        // ProRes 4444 alpha: premultiplied color
    int exportAspect = 0;                    // AspectRatio index; 0 = full frame
    bool exportAspectBars = false;
    bool burnIn = false, burnName = true, burnFrame = true, burnTimecode = false, burnDate = false;
    std::string burnText;
    std::string ffmpegPath;                  // "" = auto-detect
    // Batch conversion
    int batchDest = 0;                       // 0 next to each sequence, 1 folder
    std::string batchFolder;
    bool batchSkipExisting = true, batchRecursive = true, batchCurrentInput = false, batchUseLayer = true;

    // Update check (one small HTTPS request at most once a day)
    bool checkUpdates = true;
    long long lastUpdateCheck = 0;           // unix time
    std::string skipVersion;                 // "Skip this version"

    int winX = -1, winY = -1, winW = 1280, winH = 760;
    bool winMaximized = false;

    void load();
    void save() const;
    static void PushRecent(std::vector<std::string>& list, const std::string& item, size_t max = 10);
};
