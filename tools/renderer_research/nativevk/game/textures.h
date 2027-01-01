#pragma once

#include <vulkan/vulkan.h>

#include <cstdint>
#include <memory>

#if __has_include("../../../../ogsr_engine/Include/level_texture.h")
#include "../../../../ogsr_engine/Include/level_texture.h"
#include "../../../../ogsr_engine/Include/vk_image_pool.h"
#else
#include "level_texture.h"
#include "vk_image_pool.h"
#endif

namespace gamevk
{

// What one uploaded image holds. Two sets may share an entry only when all of it
// matches: equal bytes with another size or format are another image.
struct ImageKey
{
    uint64_t hash = 0, bytes = 0; // FNV-1a 64 and count of the tightly packed bytes
    uint32_t width = 0, height = 0, format = 0, levels = 0;
    bool operator==(const ImageKey&) const = default;
};

// Where the uploads of one set spent their time, summed over its upload calls
// (shared entries are not uploads). The readback type is the last allocation's.
struct TextureStats
{
    uint32_t images = 0;
    uint64_t bytes = 0;
    double copyMs = 0;   // source rows into the staging buffer, with its flush
    double submitMs = 0; // queue submit and fence wait
    double verifyMs = 0; // invalidate, compare and hash of the readback
    double totalMs = 0;  // whole upload call
    uint32_t readbackType = 0;
    VkMemoryPropertyFlags readbackFlags = 0;
};

using TexturePool = vk_image_pool::Pool<ImageKey>;

// Per-level immutable texture set. Uploads are synchronous and verified before
// seal(); no image or sampler is visible through the public API before the
// complete dense id range [0, count) has been uploaded and sealed.
class Textures
{
public:
    // verify off: upload() skips readback and comparison but still returns the source hash.
    Textures(VkPhysicalDevice physical, VkDevice device, VkQueue queue, uint32_t family,
        uint32_t count, const level_texture::Sampler& sampler, bool verify = true);
    // Releases the set after queue idle; samplers die here, but images shared with another set or the pool stay alive.
    ~Textures();

    Textures(const Textures&) = delete;
    Textures& operator=(const Textures&) = delete;
    Textures(Textures&&) = delete;
    Textures& operator=(Textures&&) = delete;

    // Uploads one image at the next dense id and returns its source byte hash.
    // Verification also compares the readback bytes and hash when enabled.
    uint64_t upload(const level_texture::Image& image);
    // A six-face cube in the same id space; view(id) is then a CUBE view. Each
    // mip's data holds the faces +X -X +Y -Y +Z -Z, slicePitch bytes apart
    // (level_reflection::Cube's mip-major layout). Returns the source FNV-1a 64;
    // verification also compares the readback when enabled.
    uint64_t uploadCube(const level_texture::Image& cube);
    // Places an entry already uploaded to another set of this device at id, the
    // next dense id. False when the other set holds no entry with this key. The
    // image lives until the last set holding it is destroyed.
    bool share(uint32_t id, const Textures& other, const ImageKey& key);
    // The same from the level's retained images, and the way into them: every
    // entry of this set is added, or becomes the most recently used.
    bool share(uint32_t id, const TexturePool& pool, const ImageKey& key);
    // Adds every entry to the pool, or refreshes it; shared entries stay alive.
    void retain(TexturePool& pool) const;
    // Freezes the dense id range; views and samplers become visible.
    void seal();
    // Upload time and byte totals of this set, summed over upload calls.
    TextureStats stats() const;
    // The sealed image view for an uploaded id.
    VkImageView view(uint32_t id) const;
    // The level sampler the set was created with.
    VkSampler sampler() const;
    // What sampler() was created with.
    const VkSamplerCreateInfo& samplerInfo() const;
    // sampler() with clamped addressing (R4's oClamp particle sprites).
    // Created with the set and available after seal().
    VkSampler clampedSampler() const;

private:
    struct State;
    std::unique_ptr<State> state_;
};

} // namespace gamevk