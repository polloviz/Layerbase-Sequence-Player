// Movie export: dialog, progress and the frame pump (cache -> GPU color -> FFmpeg).
#include "App.h"
#include "I18n.h"
#include "Platform.h"

#include <windows.h>
#include <shellapi.h>
#include <imgui.h>

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>

static double Seconds()
{
    static LARGE_INTEGER freq = [] { LARGE_INTEGER f; QueryPerformanceFrequency(&f); return f; }();
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return double(t.QuadPart) / double(freq.QuadPart);
}

static std::string LowerAscii(std::string s)
{
    for (auto& c : s) c = (char)tolower((unsigned char)c);
    return s;
}

static std::string FormatDuration(double sec)
{
    const int s = (int)std::max(0.0, sec);
    char buf[32];
    if (s >= 3600) snprintf(buf, sizeof(buf), "%d:%02d:%02d", s / 3600, s / 60 % 60, s % 60);
    else snprintf(buf, sizeof(buf), "%d:%02d", s / 60, s % 60);
    return buf;
}

static std::string FormatBytes(unsigned long long n)
{
    char buf[32];
    if (n >= (1ull << 20)) snprintf(buf, sizeof(buf), "%.2f MB", n / double(1 << 20));
    else snprintf(buf, sizeof(buf), "%.1f KB", n / 1024.0);
    return buf;
}

static unsigned long long FileBytes(const std::wstring& path)
{
    WIN32_FILE_ATTRIBUTE_DATA d{};
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &d)) return 0;
    return (unsigned long long(d.nFileSizeHigh) << 32) | d.nFileSizeLow;
}

bool App::exportSourceHasAlpha() const
{
    return stackActive() || (m_shown && m_shown->valid() && m_shown->hasAlpha);
}

std::string App::animatedLimitMessage(const ExportOptions& o, int frames) const
{
    if (!ExportCodecIsAnimated(o.codec) || o.width <= 0) return {};
    int w = 0, h = 0;
    ExportOutputSize(o, w, h);
    int64_t limit = 0;
    char buf[256];
    switch (CheckAnimatedLimits(ExportCodecFormat(o.codec), w, h, frames, limit)) {
    case AnimLimit::Dimension: snprintf(buf, sizeof(buf), tr(S::AnimLimitDim), (int)limit); return buf;
    case AnimLimit::Frames: snprintf(buf, sizeof(buf), tr(S::AnimLimitFrames), (int)limit); return buf;
    case AnimLimit::FramePixels: snprintf(buf, sizeof(buf), tr(S::AnimLimitFramePx), (int)limit); return buf;
    case AnimLimit::TotalPixels: snprintf(buf, sizeof(buf), tr(S::AnimLimitTotal), (int)(limit >> 20)); return buf;
    default: return {};
    }
}

void App::deriveColorTags(ExportOptions& opt) const
{
    // Tag the file with what the pixels are: the selected OCIO display encoding.
    const std::string d = m_colorManaged ? LowerAscii(m_color.display) : "srgb";
    opt.primaries = "bt709";
    opt.transfer = "iec61966-2-1";
    opt.matrix = "bt709";
    if (d.find("pq") != std::string::npos || d.find("2100") != std::string::npos || d.find("st2084") != std::string::npos) {
        opt.primaries = "bt2020"; opt.transfer = "smpte2084"; opt.matrix = "bt2020nc";
    } else if (d.find("hlg") != std::string::npos) {
        opt.primaries = "bt2020"; opt.transfer = "arib-std-b67"; opt.matrix = "bt2020nc";
    } else if (d.find("2020") != std::string::npos) {
        opt.primaries = "bt2020"; opt.transfer = "bt709"; opt.matrix = "bt2020nc";
    } else if (d.find("p3") != std::string::npos) {
        opt.primaries = "smpte432";
    } else if (d.find("srgb") == std::string::npos &&
               (d.find("1886") != std::string::npos || d.find("709") != std::string::npos)) {
        opt.transfer = "bt709";
    }
}

std::wstring App::defaultExportPath() const
{
    if (!m_seq) return {};
    std::wstring base = m_seq->prefix;
    while (!base.empty() && (base.back() == L'.' || base.back() == L'_' || base.back() == L'-' || base.back() == L' ')) base.pop_back();
    if (base.empty()) {
        base = GetFileName(m_seq->frames[0].path);
        const size_t dot = base.find_last_of(L'.');
        if (dot != std::wstring::npos) base = base.substr(0, dot);
    }
    return m_seq->directory + L"\\" + base + ExportCodecExtension(m_exportOpt.codec);
}

void App::openExportDialog()
{
    if (!m_seq || !m_shown || !m_shown->valid() || exporting()) return;
    m_playDir = 0;
    m_exportOpt.codec = (ExportCodec)m_settings.exportCodec;
    m_exportOpt.quality = (ExportQuality)m_settings.exportQuality;
    m_exportOpt.scalePercent = m_settings.exportScale;
    m_exportOpt.hardware = m_settings.exportHardware;
    m_exportOpt.premultiplied = m_settings.exportPremultiplied;
    m_exportOpt.aspect = m_settings.exportAspect;
    m_exportOpt.aspectBars = m_settings.exportAspectBars;
    m_exportOpt.burnIn = { m_settings.burnIn, m_settings.burnName, m_settings.burnFrame, m_settings.burnTimecode, m_settings.burnDate,
                           m_settings.burnText };
    m_exportOpt.fps = m_fps;
    m_exportOpt.anim = LoadAnimatedOptions(m_settings.exportAnim);
    const auto size=m_settings.reframe.size(m_shown->fullWidth(),m_shown->fullHeight());
    m_exportOpt.width=size.first;m_exportOpt.height=size.second;
    m_exportOpt.outputPath = defaultExportPath();
    m_exportInOut = m_in > 0 || m_out < frameCount() - 1;
    m_ffmpeg = FindFFmpeg(FromUtf8(m_settings.ffmpegPath));
    m_openExport = true;
}

void App::startExport()
{
    if (bloomBlocksExport()) {   // its frames would carry the demo watermark
        showToast(tr(S::LicExportBlocked), true);
        return;
    }
    if (!deflickerExportCheck(m_exportInOut ? m_in : 0, m_exportInOut ? m_out : frameCount() - 1, [this] { startExport(); })) return;   // asks first when frames get no correction
    if (const std::string w = motionBlurExportWarning(); !w.empty()) { showToast(w, true); Log("export: %s", w.c_str()); }
    if(m_shown){const auto size=m_settings.reframe.size(m_shown->fullWidth(),m_shown->fullHeight());m_exportOpt.width=size.first;m_exportOpt.height=size.second;}
    m_exportFinishSettings = m_settings.finishing;
    m_exportDither = m_settings.dither;
    m_exportOpt.dither = m_exportDither.active();
    if (m_exportOpt.dither && m_exportOpt.scalePercent != 100) { showToast(tr(S::DitherScaleWarn)); Log("export: dither is applied before FFmpeg scales to %d%%", m_exportOpt.scalePercent); }
    deriveColorTags(m_exportOpt);
    m_exportFirst = m_exportInOut ? m_in : 0;
    m_exportLast = m_exportInOut ? m_out : frameCount() - 1;
    m_exportPlan = AnimatedPlan();
    m_exportCount = m_exportLast - m_exportFirst + 1;
    m_exportPasses = 1;
    if (ExportCodecIsAnimated(m_exportOpt.codec)) {
        ExportOptions& o = m_exportOpt;
        const AnimFormat format = ExportCodecFormat(o.codec);
        auto fail = [&](const std::string& why) { showToast(std::string(tr(S::ExportFailed)) + ": " + why, true); Log("export refused: %s", why.c_str()); };
        if (!ExportCodecAvailable(m_ffmpeg, o.codec)) { fail(tr(S::AnimUnavailable)); return; }
        o.sourceFps = m_fps > 0 ? m_fps : o.fps;
        o.sourceAlpha = exportSourceHasAlpha();
        m_exportPlan = PlanAnimated(format, o.fps, o.sourceFps);
        m_exportCount = m_exportPlan.count(m_exportLast - m_exportFirst + 1);
        const std::string limit = animatedLimitMessage(o, m_exportCount);
        if (!limit.empty()) { fail(limit); return; }
        const std::wstring lowered = ToLower(o.outputPath);
        for (const auto& f : m_seq->frames)
            if (ToLower(f.path) == lowered) { fail(tr(S::AnimOverwriteSource)); return; }
        if (o.sourceAlpha && !o.anim.transparent && !AnimatedBackgroundRgb(o.anim, m_settings.background, m_exportBg)) {
            fail(tr(S::AnimBgUnavailable));
            return;
        }
        // GIF: the palette dither takes the place of the output dither. Lossy WebP would compress the noise away.
        if (m_exportOpt.dither && (format == AnimFormat::Gif || (format == AnimFormat::WebP && !o.anim.lossless))) {
            m_exportOpt.dither = false;
            Log("export: output dither not applied (%s)", format == AnimFormat::Gif ? "GIF palette dither" : "lossy WebP");
        }
        if (format == AnimFormat::Gif && o.anim.globalPalette) m_exportPasses = 2;
        if (!m_batchMode) m_settings.exportAnim = SerializeAnimated(o.anim);
    }
    m_settings.exportCodec = (int)m_exportOpt.codec;
    m_settings.exportQuality = (int)m_exportOpt.quality;
    m_settings.exportScale = m_exportOpt.scalePercent;
    m_settings.exportHardware = m_exportOpt.hardware;
    if (!m_batchMode) {
        m_settings.exportPremultiplied = m_exportOpt.premultiplied;
        m_settings.exportAspect = m_exportOpt.aspect;
        m_settings.exportAspectBars = m_exportOpt.aspectBars;
        const BurnInOptions& b = m_exportOpt.burnIn;
        m_settings.burnIn = b.enabled;
        m_settings.burnName = b.name;
        m_settings.burnFrame = b.frame;
        m_settings.burnTimecode = b.timecode;
        m_settings.burnDate = b.date;
        m_settings.burnText = b.text;
    }

    if (!startExportPass(m_exportPasses == 2 ? 1 : 0)) return;
    m_exportStartTime = Seconds();
    m_playDir = 0;
    m_index = m_exportFirst;
    if (m_planProxy != 1 || m_planDefireflyPreview) applyLoadPlan();   // full resolution, no diagnostic overlay
    Log("export started: %s", ToUtf8(m_exportOpt.outputPath).c_str());
}

bool App::startExportPass(int pass)
{
    auto exporter = std::make_unique<MovieExporter>();
    std::string err;
    if (!exporter->start(m_ffmpeg, m_exportOpt, err, pass)) {
        showToast(std::string(tr(S::ExportFailed)) + ": " + err, true);
        return false;
    }
    m_exporter = std::move(exporter);
    m_exportPass = pass;
    m_exportK = 0;
    m_exportNext = m_exportFirst + m_exportPlan.source(0);
    m_exportFinishing = false;
    return true;
}

// Called every frame while exporting. Pushes as many frames as fit in ~30 ms
// so the UI stays responsive; decoding runs ahead in the frame cache.
void App::processExport()
{
    // Command-line export starts once the first frame is decoded.
    if (!m_cliExport.exportPath.empty() && !m_exporter && m_shown && m_shown->valid()) {
        static const struct { const char* name; ExportCodec codec; } codecs[] = {
            { "h264", ExportCodec::H264 }, { "h265", ExportCodec::H265 }, { "hevc", ExportCodec::H265 },
            { "prores-proxy", ExportCodec::ProRes422Proxy }, { "prores-lt", ExportCodec::ProRes422LT },
            { "prores", ExportCodec::ProRes422 }, { "prores-hq", ExportCodec::ProRes422HQ }, { "prores-4444", ExportCodec::ProRes4444 },
            { "gif", ExportCodec::Gif }, { "apng", ExportCodec::Apng }, { "webp", ExportCodec::WebP },
        };
        openExportDialog();
        m_openExport = false;
        m_exportOpt.aspect = ParseAspect(m_cliExport.aspect);   // only what the command line asks for
        m_exportOpt.aspectBars = m_cliExport.aspectBars;
        m_exportOpt.burnIn = ParseBurnIn(m_cliExport.burnIn, m_cliExport.burnText);
        m_exportOpt.outputPath = m_cliExport.exportPath;
        m_exportOpt.hardware = m_cliExport.exportHardware;
        m_exportOpt.alpha = m_cliExport.exportAlpha;
        m_exportOpt.premultiplied = m_cliExport.exportPremultiplied;
        for (auto& c : codecs)
            if (m_cliExport.exportCodec == c.name) m_exportOpt.codec = c.codec;
        if (m_cliExport.exportCodec.empty()) {
            const std::wstring ext = GetFileExtension(m_exportOpt.outputPath);
            m_exportOpt.codec = ext == L".mov" ? ExportCodec::ProRes422HQ : ext == L".gif" ? ExportCodec::Gif
                : ext == L".png" || ext == L".apng" ? ExportCodec::Apng : ext == L".webp" ? ExportCodec::WebP : ExportCodec::H264;
        }
        if (ExportCodecIsAnimated(m_exportOpt.codec)) {   // only what the command line asks for, not the saved options
            m_exportOpt.anim = AnimatedOptions();
            double fps = 0;
            int scale = 0;
            std::string error;
            if (!ParseAnimated(m_cliExport.exportAnim, m_exportOpt.anim, fps, scale, error)) {
                Log("export refused: %s", error.c_str());
                m_cliExport = StartupOptions();
                m_exitCode = 1;
                PostMessageW(m_hwnd, WM_CLOSE, 0, 0);
                return;
            }
            if (fps > 0) m_exportOpt.fps = fps;
            if (scale > 0) m_exportOpt.scalePercent = scale;
        }
        m_cliExport = StartupOptions();
        m_quitAfterExport = true;
        startExport();
        if (!m_exporter) m_exitCode = 1;
        return;
    }
    if (!m_exporter) {
        if (m_quitAfterExport) {          // command-line export ended (any path)
            m_quitAfterExport = false;
            PostMessageW(m_hwnd, WM_CLOSE, 0, 0);
        }
        return;
    }
    // Ends the current export: records the result for the batch runner and the exit code.
    auto finishExport = [this](bool ok, const std::string& msg, bool cancelExporter) {
        if (cancelExporter) m_exporter->cancel();
        m_exporter.reset();
        m_exportResultReady = true;
        m_exportResultOk = ok;
        m_exportResultMsg = msg;
        if (!ok) m_exitCode = 1;
        Log("export %s: %s", ok ? "done" : "failed", msg.c_str());
        if (m_batchRunning) return;   // the batch dialog reports per item
        if (ok) showToast(std::string(tr(S::Exported)) + ": " + msg);
        else showToast(std::string(tr(S::ExportFailed)) + ": " + msg, true);
    };

    if (!m_exporter->running()) {
        if (m_exporter->succeeded() && m_exportPass == 1) {   // palette analyzed: encode the same frames with it
            m_exporter.reset();
            if (!startExportPass(2)) {
                DeleteFileW((m_exportOpt.outputPath + L".palette.png").c_str());   // the work file of pass 1 (m_keepPalette)
                finishExport(false, "FFmpeg", false);
            }
            return;
        }
        if (m_exporter->succeeded()) {
            m_lastExport = m_exportOpt.outputPath;
            std::string detail = FormatDuration(Seconds() - m_exportStartTime);
            if (m_exporter->animated()) detail += ", " + FormatBytes(FileBytes(m_exportOpt.outputPath));
            finishExport(true, ToUtf8(GetFileName(m_exportOpt.outputPath)) + "  (" + detail + ")", false);
        } else {
            finishExport(false, m_exporter->error(), false);
        }
        return;
    }
    if (m_exportFinishing) return;
    if (!m_exporter->error().empty()) {       // ffmpeg died: writer thread will wind down
        m_exporter->finish();
        m_exportFinishing = true;
        return;
    }

    const double t0 = Seconds();
    std::vector<uint8_t> buf;
    const bool animated = m_exporter->animated();
    // An animated output always gets straight alpha; the frame is rendered with alpha whenever the source has some.
    const bool renderAlpha = animated ? m_exportOpt.sourceAlpha : m_exporter->hasAlpha();
    m_viewer.setPremultipliedOutput(animated ? false : m_exportOpt.premultiplied);
    while (m_exportK < m_exportCount && Seconds() - t0 < 0.030 && m_exporter->canPush()) {
        const FrameSetPtr set = m_cache.get(m_exportNext);
        if (!set) break;                                   // still decoding
        const ImagePtr img = baseImage(set);
        if (!img || !img->valid() || m_settings.reframe.size(img->width,img->height)!=std::pair<int,int>{m_exportOpt.width,m_exportOpt.height}) {
            const std::string why = !img ? "no image" : img->valid() ? "frame size changes within the sequence" : img->error;
            finishExport(false, ToUtf8(GetFileName(m_seq->frames[m_exportNext].path)) + " - " + why, true);
            return;
        }
        setViewerMasks(set);
        bool rendered;
        m_viewer.setFinishing(m_exportFinishSettings, m_seq->frames[m_exportNext].number);
        deflickerApply(m_seq->frames[m_exportNext].number);
        // FFmpeg turns the RGB frames into limited-range YUV (219 of 255 levels per unit), so the noise is scaled up to be
        // one LSB of the codec's luma. Its own rounding still follows: raise the intensity if bands remain.
        DitherSettings yuvDither = m_exportDither;
        if (!animated) yuvDither.intensity *= 255.0f / 219.0f;   // GIF / APNG / WebP are RGB: one LSB is one LSB
        m_viewer.setDither(yuvDither);
        const int ditherBits = m_exportOpt.dither ? m_exporter->outputBits() : 0;
        if (stackActive()) {
            m_viewer.setComposite(compLayers(set), img->width, img->height, img->fullWidth(), img->fullHeight());
            rendered = m_viewer.renderCompositeToMemory(m_channel, m_exporter->is16Bit(), renderAlpha, buf, ditherBits);
        } else {
            m_viewer.setMatteMode(m_loadOpts && m_loadOpts->cryptoActive() ? m_matte : MatteMode::Off);
            m_viewer.setAlphaMode(alphaModeFor(img));
            rendered = m_viewer.renderToMemory(img, m_channel, m_exporter->is16Bit(), renderAlpha, buf, ditherBits);
        }
        if (!rendered) {
            finishExport(false, "GPU render", true);
            return;
        }
        frameExport(buf, m_exportOpt.width, m_exportOpt.height, m_exportNext, renderAlpha);
        if (animated && renderAlpha) {
            const size_t pixels = size_t(m_exportOpt.width) * m_exportOpt.height;
            if (m_exporter->hasAlpha()) {
                if (m_exportOpt.codec == ExportCodec::Gif) BinarizeAlpha(buf.data(), pixels, m_exportOpt.anim.alphaThreshold);
            } else {   // opaque output: the transparent areas take the chosen background
                CompositeOverBackground(buf.data(), pixels, m_exportBg, m_exportRgb);
                buf.swap(m_exportRgb);
            }
        }
        m_exporter->push(std::move(buf));
        m_index = m_exportNext;                            // timeline + viewer follow the export
        ++m_exportK;
        m_exportNext = m_exportFirst + m_exportPlan.source(m_exportK);
    }
    if (m_exportK >= m_exportCount) {
        m_exporter->finish();
        m_exportFinishing = true;
    }
}

BurnInText App::burnInText(int index) const
{
    const BurnInOptions& b = m_exportOpt.burnIn;
    BurnInText t;
    const int number = m_seq->frames[index].number;
    if (b.name) {
        t.topLeft = SequenceBaseName(*m_seq);
        const std::string layer = currentLayerLabel();
        if (!stackActive() && m_layer != m_exrInfo.defaultLayer && !layer.empty()) t.topLeft += L"  ·  " + FromUtf8(layer);
    }
    t.topRight = FromUtf8(b.text);
    if (b.date) {
        SYSTEMTIME st;
        GetLocalTime(&st);
        wchar_t date[32];
        swprintf(date, 32, L"%04d-%02d-%02d", st.wYear, st.wMonth, st.wDay);
        t.topRight += (t.topRight.empty() ? L"" : L"  ·  ") + std::wstring(date);
    }
    if (b.timecode) t.bottomLeft = FromUtf8(FrameTimecode(number, m_exportOpt.fps));
    if (b.frame) t.bottomRight = std::to_wstring(number);
    return t;
}

// Black bars and burn-in on a rendered export frame (packed RGB / RGBA, as sent to FFmpeg).
void App::frameExport(std::vector<uint8_t>& px, int width, int height, int index, bool alpha)
{
    const ExportOptions& o = m_exportOpt;
    if (!(o.aspect > 0 && o.aspectBars) && !o.burnIn.enabled) return;
    const int channels = alpha ? 4 : 3;
    const bool sixteen = m_exporter->is16Bit();
    int x = 0, y = 0, w = width, h = height;
    if (o.aspect > 0) AspectRect(width, height, o.aspect, x, y, w, h);
    if (o.aspect > 0 && o.aspectBars) {
        FillOutside(px.data(), width, height, channels, sixteen, x, y, w, h);
        x = y = 0;   // the texts go on the bars
        w = width;
        h = height;
    }
    if (o.burnIn.enabled) DrawBurnIn(px.data(), width, height, channels, sixteen, x, y, w, h, burnInText(index));
}

void App::drawCodecRows(ExportOptions& o, float labelW)
{
    auto row = [&](const char* label) {
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(label);
        ImGui::SameLine(labelW);
        ImGui::SetNextItemWidth(-FLT_MIN);
    };

    row(tr(S::Format));
    if (ImGui::BeginCombo("##codec", ExportCodecName(o.codec))) {
        for (int i = 0; i < (int)ExportCodec::Count; ++i) {
            const ExportCodec c = (ExportCodec)i;
            const bool available = ExportCodecAvailable(m_ffmpeg, c);
            ImGui::BeginDisabled(m_ffmpeg.found() && !available);
            if (ImGui::Selectable(ExportCodecName(c), o.codec == c)) {
                // Keep the chosen file name, swap the extension.
                std::wstring p = o.outputPath;
                const size_t dot = p.find_last_of(L'.'), slash = p.find_last_of(L"\\/");
                if (!p.empty() && dot != std::wstring::npos && (slash == std::wstring::npos || dot > slash)) p = p.substr(0, dot);
                o.codec = c;
                if (!p.empty()) o.outputPath = p + ExportCodecExtension(c);
            }
            ImGui::EndDisabled();
            if (m_ffmpeg.found() && !available && ExportCodecIsAnimated(c) && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
                ImGui::SetTooltip("%s", tr(S::AnimUnavailable));
        }
        ImGui::EndCombo();
    }
    if (ExportCodecIsAnimated(o.codec)) {
        drawAnimatedRows(o, labelW);
    } else {
    const bool prores = ExportCodecIsProRes(o.codec);
    const bool nvencAvailable = o.codec == ExportCodec::H264 ? m_ffmpeg.nvencH264 : m_ffmpeg.nvencH265;
    if (!prores) {
        row(tr(S::Encoder));
        const char* encoders[] = { tr(S::EncoderSoftware), tr(S::EncoderNvenc) };
        int e = o.hardware && nvencAvailable ? 1 : 0;
        ImGui::BeginDisabled(!nvencAvailable);
        if (ImGui::Combo("##encoder", &e, encoders, 2)) o.hardware = e == 1;
        ImGui::EndDisabled();

        row(tr(S::Quality));
        const char* qualities[] = { tr(S::QualityHigh), tr(S::QualityMedium), tr(S::QualityLow) };
        int q = (int)o.quality;
        if (ImGui::Combo("##quality", &q, qualities, 3)) o.quality = (ExportQuality)q;
    } else {
        row(tr(S::Quality));
        ImGui::TextDisabled("%s", tr(S::QualityProRes));
    }
    if (o.codec == ExportCodec::ProRes4444) {
        row("Alpha");
        ImGui::Checkbox(tr(S::ExportAlpha), &o.alpha);
        if (o.alpha) {
            row(tr(S::ExportAlphaKind));
            if (ImGui::RadioButton(tr(S::AlphaStraight), !o.premultiplied)) o.premultiplied = false;
            ImGui::SetItemTooltip("%s", tr(S::ExportAlphaHint));
            ImGui::SameLine();
            if (ImGui::RadioButton(tr(S::AlphaPremult), o.premultiplied)) o.premultiplied = true;
            ImGui::SetItemTooltip("%s", tr(S::ExportAlphaHint));
        }
    }
    }

    // Framing: crop to an aspect ratio, or keep the frame and paint black bars.
    row(tr(S::Framing));
    ImGui::SetNextItemWidth(o.aspect ? 120 * m_dpiScale : -FLT_MIN);
    if (ImGui::BeginCombo("##aspect", o.aspect ? AspectLabel(o.aspect) : tr(S::FullFrame))) {
        if (ImGui::Selectable(tr(S::FullFrame), o.aspect == 0)) o.aspect = 0;
        for (int i = 1; i < AspectCount(); ++i)
            if (ImGui::Selectable(AspectLabel(i), o.aspect == i)) o.aspect = i;
        ImGui::EndCombo();
    }
    if (o.aspect) {
        ImGui::SameLine();
        if (ImGui::RadioButton(tr(S::AspectCrop), !o.aspectBars)) o.aspectBars = false;
        ImGui::SameLine();
        if (ImGui::RadioButton(tr(S::AspectBars), o.aspectBars)) o.aspectBars = true;
    }

    row(tr(S::BurnIn));
    ImGui::Checkbox(tr(S::BurnInOn), &o.burnIn.enabled);
    if (o.burnIn.enabled) {
        ImGui::SetCursorPosX(labelW);
        ImGui::Checkbox(tr(S::BurnName), &o.burnIn.name);
        ImGui::SameLine();
        ImGui::Checkbox(tr(S::BurnFrame), &o.burnIn.frame);
        ImGui::SameLine();
        ImGui::Checkbox(tr(S::BurnTimecode), &o.burnIn.timecode);
        ImGui::SameLine();
        ImGui::Checkbox(tr(S::BurnDate), &o.burnIn.date);
        ImGui::SetCursorPosX(labelW);
        ImGui::SetNextItemWidth(-FLT_MIN);
        char text[256];
        snprintf(text, sizeof(text), "%s", o.burnIn.text.c_str());
        if (ImGui::InputTextWithHint("##burntext", tr(S::BurnText), text, sizeof(text))) o.burnIn.text = text;
    }

    row(tr(S::Size));
    const int scales[] = { 100, 50, 25 };
    char label[64];
    auto even = [](double v) { return std::max(2, (int)std::lround(v / 2.0) * 2); };
    int cropX = 0, cropY = 0, cropW = o.width, cropH = o.height;
    if (o.aspect && !o.aspectBars) AspectRect(o.width, o.height, o.aspect, cropX, cropY, cropW, cropH);
    const bool animatedOut = ExportCodecIsAnimated(o.codec);
    auto format = [&](int sc) {
        int aw = 0, ah = 0;
        if (animatedOut) AnimatedSize(cropW, cropH, sc, o.anim.maxWidth, aw, ah);
        if (o.width > 0 && animatedOut)
            snprintf(label, sizeof(label), "%d%%  (%d\xC3\x97%d)", sc, aw, ah);
        else if (o.width > 0)
            snprintf(label, sizeof(label), "%d%%  (%d\xC3\x97%d)", sc, even(cropW * sc / 100.0), even(cropH * sc / 100.0));
        else
            snprintf(label, sizeof(label), "%d%%", sc);
        return label;
    };
    if (ImGui::BeginCombo("##scale", format(o.scalePercent))) {
        for (int sc : scales)
            if (ImGui::Selectable(format(sc), o.scalePercent == sc)) o.scalePercent = sc;
        ImGui::EndCombo();
    }
    if (animatedOut) {
        row(tr(S::AnimMaxWidth));
        int mw = o.anim.maxWidth;
        if (ImGui::InputInt("##maxwidth", &mw, 0, 0)) o.anim.maxWidth = std::clamp(mw, 0, 16383);
        ImGui::SetItemTooltip("%s", tr(S::AnimMaxWidthHint));
    }
}

void App::drawAnimatedRows(ExportOptions& o, float labelW)
{
    auto row = [&](const char* label) {
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(label);
        ImGui::SameLine(labelW);
        ImGui::SetNextItemWidth(-FLT_MIN);
    };
    auto note = [&](const char* text, bool warn = false) {
        ImGui::SetCursorPosX(labelW);
        ImGui::PushTextWrapPos(0.0f);
        if (warn) ImGui::TextColored(ImVec4(1, 0.7f, 0.4f, 1), "%s", text);
        else ImGui::TextDisabled("%s", text);
        ImGui::PopTextWrapPos();
    };
    AnimatedOptions& a = o.anim;
    const AnimFormat format = ExportCodecFormat(o.codec);
    const bool gif = format == AnimFormat::Gif, webp = format == AnimFormat::WebP;
    char buf[400];

    note(tr(gif ? S::AnimCapGif : webp ? S::AnimCapWebP : S::AnimCapApng));
    if (!ExportCodecAvailable(m_ffmpeg, o.codec) && m_ffmpeg.found()) note(tr(S::AnimUnavailable), true);

    if (gif) {
        row(tr(S::AnimColors));
        ImGui::SliderInt("##colors", &a.colors, 2, 256);
        row(tr(S::AnimPalette));
        if (ImGui::RadioButton(tr(S::AnimPaletteGlobal), a.globalPalette)) a.globalPalette = true;
        ImGui::SetItemTooltip("%s", tr(S::AnimPaletteGlobalHint));
        ImGui::SameLine();
        if (ImGui::RadioButton(tr(S::AnimPalettePerFrame), !a.globalPalette)) a.globalPalette = false;
        ImGui::SetItemTooltip("%s", tr(S::AnimPaletteFrameHint));
        row(tr(S::AnimPaletteDither));
        const char* dithers[] = { tr(S::AnimDitherNone), tr(S::AnimDitherBayer), tr(S::AnimDitherSierra), tr(S::AnimDitherFloyd) };
        ImGui::Combo("##palettedither", &a.paletteDither, dithers, 4);
        ImGui::SetItemTooltip("%s", tr(S::AnimDitherHint));
        if (a.paletteDither == (int)PaletteDither::Bayer) {
            row(tr(S::AnimBayerScale));
            ImGui::SliderInt("##bayerscale", &a.bayerScale, 0, 5);
        }
    } else if (webp) {
        row(tr(S::AnimLossless));
        ImGui::Checkbox("##lossless", &a.lossless);
        if (!a.lossless) {
            row(tr(S::Quality));
            ImGui::SliderInt("##webpquality", &a.quality, 0, 100);
        }
        row(tr(S::AnimEffort));
        ImGui::SliderInt("##webpeffort", &a.effort, 0, 6);
        ImGui::SetItemTooltip("%s", tr(S::AnimEffortHint));
    }

    row(tr(S::AnimLoop));
    {
        const char* loops[] = { tr(S::AnimLoopForever), tr(S::AnimLoopOnce), tr(S::AnimLoopTimes) };
        int mode = a.loops == 0 ? 0 : a.loops == 1 ? 1 : 2;
        ImGui::SetNextItemWidth(a.loops >= 2 ? 180 * m_dpiScale : -FLT_MIN);
        if (ImGui::Combo("##loop", &mode, loops, 3)) a.loops = mode == 0 ? 0 : mode == 1 ? 1 : std::max(2, a.loops);
        if (a.loops >= 2) {
            ImGui::SameLine();
            ImGui::SetNextItemWidth(-FLT_MIN);
            int n = a.loops;
            if (ImGui::InputInt("##loopcount", &n, 1, 5)) a.loops = std::clamp(n, 2, 65535);
        }
    }

    // Transparency is a choice, never a silent loss.
    const bool hasAlpha = exportSourceHasAlpha();
    row(tr(S::AnimTransparency));
    if (ImGui::RadioButton(tr(S::AnimFillBackground), !a.transparent)) a.transparent = false;
    ImGui::SameLine();
    if (ImGui::RadioButton(tr(S::AnimKeepAlpha), a.transparent)) a.transparent = true;
    if (!a.transparent) {
        row(tr(S::AnimBackground));
        const char* names[] = { tr(S::AnimBgBlack), tr(S::AnimBgWhite), tr(S::AnimBgCustom), tr(S::AnimBgViewer) };
        ImGui::SetNextItemWidth(a.background == (int)AnimBackground::Custom ? 180 * m_dpiScale : -FLT_MIN);
        ImGui::Combo("##animbg", &a.background, names, 4);
        if (a.background == (int)AnimBackground::Custom) {
            ImGui::SameLine();
            float c[3] = { a.bg[0] / 255.0f, a.bg[1] / 255.0f, a.bg[2] / 255.0f };
            ImGui::SetNextItemWidth(-FLT_MIN);
            if (ImGui::ColorEdit3("##animbgcolor", c, ImGuiColorEditFlags_NoInputs))
                for (int i = 0; i < 3; ++i) a.bg[i] = (int)std::lround(std::clamp(c[i], 0.0f, 1.0f) * 255.0f);
        }
    } else if (gif && hasAlpha) {
        row(tr(S::AnimThreshold));
        ImGui::SliderInt("##alphathreshold", &a.alphaThreshold, 1, 255);
    }
    uint8_t bg[3] = { 255, 255, 255 };
    const bool bgOk = AnimatedBackgroundRgb(a, m_settings.background, bg);
    if (!hasAlpha) {
        note(tr(S::AnimAlphaNone));
    } else if (!a.transparent) {
        if (bgOk) {
            char name[48];
            snprintf(name, sizeof(name), "#%02X%02X%02X", bg[0], bg[1], bg[2]);
            snprintf(buf, sizeof(buf), tr(S::AnimAlphaFilled), name);
            note(buf);
        } else {
            note(tr(S::AnimBgUnavailable), true);
        }
    } else {
        note(tr(gif ? S::AnimAlphaKeepGif : S::AnimAlphaKeepFull));
    }

    // How the output dither of the finishing settings meets this format.
    if (m_settings.dither.active()) {
        if (gif) note(tr(S::AnimDitherGif));
        else if (webp && !a.lossless) note(tr(S::AnimDitherLossy));
        else note(tr(S::AnimDitherOn));
    }
    // The files carry no color tag: only an sRGB-like display is shown the same way everywhere.
    {
        ExportOptions tags;
        deriveColorTags(tags);
        if (tags.primaries != "bt709" || tags.transfer != "iec61966-2-1") {
            snprintf(buf, sizeof(buf), tr(S::AnimColorNote), m_colorManaged ? m_color.display.c_str() : "?");
            note(buf, true);
        }
    }
}

void App::drawExportDialog()
{
    const float s = m_dpiScale;
    if (m_openExport) {
        ImGui::OpenPopup("###export");
        m_openExport = false;
    }
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(ImVec2(vp->Pos.x + vp->Size.x * 0.5f, vp->Pos.y + vp->Size.y * 0.5f), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(600 * s, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18 * s, 14 * s));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 10 * s);
    const std::string title = std::string(tr(S::ExportTitle)) + "###export";
    if (ImGui::BeginPopupModal(title.c_str(), nullptr, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings)) {
        const float labelW = 130 * s;
        auto row = [&](const char* label) {
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(label);
            ImGui::SameLine(labelW);
            ImGui::SetNextItemWidth(-FLT_MIN);
        };
        ExportOptions& o = m_exportOpt;
        const bool editingJob = m_deliveries.editing >= 0;
        if (editingJob)
            if (const DeliveryJob* ej = deliveryJob(m_deliveries.editing)) {
                char note[400];
                snprintf(note, sizeof(note), tr(S::DeliveryEditingNote), ej->name.c_str());
                ImGui::PushTextWrapPos(0.0f);
                ImGui::TextColored(ImVec4(0.55f, 0.72f, 1.0f, 1), "%s", note);
                ImGui::PopTextWrapPos();
            }

        drawCodecRows(o, labelW);

        // Range
        row(tr(S::Range));
        if (editingJob) {
            ImGui::SetNextItemWidth(130 * s);
            ImGui::InputInt("##jobfirst", &m_deliveryEditFirst, 0, 0);
            ImGui::SameLine();
            ImGui::TextUnformatted("\xE2\x80\x93");
            ImGui::SameLine();
            ImGui::SetNextItemWidth(130 * s);
            ImGui::InputInt("##joblast", &m_deliveryEditLast, 0, 0);
        } else {
            const int n = frameCount();
            char all[96], inout[96];
            snprintf(all, sizeof(all), "%s  (%d\xE2\x80\x93%d, %d)", tr(S::AllFrames), m_seq->frames.front().number,
                     m_seq->frames.back().number, n);
            snprintf(inout, sizeof(inout), "In/Out  (%d\xE2\x80\x93%d, %d)", m_seq->frames[m_in].number,
                     m_seq->frames[m_out].number, m_out - m_in + 1);
            if (ImGui::RadioButton(all, !m_exportInOut)) m_exportInOut = false;
            ImGui::SameLine();
            ImGui::BeginDisabled(m_in == 0 && m_out == n - 1);
            if (ImGui::RadioButton(inout, m_exportInOut)) m_exportInOut = true;
            ImGui::EndDisabled();
        }


        row(tr(S::FrameRate));
        double fps = o.fps;
        if (ImGui::InputDouble("##exportfps", &fps, 0, 0, "%.3f")) o.fps = std::clamp(fps, 1.0, 240.0);
        if (ExportCodecIsAnimated(o.codec)) {
            const AnimFormat format = ExportCodecFormat(o.codec);
            const AnimatedPlan plan = PlanAnimated(format, o.fps, m_fps);
            const int n = m_exportInOut ? m_out - m_in + 1 : frameCount();
            char text[300];
            ImGui::PushTextWrapPos(0.0f);
            if (format == AnimFormat::Gif && std::fabs(plan.fps - o.fps) > 0.005) {
                snprintf(text, sizeof(text), tr(S::AnimFpsGif), plan.fps, plan.delayCs, o.fps);
                ImGui::SetCursorPosX(labelW);
                ImGui::TextColored(ImVec4(1, 0.7f, 0.4f, 1), "%s", text);
            }
            if (plan.ratio > 1.0) {
                snprintf(text, sizeof(text), tr(S::AnimFpsSkip), plan.count(n), n, plan.ratio);
                ImGui::SetCursorPosX(labelW);
                ImGui::TextDisabled("%s", text);
            } else if (m_fps > 0 && plan.fps > m_fps * 1.001) {
                snprintf(text, sizeof(text), tr(S::AnimFpsFaster), (plan.fps / m_fps - 1.0) * 100.0);
                ImGui::SetCursorPosX(labelW);
                ImGui::TextColored(ImVec4(1, 0.7f, 0.4f, 1), "%s", text);
            }
            int w = 0, h = 0;
            ExportOutputSize(o, w, h);
            snprintf(text, sizeof(text), tr(S::AnimOutput), w, h, plan.count(n), plan.fps);
            ImGui::SetCursorPosX(labelW);
            ImGui::TextDisabled("%s", text);
            const std::string limit = animatedLimitMessage(o, plan.count(n));
            if (!limit.empty()) {
                ImGui::SetCursorPosX(labelW);
                ImGui::TextColored(ImVec4(1, 0.45f, 0.4f, 1), "%s", limit.c_str());
            }
            ImGui::PopTextWrapPos();
        }

        row(tr(S::ColorBaked));
        if (m_colorManaged && stackActive())
            ImGui::TextWrapped("%s (%d) \xE2\x86\x92 %s / %s  \xC2\xB7  %s", tr(S::StackTitle), (int)m_stack.size(), m_color.display.c_str(),
                               m_color.view.c_str(), tr(S::ColorAsViewed));
        else if (m_colorManaged)
            ImGui::TextWrapped("%s \xE2\x86\x92 %s / %s  \xC2\xB7  %s", m_color.input.c_str(), m_color.display.c_str(),
                               m_color.view.c_str(), tr(S::ColorAsViewed));
        else
            ImGui::TextWrapped("%s", tr(S::ColorOff));
        if (!m_color.lutPath.empty()) {
            ImGui::SetCursorPosX(labelW);
            ImGui::TextWrapped("LUT: %s", ToUtf8(GetFileName(FromUtf8(m_color.lutPath))).c_str());
        }

        // Output
        if (editingJob) {
            row(tr(S::Destination));
            char dest[1024];
            snprintf(dest, sizeof(dest), "%s", m_deliveryEditDest.c_str());
            if (ImGui::InputText("##jobdest", dest, sizeof(dest))) m_deliveryEditDest = dest;
            ImGui::SetItemTooltip("%s", tr(S::DeliveryTemplateHint));
        } else {
            row(tr(S::OutputFile));
            std::string path = ToUtf8(o.outputPath);
            const float bw = ImGui::CalcTextSize(tr(S::Browse)).x + ImGui::GetStyle().FramePadding.x * 2;
            ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - bw - ImGui::GetStyle().ItemSpacing.x);
            char buf[1024];
            snprintf(buf, sizeof(buf), "%s", path.c_str());
            if (ImGui::InputText("##out", buf, sizeof(buf))) o.outputPath = FromUtf8(buf);
            ImGui::SameLine();
            if (ImGui::Button(tr(S::Browse))) {
                defer([this] {
                    const bool pr = ExportCodecIsProRes(m_exportOpt.codec);
                    const ExportCodec codec = m_exportOpt.codec;
                    const wchar_t* kind = codec == ExportCodec::Gif ? L"GIF (*.gif)" : codec == ExportCodec::Apng ? L"PNG (*.png)"
                        : codec == ExportCodec::WebP ? L"WebP (*.webp)" : pr ? L"QuickTime (*.mov)" : L"MPEG-4 (*.mp4)";
                    const wchar_t* pattern = codec == ExportCodec::Gif ? L"*.gif" : codec == ExportCodec::Apng ? L"*.png"
                        : codec == ExportCodec::WebP ? L"*.webp" : pr ? L"*.mov" : L"*.mp4";
                    std::wstring p = ShowSaveFileDialog(m_hwnd, FromUtf8(tr(S::ExportTitle)).c_str(), m_exportOpt.outputPath,
                                                        kind, pattern, ExportCodecExtension(m_exportOpt.codec));
                    if (!p.empty()) m_exportOpt.outputPath = p;
                    m_openExport = true;   // reopen the dialog after the native one
                });
                ImGui::CloseCurrentPopup();
            }
        }

        // FFmpeg status
        ImGui::Spacing();
        if (m_ffmpeg.found()) {
            ImGui::TextDisabled("FFmpeg: %s", ToUtf8(m_ffmpeg.path).c_str());
        } else {
            ImGui::TextColored(ImVec4(1, 0.55f, 0.4f, 1), "%s", tr(S::FFmpegMissing));
        }
        ImGui::SameLine();
        if (ImGui::SmallButton(tr(S::LocateFFmpeg))) {
            defer([this] {
                std::wstring p = ShowOpenFilteredDialog(m_hwnd, FromUtf8(tr(S::LocateFFmpeg)).c_str(), L"ffmpeg.exe", L"ffmpeg.exe");
                if (!p.empty()) {
                    FFmpegInfo info = FindFFmpeg(p);
                    if (info.found() && info.path == p) {
                        m_ffmpeg = info;
                        m_settings.ffmpegPath = ToUtf8(p);
                    }
                }
                m_openExport = true;
            });
            ImGui::CloseCurrentPopup();
        }

        // Buttons
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();
        const float bw = 120 * s, qw = 170 * s, gap = ImGui::GetStyle().ItemSpacing.x;
        const float total = bw * 2 + gap + (editingJob ? 0 : qw + gap);
        ImGui::SetCursorPosX(ImGui::GetWindowWidth() - total - ImGui::GetStyle().WindowPadding.x);
        if (ImGui::Button(tr(S::Cancel), ImVec2(bw, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
            ImGui::CloseCurrentPopup();
            if (editingJob) { m_deliveries.editing = -1; m_deliveries.openRequest = true; }
        }
        ImGui::SameLine();
        if (!editingJob) {
            ImGui::BeginDisabled(o.outputPath.empty());
            if (ImGui::Button(tr(S::DeliveryAddQueue), ImVec2(qw, 0))) {
                addDelivery(DeliveryKind::Movie);
                ImGui::CloseCurrentPopup();
            }
            ImGui::SetItemTooltip("%s", tr(S::DeliveryAddQueueHint));
            ImGui::EndDisabled();
            ImGui::SameLine();
        }
        ImGui::BeginDisabled(!editingJob && (!m_ffmpeg.found() || o.outputPath.empty() || !ExportCodecAvailable(m_ffmpeg, o.codec)));
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.29f, 0.56f, 1.0f, 0.75f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.29f, 0.56f, 1.0f, 0.9f));
        if (ImGui::Button(tr(editingJob ? S::DeliverySaveChanges : S::Export), ImVec2(bw, 0))) {
            ImGui::CloseCurrentPopup();
            if (editingJob) saveDeliveryEdit(DeliveryKind::Movie);
            else startExport();
        }
        ImGui::PopStyleColor(2);
        ImGui::EndDisabled();
        ImGui::EndPopup();
    }
    ImGui::PopStyleVar(2);
}

void App::drawExportProgress()
{
    const float s = m_dpiScale;
    if (m_exporter && !ImGui::IsPopupOpen("###exporting")) ImGui::OpenPopup("###exporting");
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(ImVec2(vp->Pos.x + vp->Size.x * 0.5f, vp->Pos.y + vp->Size.y * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(480 * s, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18 * s, 14 * s));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 10 * s);
    const std::string title = std::string(tr(S::Exporting)) + "###exporting";
    if (ImGui::BeginPopupModal(title.c_str(), nullptr, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings |
                                                           ImGuiWindowFlags_NoMove)) {
        if (!m_exporter) {
            ImGui::CloseCurrentPopup();
        } else {
            const int total = m_exportCount * m_exportPasses;
            const int done = m_exporter->framesWritten() + (m_exportPass == 2 ? m_exportCount : 0);
            const double elapsed = Seconds() - m_exportStartTime;
            const double fpsRate = done > 0 ? done / std::max(1e-3, elapsed) : 0.0;
            if (m_batchRunning && !m_queueRunning) {
                int total = 0, pos = 0;
                for (int i = 0; i < (int)m_batch.size(); ++i)
                    if (m_batch[i].include) { ++total; if (i <= m_batchCurrent) ++pos; }
                ImGui::TextColored(ImVec4(0.55f, 0.72f, 1.0f, 1), "%s  %d / %d", tr(S::BatchTitle), pos, total);
                ImGui::ProgressBar(total > 0 ? float(pos - 1) / total : 0.0f, ImVec2(-FLT_MIN, 4 * s), "");
            }
            if (m_queueRunning) drawDeliveryRunStatus();
            ImGui::TextUnformatted(ToUtf8(GetFileName(m_exportOpt.outputPath)).c_str());
            ImGui::TextDisabled("%s", ExportCodecName(m_exportOpt.codec));
            if (m_exportPasses == 2) ImGui::TextUnformatted(tr(m_exportPass == 1 ? S::AnimPass1 : S::AnimPass2));
            ImGui::Spacing();
            char overlay[64];
            snprintf(overlay, sizeof(overlay), "%d / %d", done, total);
            ImGui::ProgressBar(total > 0 ? float(done) / total : 0.0f, ImVec2(-FLT_MIN, 0), overlay);
            if (fpsRate > 0)
                ImGui::TextDisabled("%.1f fps  \xC2\xB7  %s  \xC2\xB7  %s %s", fpsRate, FormatDuration(elapsed).c_str(),
                                    FormatDuration((total - done) / fpsRate).c_str(), tr(S::Remaining));
            else
                ImGui::TextDisabled("%s", FormatDuration(elapsed).c_str());
            ImGui::Spacing();
            const float bw = 120 * s;
            if (m_queueRunning) {
                const float cw = 170 * s;
                ImGui::SetCursorPosX(ImGui::GetWindowWidth() - 2 * cw - ImGui::GetStyle().ItemSpacing.x - ImGui::GetStyle().WindowPadding.x);
                if (ImGui::Button(tr(S::DeliveryCancelJob), ImVec2(cw, 0))) cancelDeliveryJob(false);
                ImGui::SameLine();
                if (ImGui::Button(tr(S::DeliveryCancelQueue), ImVec2(cw, 0))) cancelDeliveryJob(true);
            } else {
            ImGui::SetCursorPosX(ImGui::GetWindowWidth() - bw - ImGui::GetStyle().WindowPadding.x);
            if (ImGui::Button(tr(S::Cancel), ImVec2(bw, 0))) {
                if (m_batchRunning) cancelBatch();
                m_exporter->cancel();
                m_exporter.reset();
                ImGui::CloseCurrentPopup();
            }
            }
        }
        ImGui::EndPopup();
    }
    ImGui::PopStyleVar(2);
}
