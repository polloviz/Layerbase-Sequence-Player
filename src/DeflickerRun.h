#pragma once
// Background measurement of a range of a sequence for the Deflicker filter. Nothing exists until start()
// is called by an explicit command; the workers run in background priority (CPU, I/O, memory) so the
// viewer and the playback keep priority. UI-thread API; the workers only touch the shared state below.
#include "Deflicker.h"
#include "ExrLayers.h"
#include "Sequence.h"

#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

namespace flicker {

class Analysis {
public:
    // The image of frame `index` when the frame cache already holds the plain source, else null (the file is read).
    using CachedFrame = std::function<ImagePtr(int index)>;

    // Frames first..last (indices) of *seq; `opts` selects the EXR layer that is measured (null = the default one).
    Analysis(std::shared_ptr<const Sequence> seq, int first, int last, LoadOptionsPtr opts, CachedFrame cached, std::function<void()> wake);
    ~Analysis();   // cancels and joins
    Analysis(const Analysis&) = delete;
    Analysis& operator=(const Analysis&) = delete;

    void start();
    void cancel();
    void setPaused(bool paused) { m_paused = paused; }   // exports and batches have priority

    int total() const { return m_last - m_first + 1; }
    int done() const { return m_done; }
    int decoded() const { return m_decoded; }            // read from disk
    int reused() const { return m_reused; }              // taken from the frame cache
    bool finished() const { return m_finished; }         // the result is ready
    bool cancelled() const { return m_cancel; }
    int firstNumber() const;
    int lastNumber() const;
    std::vector<Sample> result() const;                  // one per frame of the range, sorted by number

private:
    void work();
    void finish();

    std::shared_ptr<const Sequence> m_seq;
    int m_first, m_last;
    LoadOptionsPtr m_opts;
    CachedFrame m_cached;
    std::function<void()> m_wake;
    std::vector<std::thread> m_threads;
    std::vector<Sample> m_samples;   // slot i - m_first is written by exactly one worker
    std::atomic<int> m_next{ 0 }, m_done{ 0 }, m_running{ 0 }, m_decoded{ 0 }, m_reused{ 0 };
    std::atomic<bool> m_cancel{ false }, m_paused{ false }, m_finished{ false };
    mutable std::mutex m_mutex;
};

}  // namespace flicker
