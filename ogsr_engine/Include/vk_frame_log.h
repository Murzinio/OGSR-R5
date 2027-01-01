#pragma once
// The per-frame log rows (accepted view LEVEL* rows, per-frame R5VK rows) are written only with -r5_frame_log
// or -vk_validation on the command line. Errors, warnings, refusals, events and sampled-frame rows are not gated.
// Read once; engine and renderer module each parse the process command line. The list has option
// values set aside, so a value or a save name is never taken for a switch, and has no diagnostic gate.
#include "r5_diag_gate.h"

#include <string_view>

namespace vk_frame_log {
// True when the command line carries -r5_frame_log or -vk_validation.
inline bool requested(const wchar_t* const* args, int count) {
    for (int i = 0; i < count; ++i) {
        const std::wstring_view arg = args[i];
        if (arg == L"-r5_frame_log" || arg == L"-vk_validation")
            return true;
    }
    return false;
}

// True when per-frame log rows are enabled this run.
inline bool on() {
    static const bool value = [] {
        const auto args = r5_diag_gate::arguments(r5_diag_gate::process().typed);
        return requested(args.data(), static_cast<int>(args.size()));
    }();
    return value;
}
} // namespace vk_frame_log
