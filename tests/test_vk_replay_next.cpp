// Needs R5 Vulkan headers or sources (side.h); empty on a tree without them. Gate by claude-sonnet-5-6.
#include "side.h"
#if R5T_VULKAN
#include "mini_test.h"
#include "../ogsr_engine/Include/vk_startup_options.h"
#include "../ogsr_engine/Include/vk_replay_next.h"

#include <initializer_list>
#include <string>
#include <vector>

// -vk_replay_next opt-in gating and handoff gates: exact flat-reference requests, loud duplicate/missing/orphan failures, safe-path rules, and stop/arm prerequisites.

namespace
{
std::vector<const wchar_t*> Join(std::initializer_list<std::initializer_list<const wchar_t*>> parts)
{
    std::vector<const wchar_t*> args;
    for (const auto& part : parts)
        args.insert(args.end(), part.begin(), part.end());
    return args;
}

vk_startup::Options SelectV(const std::vector<const wchar_t*>& args)
{
    return vk_startup::Select(args.data(), static_cast<int>(args.size()));
}

const std::initializer_list<const wchar_t*> kVkBase = {L"-renderer_r5_vk", L"-vk_controls", L"-vk_world", L"-vk_live",
    L"-vk_textures", L"-vk_surface", L"-vk_foliage", L"-vk_atmosphere", L"-load", L"save", L"-vk_rigid", L"-vk_skin",
    L"-level_hands", L"-immersion_sim", L"-immersion_reference", L"-immersion_replay", L"n64-save.imr"};
const std::initializer_list<const wchar_t*> kR4Base = {L"-r4_atmosphere", L"-r4_foliage", L"-r4_surface", L"-r4_live_world",
    L"-start", L"server(escape)", L"-r4_rigid", L"-r4_skin", L"-r4_rigid_control", L"-level_hands", L"-immersion_sim",
    L"-immersion_reference", L"-immersion_replay", L"n64-save.imr"};
const wchar_t* const kNext = L"immersion_replay\\n64-reloaded.imr";

vk_startup::Options Vk(std::initializer_list<const wchar_t*> extra) { return SelectV(Join({kVkBase, extra})); }
vk_startup::Options R4(std::initializer_list<const wchar_t*> extra) { return SelectV(Join({kR4Base, extra})); }
}

// Off by default on flat Vulkan and empty startup lines; both base lines parse clean.
VK_TEST(VkReplayNext, OffByDefaultAndBaseLinesStayValid)
{
    CHECK(Vk({L"-level_ui"}).replayNext.empty());
    CHECK(Vk({L"-level_ui"}).error == nullptr);
    CHECK(vk_startup::Select(nullptr, 0).replayNext.empty());
}

// The exact flat-reference request is accepted in game mode; R4 and live-less Vulkan reject it, order-independently.
VK_TEST(VkReplayNext, ExactRequestOnFlatReferenceIsAccepted)
{
    const auto vk = Vk({L"-level_ui", L"-vk_replay_next", kNext});
    CHECK(vk.error == nullptr);
    CHECK(vk.flat);
    CHECK_EQ(vk.replayNext, std::string("immersion_replay\\n64-reloaded.imr"));
    CHECK(vk.mode == vk_startup::Mode::game);
    // R4 reference is rejected even with a matching explicit path; the flat R4 line itself stays valid.
    CHECK(R4({L"-level_ui"}).error == nullptr);
    const auto r4 = R4({L"-level_ui", L"-vk_replay_next", kNext});
    CHECK(r4.error != nullptr);
    CHECK(r4.mode == vk_startup::Mode::invalid);
    CHECK(r4.replayNext.empty() && !r4.flat);
    // Vulkan game without -vk_live is rejected too.
    CHECK(SelectV(Join({{L"-renderer_r5_vk", L"-vk_controls", L"-vk_world", L"-vk_textures", L"-vk_surface", L"-vk_foliage",
        L"-vk_atmosphere", L"-load", L"save", L"-vk_rigid", L"-vk_skin", L"-level_hands", L"-immersion_sim",
        L"-immersion_reference", L"-immersion_replay", L"n64-save.imr", L"-level_ui", L"-vk_replay_next"}, {kNext}})).error != nullptr);
    // Order does not matter and the value is not read as a switch.
    const auto first = Vk({L"-vk_replay_next", kNext, L"-level_ui"});
    CHECK(first.error == nullptr && first.flat && !first.replayNext.empty());
}

// Duplicates, missing values, switch-as-value, empty values, orphans and mixed routes each fail in invalid mode with no path.
VK_TEST(VkReplayNext, DuplicateMissingAndOrphanFailLoudly)
{
    CHECK(Vk({L"-level_ui", L"-vk_replay_next", kNext, L"-vk_replay_next", kNext}).error != nullptr);
    CHECK(Vk({L"-level_ui", L"-vk_replay_next"}).error != nullptr);                    // missing value at the end
    CHECK(Vk({L"-vk_replay_next", L"-level_ui"}).error != nullptr);                    // value is another switch
    CHECK(Vk({L"-level_ui", L"-vk_replay_next", L""}).error != nullptr);              // empty value
    CHECK(Vk({L"-vk_replay_next", kNext}).error != nullptr);                           // orphan, no -level_ui
    CHECK(R4({L"-vk_replay_next", kNext}).error != nullptr);
    CHECK(Vk({L"-level_ui", L"-level_ui_inventory", L"-vk_replay_next", kNext}).error != nullptr); // mixed route
    CHECK(Vk({L"-level_ui", L"-level_ui_exit_menu", L"-vk_replay_next", kNext}).error != nullptr);
    const auto bad = Vk({L"-vk_replay_next", kNext});
    CHECK(bad.mode == vk_startup::Mode::invalid);
    CHECK(bad.replayNext.empty() && !bad.flat);
}

// Traversals, absolute/drive paths, bad extensions, spaces, long paths and non-ASCII fail; simple relative .imr paths pass.
VK_TEST(VkReplayNext, UnsafeValuesAreRejected)
{
    for (const wchar_t* value : {L"..\\x.imr", L"a\\..\\b.imr", L"..\\..\\x.imr", L"\\abs.imr", L"/abs.imr", L"C:\\x.imr",
             L"C:x.imr", L"a\\\\b.imr", L".imr", L"x.IMR", L"x.imr ", L"x.txt", L"x", L"a b.imr", L"a\\.\\b.imr",
             L"dir\\", L"x.imr:stream", L"\u0142.imr", L"\"x.imr\""})
        CHECK(Vk({L"-level_ui", L"-vk_replay_next", value}).error != nullptr);
    std::wstring longPath(200, L'a');
    longPath += L".imr";
    CHECK(Vk({L"-level_ui", L"-vk_replay_next", longPath.c_str()}).error != nullptr);
    for (const wchar_t* value : {L"x.imr", L"immersion_replay/n64-reloaded.imr", L"a_b-c.d\\e.imr"})
        CHECK(Vk({L"-level_ui", L"-vk_replay_next", value}).error == nullptr);
}

// SafeRelativeImr and ValueProblem accept only safe relative .imr paths with exact values.
VK_TEST(VkReplayNext, PathPredicate)
{
    using vk_replay_next::SafeRelativeImr;
    CHECK(SafeRelativeImr("immersion_replay\\n64-reloaded.imr"));
    CHECK(!SafeRelativeImr(""));
    CHECK(!SafeRelativeImr("..\\a.imr"));
    CHECK(!SafeRelativeImr("a.imr\\"));
    CHECK(!SafeRelativeImr("A.Imr"));
    CHECK(vk_replay_next::ValueProblem(false, "") != nullptr);
    CHECK(vk_replay_next::ValueProblem(true, "-x.imr") != nullptr);
    CHECK(vk_replay_next::ValueProblem(true, "x.imr") == nullptr);
}

// ExactArgument is byte-exact: case, separators, suffixes and empties all mismatch.
VK_TEST(VkReplayNext, ExactArgumentIsCaseSensitive)
{
    using vk_replay_next::ExactArgument;
    CHECK(ExactArgument("immersion_replay\\n64-reloaded.imr", "immersion_replay\\n64-reloaded.imr"));
    CHECK(!ExactArgument("immersion_replay\\n64-reloaded.imr", "Immersion_replay\\n64-reloaded.imr"));
    CHECK(!ExactArgument("immersion_replay\\n64-reloaded.imr", "immersion_replay/n64-reloaded.imr"));
    CHECK(!ExactArgument("immersion_replay\\n64-reloaded.imr", "immersion_replay\\n64-reloaded.imr2"));
    CHECK(!ExactArgument("", ""));
}

namespace
{
vk_replay_next::StopState GoodStop()
{
    vk_replay_next::StopState s;
    s.enabled = s.reference = s.replayArmed = s.launchReplay = s.recording = s.inPlayDispatch = s.clockFixed = s.finalCommand = true;
    return s;
}
vk_replay_next::ArmState GoodArm()
{
    vk_replay_next::ArmState s;
    s.latched = s.inPlayDispatch = s.clockFixed = s.reference = s.pathExact = s.disconnectPending = s.startPending = true;
    return s;
}
}

// The stop gate needs every flag and refuses consumed, chained-continuation and mid-script states.
VK_TEST(VkReplayNext, StopGateRequiresEveryPrerequisite)
{
    CHECK(vk_replay_next::StopRefusal(GoodStop()) == nullptr);
    { auto s = GoodStop(); s.enabled = false; CHECK(vk_replay_next::StopRefusal(s) != nullptr); }
    { auto s = GoodStop(); s.consumed = true; CHECK(vk_replay_next::StopRefusal(s) != nullptr); }
    { auto s = GoodStop(); s.reference = false; CHECK(vk_replay_next::StopRefusal(s) != nullptr); }
    { auto s = GoodStop(); s.replayArmed = false; CHECK(vk_replay_next::StopRefusal(s) != nullptr); }
    { auto s = GoodStop(); s.launchReplay = false; CHECK(vk_replay_next::StopRefusal(s) != nullptr); }
    { auto s = GoodStop(); s.continuation = true; CHECK(vk_replay_next::StopRefusal(s) != nullptr); } // never chains
    { auto s = GoodStop(); s.recording = false; CHECK(vk_replay_next::StopRefusal(s) != nullptr); }
    { auto s = GoodStop(); s.inPlayDispatch = false; CHECK(vk_replay_next::StopRefusal(s) != nullptr); }
    { auto s = GoodStop(); s.clockFixed = false; CHECK(vk_replay_next::StopRefusal(s) != nullptr); }
    { auto s = GoodStop(); s.finalCommand = false; CHECK(vk_replay_next::StopRefusal(s) != nullptr); } // mid-script
}

// The arm gate needs the exact pending handoff: latched, reference, path, disconnect/start pending, and no output yet.
VK_TEST(VkReplayNext, ArmGateRequiresExactPendingHandoff)
{
    CHECK(vk_replay_next::ArmRefusal(GoodArm()) == nullptr);
    { auto s = GoodArm(); s.latched = false; CHECK(vk_replay_next::ArmRefusal(s) != nullptr); }
    { auto s = GoodArm(); s.replayArmed = true; CHECK(vk_replay_next::ArmRefusal(s) != nullptr); }
    { auto s = GoodArm(); s.inPlayDispatch = false; CHECK(vk_replay_next::ArmRefusal(s) != nullptr); }
    { auto s = GoodArm(); s.clockFixed = false; CHECK(vk_replay_next::ArmRefusal(s) != nullptr); }
    { auto s = GoodArm(); s.reference = false; CHECK(vk_replay_next::ArmRefusal(s) != nullptr); }
    { auto s = GoodArm(); s.pathExact = false; CHECK(vk_replay_next::ArmRefusal(s) != nullptr); }
    { auto s = GoodArm(); s.hasOutput = true; CHECK(vk_replay_next::ArmRefusal(s) != nullptr); }
    { auto s = GoodArm(); s.disconnectPending = false; CHECK(vk_replay_next::ArmRefusal(s) != nullptr); }
    { auto s = GoodArm(); s.startPending = false; CHECK(vk_replay_next::ArmRefusal(s) != nullptr); }
}
#endif
