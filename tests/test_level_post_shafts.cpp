// Cases under R5T_DX12 / R5T_VULKAN (side.h) come from that side's copy. Combined by claude-sonnet-5-6.
#include "side.h"
// CPU tests for the R4 sun-shaft parameter model: mode decision, tap layout,
// sky mask, blur passes, final combine, and cascade volume math. No device or game state.
// The DX file also covers the Manowar variant plus jitter-byte and volume helpers.
#include "mini_test.h"

#include "../ogsr_engine/Include/level_post_shafts.h"

namespace
{
using namespace level_post_shafts;

// OGSE needs shafts enabled outside thermal mode; heatvision wins, a disabled
// setting falls back, and a fresh input is unavailable.
TEST(LevelPostShafts, OgseRequiresR4ShaftsAndNonThermalMode)
{
    CHECK(r4Decision(false, true, true) == Decision::ogse);
    CHECK(r4Decision(false, false, true) == Decision::disabled);
    CHECK(r4Decision(false, true, false) == Decision::otherMode);
    CHECK(r4Decision(true, true, true) == Decision::heatvision);
    CHECK(Inputs{}.decision == Decision::unavailable);
}

// Taps mirror the R4 sample pattern in render pixels; edge taps truncate toward zero.
TEST(LevelPostShafts, TapsScaleDisplayUVIntoRenderPixels)
{
    const auto interior = taps(4, 4, {8, 8}, {4, 4});
    CHECK((interior[0] == std::array{2, 3}));
    CHECK((interior[1] == std::array{3, 2}));
    CHECK((interior[2] == std::array{1, 2}));

    const auto topLeft = taps(0, 0, {8, 8}, {4, 4});
    CHECK((topLeft[2] == std::array{0, 0})); // int truncates -0.75 toward zero.
    const auto bottomRight = taps(7, 7, {8, 8}, {4, 4});
    CHECK((bottomRight[0] == std::array{3, 4}));
    CHECK((bottomRight[1] == std::array{4, 4}));
}

// Sky reads white with zero alpha; geometry attenuates by packed view depth.
TEST(LevelPostShafts, SkyIsWhiteAndGeometryAttenuatesUsingPackedViewDepth)
{
    const auto sky = mask(0.f, -1.f, 0.0009f);
    CHECK_EQ(sky.rgb, 1.f);
    CHECK_EQ(sky.alpha, 0.f);

    const auto mixed = mask(0.18f, 0.f, 0.f);
    CHECK_NEAR(mixed.rgb, 0.667f, 1e-6f);
    CHECK_NEAR(mixed.alpha, 0.000333f, 1e-8f);
    CHECK(mask(0.001f, 0.f, 0.f).alpha > 0.f);

    const auto far = mask(180.f, 360.f, 720.f);
    CHECK_EQ(far.rgb, 0.f);
    CHECK_NEAR(far.alpha, 0.999f, 1e-6f);
}

// The screen sun position comes from the R4 camera via perspective divide, plus the sun angle.
TEST(LevelPostShafts, BlurProjectsWorldSunUsingR4CameraAndPerspectiveDivide)
{
    BlurInputs inputs;
    inputs.eyePosition = {4.f, 10.f, 7.f, 1.f};
    inputs.eyeDirection = {0.f, 0.f, 1.f, 0.f};
    inputs.sunDirection = {0.f, 0.6f, -0.8f, 0.f};
    inputs.viewProjection = {
        2.f, 0.f, 0.f, 1.f,
        0.f, 0.25f, 0.f, -9.25f,
        0.f, 0.f, 1.f, 0.f,
        0.f, 0.f, -1.f, 2.f,
    };
    const auto sun = projectSun(inputs);
    CHECK_NEAR(sun.u, 184.f / 350.f, 1e-6f);
    CHECK_NEAR(sun.v, 148.f / 350.f, 1e-6f);
    CHECK_NEAR(sun.angleCos, 0.8f, 1e-6f);
}

// Each blur pass keeps intensity/length/radius and tightens the step weight (1, 0.7, 0.3).
TEST(LevelPostShafts, BlurPassesKeepLiveParamsAndUseR4Steps)
{
    BlurInputs inputs;
    inputs.intensity = 0.83f;
    inputs.length = 1.2f;
    inputs.radius = 1.4f;
    CHECK((blurParams(inputs, 0) == std::array{0.83f, 1.2f, 1.f, 1.4f}));
    CHECK((blurParams(inputs, 1) == std::array{0.83f, 1.2f, 0.7f, 1.4f}));
    CHECK((blurParams(inputs, 2) == std::array{0.83f, 1.2f, 0.3f, 1.4f}));
}

// Forward blur weights RGB by the taps and keeps only the first tap alpha; back-facing drops all.
TEST(LevelPostShafts, BlurWeightsRgbAndUsesOnlyFirstTapForAlpha)
{
    const auto read = [](int, int) { return std::array{0.4f, 0.4f, 0.4f, 0.4f}; };
    const std::array params{0.f, 1.f, 1.f, 1.f};
    const auto forward = blurPixel(0, 0, {1, 1}, {0.5f, 0.5f, 1.f}, params, read);
    CHECK((forward == std::array{111.f / 255.f, 111.f / 255.f, 111.f / 255.f, 19.f / 255.f}));
    const auto away = blurPixel(0, 0, {1, 1}, {0.5f, 0.5f, -0.5f}, params, read);
    CHECK((away == std::array{0.f, 0.f, 0.f, 0.f}));
    const auto angled = blurPixel(0, 0, {1, 1}, {0.5f, 0.5f, 0.5f}, params, read);
    CHECK((angled == std::array{56.f / 255.f, 56.f / 255.f, 56.f / 255.f, 6.f / 255.f}));
    CHECK_EQ(unorm8(0.5f), 128.f / 255.f);
    CHECK_EQ(unorm8(2.f), 1.f);
}

// Sample loads truncate toward zero and return zero outside the target.
TEST(LevelPostShafts, BlurLoadTruncatesTowardZeroAndReturnsZeroOutside)
{
    const auto read = [](int x, int y) {
        CHECK(x >= 0 && x < 4 && y == 0);
        return std::array{1.f, 0.4f, 0.f, 1.f};
    };
    const auto right = blurPixel(3, 0, {4, 1}, {1.375f, 0.5f, 1.f}, {1.f, 5.f, 1.f, 2.f}, read);
    CHECK((right == std::array{35.f / 255.f, 14.f / 255.f, 0.f, 46.f / 255.f}));
    const auto left = blurPixel(0, 0, {4, 1}, {-0.375f, 0.5f, 1.f}, {1.f, 2.f, 1.f, 2.f}, read);
    CHECK((left == std::array{66.f / 255.f, 27.f / 255.f, 0.f, 46.f / 255.f}));
}

// Final taps swizzle the unit sun vector at display scale; a centered sun gives zero offset.
TEST(LevelPostShafts, FinalTapsSwizzleTheUnitSunVectorAtDisplayScale)
{
    const auto offset = finalTapOffset(0.25f, 0.25f, {0.625f, 0.75f, 0.f}, {800, 400});
    CHECK_NEAR(offset[0], 0.8f / 800.f, 1e-8f);
    CHECK_NEAR(offset[1], 0.6f / 400.f, 1e-8f);
    CHECK((finalTapOffset(0.5f, 0.5f, {0.5f, 0.5f, 0.f}, {800, 400}) == std::array{0.f, 0.f}));
    CHECK(FinalInputs{}.jitterHq == JitterHq::unavailable);
}

// The three-tap combine weights center/plus/minus and preserves HDR values above one.
TEST(LevelPostShafts, FinalUsesThreeTapWeightsAndPreservesHdr)
{
    const std::array scene{0.f, 3.f, 1.f};
    const std::array center{0.5f, 1.f, 1.f};
    const std::array plus{1.f, 0.f, 1.f};
    const std::array minus{0.f, 1.f, 0.f};
    const std::array sun{2.f, 0.5f, 10.f, 0.f};
    CHECK((finalPixel(scene, center, plus, minus, sun, 0.5f) == std::array{0.5f, 2.625f, 1.f, 1.f}));
    CHECK((finalPixel(scene, center, plus, minus, sun, 0.f) == std::array{0.f, 3.f, 1.f, 1.f}));
    CHECK((finalPixel(scene, {}, {}, {}, sun, 1.f) == std::array{0.f, 3.f, 1.f, 1.f}));
    CHECK((finalPixel(scene, center, plus, minus, {}, 1.f) == std::array{0.f, 3.f, 1.f, 1.f}));
    CHECK((finalPixel(scene, center, plus, minus, sun, 3.f) == std::array{3.f, 0.75f, 1.f, 1.f}));
    CHECK((finalPixel(scene, center, plus, minus, sun, 8.f) == std::array{8.f, -3.f, 1.f, 1.f}));
}

// The blur fade factor accounts for display aspect.
TEST(LevelPostShafts, BlurFadeUsesDisplayAspect)
{
    const auto read = [](int, int) { return std::array{1.f, 1.f, 1.f, 0.f}; };
    const auto pixel = blurPixel(0, 0, {2, 4}, {0.25f, 0.375f, 1.f}, {1.f, 0.f, 1.f, 1.f}, read);
    CHECK((pixel == std::array{93.f / 255.f, 93.f / 255.f, 93.f / 255.f, 0.f}));
}
}

#if R5T_DX12
// Manowar is its own decision: it needs the mode flag and loses to heatvision or disabled.
TEST(LevelPostShafts, ManowarModeIsItsOwnDecision)
{
    CHECK(r4Decision(false, true, false, true) == Decision::manowar);
    CHECK(r4Decision(false, false, false, true) == Decision::disabled);
    CHECK(r4Decision(true, true, false, true) == Decision::heatvision);
    CHECK(r4Decision(false, true, false) == Decision::otherMode);
}
#endif

#if R5T_DX12
// The Manowar mask keeps sky colour with zero alpha and blanks geometry to a soft mask of one.
TEST(LevelPostShafts, ManowarMaskKeepsOnlyTheSky)
{
    const auto sky = manowarMask({0.5f, 0.25f, 2.f}, 0.f);
    CHECK(sky[0] == 0.5f && sky[1] == 0.25f && sky[2] == 1.f && sky[3] == 0.f);
    const auto wall = manowarMask({0.5f, 0.25f, 1.f}, 10.f);
    CHECK(wall[0] == 0.f && wall[1] == 0.f && wall[2] == 0.f && wall[3] == 1.f);
}
#endif

#if R5T_DX12
// With no rays and no blend the composite leaves the picture unchanged.
TEST(LevelPostShafts, ManowarWithoutRaysAndBlendLeavesThePicture)
{
    const auto term = manowarTerm({0.f, 0.f, 0.f, 1.f}, {1.f, 0.8f, 0.6f}, 1.f, 0.01f, 0.3f);
    const auto out = manowarComposite({0.2f, 0.5f, 0.8f}, term);
    CHECK(std::fabs(out[0] - 0.2f) < 1e-4f && std::fabs(out[1] - 0.5f) < 1e-4f && std::fabs(out[2] - 0.8f) < 1e-4f);
}
#endif

#if R5T_DX12
// The soft-light composite matches R4 per channel and keeps HDR values above one.
TEST(LevelPostShafts, ManowarKeepsValuesAboveOneAsR4Does)
{
    const auto term = manowarTerm({1.f, 1.f, 1.f, 0.f}, {0.8f, 0.5f, 0.33f}, 0.6f * 3.3f, 1.f, 0.6f);
    const std::array<float, 3> image{0.5f, 0.5f, 0.5f};
    const auto out = manowarComposite(image, term);
    bool above = false;
    for (int c = 0; c < 3; ++c)
    {
        // ssss_mrmnwar_display.ps: outColor, then blendSoftLight(outColor, mask colour), not clamped.
        const float a = image[c] + term.light[c] * (1.f - image[c]);
        const float b = term.colour[c];
        const float r4 = b < 0.5f ? 2 * a * b + a * a * (1 - 2 * b) : std::sqrt(a) * (2 * b - 1) + 2 * a * (1 - b);
        CHECK(std::fabs(out[c] - r4) < 1e-6f);
        above = above || out[c] > 1.f;
    }
    CHECK(above);
}
#endif

#if R5T_DX12
// Rays add from the sun colour; a zero sun channel takes the scaled-colour, halved-ray branch.
TEST(LevelPostShafts, ManowarAddsTheRaysThenSoftLights)
{
    const auto term = manowarTerm({0.4f, 0.4f, 0.4f, 0.f}, {0.f, 1.f, 0.f}, 0.5f, 0.5f, 1.f);
    // A zero sun channel takes R4's other branch: the colour is scaled up and the rays halved.
    CHECK(std::fabs(term.light[1] - 0.4f * 0.5f * 0.5f * 10.f) < 1e-4f);
    CHECK(term.colour[0] == 0.5f);
    const auto out = manowarComposite({0.2f, 0.2f, 0.2f}, term);
    CHECK(std::fabs(out[0] - 0.2f) < 1e-5f && out[1] == 1.f);
}
#endif

#if R5T_DX12
// Jitter bytes read as signed normals: 127 maps to one, 128/129 clamp to minus one.
TEST(LevelPostShafts, JitterBytesReadAsSignedNormals)
{
    CHECK(level_post_shafts::snormByte(0) == 0.f);
    CHECK(level_post_shafts::snormByte(127) == 1.f);
    CHECK(level_post_shafts::snormByte(64) > 0.f);
    CHECK(level_post_shafts::snormByte(192) < 0.f);
    CHECK(level_post_shafts::snormByte(129) == -1.f);
    CHECK(level_post_shafts::snormByte(128) == -1.f); // -128 clamps
}
#endif

#if R5T_DX12
// Volume corners map back through the cascade matrix within tolerance.
TEST(LevelPostShafts, VolumeCornersMapBackThroughTheCascadeMatrix)
{
    // Row vectors: a rotated, scaled and shifted orthographic view-to-clip matrix.
    const float volume[16] = {0.f, 0.02f, 0.f, 0.f, 0.f, 0.f, 0.005f, 0.f, 0.025f, 0.f, 0.f, 0.f,
        0.1f, -0.2f, 0.4f, 1.f};
    float corners[8][4]{};
    CHECK(level_post_shafts::volumeCorners(volume, corners));
    for (int corner = 0; corner < 8; ++corner)
        for (int axis = 0; axis < 3; ++axis)
        {
            float clip = volume[12 + axis];
            for (int row = 0; row < 3; ++row)
                clip += corners[corner][row] * volume[row * 4 + axis];
            CHECK(std::fabs(clip - level_post_shafts::kVolumeCorners[corner][axis]) < 1e-4f);
        }
}
#endif

#if R5T_DX12
// A singular cascade matrix is refused instead of inverted.
TEST(LevelPostShafts, VolumeCornersRefuseASingularMatrix)
{
    const float volume[16]{};
    float corners[8][4]{};
    CHECK(!level_post_shafts::volumeCorners(volume, corners));
}
#endif

#if R5T_DX12
// Volume indices stay inside the eight corners.
TEST(LevelPostShafts, VolumeIndicesStayInsideTheEightCorners)
{
    for (const std::uint32_t index : level_post_shafts::kVolumeIndices)
        CHECK(index < 8);
}
#endif
