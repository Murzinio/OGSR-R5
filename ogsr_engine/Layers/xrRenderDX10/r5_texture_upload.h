// Registers collected level textures with the DX12 backend in one sealed batch, uploads each image
// with its verified hash, and advances the shared animation clock for later lookups.
#pragma once

#include "../../Include/level_texture.h"
#include "../../Include/level_texture_anim.h"

namespace r5
{
// Begins a level texture registration using the image count and the live sampler settings.
bool textureBegin(uint32_t count, const level_texture::Sampler& sampler);
// Uploads one collected image and returns its verified hash on success.
bool textureUpload(const level_texture::Image& image, uint64_t& verifiedHash);
// Seals the registration before native views consume the resident texture table.
bool textureEnd();
// Animated textures: register after textureBegin; textureTime picks the frames every later lookup returns.
bool textureSequence(const level_texture::Animation& animation);
// Hands over the texture animation clock in milliseconds; the next present() applies it before it records.
void textureTime(uint32_t timeMs);
} // namespace r5
