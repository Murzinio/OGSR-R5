#pragma once

// Exact producer names shared by the sun and local shadow collectors and the
// offline Cordon census.
#include <cstdint>
#include <string_view>

namespace level_shadow_pairs
{
// Shadow producer kind by shader pair; Model/ModelCutout carry the weight digit in Pair.weights.
enum class Kind { Unknown, Opaque, Cutout, TerrainParallax, Trunk, Still, Branch, Model, ModelCutout };

// One classified producer pair: kind plus the Model/ModelCutout weight digit.
struct Pair
{
    Kind kind = Kind::Unknown;
    std::uint32_t weights = 0;
};

// Classifies a vertex/pixel shader pair; hull/domain shaders and unknown pairs yield an empty Pair.
inline constexpr Pair classify(const char* vs, const char* ps, bool hull, bool domain) noexcept
{
    if (!vs || !ps || hull || domain)
        return {};
    const std::string_view vertex(vs), pixel(ps);
    if (pixel == "shadow_direct_base")
    {
        if (vertex == "shadow_direct_terrain")
            return {Kind::TerrainParallax}; // Never submitted. Refuse the whole view by setting name.
        if (vertex == "shadow_direct_tree")
            return {Kind::Trunk};
        if (vertex == "shadow_direct_tree_s")
            return {Kind::Still};
    }
    if (pixel == "dumb" && vertex == "shadow_direct_base")
        return {Kind::Opaque};
    if (pixel == "shadow_direct_base_aref")
    {
        if (vertex == "shadow_direct_base_aref")
            return {Kind::Cutout};
        if (vertex == "shadow_direct_tree_aref")
            return {Kind::Branch};
    }
    constexpr std::string_view model = "shadow_direct_model_";
    constexpr std::string_view aref = "shadow_direct_model_aref_";
    const bool cutout = pixel == "shadow_direct_base_aref";
    const auto prefix = cutout ? aref : model;
    if ((cutout || pixel == "dumb") && vertex.size() == prefix.size() + 1 && vertex.starts_with(prefix) &&
        vertex.back() >= '0' && vertex.back() <= '4')
        return {cutout ? Kind::ModelCutout : Kind::Model, static_cast<std::uint32_t>(vertex.back() - '0')};
    return {};
}
}
