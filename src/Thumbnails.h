#pragma once
// Timeline thumbnails: small pictures of the frames on screen, made by one low-priority worker.
// Nothing exists (no thread, texture or decode) until the first want() with a non-empty list.
// UI-thread API unless noted; the worker only touches the shared state under m_mutex.
#include "ColorManager.h"
#include "FrameCache.h"
#include "Sequence.h"
#include "ThumbCore.h"

#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

class Thumbnails {
public:
    ~Thumbnails();

    // What a frame looks like right now.
    struct Item {
        unsigned tex = 0;   // GL texture of a ready picture, 0 = none yet
        int w = 0, h = 0;
        thumb::Thumb::State state = thumb::Thumb::State::Ready;
        bool pending = true;   // nothing known about the frame yet (neutral placeholder)
    };

    void setWake(std::function<void()> fn) { m_wake = std::move(fn); }   // called from the worker
    void setCache(FrameCache* cache) { m_cache = cache; }
    // The worker may start (the first frame of the sequence is on screen) and what it must yield to.
    void setState(bool allowed, bool exporting, bool playing);
    void setSequence(const std::shared_ptr<const Sequence>& seq);   // another sequence: everything is dropped
    // Live refresh: old frame i is frame from[i] of `seq` (-1 = gone or rewritten); ready pictures move along.
    void remap(const std::shared_ptr<const Sequence>& seq, const std::vector<int>& from);
    void setHeight(int px);   // picture height; a change drops everything
    // Source -> display transform: `key` identifies the setup; `snapshot` is only called when the key
    // changes and returns a private copy of the color setup (null = no color management).
    void setColor(const std::string& key, const std::function<std::shared_ptr<ColorManager>()>& snapshot);
    // Frames to make, most urgent first. Frames not listed are no longer wanted.
    void want(const std::vector<int>& frames);
    Item item(int frame);
    // Uploads at most `max` finished pictures as GL textures (current context) and frees old ones.
    void uploadPending(int max = 3);
    // Both views are off: drop the queue, the pictures and the textures (needs the GL context).
    void release();
    void shutdown();   // joins the worker, frees textures (needs the GL context)

    bool active() const { return m_started; }
    bool threadRunning() const { return m_thread.joinable(); }
    size_t textureCount() const { return m_tex.size(); }
    int produced() const { return m_produced; }
    const std::string& colorKey() const { return m_colorKey; }

private:
    struct Tex { unsigned id = 0; thumb::ThumbPtr thumb; uint64_t used = 0; };
    void ensureThread();
    void run();
    ImagePtr cachedSource(int idx);
    thumb::ThumbPtr make(int idx, const std::shared_ptr<const Sequence>& seq, ImagePtr cached, int height,
                         const std::shared_ptr<ColorManager>& color, uint64_t colorGen);
    void clearTextures();
    // worker-owned
    OCIO::ConstCPUProcessorRcPtr m_cpu;
    uint64_t m_cpuGen = 0;

    std::mutex m_mutex;
    std::condition_variable m_cv;
    std::thread m_thread;
    bool m_quit = false, m_allowed = false, m_exporting = false, m_playing = false;
    bool m_started = false;   // want() was called with something: UI thread only
    std::function<void()> m_wake;
    FrameCache* m_cache = nullptr;

    // guarded by m_mutex
    std::shared_ptr<const Sequence> m_seq;
    uint64_t m_gen = 1;
    int m_height = 72;
    thumb::Lru m_lru;
    thumb::Queue m_queue;
    std::vector<int> m_inflight;
    std::shared_ptr<ColorManager> m_color;
    std::string m_colorKey;
    uint64_t m_colorGen = 1;
    int m_produced = 0;

    std::unordered_map<const thumb::Thumb*, Tex> m_tex;   // UI thread
    std::vector<thumb::ThumbPtr> m_fresh;                 // UI thread: ready, not uploaded yet
    uint64_t m_tick = 0;
};
