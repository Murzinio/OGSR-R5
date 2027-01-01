// Deterministic task execution helpers for immersion reference replay.
#pragma once

#include "ImmersionReplay.h"

// Gives a reference task its own sequence regardless of which thread runs it.
// The guard borrows the calling thread's RNG only for the lifetime of the task.
class CReferenceRng
{
public:
    // Saves the current thread's generator and installs the supplied seed during reference replay.
    explicit CReferenceRng(u32 seed) : m_active(ImmersionReplay::ReferenceActive())
    {
        if (m_active)
        {
            m_saved = xr_new<CRandom>(Random);
            Random.seed(seed);
        }
    }
    // Restores the saved generator on the same thread before the next task can draw from it.
    ~CReferenceRng()
    {
        if (m_active)
        {
            Random = *m_saved;
            xr_delete(m_saved);
        }
    }

private:
    CReferenceRng(const CReferenceRng&) = delete;
    CReferenceRng& operator=(const CReferenceRng&) = delete;

    const bool m_active;
    CRandom* m_saved = nullptr;
};

// Runs the reference task synchronously so it reads this tick's state before the caller continues.
// The next tick observed by this specialization logs the previous tick's call count and time in milliseconds.
template <class Task>
void RunReferenceInline(const Task& task)
{
    const auto start = std::chrono::steady_clock::now();
    task();
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();

    static std::mutex lock;
    static u32 tick = 0, calls = 0;
    static double total = 0.;
    std::scoped_lock guard(lock);
    const u32 now = ImmersionReplay::ReferenceTick();
    if (calls && now != tick)
    {
        Msg("N7INLINE tick=%u calls=%u ms=%.3f", tick, calls, total);
        calls = 0;
        total = 0.;
    }
    tick = now;
    ++calls;
    total += ms;
}
