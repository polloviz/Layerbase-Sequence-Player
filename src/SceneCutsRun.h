#pragma once
// Background analysis of a range of a sequence for scene cuts. Nothing exists until start() is
// called by an explicit command; the workers run in background priority (CPU, I/O, memory) so the
// viewer and the playback keep priority. UI-thread API; the workers only touch the shared state
// below.
#include "SceneCuts.h"
#include "Sequence.h"

#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

namespace cuts {

// The signatures of the frames of one sequence, kept after an analysis so another sensitivity
// only repeats the (cheap) decision and decodes nothing.
struct SignatureStore {
    std::shared_ptr<const Sequence> seq;
    std::vector<Signature> sigs;
    std::vector<uint8_t> have;
    explicit SignatureStore(std::shared_ptr<const Sequence> s) : seq(std::move(s)), sigs(seq ? seq->frames.size() : 0), have(sigs.size(), 0) {}
};

class Analysis {
public:
    // The image of frame `index` when the frame cache already holds the plain source, else null (the file is read).
    using CachedFrame = std::function<ImagePtr(int index)>;

    // Frames first..last (indices) of store->seq.
    Analysis(std::shared_ptr<SignatureStore> store, int first, int last, float sensitivity, CachedFrame cached, std::function<void()> wake);
    ~Analysis();   // cancels and joins
    Analysis(const Analysis&) = delete;
    Analysis& operator=(const Analysis&) = delete;

    void start();
    void cancel();
    void setPaused(bool paused) { m_paused = paused; }   // exports and batches have priority

    int total() const { return m_last - m_first + 1; }
    int done() const { return m_done; }
    int decoded() const { return m_decoded; }            // read from disk
    int reused() const { return m_reused; }              // taken from the frame cache or from an earlier analysis
    bool finished() const { return m_finished; }         // the result is ready
    bool cancelled() const { return m_cancel; }
    int firstNumber() const;
    int lastNumber() const;
    float sensitivity() const { return m_sensitivity; }
    std::vector<Boundary> result() const;

private:
    void work();
    void finish();

    std::shared_ptr<SignatureStore> m_store;
    int m_first, m_last;
    float m_sensitivity;
    CachedFrame m_cached;
    std::function<void()> m_wake;
    std::vector<std::thread> m_threads;
    std::atomic<int> m_next{ 0 }, m_done{ 0 }, m_running{ 0 }, m_decoded{ 0 }, m_reused{ 0 };
    std::atomic<bool> m_cancel{ false }, m_paused{ false }, m_finished{ false };
    mutable std::mutex m_mutex;
    std::vector<Boundary> m_result;
};

}  // namespace cuts
