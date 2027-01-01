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
TEST(FrameLog, OnWithTheSwitchOrValidation)
{
    CHECK(requested(L"-r5_frame_log"));
    CHECK(requested(L"-vk_validation"));
}

// Without either switch, and on every longer/suffixed/bare variant, logging stays off.
TEST(FrameLog, OffWithoutEitherAndOnLongerSwitches)
{
    CHECK(!requested(L"-vk_live"));
    CHECK(!requested(L"-r5_frame_logger"));
    CHECK(!requested(L"-r5_frame_log=0"));
    CHECK(!requested(L"-vk_validation_off"));
    CHECK(!requested(L"r5_frame_log"));
}
#endif
