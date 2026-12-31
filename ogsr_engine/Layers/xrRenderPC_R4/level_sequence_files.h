#pragma once
#include "../../Include/level_sequence_loader.h"
#include "../../Include/level_texture_choice.h"

// Filesystem lookup of UI texture sequences and mask placeholder choices.
namespace level_sequence_files {
// Reads and parses the texture sequence for a key; empty when none is installed.
inline vk_ui_seq::Sequence read(const std::string& key)
{
    string_path path{};
    vk_ui_seq::Sequence seq;
    if (vk_ui_seq::usesSequence([&](const char* ext) {
            return !!FS.exist(path, "$game_textures$", key.c_str(), ext);
        })) {
        if (IReader* reader = FS.r_open(path)) {
            vk_ui_seq::parse({static_cast<const char*>(reader->pointer()), static_cast<size_t>(reader->length())}, seq);
            FS.r_close(reader);
        }
    }
    return seq;
}

// Locates a texture across level, saves and game roots; reports the winning source.
inline level_texture_choice::Choice locate(const std::string& key, string_path& path, bool raw)
{
    using namespace level_texture_choice;
    return choose(key, [&](Root root, const char* ext) {
        const char* folder = root == Root::Level ? "$level$" : root == Root::Saves ? "$game_saves$" : "$game_textures$";
        return !!FS.exist(path, folder, key.c_str(), ext);
    }, raw);
}

// Resolves a texture key to a readable file path, following placeholders.
inline bool framePath(const std::string& key, string_path& path)
{
    using namespace level_texture_choice;
    auto choice = locate(key, path, true);
    if (choice.source == Source::Placeholder)
        choice = locate(choice.placeholder, path, true);
    return choice.source == Source::File;
}
}
