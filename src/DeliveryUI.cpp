// Delivery queue: capture of jobs from the export windows, the Deliveries window, and the runner that applies the look of
// each job, runs the existing movie / image export and puts the user's own state back when the queue ends.
#include "App.h"
#include "DeliveryIO.h"
#include "I18n.h"
#include "Platform.h"
#include "ProjectIO.h"
#include "SceneCutsIO.h"

#include <windows.h>
#include <imgui.h>

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>

using deliveries::JobState;

namespace {
double Clock()
{
    static LARGE_INTEGER freq = [] { LARGE_INTEGER f; QueryPerformanceFrequency(&f); return f; }();
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return double(t.QuadPart) / double(freq.QuadPart);
}

const struct { const char* key; ExportCodec codec; } kCodecKeys[] = {
    { "h264", ExportCodec::H264 }, { "h265", ExportCodec::H265 }, { "prores-proxy", ExportCodec::ProRes422Proxy },
    { "prores-lt", ExportCodec::ProRes422LT }, { "prores", ExportCodec::ProRes422 }, { "prores-hq", ExportCodec::ProRes422HQ },
    { "prores-4444", ExportCodec::ProRes4444 }, { "gif", ExportCodec::Gif }, { "apng", ExportCodec::Apng }, { "webp", ExportCodec::WebP },
};
const char* CodecKey(ExportCodec c)
{
    for (const auto& k : kCodecKeys)
        if (k.codec == c) return k.key;
    return "movie";
}
const char* kImageKeys[] = { "png16", "tiff16", "exr-half", "exr-float" };
const char* kImageLabels[] = { "PNG 16-bit", "TIFF 16-bit", "EXR half", "EXR float" };

std::wstring Today()
{
    SYSTEMTIME st;
    GetLocalTime(&st);
    wchar_t buf[32];
    swprintf(buf, 32, L"%04d-%02d-%02d", st.wYear, st.wMonth, st.wDay);
    return buf;
}

std::wstring StripExtension(const std::wstring& p)
{
    const size_t dot = p.find_last_of(L'.'), slash = p.find_last_of(L"\\/");
    return dot != std::wstring::npos && (slash == std::wstring::npos || dot > slash) ? p.substr(0, dot) : p;
}

std::string Label(const DeliveryJob& j)
{
    char buf[160];
    if (j.kind == DeliveryKind::Movie) {
        int w = 0, h = 0;
        ExportOptions o = j.movie;
        o.width = j.frameWidth;
        o.height = j.frameHeight;
        ExportOutputSize(o, w, h);
        snprintf(buf, sizeof(buf), "%s  %dx%d  %.4g fps", ExportCodecName(j.movie.codec), w, h, j.movie.fps);
    } else {
        snprintf(buf, sizeof(buf), "%s%s  %dx%d", kImageLabels[std::clamp((int)j.images.format, 0, 3)], j.images.linear ? " linear" : "",
                 j.frameWidth, j.frameHeight);
    }
    return buf;
}

const char* StateLabel(JobState s)
{
    switch (s) {
    case JobState::Running: return tr(S::StateRunning);
    case JobState::Done: return tr(S::StateDone);
    case JobState::Cancelled: return tr(S::StateCancelled);
    case JobState::Failed: return tr(S::StateFailed);
    case JobState::Skipped: return tr(S::DeliveryStateSkipped);
    default: return tr(S::StatePending);
    }
}
ImVec4 StateColor(JobState s)
{
    switch (s) {
    case JobState::Done: return ImVec4(0.45f, 0.85f, 0.5f, 1);
    case JobState::Failed: return ImVec4(1, 0.45f, 0.4f, 1);
    case JobState::Running: return ImVec4(0.55f, 0.72f, 1.0f, 1);
    case JobState::Cancelled: return ImVec4(1, 0.7f, 0.4f, 1);
    default: return ImVec4(0.6f, 0.6f, 0.65f, 1);
    }
}
}  // namespace

std::string DeliverySequenceKey(const Sequence& seq) { return ToUtf8(ToLower(seq.directory + L"\\" + seq.displayName())); }

DeliveryJob* App::deliveryJob(int id)
{
    for (auto& j : m_deliveries.jobs)
        if (j.id == id) return &j;
    return nullptr;
}

// ---- the look ---------------------------------------------------------------------------------------------------

std::string App::lookText(const EditState& s) const
{
    YAML::Node n = editToYaml(s, [](const std::wstring& p) { return ProjectIO::NormalizeAbsolute(ToUtf8(p)); });
    if (!s.shots.empty()) {
        cuts::Set set;
        set.list = s.shots;
        n["shots"] = cuts::ToYaml(set);
    }
    return DeliveryIO::LookText(n);
}

std::string App::currentLookText()
{
    const EditState now = captureEditState();
    if (!m_deliveries.currentLookValid || !(now == m_deliveryLookState)) {
        m_deliveryLookState = now;
        m_deliveries.currentLook = lookText(now);
        m_deliveries.currentLookValid = true;
    }
    return m_deliveries.currentLook;
}

void App::updateDeliveryLook(DeliveryJob& j)
{
    j.look = deliveries::InternSnapshot(m_deliveries.pool, lookText(captureEditState()));
    if (m_shown && m_shown->valid()) {
        const auto size = m_settings.reframe.size(m_shown->fullWidth(), m_shown->fullHeight());
        j.frameWidth = size.first;
        j.frameHeight = size.second;
    }
    j.channel = (int)m_channel;
    j.state = JobState::Prepared;
    j.message.clear();
    m_deliveries.viewsDirty = true;
}

// ---- names and collisions ---------------------------------------------------------------------------------------

deliveries::NameContext App::deliveryNames(const DeliveryJob& j) const
{
    deliveries::NameContext c;
    if (m_seq) {
        c.shot = SequenceBaseName(*m_seq);
        c.version = VersionToken(*m_seq);
    }
    c.job = FromUtf8(j.name);
    c.date = Today();
    if (j.kind == DeliveryKind::Movie) {
        c.codec = FromUtf8(CodecKey(j.movie.codec));
        ExportOptions o = j.movie;
        o.width = j.frameWidth;
        o.height = j.frameHeight;
        ExportOutputSize(o, c.width, c.height);
    } else {
        c.codec = FromUtf8(std::string(kImageKeys[std::clamp((int)j.images.format, 0, 3)]) + (j.images.linear ? "-linear" : ""));
        c.width = j.frameWidth;
        c.height = j.frameHeight;
    }
    return c;
}

bool App::deliveryDestination(const DeliveryJob& j, std::wstring& path, std::wstring& prefix, std::string& error) const
{
    if (!m_seq) { error = tr(S::DeliveryNeedsSequence); return false; }
    const auto ctx = deliveryNames(j);
    std::wstring bad;
    auto expand = [&](const std::string& t, std::wstring& out) {
        if (!deliveries::ExpandTemplate(FromUtf8(t), ctx, out, bad)) {
            error = std::string(tr(S::DeliveryBadToken)) + " " + ToUtf8(bad);
            return false;
        }
        return true;
    };
    std::wstring p;
    if (!expand(j.destTemplate, p)) return false;
    if (p.empty() || p.back() == L'\\' || p.back() == L'/') { error = tr(S::DeliveryNoDestination); return false; }
    std::filesystem::path fp(p);
    if (!fp.is_absolute()) fp = std::filesystem::path(m_seq->directory) / fp;
    path = fp.lexically_normal().wstring();
    if (j.kind == DeliveryKind::Movie) {
        path += ExportCodecExtension(j.movie.codec);
        prefix.clear();
        return true;
    }
    if (!expand(j.prefixTemplate, prefix)) return false;
    if (prefix.empty() || prefix.find_first_of(L"\\/:*?\"<>|") != std::wstring::npos || prefix.back() == L'.' || prefix.back() == L' ') {
        error = tr(S::DeliveryBadPrefix);
        return false;
    }
    return true;
}

std::vector<std::wstring> App::deliveryFiles(const DeliveryJob& j, const std::wstring& path, const std::wstring& prefix) const
{
    std::vector<std::wstring> out;
    if (j.kind == DeliveryKind::Movie) {
        out.push_back(deliveries::NormalizePath(path));
        return out;
    }
    if (!m_seq) return out;
    ImageSequenceOptions o = j.images;
    o.directory = path;
    o.prefix = ToUtf8(prefix);
    const auto& frames = m_seq->frames;
    const auto first = std::lower_bound(frames.begin(), frames.end(), j.firstNumber, [](const auto& f, int n) { return f.number < n; });
    for (auto it = first; it != frames.end() && it->number <= j.lastNumber; ++it)
        out.push_back(deliveries::NormalizePath(ImageExportName(o, it->number, int(it - first))));
    return out;
}

std::vector<std::vector<deliveries::Collision>> App::deliveryCollisions(const std::vector<int>& ids) const
{
    std::vector<std::vector<deliveries::Collision>> result(ids.size());
    if (!m_seq) return result;
    const std::string key = DeliverySequenceKey(*m_seq);
    std::vector<deliveries::JobOutputs> outs;
    std::vector<size_t> where;   // position in `ids` of each entry of `outs`
    for (size_t i = 0; i < ids.size(); ++i) {
        const DeliveryJob* j = nullptr;
        for (const auto& c : m_deliveries.jobs)
            if (c.id == ids[i]) j = &c;
        if (!j || j->sourceKey != key) continue;
        std::wstring path, prefix;
        std::string error;
        if (!deliveryDestination(*j, path, prefix, error)) continue;
        deliveries::JobOutputs o;
        o.id = j->id;
        o.files = deliveryFiles(*j, path, prefix);
        o.allowExisting = j->kind == DeliveryKind::Movie ? j->replaceExisting : j->images.resume;
        outs.push_back(std::move(o));
        where.push_back(i);
    }
    std::unordered_set<std::wstring> sources;
    for (const auto& f : m_seq->frames) sources.insert(deliveries::NormalizePath(f.path));
    const auto found = deliveries::FindCollisions(outs, sources, [](const std::wstring& p) {
        std::error_code ec;
        return std::filesystem::exists(p, ec);
    });
    for (size_t k = 0; k < found.size(); ++k) result[where[k]] = found[k];
    return result;
}

std::string App::describeCollision(const deliveries::Collision& c) const
{
    char buf[1200];
    switch (c.kind) {
    case deliveries::CollisionKind::OtherJob: {
        const DeliveryJob* other = nullptr;
        for (const auto& j : m_deliveries.jobs)
            if (j.id == c.other) other = &j;
        snprintf(buf, sizeof(buf), tr(S::DeliveryCollisionJob), other ? other->name.c_str() : "?");
        break;
    }
    case deliveries::CollisionKind::ExistsOnDisk: snprintf(buf, sizeof(buf), tr(S::DeliveryCollisionExists), ToUtf8(c.path).c_str()); break;
    default: snprintf(buf, sizeof(buf), tr(S::DeliveryCollisionSource), ToUtf8(c.path).c_str()); break;
    }
    return buf;
}

// ---- adding and editing jobs ------------------------------------------------------------------------------------

bool App::addDelivery(DeliveryKind kind)
{
    if (!m_seq || !m_shown || !m_shown->valid()) return false;
    auto& q = m_deliveries;
    DeliveryJob j;
    j.id = q.nextId++;
    j.kind = kind;
    j.sourceKey = DeliverySequenceKey(*m_seq);
    j.sourceFps = m_fps;
    j.channel = (int)m_channel;
    j.look = deliveries::InternSnapshot(q.pool, lookText(captureEditState()));
    const auto size = m_settings.reframe.size(m_shown->fullWidth(), m_shown->fullHeight());
    j.frameWidth = size.first;
    j.frameHeight = size.second;
    const std::wstring base = SequenceBaseName(*m_seq);
    std::vector<std::wstring> used;
    for (const auto& o : q.jobs) used.push_back(FromUtf8(o.name));
    if (kind == DeliveryKind::Movie) {
        j.movie = m_exportOpt;
        j.movie.width = j.frameWidth;
        j.movie.height = j.frameHeight;
        j.movie.sourceFps = 0;
        j.movie.sourceAlpha = false;
        if (ExportCodecIsAnimated(j.movie.codec) && j.movie.anim.background == (int)AnimBackground::Viewer) {
            uint8_t rgb[3];   // the viewer background belongs to the session: the job keeps the color it has now
            if (AnimatedBackgroundRgb(j.movie.anim, m_settings.background, rgb)) {
                j.movie.anim.background = (int)AnimBackground::Custom;
                for (int i = 0; i < 3; ++i) j.movie.anim.bg[i] = rgb[i];
            }
        }
        const int first = m_exportInOut ? m_in : 0, last = m_exportInOut ? m_out : frameCount() - 1;
        j.firstNumber = m_seq->frames[first].number;
        j.lastNumber = m_seq->frames[last].number;
        const std::wstring chosen = StripExtension(j.movie.outputPath);
        j.destTemplate = chosen == StripExtension(defaultExportPath()) ? "{shot}_{codec}_{width}x{height}" : ToUtf8(chosen);
        j.movie.outputPath.clear();
        j.name = ToUtf8(deliveries::UniqueName(FromUtf8(ExportCodecName(j.movie.codec)), used));
    } else {
        j.images = m_imageExportOpt;
        j.images.directory.clear();
        j.firstNumber = m_imageFirstNumber;
        j.lastNumber = m_imageLastNumber;
        const std::wstring defaultDir = m_seq->directory + L"\\" + base + L"_frames";
        j.destTemplate = ToLower(m_imageExportOpt.directory) == ToLower(defaultDir) ? "{shot}_{job}" : ToUtf8(m_imageExportOpt.directory);
        j.prefixTemplate = m_imageExportOpt.prefix == ToUtf8(base) ? "{shot}" : m_imageExportOpt.prefix;
        j.name = ToUtf8(deliveries::UniqueName(FromUtf8(std::string(kImageLabels[std::clamp((int)j.images.format, 0, 3)]) + (j.images.linear ? " linear" : "")), used));
        j.images.directory.clear();
    }
    char buf[300];
    snprintf(buf, sizeof(buf), tr(S::DeliveryAdded), j.name.c_str());
    showToast(buf);
    q.selected = (int)q.jobs.size();
    q.jobs.push_back(std::move(j));
    q.viewsDirty = true;
    return true;
}

void App::editDelivery(int index)
{
    auto& q = m_deliveries;
    if (index < 0 || index >= (int)q.jobs.size() || !m_seq || !m_shown || !m_shown->valid() || exporting() || m_batchRunning) return;
    DeliveryJob j = q.jobs[index];
    if (j.sourceKey != DeliverySequenceKey(*m_seq)) { showToast(tr(S::DeliveryNeedsSequence), true); return; }
    if (j.kind == DeliveryKind::Movie) {
        openExportDialog();
        m_exportOpt = j.movie;
        m_exportOpt.width = j.frameWidth;
        m_exportOpt.height = j.frameHeight;
        m_exportOpt.outputPath.clear();
        m_openExport = true;
    } else {
        openImageExportDialog();
        m_imageExportOpt = j.images;
        m_imageFirstNumber = j.firstNumber;
        m_imageLastNumber = j.lastNumber;
        m_deliveryEditPrefix = j.prefixTemplate;
    }
    m_deliveryEditDest = j.destTemplate;
    m_deliveryEditFirst = j.firstNumber;
    m_deliveryEditLast = j.lastNumber;
    q.editing = j.id;
}

bool App::saveDeliveryEdit(DeliveryKind kind)
{
    auto& q = m_deliveries;
    DeliveryJob* j = deliveryJob(q.editing);
    q.editing = -1;
    q.openRequest = true;
    if (!j || j->kind != kind) return false;
    if (kind == DeliveryKind::Movie) {
        j->movie = m_exportOpt;
        j->movie.outputPath.clear();
        j->movie.width = j->frameWidth;
        j->movie.height = j->frameHeight;
        j->destTemplate = m_deliveryEditDest;
        j->firstNumber = m_deliveryEditFirst;
        j->lastNumber = std::max(m_deliveryEditFirst, m_deliveryEditLast);
    } else {
        j->images = m_imageExportOpt;
        j->images.directory.clear();
        j->destTemplate = m_deliveryEditDest;
        j->prefixTemplate = m_deliveryEditPrefix;
        j->firstNumber = m_imageFirstNumber;
        j->lastNumber = std::max(m_imageFirstNumber, m_imageLastNumber);
    }
    j->state = JobState::Prepared;
    j->message.clear();
    q.viewsDirty = true;
    return true;
}

void App::adoptDeliveries(DeliveryQueue&& loaded, const std::string& key)
{
    auto& q = m_deliveries;
    q.jobs.erase(std::remove_if(q.jobs.begin(), q.jobs.end(), [&](const DeliveryJob& j) { return j.sourceKey == key; }), q.jobs.end());
    for (auto& j : loaded.jobs) {
        j.id = q.nextId++;
        j.look = deliveries::InternSnapshot(q.pool, *j.look);
        q.jobs.push_back(std::move(j));
    }
    q.selected = -1;
    q.viewsDirty = true;
    q.currentLookValid = false;
}

// ---- running ----------------------------------------------------------------------------------------------------

void App::startDeliveries(const std::vector<int>& wanted)
{
    auto& q = m_deliveries;
    if (q.running || exporting() || m_batchRunning || m_opening || !m_seq) return;
    const std::string key = DeliverySequenceKey(*m_seq);
    std::vector<int> ids;
    for (int id : wanted) {
        DeliveryJob* j = deliveryJob(id);
        if (j && j->sourceKey == key) ids.push_back(id);
    }
    if (ids.empty()) return;
    if (const auto* before = _wgetenv(L"SP_TEST_QUEUE_SAVE_BEFORE")) saveProject(before);
    // Jobs that would write the same file as another, over a file that exists or over a source image are refused.
    const auto collisions = deliveryCollisions(ids);
    q.order.clear();
    q.report.clear();
    q.runDone = q.runFailed = q.runCancelled = q.runSkipped = 0;
    for (size_t i = 0; i < ids.size(); ++i) {
        DeliveryJob& j = *deliveryJob(ids[i]);
        if (collisions[i].empty()) {
            j.state = JobState::Prepared;
            j.message.clear();
            q.order.push_back(ids[i]);
            continue;
        }
        j.state = JobState::Failed;
        char buf[1400];
        snprintf(buf, sizeof(buf), tr(S::DeliveryRefused), describeCollision(collisions[i][0]).c_str());
        j.message = buf;
        ++q.runFailed;
        q.report.push_back(j.name + "\tfailed\t" + j.message + "\t\t");
        Log("delivery refused: %s: %s", j.name.c_str(), j.message.c_str());
    }
    q.viewsDirty = true;
    if (q.order.empty()) {
        endDeliveries();
        return;
    }
    // Everything the runner changes is put back at the end.
    m_deliveryUser = captureEditState();
    q.savedSettings = m_settings;
    q.savedIn = m_in;
    q.savedOut = m_out;
    q.savedIndex = m_index;
    q.savedFps = m_fps;
    q.savedChannel = (int)m_channel;
    q.savedExport = m_exportOpt;
    q.savedImages = m_imageExportOpt;
    q.savedImageFirst = m_imageFirstNumber;
    q.savedImageLast = m_imageLastNumber;
    q.savedInOut = m_exportInOut;
    m_ffmpeg = FindFFmpeg(FromUtf8(m_settings.ffmpegPath));
    q.running = m_queueRunning = m_batchRunning = true;
    q.pos = -1;
    q.phase = 0;
    q.cancelAll = q.cancelJob = false;
    q.started = Clock();
    m_playDir = 0;
    m_renderFrames = 3;
    Log("deliveries started: %d jobs", (int)q.order.size());
}

// Applies the look of the job and checks everything that would make the result different from what was prepared.
bool App::deliveryPrepare(DeliveryJob& j, std::string& why)
{
    if (!m_seq) { why = tr(S::DeliveryNeedsSequence); return false; }
    if (j.sourceKey != DeliverySequenceKey(*m_seq)) { why = tr(S::DeliveryNeedsSequence); return false; }
    if (!j.look) { why = "No look"; return false; }
    try {
        EditState es = editFromYaml(DeliveryIO::LookNode(*j.look), [](const std::string& p) {
            return p.empty() ? std::wstring() : std::filesystem::path(FromUtf8(p)).lexically_normal().wstring();
        }, m_seq, m_exrInfo);
        ColorManager other;
        const ColorManager* color = &m_color;
        if (es.config != m_color.source()) {
            if (!other.load(es.config)) { why = other.error(); return false; }
            color = &other;
        }
        if (es.managed) {
            if (!color->hasColorSpace(es.input)) { why = "Missing input color space: " + es.input; return false; }
            for (const auto& l : es.stack)
                if (!color->hasColorSpace(l.input)) { why = "Missing stack color space: " + l.input; return false; }
        }
        const bool denoise = es.denoise || std::any_of(es.stack.begin(), es.stack.end(), [](const auto& l) { return l.denoise; });
        if (denoise && !(es.filters.denoiseEngine == 0 ? OidnInstalled() : OptixBuiltIn() && NvidiaDriverPresent())) {
            why = "The denoiser of this delivery is not available";
            return false;
        }
        m_toast.clear();
        if (!restoreEditState(es)) { why = m_toast.empty() ? "The look of this delivery cannot be applied" : m_toast; return false; }
    } catch (const std::exception& e) {
        why = e.what();
        return false;
    }
    if (bloomBlocksExport()) { why = tr(S::LicExportBlocked); return false; }
    const auto& frames = m_seq->frames;
    const auto first = std::lower_bound(frames.begin(), frames.end(), j.firstNumber, [](const auto& f, int n) { return f.number < n; });
    const auto end = std::upper_bound(frames.begin(), frames.end(), j.lastNumber, [](int n, const auto& f) { return n < f.number; });
    if (!(first < end)) { why = tr(S::DeliveryRangeOutside); return false; }
    m_in = int(first - frames.begin());
    m_out = int(end - frames.begin()) - 1;
    m_index = m_in;
    m_fps = j.sourceFps > 0 ? j.sourceFps : m_fps;
    m_channel = (ChannelMode)j.channel;
    return true;
}

bool App::deliveryStart(DeliveryJob& j, std::string& why)
{
    std::wstring path, prefix;
    if (!deliveryDestination(j, path, prefix, why)) return false;
    j.output = path;
    std::error_code ec;
    if (j.kind == DeliveryKind::Movie) {
        if (!m_ffmpeg.found()) { why = tr(S::FFmpegMissing); return false; }
        if (!ExportCodecAvailable(m_ffmpeg, j.movie.codec)) {
            char buf[300];
            snprintf(buf, sizeof(buf), tr(S::DeliveryEncoderMissing), ExportCodecName(j.movie.codec));
            why = buf;
            return false;
        }
        if (FileExists(path) && !j.replaceExisting) { why = std::string(tr(S::DeliveryExistsShort)) + " " + ToUtf8(path); return false; }
        std::filesystem::create_directories(std::filesystem::path(path).parent_path(), ec);
        m_exportOpt = j.movie;
        m_exportOpt.outputPath = path;
        m_exportInOut = true;
        m_exportResultReady = false;
        m_toast.clear();
        startExport();
        if (!m_exporter) { why = m_toast.empty() ? "FFmpeg" : m_toast; return false; }
        m_exportResultReady = false;
    } else {
        std::filesystem::create_directories(path, ec);
        m_imageExportOpt = j.images;
        m_imageExportOpt.directory = path;
        m_imageExportOpt.prefix = ToUtf8(prefix);
        m_imageFirstNumber = j.firstNumber;
        m_imageLastNumber = j.lastNumber;
        m_exportResultReady = false;
        m_openImageExport = true;   // its window shows the progress
        if (!startImageExport()) { why = m_imageExportStatus.empty() ? "Image export" : m_imageExportStatus; return false; }
        m_exportResultReady = false;
    }
    return true;
}

void App::deliveryFinish(DeliveryJob& j, JobState state, const std::string& message)
{
    auto& q = m_deliveries;
    j.state = state;
    j.message = message;
    j.seconds = Clock() - q.jobStarted;
    j.progress = state == JobState::Done ? 1.0f : j.progress;
    if (state == JobState::Done) ++q.runDone;
    else if (state == JobState::Cancelled) ++q.runCancelled;
    else if (state == JobState::Failed) ++q.runFailed;
    else if (state == JobState::Skipped) ++q.runSkipped;
    // A movie that did not finish leaves nothing behind.
    if (j.kind == DeliveryKind::Movie && state != JobState::Done && !j.output.empty() && state != JobState::Skipped) {
        DeleteFileW(j.output.c_str());
        DeleteFileW((j.output + L".part").c_str());
        DeleteFileW((j.output + L".palette.png").c_str());
    }
    char line[2400];
    snprintf(line, sizeof(line), "%s\t%s\t%s\t%s\t%s", j.name.c_str(), deliveries::StateKey(state), message.c_str(), ToUtf8(j.output).c_str(), "");
    q.report.push_back(line);
    Log("delivery %s: %s: %s", deliveries::StateKey(state), j.name.c_str(), message.c_str());
    q.viewsDirty = true;
}

void App::cancelDeliveryJob(bool all)
{
    auto& q = m_deliveries;
    if (!q.running) return;
    q.cancelJob = true;
    q.cancelAll = all;
    if (m_exporter) {
        m_exporter->cancel();
        m_exporter.reset();
        m_exportResultReady = true;
        m_exportResultOk = false;
        m_exportResultMsg = tr(S::StateCancelled);
    } else if (m_imageExportRunning) {
        m_imageExportCancel = true;   // finishImageExport reports it
    }
}

void App::processDeliveries()
{
    auto& q = m_deliveries;
    if (q.hooksPending && m_seq && m_shown && m_shown->valid() && !m_opening) {   // SP_TEST_QUEUE_ADD / UPDATE / SAVE
        q.hooksPending = false;
        deliveryTestHooks();
        if (const auto* save = _wgetenv(L"SP_TEST_QUEUE_SAVE")) {
            if (!saveProject(save)) m_exitCode = 1;
            PostMessageW(m_hwnd, WM_CLOSE, 0, 0);
        }
    }
    if (!q.running) {
        // --run-deliveries: starts once the project is open and its first frame decoded
        if (q.cliRun && m_seq && m_shown && m_shown->valid() && !m_opening && !exporting() && !m_batchRunning) {
            q.cliRun = false;
            std::vector<int> ids;
            const std::string key = DeliverySequenceKey(*m_seq);
            for (const auto& j : q.jobs)
                if (j.enabled && j.state != JobState::Done && j.sourceKey == key) ids.push_back(j.id);
            if (ids.empty()) {
                Log("deliveries: nothing to run");
                if (q.quitWhenDone) PostMessageW(m_hwnd, WM_CLOSE, 0, 0);
                return;
            }
            startDeliveries(ids);
            if (!q.running && q.quitWhenDone) endDeliveries();
        }
        return;
    }
    if (m_opening) return;

    if (q.phase == 3) {   // a job is running
        DeliveryJob* j = deliveryJob(q.order[q.pos]);
        if (!j) { q.phase = 0; return; }
        if (j->kind == DeliveryKind::Movie && m_exporter) {
            const int total = std::max(1, m_exportCount * m_exportPasses);
            j->progress = float(m_exporter->framesWritten() + (m_exportPass == 2 ? m_exportCount : 0)) / total;
            if (const auto* c = _wgetenv(L"SP_TEST_QUEUE_CANCEL_JOB"))   // test: cancel the job at this position after some frames
                if (_wtoi(c) == q.pos && m_exportK >= 2) cancelDeliveryJob(false);
        } else if (j->kind == DeliveryKind::Images) {
            j->progress = float(m_imageWritten + m_imageSkipped) / std::max(1, m_exportLast - m_exportFirst + 1);
        }
        if (!m_exportResultReady) return;
        m_exportResultReady = false;
        const bool cancelled = q.cancelJob || (j->kind == DeliveryKind::Images && m_imageExportCancel);
        if (m_exportResultOk) {
            std::string msg = m_exportResultMsg;
            if (!m_flickQueueNote.empty()) msg += "; " + m_flickQueueNote;   // done with a warning, as the command line does
            deliveryFinish(*j, JobState::Done, msg);
        }
        else deliveryFinish(*j, cancelled ? JobState::Cancelled : JobState::Failed, m_exportResultMsg);
        const bool failed = j->state == JobState::Failed;
        q.cancelJob = false;
        q.phase = 0;
        if (q.cancelAll || (failed && q.stopOnError)) {
            skipDeliveries(q.pos + 1, tr(q.cancelAll ? S::DeliverySkippedCancel : S::DeliverySkippedError));
            endDeliveries();
        }
        return;
    }

    if (q.phase == 0) {   // the next job: apply its look
        ++q.pos;
        if (q.pos >= (int)q.order.size()) { endDeliveries(); return; }
        DeliveryJob* j = deliveryJob(q.order[q.pos]);
        if (!j) return;
        q.jobStarted = Clock();
        m_flickQueueNote.clear();
        j->state = JobState::Running;
        j->message.clear();
        j->progress = 0;
        j->output.clear();
        std::string why;
        if (!deliveryPrepare(*j, why)) {
            deliveryFinish(*j, JobState::Failed, why);
            if (q.stopOnError) {
                skipDeliveries(q.pos + 1, tr(S::DeliverySkippedError));
                endDeliveries();
            }
            return;
        }
        q.phase = 1;
        q.settle = 3;
        m_renderFrames = 3;
        return;
    }

    if (q.phase == 1) {   // let the plan of the new look reach the cache
        if (--q.settle > 0 || !m_shown || !m_shown->valid()) return;
        DeliveryJob* j = deliveryJob(q.order[q.pos]);
        std::string why;
        if (!deliveryStart(*j, why)) {
            deliveryFinish(*j, JobState::Failed, why);
            q.phase = 0;
            if (q.stopOnError) {
                skipDeliveries(q.pos + 1, tr(S::DeliverySkippedError));
                endDeliveries();
            }
            return;
        }
        q.phase = 3;
    }
}

void App::skipDeliveries(size_t from, const char* message)
{
    auto& q = m_deliveries;
    for (size_t k = from; k < q.order.size(); ++k)
        if (DeliveryJob* rest = deliveryJob(q.order[k])) {
            rest->state = JobState::Skipped;
            rest->message = message;
            ++q.runSkipped;
            q.report.push_back(rest->name + "\tskipped\t" + message + "\t\t");
        }
    q.viewsDirty = true;
}

void App::endDeliveries()
{
    auto& q = m_deliveries;
    const bool wasRunning = q.running;
    q.running = m_queueRunning = m_batchRunning = false;
    if (wasRunning) {
        // The user's own state, exactly as it was; no undo step (the history saw no change) and no saved preference touched.
        restoreEditState(m_deliveryUser);
        m_settings = q.savedSettings;
        m_in = q.savedIn;
        m_out = q.savedOut;
        m_fps = q.savedFps;
        m_channel = (ChannelMode)q.savedChannel;
        m_exportOpt = q.savedExport;
        m_imageExportOpt = q.savedImages;
        m_imageFirstNumber = q.savedImageFirst;
        m_imageLastNumber = q.savedImageLast;
        m_exportInOut = q.savedInOut;
        m_index = std::clamp(q.savedIndex, 0, std::max(0, frameCount() - 1));
        m_openImageExport = false;
        q.closeImageDialog = true;
        applyLoadPlan();
        m_colorDirty = true;
        m_renderFrames = 3;
    }
    m_exportResultReady = false;
    q.viewsDirty = true;
    q.currentLookValid = false;
    char buf[300];
    snprintf(buf, sizeof(buf), tr(S::DeliveryFinishedSummary), q.runDone, q.runFailed, q.runCancelled, q.runSkipped);
    showToast(buf, q.runFailed > 0);
    Log("deliveries finished in %.1f s: %s", Clock() - q.started, buf);
    if (!q.reportPath.empty()) {
        std::ofstream f(q.reportPath, std::ios::binary | std::ios::trunc);
        for (const auto& line : q.report) f << line << "\n";
        f << "summary\t" << q.runDone << " done\t" << q.runFailed << " failed\t" << q.runCancelled << " cancelled\t" << q.runSkipped << " skipped\n";
    }
    if (const auto* after = _wgetenv(L"SP_TEST_QUEUE_SAVE_AFTER")) saveProject(after);
    if (q.quitWhenDone) {
        m_exitCode = q.runFailed ? 1 : q.runCancelled ? 2 : 0;
        PostMessageW(m_hwnd, WM_CLOSE, 0, 0);
        return;
    }
    q.openRequest = true;
}

// ---- test hooks -------------------------------------------------------------------------------------------------

// SP_TEST_QUEUE_ADD="kind=movie;codec=h264;name=A;dest=...;first=1001;last=1004;scale=50;anim=...;replace=1 | kind=images;format=exr-float;linear=1;..."
// SP_TEST_QUEUE_UPDATE=all|<index>: refreshes the look of the jobs to the current one.
void App::deliveryTestHooks()
{
    auto split = [](const std::string& text, char sep) {
        std::vector<std::string> out;
        size_t pos = 0;
        while (pos <= text.size()) {
            size_t end = text.find(sep, pos);
            if (end == std::string::npos) end = text.size();
            out.push_back(text.substr(pos, end - pos));
            pos = end + 1;
        }
        return out;
    };
    if (const auto* update = _wgetenv(L"SP_TEST_QUEUE_UPDATE")) {
        const std::wstring w = update;
        for (int i = 0; i < (int)m_deliveries.jobs.size(); ++i)
            if (w == L"all" || _wtoi(update) == i) updateDeliveryLook(m_deliveries.jobs[i]);
    }
    const auto* add = _wgetenv(L"SP_TEST_QUEUE_ADD");
    if (!add) return;
    for (const auto& spec : split(ToUtf8(add), '|')) {
        std::string kind = "movie", name, dest, prefix, format = "png16", anim, codec = "h264", aspect;
        int first = m_seq->frames.front().number, last = m_seq->frames.back().number, scale = 100;
        bool linear = false, replace = false, resume = false;
        for (const auto& kv : split(spec, ';')) {
            const size_t eq = kv.find('=');
            if (eq == std::string::npos) continue;
            const std::string k = kv.substr(0, eq), v = kv.substr(eq + 1);
            if (k == "kind") kind = v;
            else if (k == "name") name = v;
            else if (k == "dest") dest = v;
            else if (k == "prefix") prefix = v;
            else if (k == "codec") codec = v;
            else if (k == "format") format = v;
            else if (k == "anim") anim = v;
            else if (k == "aspect") aspect = v;
            else if (k == "first") first = atoi(v.c_str());
            else if (k == "last") last = atoi(v.c_str());
            else if (k == "scale") scale = atoi(v.c_str());
            else if (k == "linear") linear = v == "1";
            else if (k == "replace") replace = v == "1";
            else if (k == "resume") resume = v == "1";
        }
        if (kind == "movie") {
            m_exportOpt = ExportOptions();
            m_exportOpt.fps = m_fps;
            for (const auto& c : kCodecKeys)
                if (codec == c.key) m_exportOpt.codec = c.codec;
            m_exportOpt.scalePercent = scale;
            m_exportOpt.aspect = ParseAspect(aspect);
            if (ExportCodecIsAnimated(m_exportOpt.codec)) {
                double fps = 0;
                int sc = 0;
                std::string error;
                ParseAnimated(anim, m_exportOpt.anim, fps, sc, error);
                if (fps > 0) m_exportOpt.fps = fps;
            }
            m_exportOpt.outputPath = FromUtf8(dest);
            m_exportInOut = false;
            if (!addDelivery(DeliveryKind::Movie)) continue;
            DeliveryJob& j = m_deliveries.jobs.back();
            if (!dest.empty()) j.destTemplate = dest;
            j.firstNumber = first;
            j.lastNumber = last;
            j.replaceExisting = replace;
        } else {
            m_imageExportOpt = ImageSequenceOptions();
            for (int i = 0; i < 4; ++i)
                if (format == kImageKeys[i]) m_imageExportOpt.format = (ImageExportFormat)i;
            m_imageExportOpt.linear = linear;
            m_imageExportOpt.resume = resume;
            m_imageFirstNumber = first;
            m_imageLastNumber = last;
            if (!addDelivery(DeliveryKind::Images)) continue;
            DeliveryJob& j = m_deliveries.jobs.back();
            if (!dest.empty()) j.destTemplate = dest;
            if (!prefix.empty()) j.prefixTemplate = prefix;
        }
        if (!name.empty()) m_deliveries.jobs.back().name = name;
    }
    m_exportOpt = ExportOptions();
    m_imageExportOpt = ImageSequenceOptions();
}

// ---- the window -------------------------------------------------------------------------------------------------

void App::openDeliveries()
{
    if (m_queueRunning) return;
    m_deliveries.openRequest = true;
    m_deliveries.viewsDirty = true;
    m_deliveries.currentLookValid = false;
}

void App::drawDeliveryRunStatus()
{
    auto& q = m_deliveries;
    char head[96];
    snprintf(head, sizeof(head), "%s  %d / %d", tr(S::DeliveriesTitle), std::min(q.pos + 1, (int)q.order.size()), (int)q.order.size());
    ImGui::TextColored(ImVec4(0.55f, 0.72f, 1.0f, 1), "%s", head);
    for (int k = 0; k < (int)q.order.size(); ++k) {
        const DeliveryJob* j = deliveryJob(q.order[k]);
        if (!j) continue;
        ImGui::TextColored(StateColor(j->state), "%s", StateLabel(j->state));
        ImGui::SameLine(110 * m_dpiScale);
        ImGui::TextUnformatted(j->name.c_str());
    }
    ImGui::Spacing();
}

void App::drawDeliveryDetail(DeliveryJob& j)
{
    auto& q = m_deliveries;
    const DeliveryView* view = nullptr;
    for (const auto& v : q.views)
        if (v.id == j.id) view = &v;
    const float labelW = 150 * m_dpiScale;
    auto row = [&](const char* label) {
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(label);
        ImGui::SameLine(labelW);
        ImGui::SetNextItemWidth(-FLT_MIN);
    };
    char buf[2048];
    row(tr(S::DeliveryColName));
    snprintf(buf, sizeof(buf), "%s", j.name.c_str());
    if (ImGui::InputText("##jobname", buf, sizeof(buf)) && buf[0]) { j.name = buf; q.viewsDirty = true; }
    row(tr(S::Destination));
    snprintf(buf, sizeof(buf), "%s", j.destTemplate.c_str());
    if (ImGui::InputText("##jobdest", buf, sizeof(buf))) { j.destTemplate = buf; q.viewsDirty = true; }
    ImGui::SetItemTooltip("%s", tr(S::DeliveryTemplateHint));
    if (j.kind == DeliveryKind::Images) {
        row(tr(S::DeliveryPrefix));
        snprintf(buf, sizeof(buf), "%s", j.prefixTemplate.c_str());
        if (ImGui::InputText("##jobprefix", buf, sizeof(buf))) { j.prefixTemplate = buf; q.viewsDirty = true; }
        ImGui::SetItemTooltip("%s", tr(S::DeliveryTemplateHint));
    }
    if (view) {
        ImGui::SetCursorPosX(labelW);
        ImGui::PushTextWrapPos(0.0f);
        if (!view->error.empty()) {
            ImGui::TextColored(ImVec4(1, 0.45f, 0.4f, 1), "%s", view->error.c_str());
        } else if (view->otherSource) {
            ImGui::TextColored(ImVec4(1, 0.7f, 0.4f, 1), "%s", tr(S::DeliveryOtherSource));
        } else {
            const std::string path = ToUtf8(view->path) + (j.kind == DeliveryKind::Images ? "\\" + ToUtf8(view->prefix) + "*" : "");
            ImGui::TextDisabled("%s: %s", tr(S::DeliveryResolved), path.c_str());
            for (const auto& c : view->issues) ImGui::TextColored(ImVec4(1, 0.45f, 0.4f, 1), "%s", describeCollision(c).c_str());
        }
        ImGui::PopTextWrapPos();
    }
    row(tr(S::Range));
    ImGui::TextDisabled(tr(S::DeliveryRangeFormat), j.firstNumber, j.lastNumber);
    if (j.kind == DeliveryKind::Movie) {
        ImGui::SetCursorPosX(labelW);
        ImGui::Checkbox(tr(S::DeliveryReplace), &j.replaceExisting);
        q.viewsDirty = q.viewsDirty || ImGui::IsItemDeactivatedAfterEdit();
    } else {
        ImGui::SetCursorPosX(labelW);
        ImGui::Checkbox(tr(S::DeliveryResume), &j.images.resume);
        q.viewsDirty = q.viewsDirty || ImGui::IsItemDeactivatedAfterEdit();
    }
    ImGui::SetCursorPosX(labelW);
    ImGui::TextDisabled("%s", tr(S::DeliveryLookHint));
    if (!j.message.empty()) {
        ImGui::SetCursorPosX(labelW);
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextColored(StateColor(j.state), "%s", j.message.c_str());
        ImGui::PopTextWrapPos();
    }
}

void App::drawDeliveries()
{
    const float s = m_dpiScale;
    auto& q = m_deliveries;
    if (q.openRequest) {
        ImGui::OpenPopup("###deliveries");
        q.openRequest = false;
    }
    q.dialogOpen = false;
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(ImVec2(vp->Pos.x + vp->Size.x * 0.5f, vp->Pos.y + vp->Size.y * 0.5f), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(std::min(980 * s, vp->Size.x - 40 * s), 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18 * s, 14 * s));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 10 * s);
    const std::string title = std::string(tr(S::DeliveriesTitle)) + "###deliveries";
    if (ImGui::BeginPopupModal(title.c_str(), nullptr, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings)) {
        q.dialogOpen = true;
        const ImGuiStyle& st = ImGui::GetStyle();
        const std::string key = m_seq ? DeliverySequenceKey(*m_seq) : std::string();
        const std::string now = m_seq ? currentLookText() : std::string();
        // Resolved destinations and collisions: when something changed and now and then (files appear on disk).
        if (q.viewsDirty || Clock() - q.viewsAt > 2.0) {
            q.viewsDirty = false;
            q.viewsAt = Clock();
            q.views.clear();
            std::vector<int> ids;
            for (const auto& j : q.jobs)
                if (j.enabled && j.sourceKey == key && j.state != JobState::Done) ids.push_back(j.id);
            const auto issues = deliveryCollisions(ids);
            for (const auto& j : q.jobs) {
                DeliveryView v;
                v.id = j.id;
                v.otherSource = j.sourceKey != key;
                if (!v.otherSource) deliveryDestination(j, v.path, v.prefix, v.error);
                for (size_t i = 0; i < ids.size(); ++i)
                    if (ids[i] == j.id) v.issues = issues[i];
                q.views.push_back(std::move(v));
            }
        }
        auto viewOf = [&](int id) -> const DeliveryView* {
            for (const auto& v : q.views)
                if (v.id == id) return &v;
            return nullptr;
        };
        q.selected = std::clamp(q.selected, -1, (int)q.jobs.size() - 1);
        if (q.selected < 0 && !q.jobs.empty()) q.selected = 0;

        // Toolbar
        int runnable = 0;
        std::vector<int> toRun;
        for (const auto& j : q.jobs)
            if (j.enabled && j.state != JobState::Done && j.sourceKey == key) { ++runnable; toRun.push_back(j.id); }
        const bool canStart = m_seq && m_shown && m_shown->valid() && !exporting() && !m_opening;
        ImGui::BeginDisabled(runnable == 0 || !canStart);
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.29f, 0.56f, 1.0f, 0.75f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.29f, 0.56f, 1.0f, 0.9f));
        char runLabel[96];
        snprintf(runLabel, sizeof(runLabel), "%s (%d)", tr(S::DeliveryRunAll), runnable);
        if (ImGui::Button(runLabel)) {
            ImGui::CloseCurrentPopup();
            defer([this, toRun] { startDeliveries(toRun); });
        }
        ImGui::PopStyleColor(2);
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::BeginDisabled(!canStart || q.selected < 0 || q.jobs[q.selected].sourceKey != key);
        if (ImGui::Button(tr(S::DeliveryRunSelected))) {
            const int id = q.jobs[q.selected].id;
            ImGui::CloseCurrentPopup();
            defer([this, id] { startDeliveries({ id }); });
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::Checkbox(tr(S::DeliveryStopOnError), &q.stopOnError);
        ImGui::SameLine();
        if (ImGui::Button(tr(S::DeliveryUpdateAll)) && m_seq)
            for (auto& j : q.jobs)
                if (j.sourceKey == key && j.state != JobState::Running) updateDeliveryLook(j);
        ImGui::SetItemTooltip("%s", tr(S::DeliveryLookHint));
        ImGui::SameLine();
        if (ImGui::Button(tr(S::DeliveryRemoveDone))) {
            q.jobs.erase(std::remove_if(q.jobs.begin(), q.jobs.end(), [](const DeliveryJob& j) { return j.state == JobState::Done; }), q.jobs.end());
            q.viewsDirty = true;
        }

        // Jobs
        const ImGuiTableFlags tf = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_ScrollY |
                                   ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_Resizable;
        if (ImGui::BeginTable("##jobs", 6, tf, ImVec2(0, 190 * s))) {
            ImGui::TableSetupScrollFreeze(0, 1);
            ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFrameHeight());
            ImGui::TableSetupColumn(tr(S::DeliveryColName), ImGuiTableColumnFlags_WidthStretch, 2.0f);
            ImGui::TableSetupColumn(tr(S::DeliveryColDelivery), ImGuiTableColumnFlags_WidthStretch, 3.2f);
            ImGui::TableSetupColumn(tr(S::DeliveryColOutput), ImGuiTableColumnFlags_WidthStretch, 3.5f);
            ImGui::TableSetupColumn(tr(S::DeliveryColLook), ImGuiTableColumnFlags_WidthStretch, 1.4f);
            ImGui::TableSetupColumn(tr(S::Status), ImGuiTableColumnFlags_WidthStretch, 1.6f);
            ImGui::TableHeadersRow();
            for (int i = 0; i < (int)q.jobs.size(); ++i) {
                DeliveryJob& j = q.jobs[i];
                const DeliveryView* v = viewOf(j.id);
                ImGui::PushID(j.id);
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                if (ImGui::Checkbox("##on", &j.enabled)) q.viewsDirty = true;
                ImGui::TableNextColumn();
                ImGui::AlignTextToFramePadding();
                if (ImGui::Selectable(j.name.c_str(), q.selected == i, ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowOverlap)) q.selected = i;
                ImGui::TableNextColumn();
                ImGui::TextDisabled("%s  (%d\xE2\x80\x93%d)", Label(j).c_str(), j.firstNumber, j.lastNumber);
                ImGui::TableNextColumn();
                const bool problem = v && (!v->error.empty() || !v->issues.empty());
                const std::string out = v && v->error.empty() && !v->otherSource ? ToUtf8(j.kind == DeliveryKind::Movie ? GetFileName(v->path) : v->path) : std::string();
                if (problem) ImGui::TextColored(ImVec4(1, 0.45f, 0.4f, 1), "%s", out.empty() ? v->error.c_str() : out.c_str());
                else ImGui::TextDisabled("%s", out.empty() && v && v->otherSource ? tr(S::DeliveryOtherSource) : out.c_str());
                ImGui::TableNextColumn();
                const bool same = j.look && *j.look == now;
                ImGui::TextColored(same ? ImVec4(0.6f, 0.6f, 0.65f, 1) : ImVec4(1, 0.78f, 0.31f, 1), "%s", tr(same ? S::DeliveryLookSame : S::DeliveryLookDiffers));
                ImGui::TableNextColumn();
                ImGui::TextColored(StateColor(j.state), "%s", StateLabel(j.state));
                if (!j.message.empty() && ImGui::IsItemHovered()) ImGui::SetTooltip("%s", j.message.c_str());
                ImGui::PopID();
            }
            ImGui::EndTable();
        }
        if (q.jobs.empty()) {
            const ImVec2 ts = ImGui::CalcTextSize(tr(S::DeliveryEmpty));
            const ImVec2 min = ImGui::GetItemRectMin(), max = ImGui::GetItemRectMax();
            ImGui::GetWindowDrawList()->AddText(ImVec2((min.x + max.x - ts.x) * 0.5f, (min.y + max.y - ts.y) * 0.5f),
                                                ImGui::GetColorU32(ImGuiCol_TextDisabled), tr(S::DeliveryEmpty));
        }

        // The selected job
        if (q.selected >= 0 && q.selected < (int)q.jobs.size()) {
            enum Action { None, Edit, Update, Duplicate, Up, Down, Retry, Remove } action = None;
            const int index = q.selected;
            DeliveryJob& j = q.jobs[index];
            ImGui::Spacing();
            ImGui::Separator();
            ImGui::Spacing();
            ImGui::PushID(j.id);
            drawDeliveryDetail(j);
            ImGui::Spacing();
            const bool mine = j.sourceKey == key;
            ImGui::BeginDisabled(!mine || !m_shown || !m_shown->valid());
            if (ImGui::Button(tr(S::DeliveryEditOptions))) action = Edit;
            ImGui::SameLine();
            if (ImGui::Button(tr(S::DeliveryUpdateLook))) action = Update;
            ImGui::SetItemTooltip("%s", tr(S::DeliveryLookHint));
            ImGui::EndDisabled();
            ImGui::SameLine();
            if (ImGui::Button(tr(S::DeliveryDuplicate))) action = Duplicate;
            ImGui::SameLine();
            ImGui::BeginDisabled(index == 0);
            if (ImGui::Button(tr(S::DeliveryMoveUp))) action = Up;
            ImGui::EndDisabled();
            ImGui::SameLine();
            ImGui::BeginDisabled(index + 1 >= (int)q.jobs.size());
            if (ImGui::Button(tr(S::DeliveryMoveDown))) action = Down;
            ImGui::EndDisabled();
            ImGui::SameLine();
            if (j.state == JobState::Failed || j.state == JobState::Cancelled || j.state == JobState::Skipped) {
                ImGui::BeginDisabled(!mine || !canStart);
                if (ImGui::Button(tr(S::Retry))) action = Retry;
                ImGui::EndDisabled();
                ImGui::SameLine();
            }
            if (ImGui::Button(tr(S::DeliveryRemove))) action = Remove;
            ImGui::PopID();
            switch (action) {
            case Edit:
                ImGui::CloseCurrentPopup();
                defer([this, index] { editDelivery(index); });
                break;
            case Update: {
                updateDeliveryLook(j);
                char note[300];
                snprintf(note, sizeof(note), tr(S::DeliveryUpdated), j.name.c_str());
                showToast(note);
                break;
            }
            case Duplicate: {
                DeliveryJob copy = q.jobs[index];
                copy.id = q.nextId++;
                std::vector<std::wstring> used;
                for (const auto& o : q.jobs) used.push_back(FromUtf8(o.name));
                copy.name = ToUtf8(deliveries::UniqueName(FromUtf8(copy.name), used));
                copy.state = JobState::Prepared;
                copy.message.clear();
                copy.output.clear();
                copy.replaceExisting = false;
                q.jobs.insert(q.jobs.begin() + index + 1, std::move(copy));
                q.selected = index + 1;
                q.viewsDirty = true;
                break;
            }
            case Up: std::swap(q.jobs[index], q.jobs[index - 1]); q.selected = index - 1; q.viewsDirty = true; break;
            case Down: std::swap(q.jobs[index], q.jobs[index + 1]); q.selected = index + 1; q.viewsDirty = true; break;
            case Retry: {
                j.enabled = true;
                j.state = JobState::Prepared;
                const int id = j.id;
                ImGui::CloseCurrentPopup();
                defer([this, id] { startDeliveries({ id }); });
                break;
            }
            case Remove: q.jobs.erase(q.jobs.begin() + index); q.viewsDirty = true; break;
            default: break;
            }
        }

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();
        const float bw = 150 * s;
        ImGui::SetCursorPosX(ImGui::GetWindowWidth() - bw - st.WindowPadding.x);
        if (ImGui::Button(tr(S::Close), ImVec2(bw, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape)) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    ImGui::PopStyleVar(2);
}
