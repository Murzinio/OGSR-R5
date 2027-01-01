// Needs R5 Vulkan headers or sources (side.h); empty on a tree without them. Gate by claude-sonnet-5-6.
#include "side.h"
#if R5T_VULKAN
// M1 gate: variants imported with the later level_*.h headers stay out of the Vulkan M1 draw set.

#include "mini_test.h"

#include "../ogsr_engine/Include/vk_m1_gate.h"

// The gate keeps base_aref_bump-hq as Foliage and refuses steep variants, including one the engine classifier accepts.
VK_TEST(VkM1Gate, GlossKeepsTheM1Set) {
    level_gloss::Mode mode = level_gloss::Mode::Flat;
    CHECK(vk_m1::classifyGloss("deffer_base_aref_bump-hq", mode));
    CHECK(mode == level_gloss::Mode::Foliage);
    CHECK(level_gloss::classify("deffer_base_aref_steep-hq", mode));
    CHECK(!vk_m1::classifyGloss("deffer_base_aref_steep-hq", mode));
    CHECK(!vk_m1::classifyGloss("deffer_base_lmh_steep_d-hq", mode));
}

// Later model modes (flat_d, aref_bump-hq, bump_d-hq) classify on the engine but fail the M1 gate, leaving the mode Flat.
VK_TEST(VkM1Gate, ModelRejectsLaterModes) {
    level_model_surface::Mode mode = level_model_surface::Mode::Flat;
    CHECK(vk_m1::classifyModel("deffer_base_bump", false, false, false, mode));
    for (const char* later : {"deffer_base_flat_d", "deffer_base_aref_bump-hq", "deffer_base_bump_d-hq"}) {
        CHECK(level_model_surface::classify(later, false, false, false, mode));
        mode = level_model_surface::Mode::Flat;
        CHECK(!vk_m1::classifyModel(later, false, false, false, mode));
        CHECK(mode == level_model_surface::Mode::Flat);
    }
}
#endif
