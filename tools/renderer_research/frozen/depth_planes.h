// Split packed D24S8 rows into depth and stencil planes (and back).
#pragma once
#include <cstddef>
#include <cstring>

namespace frozen
{
// Extract the depth (3 bytes) or stencil byte of one packed row.
inline void splitDepthStencilRow(const unsigned char* packed, unsigned char* plane, size_t pixels, bool stencil)
{
    for (size_t x = 0; x < pixels; ++x)
        if (stencil) plane[x] = packed[4 * x + 3];
        else std::memcpy(plane + 4 * x, packed + 4 * x, 3);
}
// One component byte from split planes (component 3 is stencil).
inline unsigned char depthStencilByte(const unsigned char* depth, const unsigned char* stencil, size_t pixel, size_t component)
{
    return component == 3 ? stencil[pixel] : depth[4 * pixel + component];
}
}
