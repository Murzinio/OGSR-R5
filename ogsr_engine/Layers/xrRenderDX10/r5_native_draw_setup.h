#pragma once

// The draw setup paths of the frame being recorded (N9 brief I, Include/level_draw_setup.h).
// Recording runs on one thread. Latched once per frame, so every pass of a frame takes the same paths.
// Author: Claude Sonnet 5.6 (claude-sonnet-5-6).

#include "../../Include/level_draw_setup.h"
#include "../../Include/r5_diag_gate.h"

#include <windows.h>
#include <d3d12.h>

#include <cstdint>
#include <cstring>

namespace r5::native
{
// The mask of level_draw_setup bits. All paths on until latchDrawSetup() says otherwise.
inline unsigned gDrawSetup = ~0u;

inline bool drawSetup(unsigned path) noexcept { return (gDrawSetup & path) != 0u; }

inline void latchDrawSetup() noexcept
{
    static const unsigned offByLine = (r5_diag_gate::has("-r5_no_draw_prepare") ? level_draw_setup::kPrepared : 0u) |
        (r5_diag_gate::has("-r5_no_draw_delta") ? level_draw_setup::kDelta : 0u) |
        (r5_diag_gate::has("-r5_no_shadow_constants") ? level_draw_setup::kCasters : 0u) |
        (r5_diag_gate::has("-r5_no_pose_share") ? level_draw_setup::kPose : 0u);
    static const bool cycle = r5_diag_gate::has("-r5_draw_setup_cycle");
    unsigned mask = ~0u;
    if (cycle)
    {
        static const double msPerTick = [] {
            LARGE_INTEGER frequency{};
            QueryPerformanceFrequency(&frequency);
            return frequency.QuadPart > 0 ? 1000.0 / static_cast<double>(frequency.QuadPart) : 0.0;
        }();
        LARGE_INTEGER now{};
        QueryPerformanceCounter(&now);
        mask = level_draw_setup::kCycleMasks[level_draw_setup::segment(static_cast<double>(now.QuadPart) * msPerTick)];
    }
    gDrawSetup = mask & ~offByLine;
}

// What the draws of one run left on the command list, so that the next one sets only what differs.
// With the delta path off every call goes to the list, in the same order.
// Only valid while nothing else records on the list: begin() at the start of each run.
// List is ID3D12GraphicsCommandList; the unit tests pass one that notes the calls.
class DrawState
{
public:
    // splitCasters: casterConstants() sends only the part that changed.
    void begin(bool delta, bool splitCasters = false) noexcept
    {
        *this = DrawState{};
        delta_ = delta;
        split_ = splitCasters;
    }

    // Nothing on the list is known any more; the choice of paths stays.
    void forget() noexcept { begin(delta_, split_); }

    // A new root signature leaves every root argument undefined.
    void forgetRootArguments() noexcept
    {
        std::memset(tables_, 0, sizeof tables_);
        for (Words& words : words_)
            words.count = 0;
        matrixKnown_ = alphaKnown_ = false;
    }

    // The 17 words of a shadow caster at root parameter 0: the matrix, then the alpha threshold.
    template <class List>
    void casterConstants(List* list, const std::uint32_t (&words)[17]) noexcept
    {
        if (!split_)
        {
            list->SetGraphicsRoot32BitConstants(0, 17, words, 0);
            return;
        }
        if (!matrixKnown_ || std::memcmp(matrix_, words, sizeof matrix_) != 0)
        {
            list->SetGraphicsRoot32BitConstants(0, 16, words, 0);
            std::memcpy(matrix_, words, sizeof matrix_);
            matrixKnown_ = true;
        }
        if (!alphaKnown_ || alpha_ != words[16])
        {
            list->SetGraphicsRoot32BitConstant(0, words[16], 16);
            alpha_ = words[16];
            alphaKnown_ = true;
        }
    }

    template <class List>
    void root(List* list, ID3D12RootSignature* root) noexcept
    {
        if (delta_ && root_ == root)
            return;
        list->SetGraphicsRootSignature(root);
        root_ = root;
        forgetRootArguments();
    }

    template <class List>
    void pipeline(List* list, ID3D12PipelineState* pso) noexcept
    {
        if (delta_ && pso_ == pso)
            return;
        list->SetPipelineState(pso);
        pso_ = pso;
    }

    template <class List>
    void table(List* list, UINT parameter, D3D12_GPU_DESCRIPTOR_HANDLE handle) noexcept
    {
        if (delta_ && parameter < kTables)
        {
            if (tables_[parameter] == handle.ptr && handle.ptr != 0)
                return;
            tables_[parameter] = handle.ptr;
        }
        list->SetGraphicsRootDescriptorTable(parameter, handle);
    }

    // Root constants from offset 0, at most kWords of them.
    template <class List>
    void constants(List* list, UINT parameter, UINT count, const void* data) noexcept
    {
        if (delta_ && count <= kWords)
        {
            Words* words = slot(parameter);
            if (words != nullptr)
            {
                if (words->count == count && std::memcmp(words->data, data, count * 4u) == 0)
                    return;
                words->parameter = parameter;
                words->count = count;
                std::memcpy(words->data, data, count * 4u);
            }
        }
        list->SetGraphicsRoot32BitConstants(parameter, count, data, 0);
    }

    // Slots 0 and, with count 2, 1.
    template <class List>
    void vertexBuffers(List* list, UINT count, const D3D12_VERTEX_BUFFER_VIEW* views) noexcept
    {
        if (delta_)
        {
            if (count <= vbKnown_ && std::memcmp(vb_, views, count * sizeof *views) == 0)
                return;
            std::memcpy(vb_, views, count * sizeof *views);
            if (count > vbKnown_)
                vbKnown_ = count;
        }
        list->IASetVertexBuffers(0, count, views);
    }

    template <class List>
    void indexBuffer(List* list, const D3D12_INDEX_BUFFER_VIEW& view) noexcept
    {
        if (delta_)
        {
            if (ibKnown_ && std::memcmp(&ib_, &view, sizeof view) == 0)
                return;
            ib_ = view;
            ibKnown_ = true;
        }
        list->IASetIndexBuffer(&view);
    }

private:
    static constexpr UINT kTables = 21; // the largest root signature here (surface with tree wind)
    static constexpr UINT kWords = 12;
    struct Words
    {
        UINT parameter = 0, count = 0;
        std::uint32_t data[kWords]{};
    };

    // The record of one constants parameter, or a free one; null when both hold others.
    Words* slot(UINT parameter) noexcept
    {
        Words* free = nullptr;
        for (Words& words : words_)
        {
            if (words.count != 0 && words.parameter == parameter)
                return &words;
            if (words.count == 0 && free == nullptr)
                free = &words;
        }
        return free;
    }

    bool delta_ = false;
    bool split_ = false;
    bool matrixKnown_ = false, alphaKnown_ = false;
    std::uint32_t matrix_[16]{};
    std::uint32_t alpha_ = 0;
    ID3D12RootSignature* root_ = nullptr;
    ID3D12PipelineState* pso_ = nullptr;
    UINT64 tables_[kTables]{};
    Words words_[2]{};
    D3D12_VERTEX_BUFFER_VIEW vb_[2]{};
    UINT vbKnown_ = 0;
    D3D12_INDEX_BUFFER_VIEW ib_{};
    bool ibKnown_ = false;
};
} // namespace r5::native
