#pragma once

// What the recorders do differently under the performance fixes of N9 brief I. Every fix is on unless
// its name is off (Include/r5_fix_switches.h: draw_prepare, draw_delta, pose_share, opaque_ps,
// mode_samples).
// Author: Claude Sonnet 5.6 (claude-sonnet-5-6).

#include "../../Include/r5_fix_switches.h"

#include <windows.h>
#include <d3d12.h>

#include <cstdint>
#include <cstring>

namespace r5::native
{
// True unless the fix is switched off for the view being recorded.
inline bool fixOn(r5_fix_switches::Fix fix) noexcept { return !r5_fix_switches::off(fix); }

// What the draws of one run left on the command list, so that the next one sets only what differs.
// With the delta path off every call goes to the list, in the same order.
// Only valid while nothing else records on the list: begin() at the start of each run.
// List is ID3D12GraphicsCommandList; the unit tests pass one that notes the calls.
class DrawState
{
public:
    void begin(bool delta) noexcept
    {
        *this = DrawState{};
        delta_ = delta;
    }

    // Nothing on the list is known any more; the choice of path stays.
    void forget() noexcept { begin(delta_); }

    // A new root signature leaves every root argument undefined.
    void forgetRootArguments() noexcept
    {
        std::memset(tables_, 0, sizeof tables_);
        for (Words& words : words_)
            words.count = 0;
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
