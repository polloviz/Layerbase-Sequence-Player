#include "DeflickerRun.h"

#include "ImageIO.h"
#include "Platform.h"

#include <windows.h>

#include <algorithm>
#include <chrono>

namespace flicker {

Analysis::Analysis(std::shared_ptr<const Sequence> seq, int first, int last, LoadOptionsPtr opts, CachedFrame cached, std::function<void()> wake)
    : m_seq(std::move(seq)), m_first(first), m_last(last), m_opts(std::move(opts)), m_cached(std::move(cached)), m_wake(std::move(wake))
{
    m_next = m_first;
    m_samples.resize(size_t(total()));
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

int Analysis::firstNumber() const { return m_seq->frames[m_first].number; }
int Analysis::lastNumber() const { return m_seq->frames[m_last].number; }

std::vector<Sample> Analysis::result() const
{
    std::lock_guard lock(m_mutex);
    return m_samples;
}

void Analysis::work()
{
    // Background mode lowers the CPU, I/O and memory priority: the viewer and the playback win.
    if (!SetThreadPriority(GetCurrentThread(), THREAD_MODE_BACKGROUND_BEGIN)) SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    for (int i = m_next++; i <= m_last && !m_cancel; i = m_next++) {
        while (m_paused && !m_cancel) std::this_thread::sleep_for(std::chrono::milliseconds(40));
        if (m_cancel) break;
        const SequenceFrame& f = m_seq->frames[i];
        ImagePtr img = m_cached ? m_cached(i) : nullptr;
        if (img) {
            ++m_reused;
        } else {
            if (FileExists(f.path)) img = LoadImageFile(f.path, m_opts.get());
            ++m_decoded;
        }
        Sample s = img && img->valid() ? MeasureImage(*img) : Sample();   // unreadable: no coverage, no correction
        s.number = f.number;
        s.stamp = FrameStamp(f.size, f.stamp);
        m_samples[size_t(i - m_first)] = s;
        ++m_done;
        if (m_wake && (m_done % 4 == 0)) m_wake();
    }
    SetThreadPriority(GetCurrentThread(), THREAD_MODE_BACKGROUND_END);
    if (--m_running == 0) finish();
}

void Analysis::finish()
{
    if (!m_cancel) {
        const int unreadable = (int)std::count_if(m_samples.begin(), m_samples.end(), [](const Sample& s) { return !s.reliable(); });
        Log("deflicker: analysis done: %d frames (%d read, %d reused, %d not measurable)", total(), m_decoded.load(), m_reused.load(), unreadable);
        m_finished = true;
    }
    if (m_wake) m_wake();
}

}  // namespace flicker
