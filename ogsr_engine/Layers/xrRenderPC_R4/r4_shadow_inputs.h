#pragma once
#include <d3d11.h>

namespace r4shadow {
// One captured R4 draw call: shaders, bound buffers, state and geometry range.
struct Inputs {
    ID3D11DeviceContext* context;
    ID3D11VertexShader* vs;
    ID3D11PixelShader* ps;
    ID3D11Buffer *vb, *ib, *constants[14];
    ID3D11InputLayout* layout;
    ID3D11DepthStencilView* dsv;
    unsigned stride, count, start;
    int base;
    D3D11_RASTERIZER_DESC raster;
    D3D11_DEPTH_STENCIL_DESC depth;
    UINT stencil;
    D3D11_BLEND_DESC blend;
    FLOAT factor[4];
    UINT mask;
    D3D11_VIEWPORT viewport;
    D3D11_RECT scissor;
};
// Captures one draw for the shadow proof; false when too small or a check fails.
bool record(unsigned id, const Inputs& inputs);
// Marks the probe failed with a logged reason.
void reject(unsigned id, const char* reason);
}
