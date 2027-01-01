// Needs R5 Vulkan headers or sources (side.h); empty on a tree without them. Gate by claude-sonnet-5-6.
#include "side.h"
#if R5T_VULKAN
// Frame-log opt-in: -r5_frame_log and -vk_validation enable it; any longer,
// bare or suffixed switch (-r5_frame_logger, -r5_frame_log=0, -vk_validation_off,
// r5_frame_log) stays off. Exact match only, no prefix rule.
#include "mini_test.h"

#include "../ogsr_engine/Include/vk_frame_log.h"

static bool requested(const wchar_t* one) {
    const wchar_t* args[] = {L"xrEngine.exe", L"-renderer_r5_vk", one};
    return vk_frame_log::requested(args, 3);
}

// The log switch and the validation switch each enable frame logging.
VK_TEST(FrameLog, OnWithTheSwitchOrValidation)
{
    CHECK(requested(L"-r5_frame_log"));
    CHECK(requested(L"-vk_validation"));
}

// Without either switch, and on every longer/suffixed/bare variant, logging stays off.
VK_TEST(FrameLog, OffWithoutEitherAndOnLongerSwitches)
{
    CHECK(!requested(L"-vk_live"));
    CHECK(!requested(L"-r5_frame_logger"));
    CHECK(!requested(L"-r5_frame_log=0"));
    CHECK(!requested(L"-vk_validation_off"));
    CHECK(!requested(L"r5_frame_log"));
}

// A command line as the process reads it.
static bool onFor(const wchar_t* line)
{
    const auto parsed = r5_diag_gate::parse(line, r5_diag_gate::loadRule(line));
    const auto args = r5_diag_gate::arguments(parsed.typed);
    return vk_frame_log::requested(args.data(), static_cast<int>(args.size()));
}

// The switches need no -r5_diag and count after the save name, but an option's value is no switch.
TEST(FrameLog, AnOptionValueIsNoSwitch)
{
    CHECK(onFor(L"xrEngine.exe -renderer_r5_vk -vk_validation"));
    CHECK(onFor(L"xrEngine.exe -renderer_r5_vk -load save -r5_frame_log"));
    CHECK(!onFor(L"xrEngine.exe -renderer_r5_vk -ltx -r5_frame_log"));
    CHECK(!onFor(L"xrEngine.exe -renderer_r5_vk -fsltx -vk_validation"));
}
#endif
