#pragma once
// Native shader compilation uses the same D3DCompile arguments on a cache miss. The graphics PSO
// wrapper records creation latency. A request found in the built-in shader file returns
// its bytecode; any other request compiles as before and logs "R5SHADER miss".
// -r5_diag -r5_shader_off turns the lookup off: that run is the inventory of what the compiler receives.

#include "r5_diag_gate.h"
#include "r5_shader_pack.h"
#include "r5_timing.h"

#include <d3d12.h>
#include <d3dcompiler.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <source_location>
#include <vector>

namespace r5_shader
{
inline constexpr wchar_t kResource[] = L"R5_SHADERS";

// Returns the final path component for the source location printed in timing receipts.
inline const char* fileName(const char* path) noexcept
{
    const char* name = path;
    for (const char* c = path; *c; ++c)
        if (*c == '\\' || *c == '/')
            name = c + 1;
    return name;
}

#if defined(R5_SHADER_TOOL)
// tools/r5_shaders records the requests instead of looking them up.
HRESULT compile(LPCVOID source, SIZE_T bytes, LPCSTR name, const D3D_SHADER_MACRO* defines, ID3DInclude* include,
    LPCSTR entry, LPCSTR target, UINT flags1, UINT flags2, ID3DBlob** code, ID3DBlob** errors,
    const std::source_location site = std::source_location::current()) noexcept;
// Creates the tool PSO so shader inventory follows the same setup paths as runtime.
HRESULT graphicsPipeline(ID3D12Device* device, const D3D12_GRAPHICS_PIPELINE_STATE_DESC* desc, REFIID riid,
    void** pipeline, const std::source_location site = std::source_location::current()) noexcept;
#else
// Borrows the executable resource for the process lifetime and honors the lookup-off diagnostic.
inline const r5_shader_pack::Pack& builtIn() noexcept
{
    static const r5_shader_pack::Pack pack = [] {
        r5_shader_pack::Pack out;
        const HMODULE exe = GetModuleHandleW(nullptr);
        if (const HRSRC found = FindResourceW(exe, kResource, MAKEINTRESOURCEW(10))) // RT_RCDATA
            if (const HGLOBAL loaded = LoadResource(exe, found))
                out = r5_shader_pack::Pack({static_cast<const std::uint8_t*>(LockResource(loaded)),
                    static_cast<std::size_t>(SizeofResource(exe, found))});
        const bool off = r5_diag_gate::has("-r5_shader_off");
        char text[160];
        _snprintf_s(text, sizeof(text), _TRUNCATE, "R5SHADER built_in=%zu compiler=%s lookup=%d", out.count(),
            out.count() ? out.compiler().data() : "-", off ? 0 : 1);
        r5_timing::log(text);
        return off ? r5_shader_pack::Pack() : out;
    }();
    return pack;
}

// Uses the built-in shader result on an exact cache hit; otherwise forwards to the normal compiler and records the outcome.
inline HRESULT compile(LPCVOID source, SIZE_T bytes, LPCSTR name, const D3D_SHADER_MACRO* defines,
    ID3DInclude* include, LPCSTR entry, LPCSTR target, UINT flags1, UINT flags2, ID3DBlob** code, ID3DBlob** errors,
    const std::source_location site = std::source_location::current()) noexcept
{
    char where[160];
    _snprintf_s(where, sizeof(where), _TRUNCATE, "%s:%u %s", fileName(site.file_name()),
        static_cast<unsigned>(site.line()), entry ? entry : "-");
    r5_shader_pack::Digest key{};
    char list[600]{};
    try
    {
        std::vector<r5_shader_pack::Define> pairs;
        for (const D3D_SHADER_MACRO* macro = defines; macro && macro->Name; ++macro)
        {
            pairs.push_back({macro->Name, macro->Definition});
            const std::size_t used = std::strlen(list);
            _snprintf_s(list + used, sizeof(list) - used, _TRUNCATE, "%s%s=%s", used ? ";" : "", macro->Name,
                macro->Definition ? macro->Definition : "");
        }
        key = r5_shader_pack::key({{static_cast<const char*>(source), bytes}, name, pairs, entry, target, flags1, flags2});
        // Included files are not part of the key, so such a request is never looked up.
        const auto found = include ? std::span<const std::uint8_t>() : builtIn().find(key);
        if (!found.empty() && code)
        {
            r5_timing::Span span("shader_hit", where);
            const HRESULT hr = D3DCreateBlob(found.size(), code);
            if (SUCCEEDED(hr))
            {
                std::memcpy((*code)->GetBufferPointer(), found.data(), found.size());
                if (errors)
                    *errors = nullptr;
                r5_timing::countShader(true);
                return S_OK;
            }
        }
    }
    catch (...)
    {
        // Out of memory while hashing: the compiler below gives the answer it gave before.
    }

    r5_timing::Span span("compile", where);
    const HRESULT hr = D3DCompile(source, bytes, name, defines, include, entry, target, flags1, flags2, code, errors);
    const double ms = span.stop();
    r5_timing::countShader(false);
    const r5_timing::State at = r5_timing::state();
    char text[1400];
    _snprintf_s(text, sizeof(text), _TRUNCATE,
        "R5SHADER miss key=%.16s site=%s target=%s name=%s bytes=%zu flags=%x,%x include=%d defines=%s ms=%.2f "
        "frame=%u thread=%u main=%d play=%d hr=%08x",
        r5_shader_pack::hex(key).c_str(), where, target ? target : "-", name && *name ? name : "-",
        static_cast<std::size_t>(bytes), flags1, flags2, include ? 1 : 0, list[0] ? list : "-", ms, at.frame, at.thread,
        at.main, at.play, static_cast<unsigned>(hr));
    r5_timing::log(text);
    return hr;
}

// Creates a graphics PSO through the device and records the elapsed time at the caller's source location.
inline HRESULT graphicsPipeline(ID3D12Device* device, const D3D12_GRAPHICS_PIPELINE_STATE_DESC* desc, REFIID riid,
    void** pipeline, const std::source_location site = std::source_location::current()) noexcept
{
    char where[160];
    _snprintf_s(where, sizeof(where), _TRUNCATE, "%s:%u", fileName(site.file_name()),
        static_cast<unsigned>(site.line()));
    r5_timing::Span span("pipeline", where);
    const HRESULT hr = device->CreateGraphicsPipelineState(desc, riid, pipeline);
    const double ms = span.stop();
    const r5_timing::State at = r5_timing::state();
    if (at.play)
    {
        char text[300];
        _snprintf_s(text, sizeof(text), _TRUNCATE, "R5SHADER pipeline site=%s ms=%.2f frame=%u thread=%u main=%d play=%d hr=%08x",
            where, ms, at.frame, at.thread, at.main, at.play, static_cast<unsigned>(hr));
        r5_timing::log(text);
    }
    return hr;
}
#endif
} // namespace r5_shader
