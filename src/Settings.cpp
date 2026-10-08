#include "Settings.h"
#include "Platform.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>

static std::wstring SettingsPath() { return GetAppDataDir() + L"\\settings.ini"; }

// Bloom values typed by hand may go well past the sliders (an HDR sun is in the thousands).
static constexpr float kBloomMax = 100000.0f;

void Settings::load()
{
    std::ifstream f(SettingsPath());
    if (!f) return;
    std::string line;
    recentFiles.clear();
    recentConfigs.clear();
    recentLuts.clear();
    while (std::getline(f, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string k = line.substr(0, eq), v = line.substr(eq + 1);
        auto toInt = [&](int def) { return v.empty() ? def : std::atoi(v.c_str()); };
        auto toFloat = [&](float def, float lo, float hi) {
            const float f = v.empty() ? def : (float)std::atof(v.c_str());
            return std::isfinite(f) ? std::clamp(f, lo, hi) : def;
        };
        if (k == "language") language = v;
        else if (k == "defaultFps") defaultFps = std::clamp(std::atof(v.c_str()), 1.0, 240.0);
        else if (k == "cacheMB") cacheMB = std::max(0, toInt(0));
        else if (k == "loopMode") loopMode = std::clamp(toInt(0), 0, 2);
        else if (k == "configSource") configSource = v;
        else if (k == "recentConfig") recentConfigs.push_back(v);
        else if (k == "display") display = v;
        else if (k == "view") view = v;
        else if (k == "look") look = v;
        else if (k == "inputMem") {
            const size_t tab = v.find('\t');
            if (tab != std::string::npos) inputMemory[v.substr(0, tab)] = v.substr(tab + 1);
        }
        else if (k == "recentFile") recentFiles.push_back(v);
        else if (k == "recentLut") recentLuts.push_back(v);
        else if (k == "lutPosition") lutPosition = std::clamp(toInt(0), 0, 1);
        else if (k == "confirmReplace") confirmReplace = toInt(1) != 0;
        else if (k == "frameSaveDir") frameSaveDir = v;
        else if (k == "frameSaveExt") frameSaveExt = v;
        else if (k == "liveRefresh") liveRefresh = toInt(1) != 0;
        else if (k == "guideAspect") guideAspect = std::clamp(toInt(0), 0, 8);
        else if (k == "guideSafe") guideSafe = toInt(0) != 0;
        else if (k == "guideCenter") guideCenter = toInt(0) != 0;
        else if (k == "guideThirds") guideThirds = toInt(0) != 0;
        else if (k == "grade.contrast") grade.contrast = toFloat(1, 0.25, 4);
        else if (k == "grade.pivot") grade.pivot = toFloat(0.18f, 0.01f, 1);
        else if (k == "grade.shadows") grade.shadows = toFloat(0, -2, 2);
        else if (k == "grade.highlights") grade.highlights = toFloat(0, -2, 2);
        else if (k == "grade.blacks") grade.blacks = toFloat(0, -2, 2);
        else if (k == "grade.whites") grade.whites = toFloat(0, -2, 2);
        else if (k == "grade.saturation") grade.saturation = toFloat(1, 0, 2);
        else if (k == "grade.vibrance") grade.vibrance = toFloat(0, -1, 1);
        else if (k == "sharpenAmount") finishing.sharpenAmount = toFloat(finishing.sharpenAmount, 0.000f, 3.000f);
        else if (k == "sharpenRadius") finishing.sharpenRadius = toFloat(finishing.sharpenRadius, 0.500f, 10.000f);
        else if (k == "sharpenThreshold") finishing.sharpenThreshold = toFloat(finishing.sharpenThreshold, 0.000f, 0.200f);
        else if (k == "sharpenProtect") finishing.sharpenProtect = toFloat(finishing.sharpenProtect, 0.000f, 1.000f);
        else if (k == "debandAmount") finishing.debandAmount = toFloat(finishing.debandAmount, 0.000f, 1.000f);
        else if (k == "debandRadius") finishing.debandRadius = toFloat(finishing.debandRadius, 1.000f, 64.000f);
        else if (k == "debandThreshold") finishing.debandThreshold = toFloat(finishing.debandThreshold, 0.001f, 0.200f);
        else if (k == "debandProtect") finishing.debandProtect = toFloat(finishing.debandProtect, 0.000f, 1.000f);
        else if (k == "vignetteAmount") finishing.vignetteAmount = toFloat(finishing.vignetteAmount, -4.000f, 4.000f);
        else if (k == "vignetteRadius") finishing.vignetteRadius = toFloat(finishing.vignetteRadius, 0.000f, 2.000f);
        else if (k == "vignetteSoftness") finishing.vignetteSoftness = toFloat(finishing.vignetteSoftness, 0.010f, 2.000f);
        else if (k == "vignetteRoundness") finishing.vignetteRoundness = toFloat(finishing.vignetteRoundness, 0.000f, 1.000f);
        else if (k == "vignetteX") finishing.vignetteX = toFloat(finishing.vignetteX, 0.000f, 1.000f);
        else if (k == "vignetteY") finishing.vignetteY = toFloat(finishing.vignetteY, 0.000f, 1.000f);
        else if (k == "grainAmount") finishing.grainAmount = toFloat(finishing.grainAmount, 0.000f, 0.200f);
        else if (k == "grainSize") finishing.grainSize = toFloat(finishing.grainSize, 1.000f, 16.000f);
        else if (k == "grainRoughness") finishing.grainRoughness = toFloat(finishing.grainRoughness, 0.000f, 1.000f);
        else if (k == "grainChroma") finishing.grainChroma = toFloat(finishing.grainChroma, 0.000f, 1.000f);
        else if (k == "grainShadows") finishing.grainShadows = toFloat(finishing.grainShadows, 0.000f, 2.000f);
        else if (k == "grainHighlights") finishing.grainHighlights = toFloat(finishing.grainHighlights, 0.000f, 2.000f);
        else if (k == "grainSeed") finishing.grainSeed = std::clamp(toInt(1), 0, 1000000);
        else if (k == "grainAnimated") finishing.grainAnimated = toInt(1) != 0;
        else if (k == "backgroundMode") background.mode = std::clamp(toInt(0), 0, 4);
        else if (k == "backgroundR") background.color[0] = toFloat(0.18f, 0, 1);
        else if (k == "backgroundG") background.color[1] = toFloat(0.18f, 0, 1);
        else if (k == "backgroundB") background.color[2] = toFloat(0.18f, 0, 1);
        else if (k == "checkerSize") background.checkerSize = toFloat(16, 4, 128);
        else if (k == "checkerDark") background.checkerDark = toFloat(0.15f, 0, 1);
        else if (k == "checkerLight") background.checkerLight = toFloat(0.35f, 0, 1);
        else if (k == "backgroundPath") backgroundPath = v;
        else if (k == "denoiseEngine") denoiseEngine = std::clamp(toInt(0), 0, 1);
        else if (k == "defireflyThreshold") defirefly.threshold = toFloat(8, 1.1f, 100);
        else if (k == "defireflyStrength") defirefly.strength = toFloat(1, 0, 1);
        else if (k == "defireflyRadius") defirefly.radius = std::clamp(toInt(1), 1, 4);
        else if (k == "oidnDevice") oidnDevice = std::clamp(toInt(0), 0, 2);
        else if (k == "oidnQuality") oidnQuality = std::clamp(toInt(0), 0, 2);
        else if (k == "optixTemporal") optixTemporal = toInt(0) != 0;
        else if (k == "flowInvert") flowInvert = toInt(0) != 0;
        else if (k == "flowFlipY") flowFlipY = toInt(0) != 0;
        else if (k == "denoiseAntiGhost") denoiseAntiGhost = toInt(1) != 0;
        else if (k == "denoiseStrength") denoiseStrength = std::clamp(toInt(100), 0, 100);
        else if (k == "batchDenoise") batchDenoise = toInt(0) != 0;
        else if (k == "bloomIntensity") bloomIntensity = toFloat(bloomIntensity, 0.0f, kBloomMax);
        else if (k == "bloomThreshold") bloomThreshold = toFloat(bloomThreshold, 0.0f, kBloomMax);
        else if (k == "bloomSoftKnee") bloomSoftKnee = toFloat(bloomSoftKnee, 0.0f, 1.0f);
        else if (k == "bloomSize") bloomSize = toFloat(bloomSize, 0.1f, 100.0f);
        else if (k == "bloomCore") bloomCore = toFloat(bloomCore, 0.0f, kBloomMax);
        else if (k == "bloomHalo") bloomHalo = toFloat(bloomHalo, 0.0f, kBloomMax);
        else if (k == "bloomGlare") bloomGlare = toInt(1) != 0;
        else if (k == "bloomRays") bloomRays = std::clamp(toInt(6), 1, 20);
        else if (k == "bloomGlareStrength") bloomGlareStrength = toFloat(bloomGlareStrength, 0.0f, kBloomMax);
        else if (k == "bloomSharpness") bloomSharpness = toFloat(bloomSharpness, 0.01f, 1000.0f);
        else if (k == "bloomTaper") bloomTaper = toFloat(bloomTaper, -100.0f, 100.0f);
        else if (k == "bloomRotation") bloomRotation = toFloat(bloomRotation, -360.0f, 360.0f);
        else if (k == "bloomGlareOwn") bloomGlareOwn = toInt(0) != 0;
        else if (k == "bloomGlareThreshold") bloomGlareThreshold = toFloat(bloomGlareThreshold, 0.0f, kBloomMax);
        else if (k == "bloomGrid") { const int g = toInt(1024); bloomGrid = g == 512 || g == 2048 || g == 4096 ? g : 1024; }
        else if (k == "bloomPadding") bloomPadding = toFloat(bloomPadding, 0.0f, 0.75f);
        else if (k == "bloomBackend") bloomBackend = std::clamp(toInt(0), 0, 2);
        else if (k == "bloomOutput") bloomOutput = std::clamp(toInt(0), 0, 1);
        else if (k == "exportAspect") exportAspect = std::clamp(toInt(0), 0, 8);
        else if (k == "exportAspectBars") exportAspectBars = toInt(0) != 0;
        else if (k == "burnIn") burnIn = toInt(0) != 0;
        else if (k == "burnName") burnName = toInt(1) != 0;
        else if (k == "burnFrame") burnFrame = toInt(1) != 0;
        else if (k == "burnTimecode") burnTimecode = toInt(0) != 0;
        else if (k == "burnDate") burnDate = toInt(0) != 0;
        else if (k == "burnText") burnText = v;
        else if (k == "exportCodec") exportCodec = std::clamp(toInt(0), 0, 6);
        else if (k == "exportQuality") exportQuality = std::clamp(toInt(0), 0, 2);
        else if (k == "exportScale") exportScale = std::clamp(toInt(100), 10, 100);
        else if (k == "exportHardware") exportHardware = toInt(0) != 0;
        else if (k == "exportPremultiplied") exportPremultiplied = toInt(0) != 0;
        else if (k == "ffmpegPath") ffmpegPath = v;
        else if (k == "checkUpdates") checkUpdates = toInt(1) != 0;
        else if (k == "lastUpdateCheck") { try { lastUpdateCheck = std::stoll(v); } catch (...) {} }
        else if (k == "skipVersion") skipVersion = v;
        else if (k == "batchDest") batchDest = std::clamp(toInt(0), 0, 1);
        else if (k == "batchFolder") batchFolder = v;
        else if (k == "batchSkipExisting") batchSkipExisting = toInt(1) != 0;
        else if (k == "batchRecursive") batchRecursive = toInt(1) != 0;
        else if (k == "batchCurrentInput") batchCurrentInput = toInt(0) != 0;
        else if (k == "batchUseLayer") batchUseLayer = toInt(1) != 0;
        else if (k == "winX") winX = toInt(-1);
        else if (k == "winY") winY = toInt(-1);
        else if (k == "winW") winW = std::max(400, toInt(1280));
        else if (k == "winH") winH = std::max(300, toInt(760));
        else if (k == "winMaximized") winMaximized = toInt(0) != 0;
    }
}

void Settings::save() const
{
    std::ostringstream o;
    o << "defireflyThreshold=" << defirefly.threshold << "\ndefireflyStrength=" << defirefly.strength << "\ndefireflyRadius=" << defirefly.radius << "\n";
    o << "language=" << language << "\n"
      << "defaultFps=" << defaultFps << "\n"
      << "cacheMB=" << cacheMB << "\n"
      << "loopMode=" << loopMode << "\n"
      << "configSource=" << configSource << "\n"
      << "display=" << display << "\n"
      << "view=" << view << "\n"
      << "look=" << look << "\n"
      << "winX=" << winX << "\nwinY=" << winY << "\nwinW=" << winW << "\nwinH=" << winH << "\n"
      << "winMaximized=" << (winMaximized ? 1 : 0) << "\n"
      << "exportCodec=" << exportCodec << "\nexportQuality=" << exportQuality << "\nexportScale=" << exportScale << "\n"
      << "exportHardware=" << (exportHardware ? 1 : 0) << "\nexportPremultiplied=" << (exportPremultiplied ? 1 : 0)
      << "\nffmpegPath=" << ffmpegPath << "\n"
      << "batchDest=" << batchDest << "\nbatchFolder=" << batchFolder << "\nbatchSkipExisting=" << (batchSkipExisting ? 1 : 0)
      << "\nbatchRecursive=" << (batchRecursive ? 1 : 0) << "\nbatchCurrentInput=" << (batchCurrentInput ? 1 : 0)
      << "\nbatchUseLayer=" << (batchUseLayer ? 1 : 0) << "\n"
      << "lutPosition=" << lutPosition << "\nconfirmReplace=" << (confirmReplace ? 1 : 0) << "\n"
      << "frameSaveDir=" << frameSaveDir << "\nframeSaveExt=" << frameSaveExt << "\n"
      << "liveRefresh=" << (liveRefresh ? 1 : 0) << "\nguideAspect=" << guideAspect << "\nguideSafe=" << (guideSafe ? 1 : 0)
      << "\nguideCenter=" << (guideCenter ? 1 : 0) << "\nguideThirds=" << (guideThirds ? 1 : 0) << "\n"
      << "denoiseEngine=" << denoiseEngine << "\noidnDevice=" << oidnDevice << "\noidnQuality=" << oidnQuality << "\n"
      << "optixTemporal=" << (optixTemporal ? 1 : 0) << "\nflowInvert=" << (flowInvert ? 1 : 0) << "\nflowFlipY=" << (flowFlipY ? 1 : 0)
      << "\ndenoiseAntiGhost=" << (denoiseAntiGhost ? 1 : 0) << "\ndenoiseStrength=" << denoiseStrength
      << "\nbatchDenoise=" << (batchDenoise ? 1 : 0) << "\n"
      << "bloomIntensity=" << bloomIntensity << "\nbloomThreshold=" << bloomThreshold << "\nbloomSoftKnee=" << bloomSoftKnee
      << "\nbloomSize=" << bloomSize << "\nbloomCore=" << bloomCore << "\nbloomHalo=" << bloomHalo
      << "\nbloomGlare=" << (bloomGlare ? 1 : 0) << "\nbloomRays=" << bloomRays << "\nbloomGlareStrength=" << bloomGlareStrength
      << "\nbloomSharpness=" << bloomSharpness << "\nbloomTaper=" << bloomTaper << "\nbloomRotation=" << bloomRotation
      << "\nbloomGlareOwn=" << (bloomGlareOwn ? 1 : 0) << "\nbloomGlareThreshold=" << bloomGlareThreshold
      << "\nbloomGrid=" << bloomGrid << "\nbloomPadding=" << bloomPadding << "\nbloomBackend=" << bloomBackend
      << "\nbloomOutput=" << bloomOutput << "\n"
      << "exportAspect=" << exportAspect << "\nexportAspectBars=" << (exportAspectBars ? 1 : 0) << "\n"
      << "burnIn=" << (burnIn ? 1 : 0) << "\nburnName=" << (burnName ? 1 : 0) << "\nburnFrame=" << (burnFrame ? 1 : 0)
      << "\nburnTimecode=" << (burnTimecode ? 1 : 0) << "\nburnDate=" << (burnDate ? 1 : 0) << "\nburnText=" << burnText << "\n"
      << "checkUpdates=" << (checkUpdates ? 1 : 0) << "\nlastUpdateCheck=" << lastUpdateCheck << "\nskipVersion=" << skipVersion << "\n";
    o << "sharpenAmount=" << finishing.sharpenAmount << "\n";
    o << "sharpenRadius=" << finishing.sharpenRadius << "\n";
    o << "sharpenThreshold=" << finishing.sharpenThreshold << "\n";
    o << "sharpenProtect=" << finishing.sharpenProtect << "\n";
    o << "debandAmount=" << finishing.debandAmount << "\n";
    o << "debandRadius=" << finishing.debandRadius << "\n";
    o << "debandThreshold=" << finishing.debandThreshold << "\n";
    o << "debandProtect=" << finishing.debandProtect << "\n";
    o << "vignetteAmount=" << finishing.vignetteAmount << "\n";
    o << "vignetteRadius=" << finishing.vignetteRadius << "\n";
    o << "vignetteSoftness=" << finishing.vignetteSoftness << "\n";
    o << "vignetteRoundness=" << finishing.vignetteRoundness << "\n";
    o << "vignetteX=" << finishing.vignetteX << "\n";
    o << "vignetteY=" << finishing.vignetteY << "\n";
    o << "grainAmount=" << finishing.grainAmount << "\n";
    o << "grainSize=" << finishing.grainSize << "\n";
    o << "grainRoughness=" << finishing.grainRoughness << "\n";
    o << "grainChroma=" << finishing.grainChroma << "\n";
    o << "grainShadows=" << finishing.grainShadows << "\n";
    o << "grainHighlights=" << finishing.grainHighlights << "\n";
    o << "grainSeed=" << finishing.grainSeed << "\ngrainAnimated=" << finishing.grainAnimated << "\n";
    o << "backgroundMode=" << background.mode << "\nbackgroundR=" << background.color[0]
      << "\nbackgroundG=" << background.color[1] << "\nbackgroundB=" << background.color[2]
      << "\ncheckerSize=" << background.checkerSize << "\ncheckerDark=" << background.checkerDark
      << "\ncheckerLight=" << background.checkerLight << "\nbackgroundPath=" << backgroundPath << "\n";
    o << "grade.contrast=" << grade.contrast << "\n";
    o << "grade.pivot=" << grade.pivot << "\n";
    o << "grade.shadows=" << grade.shadows << "\n";
    o << "grade.highlights=" << grade.highlights << "\n";
    o << "grade.blacks=" << grade.blacks << "\n";
    o << "grade.whites=" << grade.whites << "\n";
    o << "grade.saturation=" << grade.saturation << "\n";
    o << "grade.vibrance=" << grade.vibrance << "\n";
    for (auto& r : recentConfigs) o << "recentConfig=" << r << "\n";
    for (auto& r : recentFiles) o << "recentFile=" << r << "\n";
    for (auto& r : recentLuts) o << "recentLut=" << r << "\n";
    for (auto& [key, value] : inputMemory) o << "inputMem=" << key << '\t' << value << "\n";

    // Write to temp then replace, so a crash never leaves a truncated file.
    const std::wstring path = SettingsPath(), tmp = path + L".tmp";
    {
        std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
        if (!f) return;
        f << o.str();
    }
    _wremove(path.c_str());
    _wrename(tmp.c_str(), path.c_str());
}

void Settings::PushRecent(std::vector<std::string>& list, const std::string& item, size_t max)
{
    list.erase(std::remove(list.begin(), list.end(), item), list.end());
    list.insert(list.begin(), item);
    if (list.size() > max) list.resize(max);
}
