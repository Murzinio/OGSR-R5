// Needs R5 Vulkan headers or sources (side.h); empty on a tree without them. Gate by claude-sonnet-5-6.
#include "side.h"
#if R5T_VULKAN
// UI animation sequence files: parsing, frame picking with wrap, ping-pong cycling, and sequence-vs-DDS/movie precedence.
#include "../ogsr_engine/Include/vk_ui_seq.h"
#include "mini_test.h"

#include <algorithm>
#include <initializer_list>

// Plain files parse with trimmed names and 10 ms frames (100 ms each); CYCLED files set the flag with 33 ms frames.
VK_TEST(VkUiSeq, ParsesPlainAndCycledFiles)
{
    vk_ui_seq::Sequence s;
    CHECK(vk_ui_seq::parse("10\r\n ui\\a \r\n\r\nui\\b\r\n", s));
    CHECK(!s.cycled);
    CHECK_EQ(s.msPerFrame, 100u);
    CHECK_EQ(s.frames.size(), size_t(2));
    CHECK_EQ(s.frames[0], std::string("ui\\a"));
    CHECK(vk_ui_seq::parse("CYCLED\n30\nui\\a", s));
    CHECK(s.cycled);
    CHECK_EQ(s.msPerFrame, 33u);
    CHECK_EQ(s.frames.size(), size_t(1));
}

// Empty, bad-header, bad-rate and frameless inputs all refuse to parse.
VK_TEST(VkUiSeq, RejectsMalformedFiles)
{
    vk_ui_seq::Sequence s;
    for (const char* text : {"", "cycled\n", "0\na\n", "-5\na\n", "fast\na\n", "1001\na\n", "10\n", "10\n  \n", "cycled\na\n"})
        CHECK(!vk_ui_seq::parse(text, s));
}

// Frame index advances at each 100 ms boundary and wraps after the last frame.
VK_TEST(VkUiSeq, PicksFramesAtBoundariesAndWraps)
{
    vk_ui_seq::Sequence s;
    CHECK(vk_ui_seq::parse("10\na\nb\nc\n", s));
    CHECK_EQ(vk_ui_seq::frameIndex(s, 0), size_t(0));
    CHECK_EQ(vk_ui_seq::frameIndex(s, 99), size_t(0));
    CHECK_EQ(vk_ui_seq::frameIndex(s, 100), size_t(1));
    CHECK_EQ(vk_ui_seq::frameIndex(s, 299), size_t(2));
    CHECK_EQ(vk_ui_seq::frameIndex(s, 300), size_t(0));
}

// Cycled playback goes forward then back: 0,1,2,2,1,0,0,1.
VK_TEST(VkUiSeq, CycledGoesForwardThenBack)
{
    vk_ui_seq::Sequence s;
    CHECK(vk_ui_seq::parse("cycled\n10\na\nb\nc\n", s));
    const size_t expected[] = {0, 1, 2, 2, 1, 0, 0, 1};
    for (uint32_t i = 0; i < 8; ++i)
        CHECK_EQ(vk_ui_seq::frameIndex(s, i * 100), expected[i]);
}

// A sequence beats DDS but loses to .ogm/.avi movies.
VK_TEST(VkUiSeq, SequenceWinsOverDdsButNotOverMovies)
{
    const auto uses = [](std::initializer_list<std::string_view> files) {
        return vk_ui_seq::usesSequence(
            [&](std::string_view extension) { return std::find(files.begin(), files.end(), extension) != files.end(); });
    };
    CHECK(uses({".seq", ".dds"}));
    CHECK(uses({".seq"}));
    CHECK(!uses({".dds"}));
    CHECK(!uses({".ogm", ".seq", ".dds"}));
    CHECK(!uses({".avi", ".seq"}));
}
#endif
