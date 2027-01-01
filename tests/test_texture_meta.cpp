// Needs R5 DX12 headers or sources (side.h); empty on a tree without them. Gate by claude-sonnet-5-6.
#include "side.h"
#if R5T_DX12
#include "mini_test.h"

#include "../ogsr_engine/Include/shader_stage.h"
#include "../ogsr_engine/Include/texture_meta.h"

#include <cstring>
#include <limits>



namespace {

// Hash the formatted strict metadata row for comparison across one-field changes.
std::uint64_t hashOf(const texture_meta::Info& info) {
    char line[256];
    texture_meta::formatRecord(line, sizeof(line), "a\\b", info);
    return shader_stage::hashLine(shader_stage::kHashSeed, line);
}

} // namespace

// Round positive block-compressed dimensions to the next multiple of four when necessary.
TEST(TextureMeta, BlockCompressedRoundsUpToFour) {
    CHECK(texture_meta::roundBlockCompressed(1) == 4);
    CHECK(texture_meta::roundBlockCompressed(4) == 4);
    CHECK(texture_meta::roundBlockCompressed(5) == 8);
    CHECK(texture_meta::roundBlockCompressed(1022) == 1024);
    CHECK(texture_meta::roundBlockCompressed(1024) == 1024);
}

// Emit the exact strict metadata row for the fixture dimensions and flags.
TEST(TextureMeta, RecordText) {
    char line[256];
    texture_meta::formatRecord(line, sizeof(line), "wall", {128, 64, 8, 1, 77, false});
    CHECK(std::strcmp(line, "texture name=wall w=128 h=64 mips=8 array=1 cube=0") == 0);
}

// Changing the width or omitting BC rounding changes the strict metadata hash.
TEST(TextureMeta, AlteredWidthOrDroppedRoundingChangesHash) {
    const texture_meta::Info base{1024, 512, 11, 1, 71, false};
    auto wider = base;
    ++wider.width;
    CHECK(hashOf(base) != hashOf(wider));

    auto unrounded = base;
    unrounded.width = 1022;
    CHECK(hashOf(base) != hashOf(unrounded));
}

// Changing the texture format alone does not affect the strict metadata record.
TEST(TextureMeta, FormatIsNotPartOfStrictRecord) {
    const texture_meta::Info a{16, 16, 1, 1, 71, false};
    auto b = a;
    b.format = 87;
    CHECK(hashOf(a) == hashOf(b));
}

// Round each nonaligned BC dimension before recording it so its hash matches the loader's extent.
TEST(TextureMeta, NonMultipleOfFourBlockSizeNeedsTheRoundUp) {
    texture_meta::Info rounded{10, 6, 1, 1, 71, false};
    auto dropped = rounded;
    texture_meta::applyBlockRounding(rounded, true);
    texture_meta::applyBlockRounding(dropped, false);
    CHECK(rounded.width == 12);
    CHECK(rounded.height == 8);
    CHECK(dropped.width == 10);
    CHECK(hashOf(rounded) != hashOf(dropped));
}

// Check the synthetic BC1 DDS header's unrounded dimensions, format and block data size.
TEST(TextureMeta, SyntheticBc1HeaderCarriesTheSize) {
    const auto bytes = texture_meta::syntheticBc1Header(10, 6);
    CHECK(bytes.size() == 128);
    CHECK(std::memcmp(bytes.data(), "DDS ", 4) == 0);
    CHECK(std::memcmp(bytes.data() + 84, "DXT1", 4) == 0);
    CHECK(bytes[12] == 6);
    CHECK(bytes[16] == 10);
    CHECK(bytes[20] == 48);
}

// Match legacy sequence step boundaries and wrap from the last frame to the first.
TEST(TextureMeta, SequenceFrameWrapsLikeTheLegacyBinder) {
    std::uint32_t frame = 99;
    CHECK(texture_meta::sequenceFrameIndex(0, 52, 8, false, frame));
    CHECK(frame == 0);
    CHECK(texture_meta::sequenceFrameIndex(51, 52, 8, false, frame));
    CHECK(frame == 0);
    CHECK(texture_meta::sequenceFrameIndex(52, 52, 8, false, frame));
    CHECK(frame == 1);
    CHECK(texture_meta::sequenceFrameIndex(7 * 52, 52, 8, false, frame));
    CHECK(frame == 7);
    CHECK(texture_meta::sequenceFrameIndex(8 * 52, 52, 8, false, frame));
    CHECK(frame == 0);
}

// A cycling sequence repeats the endpoint frames on each reversal.
TEST(TextureMeta, CycledSequenceRepeatsBothEndpoints) {
    const std::uint32_t expected[] = {0, 1, 2, 2, 1, 0, 0, 1};
    for (std::uint32_t i = 0; i < sizeof(expected) / sizeof(expected[0]); ++i) {
        std::uint32_t frame = 99;
        CHECK(texture_meta::sequenceFrameIndex(i * 10, 10, 3, true, frame));
        CHECK(frame == expected[i]);
    }
}

// Invalid timing or an empty sequence fails without changing the existing frame index.
TEST(TextureMeta, InvalidSequenceStateDoesNotSelectAFrame) {
    std::uint32_t frame = 99;
    CHECK(!texture_meta::sequenceFrameIndex(0, 0, 8, false, frame));
    CHECK(frame == 99);
    CHECK(!texture_meta::sequenceFrameIndex(0, 52, 0, false, frame));
    CHECK(frame == 99);
    CHECK(!texture_meta::sequenceFrameIndex(0, 52,
        static_cast<std::size_t>(std::numeric_limits<std::uint32_t>::max()) + 1, false, frame));
    CHECK(frame == 99);
}


// Select the model DDS name at the correct frame boundary and wrap with the sequence.
TEST(TextureMeta, ModelSequenceSelectsDdsAtFrameRate) {
    using texture_meta::sequenceFrameName;
    texture_meta::Sequence seq{false, 1000 / 25, {"a", "b", "c"}};
    CHECK(std::strcmp(sequenceFrameName("base", &seq, 39), "a") == 0);
    CHECK(std::strcmp(sequenceFrameName("base", &seq, 40), "b") == 0);
    CHECK(std::strcmp(sequenceFrameName("base", &seq, 119), "c") == 0);
    CHECK(std::strcmp(sequenceFrameName("base", &seq, 120), "a") == 0);
    seq.cycled = true;
    const char* expected[] = {"a", "b", "c", "c", "b", "a", "a"};
    for (unsigned i = 0; i < 7; ++i)
        CHECK(std::strcmp(sequenceFrameName("base", &seq, i * 40), expected[i]) == 0);
}

// With no sequence, keep the base texture name; a malformed sequence cannot select a name.
TEST(TextureMeta, MissingSequenceKeepsNameButMalformedSequenceFails) {
    using texture_meta::sequenceFrameName;
    const char* name = "item\\static";
    CHECK(sequenceFrameName(name, nullptr, 77) == name);
    texture_meta::Sequence seq{};
    CHECK(sequenceFrameName(name, &seq, 77) == nullptr);
    seq.frames.emplace_back("frame");
    CHECK(sequenceFrameName(name, &seq, 77) == nullptr);
}

// A failed later DDS load rolls back newly cached sequence frames and leaves existing entries intact.
TEST(TextureMeta, ModelSequenceStagesDdsNamesAndRollsBackLateFailure) {
    // Track the staged DDS names and bytes so rollback can be checked together.
    struct Cache {
        std::vector<std::string> names;
        unsigned bytes = 0;
    } cache{{"shared"}, 4};
    texture_meta::Sequence seq{false, 66, {"fire_00.tga", "fire_01.DDS", "bad.bmp"}};
    const auto load = [](Cache& staged, const char* name) {
        if (std::strcmp(name, "bad") == 0)
            return false;
        staged.names.emplace_back(name);
        staged.bytes += 4;
        return true;
    };
    CHECK(!texture_meta::cacheSequenceFrames(cache, seq, load));
    CHECK(cache.names.size() == 1 && cache.names[0] == "shared" && cache.bytes == 4);
    seq.frames.back() = "fire_02.OGM";
    CHECK(texture_meta::cacheSequenceFrames(cache, seq, load));
    CHECK(cache.names.size() == 4 && cache.bytes == 16);
    CHECK(cache.names[1] == "fire_00" && cache.names[2] == "fire_01" && cache.names[3] == "fire_02");
}
#endif
