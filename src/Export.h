#pragma once
#include "AnimatedExport.h"

#include <atomic>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

enum class ExportCodec : int { H264 = 0, H265, ProRes422Proxy, ProRes422LT, ProRes422, ProRes422HQ, ProRes4444, Gif, Apng, WebP, Count };
enum class ExportQuality : int { High = 0, Medium, Low };

// Aspect ratios of the viewer guides and of the export framing; index 0 = full frame.
int AspectCount();
const char* AspectLabel(int index);   // "2.39:1"
double AspectRatio(int index);        // width / height, 0 = full frame
// The centered area of a width x height frame with that aspect ratio (even sizes).
void AspectRect(int width, int height, int index, int& x, int& y, int& w, int& h);

// Text burned into every exported frame.
struct BurnInOptions {
    bool enabled = false;
    bool name = true, frame = true, timecode = false, date = false;
    std::string text;             // free text (UTF-8), top right
};

// Command line: "2.39:1" / "2.39" / "16:9" -> aspect index (0 = full frame); "name,frame,timecode,date" -> burn-in.
int ParseAspect(const std::string& text);
BurnInOptions ParseBurnIn(const std::string& fields, const std::string& text);

struct ExportOptions {
    std::wstring outputPath;
    ExportCodec codec = ExportCodec::H264;
    ExportQuality quality = ExportQuality::High;
    bool hardware = false;        // NVENC for H.264 / H.265
    bool alpha = false;           // ProRes 4444 only: embed alpha (image alpha / Cryptomatte mask)
    bool premultiplied = false;   // with alpha: color premultiplied by it (default straight)
    int width = 0, height = 0;    // source frame size
    int scalePercent = 100;       // 100 / 50 / 25
    bool dither = false;          // the frames come dithered to the codec depth (outputBits()): no second dither in FFmpeg
    int aspect = 0;               // AspectRatio index; 0 = full frame
    bool aspectBars = false;      // keep the frame size and paint black bars instead of cropping
    BurnInOptions burnIn;
    double fps = 30.0;            // playback rate of the output
    double sourceFps = 0.0;       // animated outputs: rate of the shot; a lower fps skips frames (0 = same as fps)
    AnimatedOptions anim;         // GIF / APNG / WebP only
    bool sourceAlpha = false;     // set when the export starts: the frames come with an alpha channel
    // Color tagging of the display-referred output (derived from the OCIO display).
    std::string primaries = "bt709", transfer = "bt709", matrix = "bt709";
};

const char* ExportCodecName(ExportCodec c);
const wchar_t* ExportCodecExtension(ExportCodec c);   // L".mp4" / L".mov"
bool ExportCodecIsProRes(ExportCodec c);
bool ExportCodecWants16Bit(ExportCodec c);           // 10-bit targets get 16-bit input
bool ExportCodecIsAnimated(ExportCodec c);           // GIF / APNG / WebP
AnimFormat ExportCodecFormat(ExportCodec c);         // animated codecs only
struct FFmpegInfo;
bool ExportCodecAvailable(const FFmpegInfo& ff, ExportCodec c);   // this FFmpeg can write it
// Size of the picture FFmpeg writes (crop to the aspect, then scale); animated codecs also honor the max width.
void ExportOutputSize(const ExportOptions& o, int& w, int& h);

struct FFmpegInfo {
    std::wstring path;
    bool libx264 = false, libx265 = false, nvencH264 = false, nvencH265 = false, prores = false, mfH264 = false, mfH265 = false;
    bool gif = false, apng = false, webpAnim = false, palettes = false;   // animated outputs (palettes: palettegen + paletteuse)
    bool found() const { return !path.empty(); }
};

// Locates ffmpeg.exe (explicit path, next to the exe, PATH, common folders) and probes encoders.
FFmpegInfo FindFFmpeg(const std::wstring& preferred);

// Feeds raw RGB frames to an ffmpeg process through a pipe on a writer thread.
class MovieExporter {
public:
    ~MovieExporter();
    // pass: animated GIF with one palette for the whole clip is encoded in two runs over the same frames:
    // 1 = analyze (writes the palette next to the output), 2 = encode with it; 0 = a single run.
    bool start(const FFmpegInfo& ff, const ExportOptions& opt, std::string& err, int pass = 0);
    bool canPush() const;                          // false while the queue is full
    void push(std::vector<uint8_t>&& frame);
    void finish();                                 // no more frames: close pipe, wait in background
    void cancel();                                 // kill ffmpeg, delete partial file

    bool running() const { return m_running; }     // process alive (also while finishing)
    bool succeeded() const { return m_succeeded; }
    std::string error() const;
    int framesWritten() const { return m_written; }
    const std::wstring& logPath() const { return m_logPath; }
    bool is16Bit() const { return m_16bit; }
    int outputBits() const { return m_outBits; }   // depth of the encoded picture: 8 or 10
    bool hasAlpha() const { return m_alpha; }       // the pushed frames are RGBA
    bool animated() const { return m_animated; }

private:
    void writerLoop();
    std::string readLogTail() const;
    bool startAnimated(const FFmpegInfo& ff, const ExportOptions& opt, std::string& err, int pass);
    bool launch(const FFmpegInfo& ff, const std::wstring& args, std::string& err);

    void* m_process = nullptr;
    void* m_stdinWrite = nullptr;
    std::thread m_thread;
    mutable std::mutex m_mutex;
    std::condition_variable m_cv;
    std::deque<std::vector<uint8_t>> m_queue;
    bool m_finishing = false, m_cancelled = false, m_16bit = false, m_alpha = false, m_animated = false;
    int m_outBits = 8;
    std::atomic<bool> m_running{ false }, m_succeeded{ false };
    std::atomic<int> m_written{ 0 };
    std::string m_error;
    std::wstring m_logPath, m_outputPath;
    std::wstring m_partPath, m_palettePath;   // animated: written under .part then renamed; palette of the two-pass GIF
    bool m_keepPalette = false;               // pass 1: the palette is the result
};
