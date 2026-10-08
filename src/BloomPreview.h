#pragma once
// Instant feedback while a Bloom&Glare slider moves. The current frame is decoded once without the
// bloom (and at most 2048 pixels wide, so every update is quick), then processed again on a worker
// thread for each change. Requests that pile up are skipped: only the latest counts. When the
// slider is released the regular decode takes over, for every frame and at full resolution.
#include "FrameCache.h"

#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

class BloomPreview {
public:
    explicit BloomPreview(std::function<void()> ready);   // called from the worker with a new image
    ~BloomPreview();

    // Frame `index` of `seq` decoded as `layer` (its own bloom ignored), with `spec`.
    void request(std::shared_ptr<const Sequence> seq, int index, const LayerLoad& layer, int proxy, BloomSpecPtr spec);

    struct Result {
        ImagePtr image;   // null = none
        int index = -1;
    };
    Result result() const;
    void clear();   // forgets the result; the decoded source stays for the next change

private:
    struct Request {
        std::shared_ptr<const Sequence> seq;
        int index = -1;
        LayerLoad layer;
        int proxy = 1;
        BloomSpecPtr spec;
    };
    void loop();

    std::function<void()> m_ready;
    mutable std::mutex m_mutex;
    std::condition_variable m_cv;
    bool m_quit = false;
    bool m_pending = false;
    Request m_request;
    Result m_result;
    std::thread m_thread;

    // Worker only: the frame without bloom and what it was decoded from.
    std::string m_sourceKey;
    ImagePtr m_source;
    std::string m_maskKey;   // and its bloom mask
    ImagePtr m_mask;
};
