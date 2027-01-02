// Needs R5 DX12 headers or sources (side.h); empty on a tree without them. Gate by claude-sonnet-5-6.
#include "side.h"
#if R5T_DX12
#include "mini_test.h"

#include "../ogsr_engine/Layers/xrRenderDX10/r5_native_arena.h"

#include <cstring>
#include <dxgi1_4.h>

#pragma comment(lib, "d3d12.lib")
#pragma comment(lib, "dxgi.lib")

// A frame larger than the first page grows instead of failing (the GA rain
// route died at 16 MiB). Uses the WARP device.
// Allocations beyond the first WARP upload page grow the arena, and retired pages are reused.
TEST(NativeArena, OverflowGrowsInsteadOfFailing)
{
    using Microsoft::WRL::ComPtr;
    ComPtr<IDXGIFactory4> factory;
    ComPtr<IDXGIAdapter> warp;
    ComPtr<ID3D12Device> device;
    CHECK(SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&factory))));
    CHECK(SUCCEEDED(factory->EnumWarpAdapter(IID_PPV_ARGS(&warp))));
    CHECK(SUCCEEDED(D3D12CreateDevice(warp.Get(), D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&device))));
    if (!device)
        return;

    r5::native::FrameArena arena;
    CHECK(SUCCEEDED(arena.init(device.Get(), 64 * 1024, 4)));
    for (int frame = 1; frame <= 2; ++frame)
    {
        CHECK(SUCCEEDED(arena.begin(static_cast<UINT64>(frame - 1))));
        D3D12_GPU_VIRTUAL_ADDRESS previous = 0;
        for (int draw = 0; draw < 40; ++draw) // 480 KiB into a 64 KiB page
        {
            r5::native::UploadSlice slice{};
            const HRESULT hr = arena.upload(12288, 256, slice);
            CHECK(SUCCEEDED(hr));
            if (FAILED(hr))
                return;
            slice.cpu[12287] = 1;
            CHECK(slice.gpu != previous && slice.offset + slice.size <= 64 * 1024);
            previous = slice.gpu;
        }
        CHECK(arena.usedBytes() >= 40 * 12288);
        CHECK_EQ(arena.pageCount(), 8u); // the second frame reuses the pages
        CHECK(SUCCEEDED(arena.seal(static_cast<UINT64>(frame))));
    }

    // The bound stays: past 16 pages it still reports out of memory.
    CHECK(SUCCEEDED(arena.begin(2)));
    HRESULT last = S_OK;
    for (int draw = 0; draw < 200 && SUCCEEDED(last); ++draw)
    {
        r5::native::UploadSlice slice{};
        last = arena.upload(12288, 256, slice);
    }
    CHECK_EQ(last, E_OUTOFMEMORY);
}

// One block per pose and frame: shorter submeshes and the shadow draws bind the camera's block,
// padded with zeros past the longest palette; the next frame writes it again.
TEST(NativeArena, PoseBlocksAreShared)
{
    using Microsoft::WRL::ComPtr;
    ComPtr<IDXGIFactory4> factory;
    ComPtr<IDXGIAdapter> warp;
    ComPtr<ID3D12Device> device;
    CHECK(SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&factory))));
    CHECK(SUCCEEDED(factory->EnumWarpAdapter(IID_PPV_ARGS(&warp))));
    CHECK(SUCCEEDED(D3D12CreateDevice(warp.Get(), D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&device))));
    if (!device)
        return;

    r5::native::FrameArena arena;
    CHECK(SUCCEEDED(arena.init(device.Get(), 64 * 1024, 4)));
    CHECK(SUCCEEDED(arena.begin(0)));
    unsigned char current[96];
    unsigned char previous[96];
    for (int i = 0; i < 96; ++i)
    {
        current[i] = static_cast<unsigned char>(i + 1);
        previous[i] = static_cast<unsigned char>(200 - i);
    }
    constexpr std::size_t block = r5::native::FrameArena::kPoseBlock;
    r5::native::UploadSlice camera{};
    r5::native::UploadSlice shorter{};
    r5::native::UploadSlice shadow{};
    CHECK(SUCCEEDED(arena.pose(7, current, previous, 96, camera)));
    CHECK(camera.size == 2 * block && (camera.gpu & 255u) == 0);
    CHECK(std::memcmp(camera.cpu, current, 96) == 0 && camera.cpu[96] == 0);
    CHECK(std::memcmp(camera.cpu + block, previous, 96) == 0 && camera.cpu[block + 96] == 0);
    CHECK(SUCCEEDED(arena.pose(7, current, previous, 48, shorter)));
    CHECK(SUCCEEDED(arena.pose(7, current, nullptr, 48, shadow)));
    CHECK(shorter.gpu == camera.gpu && shadow.gpu == camera.gpu);
    CHECK_EQ(arena.usedBytes(), 2 * block);
    CHECK(arena.pose(7, current, nullptr, block + 48, shadow) == E_INVALIDARG);
    CHECK(SUCCEEDED(arena.seal(1)));
    CHECK(SUCCEEDED(arena.begin(1)));
    CHECK(SUCCEEDED(arena.pose(7, current, nullptr, 96, shadow)));
    CHECK(shadow.size == block);
    CHECK_EQ(arena.usedBytes(), block);
}

// A full pose index writes nothing and says so (S_FALSE), so that the draw writes its block as without
// sharing; remembered poses are still bound.
TEST(NativeArena, PoseIndexFullWritesNothing)
{
    using Microsoft::WRL::ComPtr;
    ComPtr<IDXGIFactory4> factory;
    ComPtr<IDXGIAdapter> warp;
    ComPtr<ID3D12Device> device;
    CHECK(SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&factory))));
    CHECK(SUCCEEDED(factory->EnumWarpAdapter(IID_PPV_ARGS(&warp))));
    CHECK(SUCCEEDED(D3D12CreateDevice(warp.Get(), D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&device))));
    if (!device)
        return;

    constexpr std::uint32_t entries =
        static_cast<std::uint32_t>(level_pose_share::Index<r5::native::UploadSlice>::kMaxEntries);
    r5::native::FrameArena arena;
    CHECK(SUCCEEDED(arena.init(device.Get(), 1024 * 1024, 4))); // 16 pages hold the blocks
    CHECK(SUCCEEDED(arena.begin(0)));
    r5::native::UploadSlice slice{};
    for (std::uint32_t i = 0; i < entries; ++i)
        if (arena.pose(i, &i, nullptr, sizeof i, slice) != S_OK)
        {
            CHECK(false);
            return;
        }
    const auto used = arena.usedBytes();
    const std::uint32_t next = entries;
    CHECK(arena.pose(next, &next, nullptr, sizeof next, slice) == S_FALSE);
    CHECK_EQ(arena.usedBytes(), used);
    const std::uint32_t first = 0;
    CHECK(arena.pose(first, &first, nullptr, sizeof first, slice) == S_OK);
    CHECK_EQ(arena.usedBytes(), used);
}

// Equal camera poses under many skeleton ids take one block, as without sharing, so that sharing by
// skeleton never needs more of the arena than writing by content does.
TEST(NativeArena, EqualPosesUnderManyIdsTakeOneBlock)
{
    using Microsoft::WRL::ComPtr;
    ComPtr<IDXGIFactory4> factory;
    ComPtr<IDXGIAdapter> warp;
    ComPtr<ID3D12Device> device;
    CHECK(SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&factory))));
    CHECK(SUCCEEDED(factory->EnumWarpAdapter(IID_PPV_ARGS(&warp))));
    CHECK(SUCCEEDED(D3D12CreateDevice(warp.Get(), D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&device))));
    if (!device)
        return;

    constexpr std::uint64_t block = 2 * r5::native::FrameArena::kPoseBlock;
    r5::native::FrameArena arena;
    CHECK(SUCCEEDED(arena.init(device.Get(), 64 * 1024, 4))); // a block per id would not fit
    CHECK(SUCCEEDED(arena.begin(0)));
    const std::uint8_t current[96]{1, 2, 3};
    const std::uint8_t previous[96]{4, 5, 6};
    r5::native::UploadSlice first{}, slice{};
    CHECK(arena.pose(0, current, previous, sizeof current, first) == S_OK);
    // Another pose is a block of its own.
    const std::uint8_t other[96]{9};
    CHECK(arena.pose(0, other, previous, sizeof other, slice) == S_OK);
    CHECK(slice.gpu != first.gpu);
    CHECK_EQ(arena.usedBytes(), 2 * block);
    // Past the pose index's limit too: there the draw writes its block by content, which is the same one.
    constexpr std::uint32_t ids =
        static_cast<std::uint32_t>(level_pose_share::Index<r5::native::UploadSlice>::kMaxEntries) + 8;
    for (std::uint32_t id = 1; id < ids; ++id)
    {
        const HRESULT hr = arena.pose(id, current, previous, sizeof current, slice);
        if (hr == S_FALSE)
        {
            std::uint8_t both[block]{};
            std::memcpy(both, current, sizeof current);
            std::memcpy(both + r5::native::FrameArena::kPoseBlock, previous, sizeof previous);
            CHECK(arena.constantsShared(both, sizeof both, slice) == S_OK);
        }
        else
            CHECK(hr == S_OK);
        if (slice.gpu != first.gpu)
        {
            CHECK(false);
            return;
        }
    }
    CHECK_EQ(arena.usedBytes(), 2 * block);
}

namespace
{
// One camera draw: its skeleton's object and a pose of one or two bones (48 bytes each).
struct PoseDraw
{
    std::uint32_t object = 0;
    std::uint64_t model = 5;
    std::size_t bones = 1;
    std::uint32_t pose[24]{};
};

PoseDraw poseDraw(std::uint32_t object, std::uint32_t first, std::uint32_t second = 0)
{
    PoseDraw draw;
    draw.object = object;
    draw.bones = second != 0 ? 2 : 1;
    draw.pose[0] = first;
    draw.pose[12] = second;
    return draw;
}

// The camera blocks of one range, by the rule of the skin recorder (r5_native_skin.h primePoses and
// palettes). Returns the blocks the arena holds afterwards, or 0 on a failed upload.
std::uint64_t recordPoses(ID3D12Device* device, const std::vector<PoseDraw>& draws, bool poseShare)
{
    constexpr std::uint64_t block = 2 * r5::native::FrameArena::kPoseBlock;
    r5::native::FrameArena arena;
    if (FAILED(arena.init(device, 2 * 1024 * 1024, 4)) || FAILED(arena.begin(0)))
        return 0;
    const auto skeleton = [](const PoseDraw& d) { return level_pose_share::skeleton(d.object, d.model); };
    level_pose_share::Primed<r5::native::UploadSlice> primed;
    const bool share = poseShare &&
        primed.plan(draws, 0, draws.size(), [](const PoseDraw& d) { return d.bones; },
            [&](std::size_t i, r5::native::UploadSlice& written) {
                const PoseDraw& d = draws[i];
                return arena.pose(skeleton(d), d.pose, d.pose, d.bones * 48, written) == S_OK;
            });
    for (std::size_t i = 0; i < draws.size(); ++i)
    {
        const PoseDraw& d = draws[i];
        if (primed.of(i) != nullptr)
            continue;
        r5::native::UploadSlice slice{};
        HRESULT hr = share ? arena.pose(skeleton(d), d.pose, d.pose, d.bones * 48, slice) : S_FALSE;
        if (hr == S_FALSE)
        {
            std::uint8_t both[block]{};
            std::memcpy(both, d.pose, d.bones * 48);
            std::memcpy(both + r5::native::FrameArena::kPoseBlock, d.pose, d.bones * 48);
            hr = arena.constantsShared(both, sizeof both, slice);
        }
        if (FAILED(hr))
            return 0;
    }
    return arena.usedBytes() / block;
}
} // namespace

// More poses than the caches hold, of mixed lengths: sharing must not change which ones the content
// cache remembers. At the limit of skeletons per range sharing still works.
TEST(NativeArena, PrimingNeverNeedsMoreBlocksThanWithout)
{
    using Microsoft::WRL::ComPtr;
    ComPtr<IDXGIFactory4> factory;
    ComPtr<IDXGIAdapter> warp;
    ComPtr<ID3D12Device> device;
    CHECK(SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&factory))));
    CHECK(SUCCEEDED(factory->EnumWarpAdapter(IID_PPV_ARGS(&warp))));
    CHECK(SUCCEEDED(D3D12CreateDevice(warp.Get(), D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&device))));
    if (!device)
        return;

    // One skeleton's short and long child, 1,023 other long poses, then 1,024 skeletons with the short one.
    constexpr std::uint32_t entries =
        static_cast<std::uint32_t>(level_pose_share::Index<r5::native::UploadSlice>::kMaxEntries);
    std::vector<PoseDraw> mixed{poseDraw(0, 1), poseDraw(0, 1, 2)};
    for (std::uint32_t i = 1; i < entries; ++i)
        mixed.push_back(poseDraw(i, 100 + i, 2));
    for (std::uint32_t i = 0; i < entries; ++i)
        mixed.push_back(poseDraw(entries + i, 1));
    const std::uint64_t without = recordPoses(device.Get(), mixed, false);
    CHECK_EQ(without, static_cast<std::uint64_t>(entries) + 1);
    CHECK_EQ(recordPoses(device.Get(), mixed, true), without);

    // At the limit every skeleton's short child binds its long one's block.
    constexpr std::uint32_t limit = static_cast<std::uint32_t>(level_pose_share::kMaxRangeSkeletons);
    std::vector<PoseDraw> under;
    for (std::uint32_t i = 0; i < limit; ++i)
    {
        under.push_back(poseDraw(i, 100 + i));
        under.push_back(poseDraw(i, 100 + i, 2));
    }
    CHECK_EQ(recordPoses(device.Get(), under, false), static_cast<std::uint64_t>(2) * limit);
    CHECK_EQ(recordPoses(device.Get(), under, true), static_cast<std::uint64_t>(limit));
}
#endif
