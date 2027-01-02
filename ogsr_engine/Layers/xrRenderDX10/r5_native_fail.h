#pragma once

// Claude Sonnet 5.6. The present failure message only had the outer call name
// ("recordView"); record the source line that produced E_UNEXPECTED. Needs HRESULT from
// the including header.

namespace r5::native {

// Each thread its own: queue checks on the main thread fail this way too, while the render thread records.
inline thread_local const char* gFailFile = nullptr;
inline thread_local int gFailLine = 0;
// Records the source basename and line to identify the native call behind a propagated HRESULT.
inline HRESULT failSite(const char* file, int line) noexcept
{
    for (const char* p = file; *p; ++p)
        if (*p == '\\' || *p == '/')
            file = p + 1;
    gFailFile = file;
    gFailLine = line;
    return E_UNEXPECTED;
}

} // namespace r5::native

#define R5_UNEXPECTED ::r5::native::failSite(__FILE__, __LINE__)
