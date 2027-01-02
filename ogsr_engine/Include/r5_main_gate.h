#pragma once
// N9 T2: what the window thread's code needs to know about the render thread. The renderer sets
// mainJoin while such a thread exists; without one the engine does what it always did.
// Win32 and std only (unit tested).
//
// A window message can reach the window thread while the render thread is inside Present, which may
// wait for that very handler. WM_ACTIVATE runs game code: it releases held buttons, which can click a
// menu button and restart video. So with a render thread the handler only keeps the message, and the
// message loop runs it after the join, outside every handler and every frame.
// Author: Claude Sonnet 5.6 (claude-sonnet-5-6), 2 January 2027.

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include "r5_timing.h"

#include <deque>
#include <optional>

namespace r5_render
{
// Waits until the render thread has no job. Null without a render thread. Window thread only.
inline void (*mainJoin)() = nullptr;
inline bool threadExists() noexcept { return mainJoin != nullptr; }

// A loading drawing advances the device frame without telling the timers. With a render thread the whole
// drawing, its present and the waits after it included, belongs to the frame it presents. Without one
// the timers stay as they were.
class DrawingScope
{
public:
    explicit DrawingScope(unsigned deviceFrame) noexcept
    {
        if (threadExists())
            frame_.emplace(deviceFrame);
    }

private:
    std::optional<r5_timing::FrameScope> frame_;
};

// Window thread only.
class DeferredActivations
{
public:
    // True: the message is kept for replay() and its handler returns now. False without a render
    // thread and with nothing kept: the caller handles it at once.
    bool keep(WPARAM wParam, LPARAM lParam)
    {
        if (!mainJoin && kept_.empty())
            return false;
        kept_.push_back({wParam, lParam});
        return true;
    }
    // Runs the kept messages in the order they came, each after a join. One that arrives meanwhile
    // runs last. Not from a message handler.
    template <class Handle> void replay(Handle&& handle)
    {
        if (replaying_)
            return;
        replaying_ = true;
        while (!kept_.empty())
        {
            const Message message = kept_.front();
            if (mainJoin)
                mainJoin();
            handle(message.wParam, message.lParam);
            // Removed after its handler, so what arrives meanwhile is kept too and stays in order.
            kept_.pop_front();
        }
        replaying_ = false;
    }

private:
    struct Message
    {
        WPARAM wParam;
        LPARAM lParam;
    };
    std::deque<Message> kept_;
    bool replaying_ = false;
};
inline DeferredActivations activations;
} // namespace r5_render
