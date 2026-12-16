#include "SceneCutsRun.h"

#include "ImageIO.h"
#include "Platform.h"

#include <windows.h>

#include <algorithm>
#include <chrono>

namespace cuts {

Analysis::Analysis(std::shared_ptr<SignatureStore> store, int first, int last, float sensitivity, CachedFrame cached, std::function<void()> wake)
    : m_store(std::move(store)), m_first(first), m_last(last), m_sensitivity(sensitivity), m_cached(std::move(cached)), m_wake(std::move(wake))
{
    m_next = m_first;
}

Analysis::~Analysis()
{
    m_cancel = true;
    for (auto& t : m_threads)
        if (t.joinable()) t.join();
}

void Analysis::start()
{
    const unsigned workers = std::clamp(std::thread::hardware_concurrency() / 4, 1u, 3u);
    m_running = (int)workers;
    for (unsigned t = 0; t < workers; ++t) m_threads.emplace_back([this] { work(); });
}

void Analysis::cancel() { m_cancel = true; }

int Analysis::firstNumber() const { return m_store->seq->frames[m_first].number; }
int Analysis::lastNumber() const { return m_store->seq->frames[m_last].number; }

std::vector<Boundary> Analysis::result() const
{
    std::lock_guard lock(m_mutex);
    return m_result;
}

void Analysis::work()
{
    // Background mode lowers the CPU, I/O and memory priority: the viewer and the playback win.
    if (!SetThreadPriority(GetCurrentThread(), THREAD_MODE_BACKGROUND_BEGIN)) SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    const Sequence& seq = *m_store->seq;
    for (int i = m_next++; i <= m_last && !m_cancel; i = m_next++) {
        while (m_paused && !m_cancel) std::this_thread::sleep_for(std::chrono::milliseconds(40));
        if (m_cancel) break;
        if (m_store->have[i]) {
            ++m_reused;
        } else {
            ImagePtr img = m_cached ? m_cached(i) : nullptr;
            if (img) {
                ++m_reused;
            } else {
                const std::wstring& path = seq.frames[i].path;
                if (FileExists(path)) img = LoadImageFile(path);
                ++m_decoded;
            }
            m_store->sigs[i] = img && img->valid() ? ComputeSignature(*img) : Signature();
            m_store->have[i] = 1;
        }
        ++m_done;
        if (m_wake && (m_done % 4 == 0)) m_wake();
    }
    SetThreadPriority(GetCurrentThread(), THREAD_MODE_BACKGROUND_END);
    if (--m_running == 0) finish();
}

void Analysis::finish()
{
    if (!m_cancel) {
        const Sequence& seq = *m_store->seq;
        std::vector<Signature> sigs(m_store->sigs.begin() + m_first, m_store->sigs.begin() + m_last + 1);
        std::vector<int> numbers;
        for (int i = m_first; i <= m_last; ++i) numbers.push_back(seq.frames[i].number);
        std::vector<Boundary> found = Detect(sigs, numbers, m_sensitivity);
        const int unreadable = (int)std::count_if(sigs.begin(), sigs.end(), [](const Signature& s) { return !s.valid; });
        Log("shots: analysis done: %d frames (%d read, %d reused, %d unreadable), %d boundaries", total(), m_decoded.load(), m_reused.load(), unreadable, (int)found.size());
        {
            std::lock_guard lock(m_mutex);
            m_result = std::move(found);
        }
        m_finished = true;
    }
    if (m_wake) m_wake();
}

}  // namespace cuts
