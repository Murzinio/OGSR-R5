// N9 brief I: the draw setup paths. Needs R5 DX12 headers (side.h). By claude-sonnet-5-6.
#include "side.h"
#if R5T_DX12
#include "mini_test.h"

#include "../ogsr_engine/Include/level_pose_share.h"
#include "../ogsr_engine/Include/level_surface_forms.h"
#include "../ogsr_engine/Layers/xrRenderDX10/r5_native_draw_setup.h"

#include <new>
#include <string>
#include <vector>

namespace
{
// Notes which calls reached the command list.
struct Calls
{
    std::string log;
    void SetGraphicsRootSignature(ID3D12RootSignature*) { log += "root "; }
    void SetPipelineState(ID3D12PipelineState*) { log += "pso "; }
    void SetGraphicsRootDescriptorTable(UINT p, D3D12_GPU_DESCRIPTOR_HANDLE) { log += "table" + std::to_string(p) + " "; }
    void SetGraphicsRoot32BitConstants(UINT p, UINT n, const void*, UINT) { log += "words" + std::to_string(p) + "x" + std::to_string(n) + " "; }
    void SetGraphicsRoot32BitConstant(UINT p, UINT, UINT offset) { log += "word" + std::to_string(p) + "@" + std::to_string(offset) + " "; }
    void IASetVertexBuffers(UINT, UINT n, const D3D12_VERTEX_BUFFER_VIEW*) { log += "vb" + std::to_string(n) + " "; }
    void IASetIndexBuffer(const D3D12_INDEX_BUFFER_VIEW*) { log += "ib "; }
    std::string take() { std::string out; out.swap(log); return out; }
};

ID3D12RootSignature* rootOf(int n) { return reinterpret_cast<ID3D12RootSignature*>(static_cast<std::uintptr_t>(n * 16)); }
ID3D12PipelineState* psoOf(int n) { return reinterpret_cast<ID3D12PipelineState*>(static_cast<std::uintptr_t>(n * 16)); }

// The state calls of one draw, the same for every draw unless a value differs.
void draw(r5::native::DrawState& state, Calls& list, int pso, UINT64 table, float word)
{
    state.root(&list, rootOf(1));
    state.pipeline(&list, psoOf(pso));
    state.table(&list, 3, {table});
    const float words[4]{word, 0, 0, 0};
    state.constants(&list, 5, 4, words);
    const D3D12_VERTEX_BUFFER_VIEW vb{100, 64, 32};
    state.vertexBuffers(&list, 1, &vb);
    state.indexBuffer(&list, {200, 12, DXGI_FORMAT_R16_UINT});
}
} // namespace

TEST(DrawSetup, OffSendsEveryCall)
{
    r5::native::DrawState state;
    state.begin(false);
    Calls list;
    const std::string every = "root pso table3 words5x4 vb1 ib ";
    draw(state, list, 1, 7, 1.f);
    CHECK_EQ(list.take(), every);
    draw(state, list, 1, 7, 1.f);
    CHECK_EQ(list.take(), every);
}

TEST(DrawSetup, DeltaSendsOnlyWhatDiffers)
{
    r5::native::DrawState state;
    state.begin(true);
    Calls list;
    draw(state, list, 1, 7, 1.f);
    CHECK_EQ(list.take(), std::string("root pso table3 words5x4 vb1 ib "));
    draw(state, list, 1, 7, 1.f);
    CHECK_EQ(list.take(), std::string(""));
    draw(state, list, 2, 8, 1.f);
    CHECK_EQ(list.take(), std::string("pso table3 "));
    draw(state, list, 2, 8, 2.f);
    CHECK_EQ(list.take(), std::string("words5x4 "));
    state.forget(); // another pass recorded on the list
    draw(state, list, 2, 8, 2.f);
    CHECK_EQ(list.take(), std::string("root pso table3 words5x4 vb1 ib "));
}

// A new root signature leaves the root arguments undefined; the input assembler keeps its buffers.
TEST(DrawSetup, AnotherRootDropsTheRootArguments)
{
    r5::native::DrawState state;
    state.begin(true);
    Calls list;
    draw(state, list, 1, 7, 1.f);
    list.take();
    state.root(&list, rootOf(2));
    state.table(&list, 3, {7});
    CHECK_EQ(list.take(), std::string("root table3 "));
    state.forgetRootArguments();
    state.table(&list, 3, {7});
    const D3D12_VERTEX_BUFFER_VIEW vb{100, 64, 32};
    state.vertexBuffers(&list, 1, &vb);
    CHECK_EQ(list.take(), std::string("table3 "));
}

// Two buffers after one: both are set; one after two of the same first one: nothing.
TEST(DrawSetup, SecondVertexBuffer)
{
    r5::native::DrawState state;
    state.begin(true);
    Calls list;
    const D3D12_VERTEX_BUFFER_VIEW views[2]{{100, 64, 32}, {300, 64, 64}};
    state.vertexBuffers(&list, 1, views);
    state.vertexBuffers(&list, 2, views);
    CHECK_EQ(list.take(), std::string("vb1 vb2 "));
    state.vertexBuffers(&list, 1, views);
    state.vertexBuffers(&list, 2, views);
    CHECK_EQ(list.take(), std::string(""));
}

TEST(DrawSetup, CasterMatrixAndThresholdSeparately)
{
    std::uint32_t words[17]{};
    r5::native::DrawState state;
    Calls list;
    state.begin(true, false);
    state.casterConstants(&list, words);
    state.casterConstants(&list, words);
    CHECK_EQ(list.take(), std::string("words0x17 words0x17 "));
    state.begin(true, true);
    state.casterConstants(&list, words);
    CHECK_EQ(list.take(), std::string("words0x16 word0@16 "));
    state.casterConstants(&list, words);
    CHECK_EQ(list.take(), std::string(""));
    words[16] = 5;
    state.casterConstants(&list, words);
    CHECK_EQ(list.take(), std::string("word0@16 "));
    words[12] = 1;
    state.casterConstants(&list, words);
    CHECK_EQ(list.take(), std::string("words0x16 "));
    state.forgetRootArguments();
    state.casterConstants(&list, words);
    CHECK_EQ(list.take(), std::string("words0x16 word0@16 "));
}

// A pose serves every draw whose bones it begins with, whichever of them came first.
TEST(PoseShare, PrefixServesShorterDraws)
{
    level_pose_share::Index<int> index;
    const char longPose[96]{1, 2, 3};
    const char history[96]{4, 5};
    index.add(9, longPose, history, 96, 1);
    CHECK(index.find(9, longPose, history, 96) != nullptr);
    CHECK(index.find(9, longPose, history, 48) != nullptr);
    CHECK(index.find(9, longPose, nullptr, 48) != nullptr); // a shadow draw
    CHECK(index.find(8, longPose, history, 48) == nullptr);  // another skeleton
    CHECK(index.find(9, history, history, 48) == nullptr);   // another pose
    CHECK(index.find(9, longPose, longPose, 48) == nullptr); // another history
}

TEST(PoseShare, LongerAndHistoryNeedTheirOwnBlock)
{
    level_pose_share::Index<int> index;
    const char pose[96]{1, 2, 3};
    index.add(9, pose, nullptr, 48, 1); // a shadow draw with few bones came first
    CHECK(index.find(9, pose, nullptr, 96) == nullptr);
    CHECK(index.find(9, pose, pose, 48) == nullptr);
    index.add(9, pose, nullptr, 96, 2);
    const int* found = index.find(9, pose, nullptr, 96);
    CHECK(found != nullptr && *found == 2);
    index.clear();
    CHECK(index.find(9, pose, nullptr, 48) == nullptr);
    CHECK_EQ(index.size(), 0u);
}

TEST(PoseShare, LongestOfEverySkeleton)
{
    struct Draw
    {
        std::uint32_t object;
        std::uint64_t model;
        std::size_t bones;
    };
    const std::vector<Draw> draws{{1, 5, 10}, {1, 5, 30}, {2, 5, 7}, {1, 5, 20}, {3, 6, 0}};
    auto longest = level_pose_share::longest(draws, 0, draws.size(), [](const Draw& d) { return d.bones; });
    std::sort(longest.begin(), longest.end());
    CHECK_EQ(longest.size(), 2u);
    CHECK_EQ(longest[0], 1u);
    CHECK_EQ(longest[1], 2u);
    const auto tail = level_pose_share::longest(draws, 3, draws.size(), [](const Draw& d) { return d.bones; });
    CHECK_EQ(tail.size(), 1u);
    CHECK_EQ(tail[0], 3u);
}
// An index that is full remembers no more; the blocks written ahead still serve their draws, and every
// other draw writes its own block once: never twice.
TEST(PoseShare, SaturationUploadsEveryPoseOnce)
{
    struct Draw
    {
        std::uint32_t object;
        std::uint64_t model;
        std::size_t bones;
    };
    using Index = level_pose_share::Index<int>;
    std::vector<Draw> draws;
    for (std::uint32_t i = 0; i < Index::kMaxEntries + 1; ++i)
        draws.push_back({i, 5, 1});

    Index index;
    int uploads = 0;
    // The arena's rule: bind a remembered block, else write one while the index has room.
    const auto shared = [&](std::size_t i, int& slice) {
        if (const int* found = index.find(draws[i].object, &draws[i].object, nullptr, 4))
        {
            slice = *found;
            return true;
        }
        if (index.full())
            return false;
        slice = ++uploads;
        index.add(draws[i].object, &draws[i].object, nullptr, 4, slice);
        return true;
    };
    const auto bones = [](const Draw& d) { return d.bones; };
    for (int pass = 0; pass < 2; ++pass) // a second shadow cascade
    {
        level_pose_share::Primed<int> primed;
        primed.plan(draws, 0, draws.size(), bones, shared);
        const int before = uploads;
        int own = 0;
        for (std::size_t i = 0; i < draws.size(); ++i)
        {
            int slice = 0;
            if (primed.of(i) == nullptr && !shared(i, slice))
                ++own; // written as without sharing
        }
        CHECK_EQ(uploads, before); // the draws upload no primed or remembered pose again
        CHECK_EQ(own, 1);
    }
    CHECK_EQ(uploads, static_cast<int>(Index::kMaxEntries));
}

// A block that the index could not remember still serves the draw it was written for, and a failed plan
// leaves the draws to themselves.
TEST(PoseShare, PrimedBlocksAreKeptAndPlanningNeverFails)
{
    struct Draw
    {
        std::uint32_t object;
        std::uint64_t model;
        std::size_t bones;
    };
    const std::vector<Draw> draws{{1, 5, 10}, {2, 5, 7}, {1, 5, 30}, {3, 5, 0}};
    level_pose_share::Primed<int> primed;
    primed.plan(draws, 0, draws.size(), [](const Draw& d) { return d.bones; },
        [](std::size_t i, int& slice) {
            slice = 100 + static_cast<int>(i);
            return i != 1; // the second upload fails
        });
    CHECK(primed.of(2) != nullptr && *primed.of(2) == 102);
    CHECK(primed.of(0) == nullptr && primed.of(1) == nullptr && primed.of(3) == nullptr);
    primed.plan(draws, 0, draws.size(), [](const Draw&) -> std::size_t { throw std::bad_alloc(); },
        [](std::size_t, int&) { return true; });
    CHECK(primed.of(2) == nullptr);
}

TEST(SurfaceForms, OnlyTheFormsTheSwitchesNeed)
{
    using namespace level_surface;
    constexpr auto bit = [](unsigned form) { return 1u << (form - 1u); };
    static_assert(wantedForms(false, false) == 0u);
    static_assert(wantedForms(true, false) == bit(kOpaqueForm));
    static_assert(wantedForms(false, true) == bit(kModeForm));
    static_assert(wantedForms(true, true) == (bit(kModeForm) | bit(kOpaqueForm | kModeForm)));

    Forms forms;
    std::string built;
    const auto build = [&](unsigned form) { built += std::to_string(form); return true; };
    forms.ensure(wantedForms(false, false), build);
    CHECK_EQ(built, std::string());
    CHECK_EQ(forms.choose(kModeForm), 0u);
    forms.ensure(wantedForms(true, false), build);
    forms.ensure(wantedForms(true, false), build);
    CHECK_EQ(built, std::string("1"));
    CHECK_EQ(forms.choose(kOpaqueForm), kOpaqueForm);
    forms.ensure(wantedForms(true, true), build); // switched on while the game runs
    CHECK_EQ(built, std::string("123"));
}

TEST(SurfaceForms, AFailedFormLeavesTheOriginalAndIsNotTriedAgain)
{
    using namespace level_surface;
    Forms forms;
    int calls = 0;
    const auto failing = [&](unsigned form) -> bool {
        ++calls;
        if (form == kOpaqueForm)
            throw std::bad_alloc();
        return form != kModeForm;
    };
    forms.ensure(7u, failing);
    forms.ensure(7u, failing);
    CHECK_EQ(calls, 3);
    CHECK_EQ(forms.choose(kOpaqueForm), 0u);
    CHECK_EQ(forms.choose(kModeForm), 0u);
    CHECK_EQ(forms.choose(kOpaqueForm | kModeForm), kOpaqueForm | kModeForm);
    CHECK_EQ(forms.choose(0u), 0u);
    forms.reset();
    CHECK_EQ(forms.choose(kOpaqueForm | kModeForm), 0u);
    forms.ensure(7u, [](unsigned) { return true; });
    CHECK_EQ(forms.choose(kModeForm), kModeForm);
}
#endif
