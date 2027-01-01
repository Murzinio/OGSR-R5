// Needs R5 DX12 headers or sources (side.h); empty on a tree without them. Gate by claude-sonnet-5-6.
#include "side.h"
#if R5T_DX12
// Exercise the memory-priority guard used on the level loader's thread.

#include "mini_test.h"

#include "../ogsr_engine/Include/memory_priority.h"

#include <stdexcept>

namespace
{
// Read the current thread's memory-priority value for the guard checks.
ULONG current()
{
    MEMORY_PRIORITY_INFORMATION now{};
    GetThreadInformation(GetCurrentThread(), ThreadMemoryPriority, &now, sizeof(now));
    return now.MemoryPriority;
}

// Give the test a known starting priority and restore the caller's value on scope exit.
struct At
{
    ULONG before = current();
    // Set the requested fixture priority after capturing the original value.
    explicit At(ULONG value) { set(value); }
    // Restore the priority that preceded the fixture.
    ~At() { set(before); }
    // Set memory priority on the calling thread for the fixture.
    static void set(ULONG value)
    {
        MEMORY_PRIORITY_INFORMATION wanted{value};
        SetThreadInformation(GetCurrentThread(), ThreadMemoryPriority, &wanted, sizeof(wanted));
    }
};
} // namespace

// The guard raises below-normal memory priority while active and restores it on exit.
TEST(MemoryPriority, RaisedForTheScopeAndPutBack)
{
    At low(MEMORY_PRIORITY_BELOW_NORMAL);
    CHECK(current() == MEMORY_PRIORITY_BELOW_NORMAL);
    {
        memory_priority::NormalScope scope;
        CHECK(current() == MEMORY_PRIORITY_NORMAL);
    }
    CHECK(current() == MEMORY_PRIORITY_BELOW_NORMAL);
}

// Unwinding restores the original memory priority.
TEST(MemoryPriority, PutBackAfterAnException)
{
    At low(MEMORY_PRIORITY_LOW);
    try
    {
        memory_priority::NormalScope scope;
        throw std::runtime_error("x");
    }
    catch (const std::runtime_error&)
    {}
    CHECK(current() == MEMORY_PRIORITY_LOW);
}

// A guard that did not raise priority leaves a later change to low priority in effect.
TEST(MemoryPriority, NormalIsLeftAlone)
{
    At normal(MEMORY_PRIORITY_NORMAL);
    {
        memory_priority::NormalScope scope;
        At::set(MEMORY_PRIORITY_LOW); // a scope that set nothing puts nothing back
    }
    CHECK(current() == MEMORY_PRIORITY_LOW);
}
#endif
