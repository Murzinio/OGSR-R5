// Frozen two-frame validation oracle (64x64) plus draw-grouping counts.
#pragma once
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace renderer_validation {
constexpr unsigned width = 64, height = 64;
using Color = std::array<std::uint8_t, 4>;
enum class Pass { shadow, main, pip };
// One oracle pixel: colour, object id and depth.
struct Pixel { Color color; std::uint32_t id; float depth; };
// Tightly packed 64x64 oracle image, row-major from top-left.
struct Image { std::vector<Pixel> pixels; };
// One pass result: kind, draw/skip order and image.
struct PassResult {
    Pass pass;
    std::vector<unsigned> draws; // Ordered draw identities, including explicit skips.
    std::vector<unsigned> skipped;
    Image image;
};
// One frame result: histories plus per-pass results.
struct FrameResult {
    unsigned frame;
    // Previous frame for the same view; no history is represented by nullopt.
    std::optional<unsigned> main_history, pip_history;
    std::vector<PassResult> passes;
};
// Generates the frozen two-frame oracle, not a general software rasterizer.
FrameResult expected_frame(unsigned frame);
// Empty means success. Images are tightly packed row-major, top-left origin.
std::vector<std::string> compare(const FrameResult& actual);

// One draw's grouping keys: ids, pool/pipeline/depth/texture, indexable flag.
struct DrawState {
    unsigned draw_id, mesh_pool, pipeline, depth_state, texture;
    bool material_indexable;
};
// Grouping totals: draws, batches, material runs.
struct Counts { unsigned draws, batches, material_runs; };
// Counts consecutive compatible runs only. Material runs may ignore texture
// differences only when every draw in the material run is indexable.
Counts grouping(const std::vector<DrawState>& draws);
// Verifies the complete draw sequence as well as the three counts.
std::vector<std::string> compare_grouping(const std::vector<DrawState>& actual,
                                           const std::vector<unsigned>& expected_order,
                                           Counts expected);
}
