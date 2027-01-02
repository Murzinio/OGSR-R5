// N9 T1: the render thread (Include/r5_render_thread.h): one job at a time, the join, failures, sent
// window messages during the join, and the end of the thread.
// Author: claude-sonnet-5-6.
#include "mini_test.h"

#include "../ogsr_engine/Include/r5_built_pair.h"
#include "../ogsr_engine/Include/r5_main_gate.h"
#include "../ogsr_engine/Include/r5_render_thread.h"

#include <atomic>

#include <functional>
#include <memory>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

using r5_render::Mode;
using r5_render::Thread;

namespace
{
constexpr UINT kSent = WM_USER + 1, kPosted = WM_USER + 2;

std::function<void(UINT)> onMessage; // of the test window

LRESULT CALLBACK testWindow(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
{
    if ((message == kSent || message == kPosted) && onMessage)
    {
        onMessage(message);
        return 1;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

// A message-only window of the calling thread.
struct Window
{
    HWND handle = nullptr;
    Window()
    {
        WNDCLASSW type{};
        type.lpfnWndProc = testWindow;
        type.hInstance = GetModuleHandleW(nullptr);
        type.lpszClassName = L"r5_render_thread_test";
        RegisterClassW(&type); // fails the second time, which is fine
        handle = CreateWindowExW(
            0, type.lpszClassName, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, type.hInstance, nullptr);
    }
    ~Window()
    {
        onMessage = nullptr;
        if (handle)
            DestroyWindow(handle);
    }
    // False when the window's thread did not handle it in five seconds.
    bool send() const
    {
        DWORD_PTR result = 0;
        return SendMessageTimeoutW(handle, kSent, 0, 0, SMTO_NORMAL, 5000, &result) != 0 && result == 1;
    }
};

// What startRenderThread does: window messages that use the device wait for this thread.
struct Gate
{
    static inline Thread* joined = nullptr;
    static void join() { joined->wait(); }
    explicit Gate(Thread& thread)
    {
        joined = &thread;
        r5_render::mainJoin = &join;
    }
    ~Gate()
    {
        r5_render::mainJoin = nullptr;
        joined = nullptr;
    }
};

struct Event
{
    HANDLE handle = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    ~Event() { CloseHandle(handle); }
    void set() const { SetEvent(handle); }
    bool wait(DWORD ms = 5000) const { return WaitForSingleObject(handle, ms) == WAIT_OBJECT_0; }
};
} // namespace

TEST(R5RenderThread, TheSwitchHasThreeValues)
{
    Mode mode = Mode::off;
    CHECK(r5_render::parseMode("sync", mode));
    CHECK(mode == Mode::sync);
    CHECK(r5_render::parseMode("on", mode));
    CHECK(mode == Mode::on);
    CHECK(r5_render::parseMode("off", mode));
    CHECK(mode == Mode::off);
    CHECK(!r5_render::parseMode("yes", mode));
    CHECK(!r5_render::parseMode("", mode));
    CHECK(!r5_render::parseMode("SYNC", mode));
    CHECK(mode == Mode::off);
}

// The switch as the diagnostic gate shows it: absent is off, an empty or unknown value is an error.
TEST(R5RenderThread, TheSwitchIsReadFromTheGatedCommandLine)
{
    const auto from = [](const wchar_t* line, Mode& mode) {
        return r5_render::modeFrom(r5_diag_gate::parse(line), mode);
    };
    Mode mode = Mode::on;
    CHECK(from(L"x.exe -r5_diag", mode));
    CHECK(mode == Mode::off);
    CHECK(from(L"x.exe -r5_diag -r5_render_thread=sync", mode));
    CHECK(mode == Mode::sync);
    CHECK(!from(L"x.exe -r5_diag -r5_render_thread=", mode));
    CHECK(!from(L"x.exe -r5_diag -r5_render_thread=yes", mode));
    CHECK(from(L"x.exe -r5_render_thread=sync", mode)); // without -r5_diag the switch is not seen
    CHECK(mode == Mode::off);
}

TEST(R5RenderThread, AThreadThatCannotStartLeavesNone)
{
    Thread thread;
    CHECK(!thread.start([] { throw std::runtime_error("no name"); }));
    CHECK(!thread.started());
    bool ran = false;
    CHECK(thread.run([&] { ran = true; })); // on the caller
    CHECK(ran);
    CHECK(thread.start());
    thread.stop();
}

// stop() from a handler waits for nothing: the wait that runs the handler ends the thread after it.
TEST(R5RenderThread, AStopInsideAHandlerEndsTheThreadAfterTheJoin)
{
    const Window window;
    // The job's own message, with the job waiting for the handler.
    {
        Thread thread;
        CHECK(thread.start());
        bool stillThere = false, answered = false, done = false;
        onMessage = [&](UINT) {
            thread.stop();
            stillThere = thread.started();
        };
        CHECK(thread.run([&] {
            const Thread::Dxgi sending(thread);
            answered = window.send();
            done = true;
        }));
        CHECK(answered);
        CHECK(stillThere);
        CHECK(done);
        CHECK(!thread.started());
    }
    // Another thread's message while the job runs on its own.
    {
        Thread thread;
        CHECK(thread.start());
        Event running, handled;
        bool done = false;
        onMessage = [&](UINT) {
            thread.stop();
            handled.set();
        };
        bool answered = false;
        std::thread other([&] {
            running.wait();
            answered = window.send();
        });
        CHECK(thread.run([&] {
            running.set();
            handled.wait();
            done = true;
        }));
        other.join();
        CHECK(answered);
        CHECK(done);
        CHECK(!thread.started());
    }
}

TEST(R5RenderThread, WithoutAThreadAJobRunsOnTheCaller)
{
    Thread thread;
    std::thread::id ran;
    thread.run([&] { ran = std::this_thread::get_id(); });
    CHECK(ran == std::this_thread::get_id());
    CHECK(thread.wait());
    CHECK(!thread.started());
    CHECK(!thread.current());
    CHECK_EQ(thread.jobs(), 0u);
    thread.stop();
}

TEST(R5RenderThread, JobsRunInOrderOnOneOtherThread)
{
    Thread thread;
    int started = 0;
    CHECK(thread.start([&] { ++started; }));
    CHECK_EQ(started, 1); // onStart ran before start() returned
    std::vector<int> order;
    std::vector<std::thread::id> threads;
    bool current = false;
    for (int i = 0; i < 100; ++i)
    {
        thread.run([&] {
            order.push_back(i);
            threads.push_back(std::this_thread::get_id());
            current = thread.current() && thread.wait(); // a join from the job itself returns at once
        });
        order.push_back(1000 + i); // the caller goes on only after the job
    }
    CHECK_EQ(order.size(), 200u);
    for (int i = 0; i < 100; ++i)
    {
        CHECK_EQ(order[2 * i], i);
        CHECK_EQ(order[2 * i + 1], 1000 + i);
        CHECK(threads[i] == threads[0]);
    }
    CHECK(threads[0] != std::this_thread::get_id());
    CHECK(current);
    CHECK(!thread.current());
    CHECK_EQ(thread.jobs(), 100u);
    CHECK(thread.handoffMicroseconds() > 0.0); // waking a thread is not free
    thread.stop();
    CHECK(!thread.started());
}

TEST(R5RenderThread, WaitJoinsTheRunningJob)
{
    Thread thread;
    CHECK(thread.start());
    Event release, waiting;
    bool done = false, seen = false;
    auto job = [&] {
        release.wait();
        done = true;
    };
    thread.post([](void* argument) { (*static_cast<decltype(job)*>(argument))(); }, &job, nullptr);
    std::thread other([&] {
        waiting.set();
        CHECK(thread.wait()); // any thread may join
        seen = done;
    });
    CHECK(waiting.wait());
    CHECK(!done);
    release.set();
    CHECK(thread.wait());
    CHECK(done);
    other.join();
    CHECK(seen);
    thread.stop();
}

TEST(R5RenderThread, WhatAJobThrowsReachesTheCaller)
{
    Thread thread;
    CHECK(thread.start());
    std::string caught;
    try
    {
        thread.run([] { throw std::runtime_error("present step: swapchain->Present"); });
    }
    catch (const std::runtime_error& error)
    {
        caught = error.what();
    }
    CHECK_EQ(caught, std::string("present step: swapchain->Present"));
    bool ran = false;
    thread.run([&] { ran = true; }); // the thread goes on
    CHECK(ran);
    CHECK_EQ(thread.jobs(), 2u);
    thread.stop();
}

// The deadlock of Microsoft's DXGI notes: the job sends the window a message while its thread waits.
TEST(R5RenderThread, TheJoinHandlesSentMessagesAndNoPostedOnes)
{
    const Window window;
    CHECK(window.handle != nullptr);
    Thread thread;
    CHECK(thread.start());
    std::vector<UINT> handled;
    std::thread::id handledOn;
    onMessage = [&](UINT message) {
        handled.push_back(message);
        handledOn = std::this_thread::get_id();
    };
    CHECK(PostMessageW(window.handle, kPosted, 0, 0) != 0); // queued before the job, like input
    bool answered = false;
    thread.run([&] { answered = window.send(); });
    CHECK(answered);
    CHECK_EQ(handled.size(), 1u);
    CHECK_EQ(handled.empty() ? 0u : handled[0], kSent);
    CHECK(handledOn == std::this_thread::get_id());
    MSG message{};
    CHECK(PeekMessageW(&message, window.handle, kPosted, kPosted, PM_REMOVE) != 0); // still queued
    thread.stop();
}

// A handler of a message the job's Present sent must not wait for that job.
TEST(R5RenderThread, AJoinInsideAHandlerReturnsWhileTheJobIsInDxgi)
{
    const Window window;
    Thread thread;
    CHECK(thread.start());
    bool waited = true, answered = false, done = false;
    onMessage = [&](UINT) { waited = thread.wait(); };
    thread.run([&] {
        {
            const Thread::Dxgi sending(thread);
            answered = window.send();
        }
        done = true;
    });
    CHECK(answered);
    CHECK(!waited);
    CHECK(done);
    thread.stop();
}

// Any other handler waits for the job, which is not waiting for it.
TEST(R5RenderThread, AJoinInsideAHandlerWaitsOutsideDxgi)
{
    const Window window;
    Thread thread;
    CHECK(thread.start());
    Event running;
    bool done = false, waited = false, doneAfterWait = false, answered = false;
    onMessage = [&](UINT) {
        waited = thread.wait();
        doneAfterWait = done;
    };
    std::thread other([&] {
        running.wait();
        answered = window.send();
    });
    thread.run([&] {
        running.set();
        Sleep(200);
        done = true;
    });
    // The message may come after the job if the other thread was late; handle it then.
    MSG message;
    for (int i = 0; i < 500 && !waited; ++i)
    {
        PeekMessageW(&message, window.handle, 0, 0, PM_NOREMOVE | PM_QS_SENDMESSAGE);
        Sleep(1);
    }
    other.join();
    CHECK(answered);
    CHECK(waited);
    CHECK(doneAfterWait);
    thread.stop();
}

// The engine's case: an activation change is sent while the job holds the back buffer, and what it runs
// would restart video. The handler returns, the job ends, and the reset runs once, on the window thread,
// with the buffer released.
TEST(R5RenderThread, ASentActivationRunsAfterTheJoin)
{
    const Window window;
    Thread thread;
    CHECK(thread.start());
    const Gate gate(thread);
    r5_render::DeferredActivations kept;
    bool held = false, releasedAtReset = false, answered = false;
    int resets = 0;
    std::thread::id resetOn;
    const auto reset = [&] {
        ++resets;
        resetOn = std::this_thread::get_id();
        releasedAtReset = !held;
    };
    onMessage = [&](UINT) {
        if (!kept.keep(WA_INACTIVE, 0))
            reset(); // what the handler did before
    };
    CHECK(thread.run([&] {
        held = true;
        {
            const Thread::Dxgi sending(thread);
            answered = window.send();
        }
        held = false;
    }));
    CHECK(answered);
    CHECK_EQ(resets, 0);
    kept.replay([&](WPARAM, LPARAM) { reset(); });
    CHECK_EQ(resets, 1);
    CHECK(releasedAtReset);
    CHECK(resetOn == std::this_thread::get_id());
    kept.replay([&](WPARAM, LPARAM) { reset(); });
    CHECK_EQ(resets, 1);
    thread.stop();
}

// The same with an overlapping job: the ordinary message loop dispatches the message while the job
// runs, and the replay joins before the reset.
TEST(R5RenderThread, AnActivationFromTheOrdinaryLoopWaitsForTheJob)
{
    const Window window;
    Thread thread;
    CHECK(thread.start());
    const Gate gate(thread);
    r5_render::DeferredActivations kept;
    Event handled, loopLeft;
    std::atomic<bool> held{false};
    bool releasedAtReset = false, answered = false, answeredAgain = false;
    int resets = 0, messages = 0;
    onMessage = [&](UINT) {
        if (++messages == 1)
        {
            CHECK(kept.keep(WA_INACTIVE, 0));
            handled.set();
        }
    };
    // The job goes on after the ordinary loop: its second message is answered only by a wait that
    // handles sent messages, so a replay that does not join runs the reset with the buffer held.
    auto job = [&] {
        held = true;
        {
            const Thread::Dxgi sending(thread);
            answered = window.send();
        }
        loopLeft.wait();
        answeredAgain = window.send();
        held = false;
    };
    thread.post([](void* argument) { (*static_cast<decltype(job)*>(argument))(); }, &job, nullptr);
    MSG message;
    for (int i = 0; i < 5000 && !handled.wait(0); ++i)
    {
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE))
            DispatchMessageW(&message);
        Sleep(1);
    }
    loopLeft.set();
    kept.replay([&](WPARAM, LPARAM) {
        ++resets;
        releasedAtReset = !held.load();
    });
    CHECK_EQ(resets, 1);
    CHECK(releasedAtReset);
    CHECK(thread.wait());
    CHECK(answered);
    CHECK(answeredAgain);
    thread.stop();
}

// A handler the ordinary loop runs for the job's own message can't wait for the job either, and no
// second job is run in its place.
TEST(R5RenderThread, AHandlerOfTheOrdinaryLoopCannotJoinAJobInDxgi)
{
    const Window window;
    Thread thread;
    CHECK(thread.start());
    Event handled;
    bool waited = true, ran = true, second = false, answered = false;
    onMessage = [&](UINT) {
        waited = thread.wait();
        ran = thread.run([&] { second = true; });
        handled.set();
    };
    auto job = [&] {
        const Thread::Dxgi sending(thread);
        answered = window.send();
    };
    thread.post([](void* argument) { (*static_cast<decltype(job)*>(argument))(); }, &job, nullptr);
    MSG message;
    for (int i = 0; i < 5000 && !handled.wait(0); ++i)
    {
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE))
            DispatchMessageW(&message);
        Sleep(1);
    }
    CHECK(thread.wait());
    CHECK(answered);
    CHECK(!waited);
    CHECK(!ran);
    CHECK(!second);
    thread.stop();
}

TEST(R5RenderThread, ActivationsAreKeptOnlyWithAThreadAndRunInOrder)
{
    r5_render::DeferredActivations kept;
    CHECK(!kept.keep(1, 2)); // no render thread: the caller handles it
    Thread thread;
    CHECK(thread.start());
    std::vector<WPARAM> order;
    {
        const Gate gate(thread);
        CHECK(kept.keep(1, 0));
        CHECK(kept.keep(2, 0));
    }
    // Kept messages stay in front of later ones when the thread has gone meanwhile.
    CHECK(kept.keep(3, 0));
    kept.replay([&](WPARAM wParam, LPARAM) {
        order.push_back(wParam);
        if (wParam == 1)
            CHECK(kept.keep(4, 0)); // sent while its handler runs
    });
    CHECK_EQ(order.size(), 4u);
    for (std::size_t i = 0; i < order.size(); ++i)
        CHECK_EQ(order[i], static_cast<WPARAM>(i + 1));
    CHECK(!kept.keep(5, 0));
    thread.stop();
}

// The wait for a present-queue slot while the job's Present needs the window.
TEST(R5RenderThread, TheSlotWaitHandlesSentMessages)
{
    const Window window;
    Thread thread;
    CHECK(thread.start());
    const Event slot;
    bool handled = false, answered = false;
    onMessage = [&](UINT) { handled = true; };
    auto job = [&] {
        answered = window.send(); // Present
        slot.set();               // and only then is a slot free
    };
    thread.post([](void* argument) { (*static_cast<decltype(job)*>(argument))(); }, &job, nullptr);
    CHECK(r5_render::waitPumpingSends(slot.handle, 5000) == r5_wait::SlotWait::signalled);
    CHECK(handled);
    CHECK(answered);
    CHECK(thread.wait());
    const Event never;
    CHECK(r5_render::waitPumpingSends(never.handle, 20) == r5_wait::SlotWait::timeout);
    CHECK(r5_render::waitPumpingSends(nullptr, 20) == r5_wait::SlotWait::failed);
    thread.stop();
}

// ReShade's callback runs inside Present and writes globals the next frame renders through: while it is
// registered the hand-over returns only after it.
TEST(R5RenderThread, NoOverlapWhileTheReShadeAddonIsRegistered)
{
    CHECK(r5_render::overlapAllowed(true, true, false));
    CHECK(!r5_render::overlapAllowed(true, true, true));
    CHECK(!r5_render::overlapAllowed(true, false, false));
    CHECK(!r5_render::overlapAllowed(false, true, false));
    const Window window;
    Thread thread;
    CHECK(thread.start());
    const Gate gate(thread);
    onMessage = [](UINT) {};
    std::atomic<bool> callbackDone{false};
    // The mock callback stays inside Present until the window thread is in a wait that handles it.
    auto present = [&] {
        const Thread::Dxgi sending(thread);
        window.send();
        callbackDone = true;
    };
    if (r5_render::overlapAllowed(true, true, true))
        thread.post([](void* argument) { (*static_cast<decltype(present)*>(argument))(); }, &present, nullptr);
    else
        CHECK(thread.run(present));
    CHECK(callbackDone.load());
    CHECK(thread.wait());
    // A frame posted before the add-on was registered: unregistering joins before it clears the globals.
    callbackDone = false;
    CHECK(thread.post([](void* argument) { (*static_cast<decltype(present)*>(argument))(); }, &present, nullptr));
    r5_render::joinIfThreaded();
    CHECK(callbackDone.load());
    CHECK(thread.wait());
    thread.stop();
}

// A failed event or wait leaves nothing known about the job: the game ends (here a counted handler), and
// no caller sees an idle thread or runs its job.
TEST(R5RenderThread, AFailedEventOrWaitFailsClosed)
{
    static int failures;
    failures = 0;
    const r5_render::SyncCalls real = r5_render::syncCalls;
    Thread thread;
    CHECK(thread.start());
    CHECK(thread.run([] {}));
    r5_render::syncCalls.failed = [] { ++failures; };
    bool ran = false;
    r5_render::syncCalls.resetEvent = [](HANDLE) -> BOOL { return FALSE; };
    CHECK(!thread.run([&] { ran = true; }));
    CHECK_EQ(failures, 1);
    r5_render::syncCalls.resetEvent = real.resetEvent;
    r5_render::syncCalls.setEvent = [](HANDLE) -> BOOL { return FALSE; };
    CHECK(!thread.run([&] { ran = true; }));
    CHECK_EQ(failures, 2);
    r5_render::syncCalls.setEvent = real.setEvent;
    r5_render::syncCalls.wait = [](HANDLE, DWORD) -> DWORD { return WAIT_FAILED; };
    CHECK(!thread.wait());
    CHECK_EQ(failures, 3);
    r5_render::syncCalls.wait = real.wait;
    CHECK(!ran);
    r5_render::syncCalls = real;
    CHECK(thread.run([&] { ran = true; }));
    CHECK(ran);
    thread.stop();
}

TEST(R5RenderThread, APipelineCountAndBiasAreReadTogether)
{
    r5_sampler::Built built;
    CHECK_EQ(built.read().count, 0u);
    std::atomic<bool> stop{false};
    std::thread writer([&] {
        for (int i = 1; i <= 100000; ++i)
            built.note(static_cast<float>(i));
        stop = true;
    });
    bool together = true;
    while (!stop.load())
    {
        const r5_sampler::Build build = built.read();
        together = together && build.bias == static_cast<float>(build.count);
    }
    writer.join();
    CHECK(together);
    CHECK_EQ(built.read().count, 100000u);
}

TEST(R5RenderThread, FloatSettingsFollowTheCaller)
{
    Thread thread;
    CHECK(thread.start());
    const unsigned before = _mm_getcsr();
    // Rounding mode too, not only the two flush bits.
    _mm_setcsr((before & ~0x6000u) | 0x2000u);
    unsigned rounding = 0;
    thread.run([&] { rounding = _mm_getcsr(); });
    CHECK_EQ(rounding & 0x6000u, 0x2000u);
    _mm_setcsr(before);
    unsigned seen = 0;
    _mm_setcsr(before | 0x8040); // flush to zero and denormals are zero
    thread.run([&] { seen = _mm_getcsr(); });
    CHECK_EQ(seen & 0x8040u, 0x8040u);
    _mm_setcsr(before & ~0x8040u);
    thread.run([&] { seen = _mm_getcsr(); });
    CHECK_EQ(seen & 0x8040u, 0u);
    _mm_setcsr(before);
    thread.stop();
}

// Quit with a job running: stop() lets it finish first.
TEST(R5RenderThread, StopWaitsForTheRunningJob)
{
    Thread thread;
    CHECK(thread.start());
    bool done = false;
    auto job = [&] {
        Sleep(50);
        done = true;
    };
    thread.post([](void* argument) { (*static_cast<decltype(job)*>(argument))(); }, &job, nullptr);
    thread.stop();
    CHECK(done);
    CHECK(!thread.started());
}

// A global holds the thread in the engine: its destructor may run with a job still going and must not
// wait. The job keeps what it needs. (This leaves one idle thread behind in the test process.)
TEST(R5RenderThread, TheDestructorDoesNotWait)
{
    static Event release, finished;
    static auto job = [] {
        release.wait();
        finished.set();
    };
    auto thread = std::make_unique<Thread>();
    CHECK(thread->start());
    thread->post([](void* argument) { (*static_cast<decltype(job)*>(argument))(); }, &job, nullptr);
    thread.reset(); // returns while the job waits
    CHECK(!finished.wait(0));
    release.set();
    CHECK(finished.wait());
}
