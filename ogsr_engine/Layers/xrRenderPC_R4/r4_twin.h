#pragma once
class CBackend;

// Release diagnostic, authored by GPT-6.1 Terra. The caller selects -r4_twin
// frames and calls begin once per context/scope, after the original attachments
// are bound. Before each original draw call bind, issue the twin draw only if
// it returns true, then restore and issue the original draw. No backend state may change between those calls.
// seal ends recording; compare runs on the controlling thread after deferred
// command-list submission, before the original attachments are modified.
// Contexts are independently owned; do not reuse one until compare finishes.
// Copies cover entire resources; comparison covers the selected view subresource
// and raw logical pixels (including stencil, excluding row-pitch padding).
// Single-sample 2D views and a limited set of uncompressed formats are supported.
// This stalls the GPU and does not isolate shader side effects or input hazards.
// -r4_twin_fault clears cloned depth before comparison as a negative control.
// -r4_marker counts RGBA (17,103,229,191) in format 28 RT1 readbacks.
// R4MARK: frame view original-count twin-count.
// R4TWIN diff: frame view role width height resource-format draws differing-pixels
// first-x first-y; equal images report 0 0. Failures use R4TWIN error.
namespace r4twin {
// Opens a twin capture for context on frame (pip view, cascade); call once after the original attachments are bound.
void begin(unsigned context, unsigned frame, bool pip, int cascade);
// Mirrors the next original draw into the twin attachments; true means issue the twin draw now.
bool bind(CBackend& cmd);
// Restores the original attachments on context after the twin draw.
void restore(unsigned context);
// Ends recording on context; the twin attachments must stay alive until compare.
void seal(unsigned context);
// Compares twin vs original on context and reports R4TWIN diff or error.
void compare(unsigned context);
}

// Independent final-colour diagnostic. Only immediate draws to the exact base
// RTV are mirrored; non-draw writes and shader side effects are not replayed.
// Single-sample 2D, typed RGBA/BGRA 8-bit targets, no MRT, DSV or OM UAVs.
// Full logical pixels are compared after flash; Map stalls the GPU. Copy and
// draw failures without HRESULT require the D3D debug layer/device checks.
namespace r4final {
// Opens a final-colour capture of the exact base RTV on frame.
void begin(CBackend& cmd, ID3D11RenderTargetView* base, unsigned frame);
// Mirrors the next immediate draw into the twin target; true means issue the twin draw now.
bool bind(CBackend& cmd);
// Restores the base RTV after the twin draw.
void restore();
// Compares twin vs base pixels and reports an R4FINAL diff or error line.
void compare();
// Drops the capture state; the next begin re-arms.
void reset();
}

namespace r4shadow {
// Opens a sun-depth proof probe for context on frame (pip view); needs OGSR_VK_SHADOW=1 with vkproof and frozen active.
void begin(unsigned context, unsigned frame, bool pip);
// True while context holds an armed probe waiting for its draw.
bool wanted(unsigned context);
// Records the draw's depth-buffer proof when it qualifies (large dumb-stage depth-only draw); false skips or rejects.
bool before(CBackend&, ID3D11Buffer* vb, ID3D11Buffer* ib, unsigned stride, ID3D11VertexShader* vs,
            ID3D11PixelShader* ps, unsigned count, unsigned start, int base);
// Copies the post-draw depth target; the draw must have been recorded by before.
void after(unsigned context, ID3D11DeviceContext*);
// Compares pre/post depth, writes the proof files and reports R4SHADOW ok or error; ends the probe.
void finish(unsigned context, ID3D11DeviceContext*);
}
