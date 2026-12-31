// tail_dll.cpp - calls back from its process detach (warp_probe tail-dll).
#include <windows.h>

static void (*g_call)();

// Store the callback arm() hands over; DllMain invokes it at process detach.
extern "C" __declspec(dllexport) void arm(void (*call)()) { g_call = call; }

// Invoke the armed callback once, at process detach; all other reasons no-op.
BOOL WINAPI DllMain(HINSTANCE, DWORD reason, LPVOID)
{
    if (reason == DLL_PROCESS_DETACH && g_call)
        g_call();
    return TRUE;
}
