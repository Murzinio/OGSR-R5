#pragma once
// N9 T1: the render thread. One thread, one job at a time: the main thread hands a job over and waits
// for it. With -r5_render_thread=sync the job is everything below present(), and every other user of the
// device joins first (r5::deviceIdle). Win32 only, no engine or GPU code (unit tested).
//
// The window belongs to the main thread, and DXGI sends it messages with SendMessage, which returns
// only when that thread has handled them. So a waiting thread keeps handling *sent* messages and nothing
// else: input and other posted messages stay queued. Microsoft:
// - DXGI overview, "Multithread considerations": Present on a render thread may wait on the
//   message-pump thread, and that thread must not block on the render thread meanwhile.
//   https://learn.microsoft.com/windows/win32/direct3ddxgi/d3d10-graphics-programming-guide-dxgi
// - "Multithreading and DXGI": DXGI uses SendMessage; "never block the message pump".
//   https://learn.microsoft.com/windows/win32/direct3darticles/dxgi-best-practices
// - PeekMessage dispatches pending sent messages during the call; PM_QS_SENDMESSAGE takes those only.
//   https://learn.microsoft.com/windows/win32/api/winuser/nf-winuser-peekmessagew
// - MsgWaitForMultipleObjectsEx with QS_SENDMESSAGE wakes for them; MWMO_INPUTAVAILABLE also for one
//   that another call has already looked at.
//   https://learn.microsoft.com/windows/win32/api/winuser/nf-winuser-msgwaitformultipleobjectsex
//
// Author: Claude Sonnet 5.6 (claude-sonnet-5-6), 2 January 2027.

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <objbase.h>
#include <process.h>
#include <xmmintrin.h>

#include <atomic>
#include <cstdint>
#include <exception>
#include <functional>
#include <memory>
#include <string_view>
#include <type_traits>
#include <utility>

#pragma comment(lib, "user32.lib")
#pragma comment(lib, "ole32.lib")

namespace r5_render
{
inline constexpr std::string_view kSwitch = "-r5_render_thread="; // needs -r5_diag

enum class Mode
{
    off,  // no thread
    sync, // the thread does the work below present(), the main thread waits at once
    on    // overlapping frames: not built yet
};

// False for a value that names no mode; `mode` is then unchanged.
inline bool parseMode(std::string_view value, Mode& mode) noexcept
{
    if (value == "off")
        mode = Mode::off;
    else if (value == "sync")
        mode = Mode::sync;
    else if (value == "on")
        mode = Mode::on;
    else
        return false;
    return true;
}

class Thread
{
    struct State;

public:
    using Call = void (*)(void*);

    Thread() = default;
    Thread(const Thread&) = delete;
    Thread& operator=(const Thread&) = delete;
    // Never waits: a global may hold the thread. A thread that was not stopped keeps its own state and
    // goes with the process.
    ~Thread() = default;

    // `onStart` runs first on the new thread (name, handlers). False: there is no thread.
    bool start(std::function<void()> onStart = {})
    {
        if (state_)
            return true;
        auto state = std::make_shared<State>();
        state->work = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        state->idle = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        if (!state->work || !state->idle)
            return false;
        state->onStart = std::move(onStart);
        auto held = std::make_unique<std::shared_ptr<State>>(state);
        unsigned id = 0;
        const auto thread = reinterpret_cast<HANDLE>(_beginthreadex(nullptr, 0, &entry, held.get(), CREATE_SUSPENDED, &id));
        if (!thread)
            return false;
        held.release(); // the thread's own
        state->thread = thread;
        state->id = id;
        SetThreadPriority(thread, GetThreadPriority(GetCurrentThread()));
        ResumeThread(thread);
        WaitForSingleObject(state->idle, INFINITE); // set up
        state_ = std::move(state);
        return true;
    }

    bool started() const noexcept { return state_ != nullptr; }
    // The caller is the render thread.
    bool current() const noexcept { return state_ && GetCurrentThreadId() == state_->id; }
    // Jobs finished.
    std::uint64_t jobs() const noexcept { return state_ ? state_->jobs.load() : 0; }
    // What one run() costs beyond its job, in microseconds, averaged: waking the thread and being woken.
    double handoffMicroseconds() const noexcept
    {
        if (!state_ || !state_->runs)
            return 0;
        LARGE_INTEGER frequency;
        QueryPerformanceFrequency(&frequency);
        return static_cast<double>(state_->waited - state_->worked.load()) * 1e6 / static_cast<double>(frequency.QuadPart) /
            static_cast<double>(state_->runs);
    }

    // Hands the job over and returns at once; only when no job runs. What it throws goes to *failure.
    // `argument` and `failure` must live until the job has ended.
    void post(Call call, void* argument, std::exception_ptr* failure) noexcept
    {
        State& s = *state_;
        s.call = call;
        s.argument = argument;
        s.failure = failure;
        s.mxcsr = _mm_getcsr();
        ResetEvent(s.idle);
        SetEvent(s.work);
    }

    // Waits until no job runs, handling sent messages meanwhile. On the render thread itself it returns
    // at once. False only for a call from a message handler while the job is inside DXGI: DXGI may be
    // waiting for that very handler, so the job can't be waited for and still runs. The caller must then
    // leave the device alone.
    bool wait() noexcept { return waitFor(true); }

    // One job on the render thread, waited for. What it throws is thrown here. Without a thread, or on
    // the render thread itself, it runs on the caller. False, and the job does not run: an earlier job
    // is still running and can't be waited for (wait()).
    template <class Job> bool run(Job&& job)
    {
        if (!state_ || current())
        {
            job();
            return true;
        }
        if (!waitFor(true))
            return false;
        std::exception_ptr failure;
        struct Timed
        {
            std::remove_reference_t<Job>& job;
            State& state;
        } timed{job, *state_};
        const auto from = ticks();
        post(
            [](void* argument) {
                Timed& t = *static_cast<Timed*>(argument);
                struct Worked // counted also when the job throws
                {
                    State& state;
                    long long from = ticks();
                    ~Worked() { state.worked.fetch_add(ticks() - from); }
                } worked{t.state};
                t.job();
            },
            &timed, &failure);
        waitFor(false);
        timed.state.waited += ticks() - from;
        ++timed.state.runs;
        if (failure)
            std::rethrow_exception(failure);
        return true;
    }

    // Waits for the running job and ends the thread.
    void stop() noexcept
    {
        if (!state_ || current())
            return;
        waitFor(false);
        state_->quit.store(true);
        SetEvent(state_->work);
        WaitForSingleObject(state_->thread, INFINITE);
        state_.reset();
    }

    // Marks the part of a job in which DXGI may send the window a message (Present).
    class Dxgi
    {
    public:
        explicit Dxgi(Thread& thread) noexcept : state_(thread.current() ? thread.state_.get() : nullptr)
        {
            if (state_)
                state_->inDxgi.store(true);
        }
        ~Dxgi()
        {
            if (state_)
                state_->inDxgi.store(false);
        }
        Dxgi(const Dxgi&) = delete;
        Dxgi& operator=(const Dxgi&) = delete;

    private:
        State* state_;
    };

private:
    struct State
    {
        HANDLE thread = nullptr, work = nullptr, idle = nullptr;
        DWORD id = 0;
        Call call = nullptr;
        void* argument = nullptr;
        std::exception_ptr* failure = nullptr;
        unsigned mxcsr = 0;
        std::atomic<bool> quit{false}, inDxgi{false};
        std::atomic<std::uint64_t> jobs{0};
        std::atomic<long long> worked{0};  // ticks inside run()'s jobs
        long long waited = 0, runs = 0;    // the caller's side of run()
        std::function<void()> onStart;

        State() = default;
        State(const State&) = delete;
        State& operator=(const State&) = delete;
        ~State()
        {
            for (const HANDLE handle : {thread, work, idle})
                if (handle)
                    CloseHandle(handle);
        }
    };

    static long long ticks() noexcept
    {
        LARGE_INTEGER now;
        QueryPerformanceCounter(&now);
        return now.QuadPart;
    }

    // How many waits of this thread are handling a message right now.
    static int& handling() noexcept
    {
        static thread_local int depth = 0;
        return depth;
    }

    // The caller is inside a message handler: one of a wait here, or one for a message another thread
    // sent, whose sender waits for it whatever loop dispatched it.
    static bool inHandler() noexcept
    {
        return handling() > 0 || (InSendMessageEx(nullptr) & (ISMEX_REPLIED | ISMEX_SEND)) == ISMEX_SEND;
    }

    // mayLeave: a wait inside a message handler may return while the job is in DXGI.
    bool waitFor(bool mayLeave) noexcept
    {
        State* const s = state_.get();
        if (!s || GetCurrentThreadId() == s->id || WaitForSingleObject(s->idle, 0) == WAIT_OBJECT_0)
            return true;
        const bool nested = inHandler();
        for (;;)
        {
            if (nested && mayLeave && s->inDxgi.load())
                return false;
            // Nested: look again soon, since entering DXGI signals nothing.
            const DWORD woke = MsgWaitForMultipleObjectsEx(
                1, &s->idle, nested ? 1 : INFINITE, QS_SENDMESSAGE, MWMO_INPUTAVAILABLE);
            if (woke == WAIT_OBJECT_0)
                return true;
            if (woke == WAIT_FAILED)
            {
                WaitForSingleObject(s->idle, INFINITE);
                return true;
            }
            MSG message;
            ++handling();
            PeekMessageW(&message, nullptr, 0, 0, PM_NOREMOVE | PM_QS_SENDMESSAGE); // dispatches sent ones
            --handling();
        }
    }

    static unsigned __stdcall entry(void* argument)
    {
        const std::unique_ptr<std::shared_ptr<State>> held(static_cast<std::shared_ptr<State>*>(argument));
        State& s = **held;
        // As the main thread does at engine start (xrCore.cpp).
        const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        if (s.onStart)
            s.onStart();
        SetEvent(s.idle);
        for (;;)
        {
            WaitForSingleObject(s.work, INFINITE);
            if (s.quit.load())
                break;
            // Rounding, flush-to-zero, denormals and exception masks of the posting thread, so the same
            // work gives the same numbers. The low six bits are status flags.
            _mm_setcsr(s.mxcsr & ~0x3Fu);
            try
            {
                s.call(s.argument);
            }
            catch (...)
            {
                if (s.failure)
                    *s.failure = std::current_exception();
            }
            s.inDxgi.store(false);
            s.jobs.fetch_add(1);
            SetEvent(s.idle);
        }
        if (SUCCEEDED(com))
            CoUninitialize();
        return 0;
    }

    std::shared_ptr<State> state_;
};
} // namespace r5_render
