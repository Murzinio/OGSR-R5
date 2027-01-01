// Needs R5 Vulkan headers or sources (side.h); empty on a tree without them. Gate by claude-sonnet-5-6.
#include "side.h"
#if R5T_VULKAN
// -immersion_reference watch: a skeleton recalculated after its draw in the same frame names
// that pass once, then goes silent until another pass draws.
#include "mini_test.h"

#include "../ogsr_engine/Include/pip_dlssg_math.h"

#include <cstring>

// A recalculation with no same-frame draw after it reports nothing.
VK_TEST(LateBones, CalcBeforeDrawIsSilent)
{
    pipdlssg::LateBoneMark mark;
    CHECK(mark.Recalculated(0) == nullptr);
    CHECK(mark.Recalculated(31) == nullptr);
    mark.Drawn(31, "r4_main");
    CHECK(mark.Recalculated(32) == nullptr);
}

// A recalculation after a same-frame draw names the last drawn pass once; a draw from another pass re-arms it.
VK_TEST(LateBones, CalcAfterDrawInSameFrameNamesPassOnce)
{
    pipdlssg::LateBoneMark mark;
    mark.Drawn(31, "r4_shadow");
    mark.Drawn(31, "r4_main");
    const char* pass = mark.Recalculated(31);
    CHECK(pass != nullptr && std::strcmp(pass, "r4_main") == 0);
    CHECK(mark.Recalculated(31) == nullptr);
    mark.Drawn(31, "vk_skin");
    CHECK(mark.Recalculated(31) != nullptr);
}
#endif
