#pragma once
// N7 interactive preview by GPT-6.3 Astra (Codex).
// Keep the game clock and the input queue independent of replay. Never
// accept this mode as a source of reference frames or sampled evidence.
#include <shellapi.h>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>
#include "../../Include/level_interactive_args.h"
#include "../../Include/r5_diag_gate.h"

namespace level_interactive
{
// True when this process runs the interactive preview.
inline bool enabled() noexcept;

// The switches as typed, without option values. Vulkan's preview rule reads these, as its startup does.
inline const level_interactive_args::Args& scanned() noexcept
{
    static const level_interactive_args::Args result = [] {
        const auto args = r5_diag_gate::arguments(r5_diag_gate::process().typed);
        return level_interactive_args::Scan(args.data(), static_cast<int>(args.size()));
    }();
    return result;
}

// -r5_native_only, for headers that do not see HW.nativeOnly.
inline bool nativeOnly() noexcept
{
    static const bool value = r5_diag_gate::has("-r5_native_only");
    return value;
}

// terrain_high (r_terrain_parallax_enable on) is also a native replay path: it needs
// the full single pass and the terrain_high gloss variants outside the preview.
// DX12 only: the Vulkan preview does not force the variant.
inline bool terrainHigh() noexcept
{
    return nativeOnly() || (enabled() && !scanned().vulkan);
}

// The refusal reason of this process's command line, or empty.
inline std::wstring refusal()
{
    int count = 0;
    auto args = r5_diag_gate::argv(&count);
    if (!args)
        return L"unreadable=command_line";
    std::vector<std::wstring_view> list(args + (count > 0 ? 1 : 0), args + count);
    std::wstring why = level_interactive_args::refusal(list);
    LocalFree(args);
    return why;
}

// A Vulkan command line is judged by Vulkan's rule, every other one by DX12's refusal().
inline bool enabled() noexcept
{
    static const bool result = scanned().vulkan
        ? level_interactive_args::Enabled(scanned())
        : r5_diag_gate::has("-n7_interactive") && [] {
              int count = 0;
              auto args = r5_diag_gate::argv(&count);
              if (!args)
                  return false;
              bool asked = false;
              for (int i = 1; i < count; ++i)
                  asked = asked || std::wstring_view(args[i]) == L"-n7_interactive";
              LocalFree(args);
              return asked && refusal().empty();
          }();
    return result;
}

// The Vulkan preview does not draw night vision, heat vision or the gas mask and packs the view
// without them. The DX12 preview shares these headers, so the caller says whether it is Vulkan.
inline bool omitsViewEffects(bool vulkanCollecting) noexcept { return vulkanCollecting && enabled(); }
// Packed night-vision mode with the preview effect applied.
inline int packedPnvMode(int mode, bool vulkanCollecting) noexcept { return omitsViewEffects(vulkanCollecting) ? 0 : mode; }
}
