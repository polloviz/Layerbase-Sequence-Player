#include "AnimatedExport.h"
#include "Finishing.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace {

bool ToInt(const std::string& s, int& v)
{
    if (s.empty()) return false;
    char* end = nullptr;
    const long x = std::strtol(s.c_str(), &end, 10);
    if (*end || x < -1000000 || x > 1000000) return false;
    v = (int)x;
    return true;
}

bool ToDouble(const std::string& s, double& v)
{
    if (s.empty()) return false;
    char* end = nullptr;
    v = std::strtod(s.c_str(), &end);
    return !*end && std::isfinite(v);
}

bool ParseHex(const std::string& s, int rgb[3])
{
    if (s.size() != 7 || s[0] != '#') return false;
    char* end = nullptr;
    const long v = std::strtol(s.c_str() + 1, &end, 16);
    if (*end) return false;
    rgb[0] = (v >> 16) & 255;
    rgb[1] = (v >> 8) & 255;
    rgb[2] = v & 255;
    return true;
}

}  // namespace

bool ParseAnimated(const std::string& text, AnimatedOptions& o, double& fps, int& scalePercent, std::string& error)
{
    size_t pos = 0;
    while (pos < text.size()) {
        size_t end = text.find(',', pos);
        if (end == std::string::npos) end = text.size();
        const std::string item = text.substr(pos, end - pos);
        pos = end + 1;
        if (item.empty()) continue;
        const size_t eq = item.find('=');
        const std::string key = item.substr(0, eq), value = eq == std::string::npos ? std::string() : item.substr(eq + 1);
        int n = 0;
        double d = 0;
        auto bad = [&] { error = "invalid animated option: " + item; return false; };
        if (key == "loops") { if (!ToInt(value, n) || n < 0 || n > 65535) return bad(); o.loops = n; }
        else if (key == "maxwidth") { if (!ToInt(value, n) || n < 0 || n > 65535) return bad(); o.maxWidth = n; }
        else if (key == "colors") { if (!ToInt(value, n) || n < 2 || n > 256) return bad(); o.colors = n; }
        else if (key == "palette") {
            if (value == "global") o.globalPalette = true;
            else if (value == "frame") o.globalPalette = false;
            else return bad();
        } else if (key == "dither") {
            if (value == "none") o.paletteDither = (int)PaletteDither::None;
            else if (value == "sierra") o.paletteDither = (int)PaletteDither::Sierra;
            else if (value == "floyd") o.paletteDither = (int)PaletteDither::Floyd;
            else if (value == "bayer") o.paletteDither = (int)PaletteDither::Bayer;
            else if (value.rfind("bayer:", 0) == 0 && ToInt(value.substr(6), n) && n >= 0 && n <= 5) {
                o.paletteDither = (int)PaletteDither::Bayer;
                o.bayerScale = n;
            } else return bad();
        } else if (key == "lossless") { if (!ToInt(value, n) || (n != 0 && n != 1)) return bad(); o.lossless = n == 1; }
        else if (key == "quality") { if (!ToInt(value, n) || n < 0 || n > 100) return bad(); o.quality = n; }
        else if (key == "effort") { if (!ToInt(value, n) || n < 0 || n > 6) return bad(); o.effort = n; }
        else if (key == "alpha") {
            if (value == "keep") o.transparent = true;
            else if (value == "opaque") o.transparent = false;
            else return bad();
        } else if (key == "background") {
            if (value == "black") o.background = (int)AnimBackground::Black;
            else if (value == "white") o.background = (int)AnimBackground::White;
            else if (value == "viewer") o.background = (int)AnimBackground::Viewer;
            else if (ParseHex(value, o.bg)) o.background = (int)AnimBackground::Custom;
            else return bad();
        } else if (key == "threshold") { if (!ToInt(value, n) || n < 1 || n > 255) return bad(); o.alphaThreshold = n; }
        else if (key == "fps") { if (!ToDouble(value, d) || d < 0.1 || d > 240) return bad(); fps = d; }
        else if (key == "scale") { if (!ToInt(value, n) || n < 10 || n > 100) return bad(); scalePercent = n; }
        else return bad();
    }
    return true;
}

std::string SerializeAnimated(const AnimatedOptions& o)
{
    static const char* dithers[] = { "none", "bayer", "sierra", "floyd" };
    std::string dither = dithers[std::clamp(o.paletteDither, 0, 3)];
    if (o.paletteDither == (int)PaletteDither::Bayer) dither += ":" + std::to_string(std::clamp(o.bayerScale, 0, 5));
    char buf[320];
    snprintf(buf, sizeof(buf), "loops=%d,maxwidth=%d,colors=%d,palette=%s,dither=%s,lossless=%d,quality=%d,effort=%d,alpha=%s,threshold=%d",
             o.loops, o.maxWidth, o.colors, o.globalPalette ? "global" : "frame", dither.c_str(), o.lossless ? 1 : 0, o.quality,
             o.effort, o.transparent ? "keep" : "opaque", o.alphaThreshold);
    std::string s = buf;
    if (o.background == (int)AnimBackground::Black) s += ",background=black";
    else if (o.background == (int)AnimBackground::Viewer) s += ",background=viewer";
    else if (o.background == (int)AnimBackground::Custom) {
        snprintf(buf, sizeof(buf), ",background=#%02x%02x%02x", std::clamp(o.bg[0], 0, 255), std::clamp(o.bg[1], 0, 255), std::clamp(o.bg[2], 0, 255));
        s += buf;
    } else s += ",background=white";
    return s;
}

AnimatedOptions LoadAnimatedOptions(const std::string& text)
{
    AnimatedOptions o;
    double fps = 0;
    int scale = 0;
    std::string error;
    if (!ParseAnimated(text, o, fps, scale, error)) o = AnimatedOptions();
    return o;
}

int AnimatedPlan::count(int n) const
{
    return std::max(1, (int)std::floor((n - 1) / ratio + 1e-9) + 1);
}

int AnimatedPlan::source(int k) const
{
    return (int)std::floor(k * ratio + 0.5);
}

AnimatedPlan PlanAnimated(AnimFormat format, double outFps, double shotFps)
{
    AnimatedPlan p;
    outFps = std::clamp(outFps, 0.1, 240.0);
    if (format == AnimFormat::Gif) {
        // GIF counts time in hundredths of a second, and browsers show a delay under 2 as 10.
        p.delayCs = std::clamp((int)std::lround(100.0 / outFps), 2, 6000);
        p.fps = 100.0 / p.delayCs;
    } else {
        p.fps = outFps;
        p.delayCs = 0;
    }
    p.ratio = shotFps > 0 && p.fps < shotFps * 0.999 ? shotFps / p.fps : 1.0;
    return p;
}

AnimLimit CheckAnimatedLimits(AnimFormat format, int width, int height, int frames, int64_t& limit)
{
    int64_t maxDim, maxFrames, maxFramePx, maxTotal;
    switch (format) {
    case AnimFormat::Gif: maxDim = 65535; maxFrames = 2000; maxFramePx = 4LL << 20; maxTotal = 500LL << 20; break;
    case AnimFormat::Apng: maxDim = 65535; maxFrames = 10000; maxFramePx = 16LL << 20; maxTotal = 2000LL << 20; break;
    default: maxDim = 16383; maxFrames = 5000; maxFramePx = 16LL << 20; maxTotal = 600LL << 20; break;   // the WebP encoder keeps the clip in memory
    }
    if (width > maxDim || height > maxDim) { limit = maxDim; return AnimLimit::Dimension; }
    if (frames > maxFrames) { limit = maxFrames; return AnimLimit::Frames; }
    if ((int64_t)width * height > maxFramePx) { limit = maxFramePx; return AnimLimit::FramePixels; }
    if ((int64_t)width * height * frames > maxTotal) { limit = maxTotal; return AnimLimit::TotalPixels; }
    return AnimLimit::Ok;
}

void AnimatedSize(int cropW, int cropH, int scalePercent, int maxWidth, int& outW, int& outH)
{
    double s = std::clamp(scalePercent, 1, 100) / 100.0;
    double w = cropW * s, h = cropH * s;
    if (maxWidth > 0 && w > maxWidth) {
        h = h * maxWidth / w;
        w = maxWidth;
    }
    outW = std::max(1, (int)std::lround(w));
    outH = std::max(1, (int)std::lround(h));
}

bool AnimatedBackgroundRgb(const AnimatedOptions& o, const ViewerBackground& viewer, uint8_t rgb[3])
{
    auto set = [&](int r, int g, int b) { rgb[0] = (uint8_t)r; rgb[1] = (uint8_t)g; rgb[2] = (uint8_t)b; };
    switch ((AnimBackground)o.background) {
    case AnimBackground::Black: set(0, 0, 0); return true;
    case AnimBackground::Custom: set(std::clamp(o.bg[0], 0, 255), std::clamp(o.bg[1], 0, 255), std::clamp(o.bg[2], 0, 255)); return true;
    case AnimBackground::Viewer:
        if (viewer.mode == 0) { set(0, 0, 0); return true; }
        if (viewer.mode == 1) { set(255, 255, 255); return true; }
        if (viewer.mode == 2) {
            auto q = [](float v) { return (int)std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f); };
            set(q(viewer.color[0]), q(viewer.color[1]), q(viewer.color[2]));
            return true;
        }
        return false;
    default: set(255, 255, 255); return true;
    }
}

void CompositeOverBackground(const uint8_t* rgba, size_t pixels, const uint8_t bg[3], std::vector<uint8_t>& rgb)
{
    rgb.resize(pixels * 3);
    for (size_t i = 0; i < pixels; ++i) {
        const int a = rgba[4 * i + 3];
        for (int c = 0; c < 3; ++c) rgb[3 * i + c] = (uint8_t)((rgba[4 * i + c] * a + bg[c] * (255 - a) + 127) / 255);
    }
}

void BinarizeAlpha(uint8_t* rgba, size_t pixels, int threshold)
{
    for (size_t i = 0; i < pixels; ++i) rgba[4 * i + 3] = rgba[4 * i + 3] >= threshold ? 255 : 0;
}
