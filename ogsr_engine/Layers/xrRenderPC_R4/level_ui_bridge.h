#pragma once
#include "../../Include/r5_diag_gate.h"

#include "../../Include/level_peaks.h"
// UI capture bridge. Included from xrRenderDX10/dx10HW.cpp
// only, after stdafx.h and r5_device.h context; never from xrGame (which
// sees only the portable level_ui_tap.h) and never from a backend header.
//
// Interactive mode uses live HUD draws without sampling or replay.
// The reference mode below retains its archive and playback checks.
// Mode: exact -r5_native -level_live -level_live_no_import -level_hands
// -immersion_reference plus -level_ui_dir <existing empty absolute UTF-16
// dir> -level_ui_frames <positive u32 CSV sorted unique device frames, max
// 64>. Optional -level_ui_exit_menu quits after six real paused-menu
// OnRender calls (counted in MainMenu.cpp). Malformed, duplicate or orphan
// flags fail loudly via Msg("LEVELUI error ...") + FATAL, on any renderer:
// the parse runs on first tap use even on non-R5, so a wrong mode or flag
// set is never silent. All flags absent means no diagnostic rows or archive;
// native-only still captures production UI for its D3D12 presenter.
//
// Lifetime: game() arms at CLevel::OnRender right before HUD().RenderUI(),
// menu() arms in CMainMenu::OnRender right before DoRenderDialogs(). Diagnostic
// captures require active reference playback outside the interactive preview;
// native-only production captures do not. The render path submits batches in RCache
// issue order. CHW::PresentSwapChain routes R5 presentation through present(),
// which hands the open frame to the presenter inside the frame packet.
// finishPresent() takes the frame back from the present result, validates
// issuance and logs or archives diagnostic frames.
// The open frame's device id is verified unchanged at present; nested begins,
// stray submits and bypassed presents fail loudly. Inactive or no-world
// prelevel loading never arms a diagnostic capture; native production loading
// UI is still collected and presented.
//
// Samples (device frames in -level_ui_frames) run the isolated D3D11
// reference (r4diag::ui::render over the presenter's before pixels) and are
// archived under -level_ui_dir as d<dev>/{draws.bin,before.raw,after.raw,
// reference.raw} plus root images/<hash16>.rgba per distinct image hash
// (byte-compared dedup, no overwrites, nothing outside the private root).
// For every frame the native issued count and digest must equal the frame
// draws size and digest (samples additionally match the reference); every
// collected frame then logs one canonical ASCII row (LEVELUI <dev>
// <game|menu> <w> <h> <draws> <digest16> <issued> <issuedDigest16> <sample>,
// lowercase hex, canonical unsigned decimals) and each sample a second row
// (LEVELUIREF <dev> <issued> <issuedDigest16>). The full selected list is
// required before clean shutdown (checked in CHW::DestroyDevice).
//
// Threading: collecting() may be called from a video decoder thread, so
// flag parsing is mutex-guarded (double-checked) and the cross-thread
// flags are atomic; all capture mutation stays on the main thread.

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include <shellapi.h>
#include "level_interactive.h"

#include "../../Include/level_live.h"
#include "../../Include/level_ui.h"
#include "../../Include/level_recover.h"
#include "../../Include/r5_timing.h"
#include "../../Include/r5_fix_switches.h"
#include "../../Include/r5_ui_neg.h"
#include "../../xrGame/ImmersionReplay.h"
#include "../xrRenderDX10/r5_device.h"
#include "level_ui_images.h"
#include "r4_ui.h"

extern ENGINE_API bool g_r5_native;
extern ENGINE_API int g_current_renderer;

namespace level_ui_bridge {

constexpr uint32_t kMaxUiFrames = 64u;

// Owns the open UI capture. Atomic flags are visible to capture-status readers.
struct State {
    std::atomic<bool> parsed{false};
    std::atomic<bool> enabled{false};
    std::atomic<bool> failed{false};
    std::atomic<bool> open{false};
    std::atomic<bool> exitMenu{false};
    bool menuFrame = false;
    bool loadingFrame = false;
    bool mergeable = false; // opened by loading or an overlay; level/menu join it
    r5_ui_neg::Options neg;
    uint32_t openDev = 0;
    uint32_t selected[kMaxUiFrames]{};
    uint32_t selectedCount = 0;
    uint32_t archivedCount = 0;
    bool archived[kMaxUiFrames]{};
    std::wstring root;
    std::vector<level_ui::Draw> draws;
    bool pdaOpen = false;
    uint32_t pdaDev = 0;
    std::vector<level_ui::Draw> pdaDraws;
};

// Returns the process-wide UI capture state shared by the tap and presentation hooks.
inline State& state() {
    static State s;
    return s;
}

// Serializes the first configuration read across the render and video threads.
inline std::mutex& initMutex() {
    static std::mutex m;
    return m;
}

// Latches the first capture failure, discards pending frame data and reports a fatal error.
inline void fail(const char* token) {
    State& s = state();
    if (s.failed.exchange(true))
        return;
    s.open.store(false);
    s.draws.clear();
    Msg("LEVELUI error %s", token ? token : "unknown");
    FATAL("LEVELUI error %s", token ? token : "unknown");
}

// Negative controls only mean something with the UI mode armed; a log that
// carries R5UINEG is never acceptance evidence.
inline bool parseNegative(r5_ui_neg::Options& out) {
    int argc = 0;
    LPWSTR* argv = r5_diag_gate::argv(&argc);
    if (!argv)
        return false;
    const bool ok = r5_ui_neg::parse(argc, argv, out);
    LocalFree(argv);
    if (ok && out.any())
        Msg("R5UINEG drop=%s blank=%u freeze=%u noload=%u", out.drop.c_str(), out.blank ? 1u : 0u,
            out.freeze ? 1u : 0u, out.noLoading ? 1u : 0u);
    return ok;
}

// Parses the capture request once and publishes the configuration after validation.
inline void initOnce() {
    State& s = state();
    if (s.parsed.load(std::memory_order_acquire))
        return;
    std::lock_guard<std::mutex> lock(initMutex());
    if (s.parsed.load(std::memory_order_relaxed))
        return;
    const level_recover::ParseGuard guard{s.failed};

    int argc = 0;
    LPWSTR* argv = r5_diag_gate::argv(&argc);
    if (!argv) {
        level_recover::latch().fatal();
        fail("command_line_parse_failed");
        return;
    }

    bool sawUi = false, dupUi = false;
    bool sawR5 = false;
    bool sawLive = false, sawNoImport = false, sawHands = false, sawRef = false;
    bool sawDir = false, dupDir = false, dirError = false;
    bool sawFrames = false, dupFrames = false, framesError = false;
    bool sawExit = false, dupExit = false;
    std::wstring directory, framesText;

    for (int i = 1; i < argc; ++i) {
        if (std::wcscmp(argv[i], L"-level_ui") == 0) {
            if (sawUi)
                dupUi = true;
            sawUi = true;
        } else if (std::wcscmp(argv[i], L"-r5_native") == 0) {
            sawR5 = true;
        } else if (std::wcscmp(argv[i], L"-level_live") == 0) {
            sawLive = true;
        } else if (std::wcscmp(argv[i], L"-level_live_no_import") == 0) {
            sawNoImport = true;
        } else if (std::wcscmp(argv[i], L"-level_hands") == 0) {
            sawHands = true;
        } else if (std::wcscmp(argv[i], L"-immersion_reference") == 0) {
            sawRef = true;
        } else if (std::wcscmp(argv[i], L"-level_ui_dir") == 0) {
            if (sawDir)
                dupDir = true;
            sawDir = true;
            if (i + 1 >= argc || !argv[i + 1][0] || argv[i + 1][0] == L'-')
                dirError = true;
            else
                directory = argv[++i];
        } else if (std::wcscmp(argv[i], L"-level_ui_frames") == 0) {
            if (sawFrames)
                dupFrames = true;
            sawFrames = true;
            if (i + 1 >= argc || !argv[i + 1][0] || argv[i + 1][0] == L'-')
                framesError = true;
            else
                framesText = argv[++i];
        } else if (std::wcscmp(argv[i], L"-level_ui_exit_menu") == 0) {
            if (sawExit)
                dupExit = true;
            sawExit = true;
        }
    }
    LocalFree(argv);

    if (!sawUi) {
        if (sawDir || sawFrames || sawExit)
            fail("level_ui_args_require_mode");
        s.parsed.store(true, std::memory_order_release);
        return;
    }
    if (dupUi) {
        fail("duplicate_level_ui_switch");
        return;
    }
    if (dupDir) {
        fail("duplicate_level_ui_dir");
        return;
    }
    if (dupFrames) {
        fail("duplicate_level_ui_frames");
        return;
    }
    if (dupExit) {
        fail("duplicate_level_ui_exit_menu");
        return;
    }
    if (dirError) {
        fail("invalid_level_ui_dir");
        return;
    }
    if (framesError) {
        fail("invalid_level_ui_frames");
        return;
    }
    if (!sawR5 || !g_r5_native || g_current_renderer != 5) {
        fail("level_ui_requires_r5_native");
        return;
    }
    if (!sawLive) {
        fail("level_ui_requires_level_live");
        return;
    }
    if (!sawNoImport) {
        fail("level_ui_requires_no_import");
        return;
    }
    if (!sawHands) {
        fail("level_ui_requires_level_hands");
        return;
    }
    // Live preview has no selected frames, archive, reference pass or auto-exit.
    if (level_interactive::enabled()) {
        Msg("N7INTERACTIVE live input, native UI, unsampled");
        if (!parseNegative(s.neg)) {
            fail("invalid_r5_ui_drop");
            return;
        }
        s.enabled.store(true, std::memory_order_release);
        s.parsed.store(true, std::memory_order_release);
        return;
    }
    if (!sawRef) {
        fail("level_ui_requires_reference");
        return;
    }
    if (!sawDir || !sawFrames) {
        fail("level_ui_sample_requires_dir_and_frames");
        return;
    }

    std::string narrow;
    narrow.reserve(framesText.size());
    for (wchar_t ch : framesText) {
        if (ch <= 0 || ch > 127) {
            fail("invalid_level_ui_frames");
            return;
        }
        narrow.push_back(static_cast<char>(ch));
    }
    uint32_t parsed[kMaxUiFrames]{};
    uint32_t count = 0;
    std::string error;
    if (!level_live::parseSampleFrames(narrow.c_str(), parsed, kMaxUiFrames, count, error) || count == 0) {
        fail("invalid_level_ui_frames");
        return;
    }
    for (uint32_t i = 0; i < count; ++i) {
        if (parsed[i] == 0 || (i > 0 && parsed[i] <= parsed[i - 1])) {
            fail("invalid_level_ui_frames");
            return;
        }
        s.selected[i] = parsed[i];
    }
    s.selectedCount = count;

    if (directory.empty()) {
        fail("invalid_level_ui_dir");
        return;
    }
    const bool rooted = (directory.size() >= 3 && directory[1] == L':' &&
                            (directory[2] == L'\\' || directory[2] == L'/')) ||
        (directory.size() >= 2 && directory[0] == L'\\' && directory[1] == L'\\');
    if (!rooted) {
        fail("invalid_level_ui_dir");
        return;
    }
    while (directory.size() > 3 && (directory.back() == L'\\' || directory.back() == L'/'))
        directory.pop_back();
    const DWORD attrs = GetFileAttributesW(directory.c_str());
    if (attrs == INVALID_FILE_ATTRIBUTES || !(attrs & FILE_ATTRIBUTE_DIRECTORY)) {
        fail("invalid_level_ui_dir");
        return;
    }
    const std::wstring pattern = directory + L"\\*";
    WIN32_FIND_DATAW fd{};
    const HANDLE h = FindFirstFileW(pattern.c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) {
        fail("invalid_level_ui_dir");
        return;
    }
    bool empty = true;
    do {
        if (std::wcscmp(fd.cFileName, L".") != 0 && std::wcscmp(fd.cFileName, L"..") != 0) {
            empty = false;
            break;
        }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    if (!empty) {
        fail("level_ui_dir_not_empty");
        return;
    }
    s.root = directory;
    const std::wstring images = s.root + L"\\images";
    if (!CreateDirectoryW(images.c_str(), nullptr) && GetLastError() != ERROR_ALREADY_EXISTS) {
        fail("level_ui_dir_not_writable");
        return;
    }

    if (!parseNegative(s.neg)) {
        fail("invalid_r5_ui_drop");
        return;
    }

    s.enabled.store(true, std::memory_order_release);
    s.exitMenu.store(sawExit, std::memory_order_release);
    s.parsed.store(true, std::memory_order_release);
}

// Native-only production always needs portable UI pixels for its D3D12
// presenter. Diagnostic logging/archive/reference sampling is a separate,
// opt-in state (s.enabled); production captures never invoke that D3D11 path.
inline bool armed() {
    initOnce();
    const State& s = state();
    return (s.enabled.load() || HW.nativeOnly) && !s.failed.load();
}

// Returns whether the active capture requested the movie-freeze diagnostic.
inline bool freezeMovies() {
    return armed() && state().neg.freeze;
}

// Checks whether the armed capture is accepting draws for an open frame.
inline bool captureOpen() {
    initOnce();
    const State& s = state();
    return (s.enabled.load() || HW.nativeOnly) && !s.failed.load() && s.open.load();
}

// Exact-parsed -level_ui_exit_menu on an armed valid mode. Published to
// xrGame through level_ui_tap::exitMenu; MainMenu.cpp tests only this.
inline bool exitMenuOptIn() {
    initOnce();
    const State& s = state();
    return s.enabled.load() && !s.failed.load() && s.exitMenu.load();
}

// Opens a game or menu capture for this device frame, or joins an existing mergeable capture.
inline void beginFrame(bool menu) {
    initOnce();
    State& s = state();
    if ((!s.enabled.load() && !HW.nativeOnly) || s.failed.load())
        return;
    if (s.open.load()) {
        // The in-frame load screen renderer may have opened the capture first.
        if (s.mergeable) {
            s.menuFrame = s.menuFrame || menu;
            return;
        }
        fail("nested_ui_begin");
        return;
    }
    if (s.enabled.load() && !ImmersionReplay::ReferenceActive() && !level_interactive::enabled()) {
        fail("reference_inactive");
        return;
    }
    s.draws.clear();
    s.menuFrame = menu;
    s.loadingFrame = false;
    s.mergeable = false;
    s.openDev = Device.dwFrame;
    s.open.store(true);
}

// 3D PDA screen capture. Its draws never join the display frame.
inline void beginPda() {
    if (!HW.nativeOnly || state().open.load())
        return;
    beginFrame(false);
    state().pdaOpen = state().open.load();
}
// Moves the open PDA draws out of the display stream and tags them with the current device frame.
inline void endPda() {
    State& s = state();
    if (!s.pdaOpen)
        return;
    s.pdaOpen = false;
    s.open.store(false);
    s.pdaDraws = std::move(s.draws);
    s.draws.clear();
    s.pdaDev = Device.dwFrame;
}

// Console and tutorial/intro sequencer: open a capture only when no level,
// menu or loading screen already did in this frame.
inline void beginOverlay() {
    if (!armed() || state().open.load())
        return;
    if (state().enabled.load() && !ImmersionReplay::ReferenceActive() && !level_interactive::enabled())
        return;
    beginFrame(false);
    state().mergeable = true;
}

// CApplication::load_draw_internal. Loading happens outside a replay, so the
// sampled reference mode leaves it uncaptured instead of failing.
inline void beginLoading() {
    if (!armed())
        return;
    State& s = state();
    if (s.neg.noLoading || s.open.load())
        return;
    if (s.enabled.load() && !ImmersionReplay::ReferenceActive() && !level_interactive::enabled())
        return;
    beginFrame(false);
    s.loadingFrame = true;
    s.mergeable = true;
}

// True when a submitted draw may be stored: mode armed and a capture open.
// Stray submits fail loudly; the mode-off path stays silent and allocation
// free.
inline bool submitCheck() {
    State& s = state();
    if ((!s.enabled.load() && !HW.nativeOnly) || s.failed.load())
        return false;
    if (!s.open.load()) {
        fail("stray_ui_submit");
        return false;
    }
    return true;
}

// Appends a draw in issue order after checking that the frame capture is open.
inline void submitDraw(level_ui::Draw&& draw) {
    if (!submitCheck())
        return;
    level_peaks::note(level_peaks::List::ui, state().draws.size() + 1, level_ui::detail::kMaxDraws);
    state().draws.push_back(std::move(draw));
}

// Returns the archive slot for this device frame, or -1 for an unsampled frame.
inline int selectedIndex(uint32_t dev) {
    const State& s = state();
    for (uint32_t i = 0; i < s.selectedCount; ++i) {
        if (s.selected[i] == dev)
            return static_cast<int>(i);
    }
    return -1;
}

// CHW::PresentSwapChain R5 path: the hand-over. The queued views and the open
// capture's frame go to the native presenter in one packet.
// Nothing when `overlap`: the frame went to the render thread and its result is collected later.
inline std::optional<r5::FrameResult> present(
    IDXGISwapChain3* chain, unsigned syncInterval, unsigned presentFlags, bool overlap) {
    initOnce();
    State& s = state();
    const bool captured = (s.enabled.load() || HW.nativeOnly) && !s.failed.load() && s.open.load();
    if (captured && Device.dwFrame != s.openDev) {
        fail("device_frame_changed");
        r5::FrameResult refused;
        refused.frame = Device.dwFrame;
        refused.hr = E_FAIL;
        return refused;
    }
    r5::FramePacket packet = r5::takeFramePacket();
    packet.frame = Device.dwFrame;
    packet.timeGlobal = Device.dwTimeGlobal;
    packet.levelReady = g_pGameLevel && g_pGameLevel->bReady;
    packet.precache = Device.dwPrecacheFrame;
    packet.syncInterval = syncInterval;
    packet.presentFlags = presentFlags;
    const auto handOver = [chain, overlap](r5::FramePacket&& ready) -> std::optional<r5::FrameResult> {
        if (!overlap)
            return r5::present(chain, std::move(ready));
        r5::presentLater(chain, std::move(ready));
        return std::nullopt;
    };
    if (!captured)
        return handOver(std::move(packet));
    level_ui::Frame frame{};
    frame.deviceFrame = Device.dwFrame;
    frame.width = Device.dwWidth;
    frame.height = Device.dwHeight;
    frame.menu = s.menuFrame;
    frame.sample = s.enabled.load() && selectedIndex(Device.dwFrame) >= 0;
    // Negative runs only: name every atlas once, so a drop string that matches
    // nothing is visible in the log and can be corrected.
    if (!s.neg.drop.empty()) {
        static std::vector<std::string> seen;
        for (const level_ui::Draw& d : s.draws)
            if (std::find(seen.begin(), seen.end(), d.name) == seen.end()) {
                seen.push_back(d.name);
                Msg("R5UINEG %s %s", d.name.find(s.neg.drop) != std::string::npos ? "removed" : "kept", d.name.c_str());
            }
    }
    r5_ui_neg::apply(s.neg, s.draws);
    frame.draws = std::move(s.draws);
    s.draws.clear();
    const bool repaired = !r5_fix_switches::off(r5_fix_switches::Fix::ui);
    frame.frameArena = repaired;
    // The digest is compared and logged by sampled frames and by the rows of a diagnostic run. The
    // presenter validates every frame, so the check after the present repeats it only for those.
    const bool rows = s.enabled.load() && r5_diag_gate::frameLog();
    frame.noDigest = repaired && !frame.sample && !rows;
    if (s.pdaDev == Device.dwFrame) {
        level_ui::Frame pda{};
        pda.deviceFrame = Device.dwFrame;
        pda.width = Device.dwWidth;
        pda.height = Device.dwHeight;
        pda.frameArena = frame.frameArena;
        pda.noDigest = repaired; // nothing reads the PDA screen's result
        pda.draws = std::move(s.pdaDraws);
        s.pdaDraws.clear();
        static bool logged = false;
        if (!logged && !pda.draws.empty()) {
            logged = true;
            Msg("R5PDA screen frame=%u draws=%u", Device.dwFrame, static_cast<uint32_t>(pda.draws.size()));
        }
        packet.pda = std::move(pda);
    }
    // The capture is complete: it belongs to the packet from here on.
    s.open.store(false);
    packet.uiLoading = s.loadingFrame;
    packet.ui = std::move(frame);
    return handOver(std::move(packet));
}

// Writes one archive file with exclusive creation and reports whether all bytes were written.
inline bool writeFile(const std::wstring& path, const void* data, size_t size) {
    HANDLE h = CreateFileW(
        path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE)
        return false;
    bool ok = true;
    if (size > 0) {
        DWORD written = 0;
        ok = WriteFile(h, data, static_cast<DWORD>(size), &written, nullptr) != 0 &&
            written == static_cast<DWORD>(size);
    }
    CloseHandle(h);
    return ok;
}

// Formats a 64-bit image hash as the fixed-width lowercase archive key.
inline std::wstring hashName(uint64_t hash) {
    std::string narrow;
    level_live::appendDigest(narrow, hash);
    return std::wstring(narrow.begin(), narrow.end());
}

// Records one distinct sample image: writes images/<hash16>.rgba once,
// byte-compares on later sightings so a hash collision fails loudly.
inline void recordImage(const std::wstring& path, const level_ui::Image& image) {
    HANDLE h = CreateFileW(
        path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h != INVALID_HANDLE_VALUE) {
        LARGE_INTEGER size{};
        bool same = GetFileSizeEx(h, &size) != 0 &&
            size.QuadPart == static_cast<LONGLONG>(image.rgba.size());
        if (same && !image.rgba.empty()) {
            std::vector<uint8_t> disk(image.rgba.size());
            DWORD got = 0;
            same = ReadFile(h, disk.data(), static_cast<DWORD>(disk.size()), &got, nullptr) != 0 &&
                got == static_cast<DWORD>(disk.size()) &&
                std::memcmp(disk.data(), image.rgba.data(), disk.size()) == 0;
        }
        CloseHandle(h);
        if (!same)
            fail("image_hash_collision");
        return;
    }
    if (!writeFile(path, image.rgba.data(), image.rgba.size()))
        fail("output_write_failed");
}

// ref is null under native-only, which has no D3D11 reference: no reference.raw.
inline void archiveSample(const level_ui::Frame& f, const level_ui::Result& r, const level_ui::Result* ref) {
    State& s = state();
    const uint32_t dev = f.deviceFrame;
    const std::wstring dir = s.root + L"\\d" + std::to_wstring(dev);
    if (GetFileAttributesW(dir.c_str()) != INVALID_FILE_ATTRIBUTES) {
        fail("output_exists");
        return;
    }
    if (!CreateDirectoryW(dir.c_str(), nullptr)) {
        level_recover::latch().fatal();
        fail("output_create_failed");
        return;
    }
    const std::vector<uint32_t> receipt = level_ui::receipt(f);
    if (!writeFile(dir + L"\\draws.bin", receipt.data(), receipt.size() * sizeof(uint32_t))) {
        fail("output_write_failed");
        return;
    }
    if (!writeFile(dir + L"\\before.raw", r.before.data(), r.before.size())) {
        fail("output_write_failed");
        return;
    }
    if (!writeFile(dir + L"\\after.raw", r.after.data(), r.after.size())) {
        fail("output_write_failed");
        return;
    }
    if (ref && !writeFile(dir + L"\\reference.raw", ref->after.data(), ref->after.size())) {
        fail("output_write_failed");
        return;
    }
    for (const level_ui::Draw& d : f.draws) {
        if (!d.image || s.failed.load())
            continue;
        recordImage(s.root + L"\\images\\" + hashName(d.image->hash) + L".rgba", *d.image);
    }
    if (s.failed.load())
        return;
    const int i = selectedIndex(dev);
    if (i < 0) {
        fail("present_unselected_sample");
        return;
    }
    if (s.archived[i]) {
        fail("duplicate_ui_present");
        return;
    }
    s.archived[i] = true;
    ++s.archivedCount;
}

// Runs after the successful R5 present: the native issued count must equal the
// frame draws size, and with a digest (sampled frames, diagnostic rows, or
// the fix switch ui) the digests must match before any row is logged;
// samples additionally run the D3D11 reference, require the
// same reference digest and pixels, archive and log both canonical rows.
// Non-samples log only the LEVELUI row. It reads the present's result, not the
// running capture or the device's frame number.
inline void finishPresent(const r5::FrameResult& result) {
    State& s = state();
    if (!result.ui || s.failed.load())
        return;
    r5_timing::CsvPhase checkTime("present_ui_check");
    const level_ui::Frame& f = *result.ui;
    const level_ui::Result& r = result.uiResult;
    if (f.deviceFrame != result.frame) {
        fail("device_frame_changed");
        return;
    }
    // f.noDigest: NativeUi::render already validated this frame, and refuses a bad one.
    if (!f.noDigest && !level_ui::validate(f)) {
        fail("frame_validate_failed");
        return;
    }
    const uint64_t digest = f.noDigest ? 0 : level_ui::digest(f);
    if (result.uiLoading)
        Msg("LEVELUILOAD %u", f.deviceFrame);
    if (r.issued != static_cast<uint32_t>(f.draws.size()) || r.digest != digest) {
        fail("result_mismatch");
        return;
    }
    if (!s.enabled.load()) {
        // Native-only production: the D3D12 presenter consumed the validated
        // portable frame. No diagnostic row, archive or D3D11 reference run.
        return;
    }
    if (!f.sample) {
        if (r5_diag_gate::frameLog())
            Msg("LEVELUI %u %s %u %u %u %016llx %u %016llx %u", f.deviceFrame, f.menu ? "menu" : "game",
            f.width, f.height, static_cast<uint32_t>(f.draws.size()),
            static_cast<unsigned long long>(digest), r.issued,
            static_cast<unsigned long long>(r.digest), 0u);
        return;
    }
    const size_t pixels = static_cast<size_t>(f.width) * f.height * 4u;
    if (r.before.size() != pixels || r.after.size() != pixels) {
        fail("sample_size_mismatch");
        return;
    }
    const int i = selectedIndex(f.deviceFrame);
    if (i < 0 || s.archived[i]) {
        fail("duplicate_ui_present");
        return;
    }
    // Native-only archives the D3D12 sample alone: its after.raw is compared
    // offline with the reference.raw of a hybrid run at the same frames.
    level_ui::Result ref{};
    if (!HW.nativeOnly) {
        if (!r4diag::ui::render(f, r.before, ref)) {
            fail("reference_failed");
            return;
        }
        if (ref.issued != r.issued || ref.digest != r.digest || ref.after != r.after) {
            fail("reference_mismatch");
            return;
        }
    }
    archiveSample(f, r, HW.nativeOnly ? nullptr : &ref);
    if (s.failed.load())
        return;
    Msg("LEVELUI %u %s %u %u %u %016llx %u %016llx %u", f.deviceFrame, f.menu ? "menu" : "game",
        f.width, f.height, static_cast<uint32_t>(f.draws.size()),
        static_cast<unsigned long long>(digest), r.issued,
        static_cast<unsigned long long>(r.digest), 1u);
    if (!HW.nativeOnly)
        Msg("LEVELUIREF %u %u %016llx", f.deviceFrame, ref.issued,
            static_cast<unsigned long long>(ref.digest));
}

// Backstop for presents that bypass the R5 hook (DLSSG path, D3D11 path):
// an open capture can never close there, so fail loudly instead of leaking
// it into the next frame. Silent when the mode is off.
inline void bypassPresent() {
    if (captureOpen())
        fail("ui_present_bypassed");
}

// End of CHW::DestroyDevice: requires the full selected list before a clean
// shutdown, then drops the shared image cache.
inline void onDeviceDestroy() {
    State& s = state();
    if (s.enabled.load() && !s.failed.load() && s.archivedCount != s.selectedCount) {
        Msg("LEVELUI error incomplete_selection %u of %u", s.archivedCount, s.selectedCount);
        FATAL("LEVELUI error incomplete_selection");
        return;
    }
    level_ui_images::clear();
}

} // namespace level_ui_bridge
