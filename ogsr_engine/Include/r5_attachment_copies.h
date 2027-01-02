#pragma once
// R5 native DX12: which of a view's images go to COPY_SOURCE after its passes (N9 candidate 7b).
// A sampled view is captured whole; without a grade pass the main view's colour is the picture that
// goes to the back buffer; nothing else is read by a copy. No engine or GPU code.
// Author: Claude Sonnet 5.6 (claude-sonnet-5-6, Claude Code), 2 January 2027.

namespace r5_attachments
{
inline constexpr unsigned kId = 1, kColor = 2, kDepth = 4;

// always: move all three, as before N9.
inline constexpr unsigned copied(bool always, bool sampled, bool graded, bool pip) noexcept
{
    if (always || sampled)
        return kId | kColor | kDepth;
    return !graded && !pip ? kColor : 0u;
}
} // namespace r5_attachments
