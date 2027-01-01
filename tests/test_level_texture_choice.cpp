// Needs R5 Vulkan headers or sources (side.h); empty on a tree without them. Gate by claude-sonnet-5-6.
#include "side.h"
#if R5T_VULKAN
// The texture a missing name takes (level_model_images::resolve asks this).
#include "mini_test.h"

#include "level_texture_choice.h"

#include <set>
#include <string>

namespace
{
using level_texture_choice::Root;
using level_texture_choice::Source;

// Test helper: resolves a key against a fake file set across the three roots.
level_texture_choice::Choice choose(const std::string& key, const std::set<std::string>& files)
{
    return level_texture_choice::choose(key, [&](Root root, const char* extension) {
        const char* prefix = root == Root::Level ? "level:" : root == Root::Saves ? "saves:" : "textures:";
        return files.count(prefix + key + extension) != 0;
    });
}
} // namespace

// A file in any root (level, saves, textures) loads from the file.
VK_TEST(LevelTextureChoice, FileInAnyRootIsLoaded)
{
    for (const char* file : {"level:fx\\fx_moon.dds", "saves:fx\\fx_moon.dds", "textures:fx\\fx_moon.dds"})
        CHECK(choose("fx\\fx_moon", {file}).source == Source::File);
}

// A missing name takes the placeholder; bump maps only count in $game_textures$.
VK_TEST(LevelTextureChoice, MissingNameTakesThePlaceholder)
{
    const auto choice = choose("fx\\gone", {});
    CHECK(choice.source == Source::Placeholder);
    CHECK_EQ(std::string(choice.placeholder), std::string("ed\\ed_not_existing_texture"));
    // A bump map counts only in $game_textures$.
    const auto bump = choose("a_bump", {"level:a_bump.dds"});
    CHECK(bump.source == Source::Placeholder);
    CHECK_EQ(std::string(bump.placeholder), std::string("ed\\ed_dummy_bump"));
    CHECK_EQ(std::string(choose("a_bump#", {}).placeholder), std::string("ed\\ed_dummy_bump#"));
    CHECK(choose("a_bump", {"textures:a_bump.dds"}).source == Source::File);
}

// Missing placeholders and non-DDS played names are refused by category.
VK_TEST(LevelTextureChoice, MissingPlaceholderAndPlayedNamesAreRefused)
{
    CHECK(choose("ed\\ed_not_existing_texture", {}).source == Source::PlaceholderMissing);
    CHECK(choose("ed\\ed_dummy_bump", {}).source == Source::PlaceholderMissing);
    CHECK(choose("$user$x", {}).source == Source::NotDds);
    CHECK(choose("video", {"textures:video.ogm"}).source == Source::NotDds);
    CHECK(choose("frames", {"textures:frames.seq"}).source == Source::NotDds);
}
#endif
