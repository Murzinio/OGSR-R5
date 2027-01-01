// Which R5 renderer's headers this tree has, for test cases that need an API only one side has.
// Both are 1 once the shared headers of both sides are in one tree; the DX12 form of a differing case then wins.
// Author: claude-sonnet-5-6
#pragma once
#if __has_include("../ogsr_engine/Include/level_ambient_seed.h")
#define R5T_DX12 1
#else
#define R5T_DX12 0
#endif
#if __has_include("../ogsr_engine/Include/vk_frame.h")
#define R5T_VULKAN 1
#else
#define R5T_VULKAN 0
#endif
