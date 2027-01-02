#pragma once
// N9 T2: the one frame handed to the render thread without waiting (`on`), from the hand-over to its
// completion. Joining and completing are separate steps. join() only waits and takes what the next
// queuing needs. complete() is the window thread's: every path that must not go on while the frame's
// outcome is unknown calls it (the device's entry points, the window message gate, level load and unload,
// quickload, capture, shutdown). Its consumer takes the result once: what the job threw, the HRESULT,
// the fault exit, the CSV row and the UI check. The join never calls the consumer, so a completion can't
// run inside itself. Std and Win32 only (unit tested).
// Author: Claude Sonnet 5.6 (claude-sonnet-5-6), 2 January 2027.

#include "r5_render_thread.h"

#include <exception>
#include <utility>

namespace r5_render
{
template <class Packet, class Result> class PostedFrame
{
public:
    // The job's input and output. The packet is released as soon as the job has ended; the result when
    // its consumer has taken it.
    Packet packet{};
    Result result{};

    // Nothing is out: the next frame may be posted.
    bool empty() const noexcept { return state_ == State::empty; }
    // The caller is the thread that posted the frame.
    bool onPostingThread() const noexcept { return GetCurrentThreadId() == poster_; }

    // `call` fills result from packet. Only when empty. False: nothing was posted.
    bool post(Thread& thread, Thread::Call call, void* argument) noexcept
    {
        result = Result{};
        failure_ = nullptr;
        poster_ = GetCurrentThreadId();
        if (!thread.post(call, argument, &failure_))
            return false;
        state_ = State::running;
        return true;
    }

    // Waits for the job. Then `adopt(packet, result)` takes what queuing needs, once, and the packet is
    // released. False: the job can't be waited for (Thread::wait) and the caller leaves the device alone.
    template <class Adopt> bool join(Thread& thread, Adopt&& adopt) noexcept
    {
        if (!thread.wait())
            return false;
        // From the job itself the wait returns at once: the frame is still its own. The thread is asked
        // first: the job must not read state_, which the poster may be writing.
        if (!thread.current() && state_ == State::running)
        {
            adopt(packet, result);
            packet = Packet{};
            state_ = State::ready;
        }
        return true;
    }

    // True when a finished frame was given to `out`. What the job threw is thrown here. Either way the
    // frame is taken: a second call gets nothing.
    bool take(Result& out)
    {
        if (state_ != State::ready)
            return false;
        state_ = State::empty;
        out = std::move(result);
        result = Result{};
        if (failure_)
            std::rethrow_exception(std::exchange(failure_, nullptr));
        return true;
    }

    // Joins, and on the posting thread hands a finished frame to `consume`, which must take() it. False:
    // the join was not possible.
    template <class Adopt, class Consume> bool complete(Thread& thread, Adopt&& adopt, Consume&& consume)
    {
        if (!join(thread, adopt))
            return false;
        if (onPostingThread() && state_ == State::ready)
            consume();
        return true;
    }

private:
    enum class State { empty, running, ready };
    State state_ = State::empty;
    std::exception_ptr failure_;
    DWORD poster_ = 0;
};
} // namespace r5_render
