// Level-load hooks of the shared CPU collection, called by r4_loader.cpp
// only when level_backend::catalogUploads(). Kept in their own unit because the
// DX12 loaders share names with Vulkan's R4 oracle headers.
#pragma once

struct ogf_header;
class dxRender_Visual;
class CRender;

namespace level_collect_load
{
// Starts a level upload; call before feeding visuals.
void begin();
// Registers one visual's geometry references, LOD windows and shader id with the catalog and live bridge; uploads nothing.
void visual(dxRender_Visual* V, u32 index, const ogf_header& H, IReader* chunk);
// Finishes the upload and resolves shader handles; call after the last visual.
void finish(const xr_vector<ref_shader>& shaders);
// Drops uploaded level data; safe to call without a prior begin().
void unload();
// DX12's pinned sun update for an armed view (CalculateInternal). Defined in
// level_collect_render.cpp, next to the lighting bridge.
void updateSun(CRender& renderer);
} // namespace level_collect_load
