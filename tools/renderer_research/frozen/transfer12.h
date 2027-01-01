// D3D12 transfers for frozen draws: texture uploads, output readback
// and the colour/velocity comparisons in compare().
#pragma once

#include "format.h"
#include <d3d12.h>
#include <wrl/client.h>
#include <string>
#include <vector>

namespace frozen
{
using Gpu = Microsoft::WRL::ComPtr<ID3D12Resource>;
// Per-draw D3D12 transfers: uploads kept alive, outputs read back and compared.
struct Transfers
{
    ID3D12Device* device;
    ID3D12GraphicsCommandList* list;
    std::vector<Gpu> keep;
    // Upload one texture; the resource is kept alive until retirement.
    Gpu upload(const Texture&, D3D12_RESOURCE_FLAGS flags, D3D12_RESOURCE_STATES finalState);
    // Queue one output's readback against its before/after textures.
    void readback(ID3D12Resource*, D3D12_RESOURCE_STATES current, const Texture& before, const Texture& after, const std::string& name);
    // Compare all read-back outputs (colour/velocity gates; throws on failure).
    void compare(bool stationaryVelocity = false, std::vector<unsigned char>* previousVelocity = nullptr,
        bool movingVelocity = false, const Draw* linkedColour = nullptr);

    // One read-back output: GPU buffer, textures, name and footprints.
    struct Output
    {
        Gpu buffer;
        Texture before, after;
        std::string name;
        std::vector<D3D12_PLACED_SUBRESOURCE_FOOTPRINT> footprints;
        std::vector<UINT> rows;
        std::vector<UINT64> rowBytes;
        UINT64 size{};
    };
    std::vector<Output> outputs;
};
}
