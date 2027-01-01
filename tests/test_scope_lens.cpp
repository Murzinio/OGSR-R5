// Needs R5 Vulkan headers or sources (side.h); empty on a tree without them. Gate by claude-sonnet-5-6.
#include "side.h"
#if R5T_VULKAN
// Scope-lens shader classification: exact shader names map to hud/distort/none, the HUD-parts
// log field lists only what Vulkan renders, and an overlong list becomes TOO_LONG.
#include "mini_test.h"
#include "../ogsr_engine/Include/pip_dlssg_math.h"

using pipdlssg::ScopeLens;
using pipdlssg::scopeLens;
using pipdlssg::hudPartListed;
using pipdlssg::hudPartsField;

// Only exact shader names classify: prefixes, suffixes and null never match.
VK_TEST(ScopeLens, ExactShaderNamesOnly)
{
    CHECK(scopeLens("3dss_lplanes") == ScopeLens::none);
    CHECK(scopeLens("3dss_base") == ScopeLens::hud);
    CHECK(scopeLens("3dss_reticle") == ScopeLens::distort);
    CHECK(scopeLens("3dss_reticle_susat") == ScopeLens::none);
    CHECK(scopeLens("3dss") == ScopeLens::none);
    CHECK(scopeLens("models_collimsight") == ScopeLens::none);
    CHECK(scopeLens(nullptr) == ScopeLens::none);
}

// None is always listed, hud only when Vulkan does not skip it.
VK_TEST(ScopeLens, HudPartsLeaveOutWhatVulkanSkips)
{
    CHECK(hudPartListed(ScopeLens::none, false));
    CHECK(!hudPartListed(ScopeLens::hud, false));
    CHECK(!hudPartListed(ScopeLens::none, true));
    CHECK(!hudPartListed(ScopeLens::hud, true));
}

// A 3500-char HUD list passes through, 3501 becomes TOO_LONG.
VK_TEST(ScopeLens, HudPartsFieldRefusesAListTooLongForTheLog)
{
    CHECK_EQ(std::string(hudPartsField(std::string(3500, 'a'))).size(), size_t(3500));
    CHECK_EQ(std::string(hudPartsField(std::string(3501, 'a'))), std::string("TOO_LONG"));
}
#endif
