#pragma once
// R4 registry and hooks for the opt-in -r4_level_inventory diagnostic
// (https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/DX12_NATIVE_PLAN.md N0/N2). The portable types (element types and usages,
// vertex layouts, buffer references, visual metadata, geometry selection) live in
// Include/level_geometry.h; they are re-exported here into r4level:: below so existing
// consumers keep compiling. No D3D/DXGI/Vulkan type appears in either header; only the
// loader (r4_loader.cpp) translates API vertex declarations into this form.
// Needs -r4_draw_capture -r4_stationary -r4_snapshot -r4_level_inventory (exact
// switches); otherwise every function below is a no-op and `active` stays false.
// Identity: a visual's stable index is its chunk index in the level's visuals chunk
// (CRender::Visuals); buffer ids are the container indices inside level.geom
// (normal set) and level.geomX (alternate set). Neither depends on encounter order.
// Threading: registration runs on the loading thread; select() is called from the
// render thread of its context (immediate or one deferred context) and writes only
// that context's capture state. Registry is read-only while a frame is captured.
// Pointers passed to visual() are lookup keys only: never dereferenced or exported.
// Output prefix is LEVELINV (see r4_draw_capture.cpp / r4_casters.cpp); the R4DRAW
// and R4CAST line formats are unchanged. Implementation: Claude Sonnet 5.5.
#include <cstddef>
#include <cstdint>
#include "../../Include/level_geometry.h"

namespace r4level {
// Compatibility re-exports of the portable types and names (no using-directive).
using level_geometry::unknown;
using level_geometry::maxElements;
using level_geometry::ElementType;
using level_geometry::TypeUnknown;
using level_geometry::Float1;
using level_geometry::Float2;
using level_geometry::Float3;
using level_geometry::Float4;
using level_geometry::Color4x8;
using level_geometry::UByte4;
using level_geometry::Short2;
using level_geometry::Short4;
using level_geometry::UByte4N;
using level_geometry::Short2N;
using level_geometry::Short4N;
using level_geometry::UShort2N;
using level_geometry::UShort4N;
using level_geometry::UDec3;
using level_geometry::Dec3N;
using level_geometry::Float16x2;
using level_geometry::Float16x4;
using level_geometry::ElementUsage;
using level_geometry::UsageUnknown;
using level_geometry::Position;
using level_geometry::BlendWeight;
using level_geometry::BlendIndices;
using level_geometry::Normal;
using level_geometry::PointSize;
using level_geometry::TexCoord;
using level_geometry::Tangent;
using level_geometry::Binormal;
using level_geometry::TessFactor;
using level_geometry::PositionT;
using level_geometry::Color;
using level_geometry::Fog;
using level_geometry::Depth;
using level_geometry::Sample;
using level_geometry::typeName;
using level_geometry::usageName;
using level_geometry::Element;
using level_geometry::VertexLayout;
using level_geometry::GeometryRef;
using level_geometry::VisualMeta;
using level_geometry::GeomSet;
using level_geometry::Selection;

extern bool active; // true only with -r4_level_inventory (and its prerequisites) in force

// True when the diagnostic is requested and valid. Safe to call at load time.
bool enabled();
// Loader adapter. Counts are reset by unload(); set indexes with alternate=false/true.
// Declares how many vertex buffers the load will register in the normal (alternate=false) or X (true) set.
void beginVertexBuffers(bool alternate, uint32_t count);
// Declares how many index buffers the load will register in the normal or X set.
void beginIndexBuffers(bool alternate, uint32_t count);
// Registers vertex buffer id with its portable layout in the normal or X set.
void vertexBuffer(bool alternate, uint32_t id, const VertexLayout& layout);
// Registers index buffer id with its index count in the normal or X set.
void indexBuffer(bool alternate, uint32_t id, uint32_t indexCount);
// Registers level shader id with its debug name.
void shader(uint32_t id, const char* name);
// Registers a level visual's metadata under its render key.
void visual(const void* key, const VisualMeta& meta);
// Drops all registered buffers, shaders and visuals; counts restart at the next load.
void unload();
// Called by a visual's Render for the context that is drawing it.
void select(unsigned contextId, const Selection& s);
// Capture-side helpers (used by r4_draw_capture.cpp and r4_casters.cpp, main thread).
// Looks up a visual's metadata by render key; null when never registered.
const VisualMeta* find(const void* key);
void beginBlock(const char* kind, unsigned frame);   // prints "LEVELINV begin <kind> <frame> <visuals>"
// Writes the fields after the caller's own prefix: level type shader set vb ib baseV startI count
// lod lodCount winOffset winVerts winTris range; "-" = unknown, range = ok|bad|unk.
void describe(char* buf, size_t n, const void* visual, const Selection& sel, unsigned baseV, unsigned startI, unsigned count);
// Prints the block end line with the shaders-used and buffer counts for the block; draw blocks also report buffers.
void endBlock(const char* kind, unsigned frame, unsigned count); // shaders used, buffers (draw only), end line
}
