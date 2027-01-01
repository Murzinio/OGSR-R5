// Freezes one eligible R4 draw into the reserved archive output, retaining its render targets
// until the write finishes and surveying occlusion in a separate discovery mode.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "r4_freeze_bridge.h"
#include "../../Include/r5_diag_gate.h"
#include "../../../tools/renderer_research/frozen/capture.h"
#include "../../../tools/vulkan_research/proof_impl.h"
#include <cstring>
#include <exception>
#include <limits>
#include <string>
#include <wrl/client.h>

void __cdecl Msg(const char*, ...);
namespace r4freeze {
namespace {
bool done = false, failed = false, lightMode = false, motionMode = false, capturingLight = false;
unsigned selected = 0, captureCount = 1, captured = 0;
unsigned lastMotionFrame = 0;
Microsoft::WRL::ComPtr<ID3D11RenderTargetView> retainedTargets[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT];
Microsoft::WRL::ComPtr<ID3D11DepthStencilView> retainedDepth;
frozen::Draw draw;
std::wstring path;

// A separate discovery launch locates observable contiguous ranges. Only
// the later archive and per-draw readbacks can qualify their actual pixels.
struct SurveyDraw {
    unsigned frame, ordinal;
    Microsoft::WRL::ComPtr<ID3D11Query> query;
    UINT64 samples = 0;
};
bool survey = false;
std::vector<SurveyDraw> observations;
Microsoft::WRL::ComPtr<ID3D11DeviceContext> surveyContext;

std::string proof;
// Releases retained render targets after capture completion or failure.
void releaseOutputs() {
    for (auto& target : retainedTargets) target.Reset();
    retainedDepth.Reset();
}
// Fails the capture with reason, releases outputs and logs R4FREEZE error.
void error(const char* reason) { done = failed = true; releaseOutputs(); Msg("R4FREEZE error %s", reason); }
// Reads a wide-char environment variable; empty when absent.
std::wstring environment(const wchar_t* name) {
    DWORD size = r5_diag_gate::envW(name, nullptr, 0);
    if (!size) return {};
    std::wstring result(size, L'\0');
    DWORD length = r5_diag_gate::envW(name, &result[0], size);
    if (!length || length >= size) return {};
    result.resize(length); return result;
}
// True for drive-letter or UNC absolute paths.
bool absolute(const std::wstring& p) {
    return (p.size() >= 3 && ((p[0] >= L'A' && p[0] <= L'Z') || (p[0] >= L'a' && p[0] <= L'z')) && p[1] == L':' && (p[2] == L'\\' || p[2] == L'/')) ||
        (p.size() >= 3 && p[0] == L'\\' && p[1] == L'\\' && p[2] != L'\\');
}
}
// Strict decimal parse into result; false on empty, non-digit or overflow.
bool number(const std::wstring& value, unsigned& result) {
    if (value.empty()) return false;
    result = 0;
    for (wchar_t c : value) {
        if (c < L'0' || c > L'9' || result > ((std::numeric_limits<unsigned>::max)() - unsigned(c - L'0')) / 10) return false;
        result = result * 10 + unsigned(c - L'0');
    }
    return true;
}
// Retains the first call's render targets and checks later calls bind the same ones.
bool sameOutputs(ID3D11DeviceContext* context) {
    ID3D11RenderTargetView* raw[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT]{};
    ID3D11DepthStencilView* depth = nullptr;
    context->OMGetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, raw, &depth);
    bool same = true;
    for (unsigned i = 0; i < D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT; ++i) {
        if (!captured) retainedTargets[i].Attach(raw[i]);
        else { if (retainedTargets[i].Get() != raw[i]) same = false; if (raw[i]) raw[i]->Release(); }
    }
    if (!captured) retainedDepth.Attach(depth);
    else { if (retainedDepth.Get() != depth) same = false; if (depth) depth->Release(); }
    return same;
}
void configure(bool valid, bool light, bool motion, bool retiredMode) noexcept {
    motionMode = motion;
    lightMode = light;
    try {
        if (done) return;
        if (retiredMode) { error("PiP, lens and linked capture modes were retired"); return; }
        if (!frozen::enabled()) { if (motion) error("motion requires -r4_freeze"); return; }
        if (!valid) { error("requires -r4_draw_capture -r4_stationary -r4_snapshot"); return; }
        if (motion && light) { error("conflicting motion mode"); return; }
        auto value = environment(L"OGSR_FREEZE_ORDINAL");
        if (!light && !value.empty() && !number(value, selected)) { error("invalid ordinal"); return; }
        SetLastError(ERROR_SUCCESS);
        DWORD countSize = r5_diag_gate::envW(L"OGSR_FREEZE_COUNT", nullptr, 0);
        DWORD countError = GetLastError();
        if (countSize || countError != ERROR_ENVVAR_NOT_FOUND) {
            if (!number(environment(L"OGSR_FREEZE_COUNT"), captureCount) || captureCount < 1 || captureCount > 8) { error("invalid count"); return; }
        }
        if (motion && captureCount != 1) { error("motion requires count 1"); return; }
        if (light && captureCount != 1) { error("conflicting light and count"); return; }
        if (!light && selected > (std::numeric_limits<unsigned>::max)() - (captureCount - 1)) { error("ordinal range overflow"); return; }
        survey = environment(L"OGSR_FREEZE_SURVEY") == L"1";
        if (survey) {
            if (motion || light || selected || captureCount != 1)
                error("survey requires static ordinal zero and count one");
            return;
        }
        path = environment(L"OGSR_FREEZE_PATH");
        if (!absolute(path)) error("OGSR_FREEZE_PATH must be absolute");
    } catch (...) { error("unexpected exception during configuration"); }
}
// Output path for the next capture: motion frames append ".<index>.main", others suffix per capture index after the first.
std::wstring outputPath() {
    if (motionMode) return path + L"." + std::to_wstring(captured) + L".main";
    return captured ? path + L"." + std::to_wstring(captured) : path;
}
void rejectLight() noexcept { if (lightMode && frozen::enabled() && !done) error("lighting draw missed or wrong issue"); }
bool before(ID3D11DeviceContext* context, unsigned frame, unsigned ordinal, bool eligible,
    unsigned count, unsigned start, int base, bool light) noexcept {
    try {
        if (done || !frozen::enabled() || light != lightMode) return false;
        if (survey) {
            if (!eligible) return false;
            if (observations.size() >= 4096 || (surveyContext && surveyContext.Get() != context)) {
                error("invalid survey context or capacity"); return false;
            }
            surveyContext = context;
            Microsoft::WRL::ComPtr<ID3D11Device> device;
            context->GetDevice(&device);
            D3D11_QUERY_DESC desc{D3D11_QUERY_OCCLUSION, 0};
            SurveyDraw sample{frame, ordinal, {}};
            if (FAILED(device->CreateQuery(&desc, &sample.query))) { error("survey query creation"); return false; }
            observations.push_back(std::move(sample));
            context->Begin(observations.back().query.Get());
            return true;
        }
        if (motionMode && captured && frame == lastMotionFrame) return false;
        if (!light) {
            const unsigned expected = selected + (motionMode ? 0 : captured);
            if (ordinal < expected) return false;
            if (ordinal > expected) { error("ordinal gap"); return false; }
        }
        if (!eligible) { error("selected draw is not eligible or stationary snapshot is disabled"); return false; }
        const std::wstring output = outputPath();
        DWORD attributes = GetFileAttributesW(output.c_str());
        if (attributes != INVALID_FILE_ATTRIBUTES || (GetLastError() != ERROR_FILE_NOT_FOUND && GetLastError() != ERROR_PATH_NOT_FOUND)) {
            error("output path already exists or cannot be checked"); return false;
        }
        if (captureCount > 1 && !sameOutputs(context)) { error("output attachments changed"); return false; }
        std::string reason;
        if (!frozen::capture(context, count, start, base, draw, reason)) { error(reason.c_str()); return false; }
        if (vkproof::active()) proof = vkproof::snapshot(context, draw);
        draw.frame = frame;
        // The R5 baseline captures the main view, which is view 1 in the archive format.
        draw.view = 1;
        draw.ordinal = ordinal;
        capturingLight = light;
        return true;
    } catch (const std::exception& e) { error(e.what()); }
      catch (...) { error("unexpected exception during capture"); }
    return false;
}
void after(ID3D11DeviceContext* context) noexcept {
    if (survey) { context->End(observations.back().query.Get()); return; }
    struct DrawReset { ~DrawReset() { draw = {}; } } reset; // clears the pending draw on scope exit
    bool reserved = false;
    std::wstring output;
    try {
        output = outputPath();
        std::string reason;
        if (!frozen::after(context, draw, reason)) { error(reason.c_str()); return; }
        HANDLE file = CreateFileW(output.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE) { error("cannot create new output file"); return; }
        CloseHandle(file); reserved = true;
        frozen::write(output.c_str(), draw);
        if (vkproof::active()) vkproof::write(output, proof);
        // Opt-in synchronous twin. R4 remains the sole producer of game-visible pixels.
        if (environment(L"OGSR_VK_TWIN") == L"1") {
            if (!motionMode || !vkproof::active() || draw.ordinal != 0 || !draw.gs.code.empty()) {
                error("Vulkan twin requires proven moving terrain"); return;
            }
            wchar_t name[32768];
            const DWORD len = GetModuleFileNameW(nullptr, name, 32768);
            if (!len || len >= 32768) { error("Vulkan twin executable path"); return; }
            const std::wstring exe(name, len);
            const auto baseDir = exe.substr(0, exe.find_last_of(L"\\/") + 1) + L"r5_vk_twin\\";
            const auto module = LoadLibraryExW((baseDir + L"r5_vk_twin.dll").c_str(), nullptr,
                                                LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
            if (!module) { Msg("R5VKTWIN load error %u", GetLastError()); error("Vulkan twin missing"); return; }
            using Twin = int (__cdecl*)(const wchar_t*, const wchar_t*, char*, unsigned);
            const auto twin = reinterpret_cast<Twin>(GetProcAddress(module, "ReplayTerrain"));
            char report[512] = {};
            const int result = twin ? twin(output.c_str(), baseDir.c_str(), report, sizeof report) : -1;
            const BOOL unloaded = FreeLibrary(module);
            Msg("R5VKTWIN frame=%u view=%u result=%d unloaded=%d %s", draw.frame, draw.view, result, unloaded, report);
            if (result != 0 || !unloaded) { error("Vulkan twin failed"); return; }
        }
        if (capturingLight) Msg("R4LIGHT begin %u", draw.frame);
        Msg("R4FREEZE ok %u %u %u %d %u %u", draw.frame, draw.view, draw.ordinal, draw.base, draw.start, draw.count);
        if (capturingLight) Msg("R4LIGHT end %u", draw.frame);
        if (motionMode) lastMotionFrame = draw.frame;
        if (++captured == (motionMode ? 2u : captureCount)) { done = true; releaseOutputs(); }
    } catch (const std::exception& e) { if (reserved) DeleteFileW(output.c_str()); error(e.what()); }
      catch (...) { if (reserved) DeleteFileW(output.c_str()); error("unexpected exception during write"); }
}
bool finish(bool lastFrame) noexcept {
    try {
        if (survey) {
            bool valid = !done && !observations.empty();
            const auto deadline = GetTickCount64() + 10000;
            if (valid) surveyContext->Flush();
            for (auto& sample : observations) {
                if (!valid) break;
                HRESULT hr;
                while ((hr = surveyContext->GetData(sample.query.Get(), &sample.samples,
                    sizeof(sample.samples), D3D11_ASYNC_GETDATA_DONOTFLUSH)) == S_FALSE &&
                    GetTickCount64() < deadline) Sleep(1);
                valid = hr == S_OK;
            }
            if (valid) {
                for (const auto& sample : observations)
                    Msg("R4SURVEY %u %u %u %llu", sample.frame, 1u, sample.ordinal, sample.samples);
                Msg("R4SURVEY end %zu", observations.size());
            } else Msg("R4SURVEY error");
            observations.clear();
            surveyContext.Reset();
            survey = false;
            done = true;
            return valid;
        }
        if (failed) return false;
        if (motionMode && !lastFrame && !done && captured == 1) return true;
        if (!done && frozen::enabled()) error(lightMode ? "lighting draw was not captured" : "selected ordinal range was not captured");
        return !failed && (!motionMode || captured == 2);
    } catch (...) { error("unexpected exception during finalization"); return false; }
}
}
#include "r4_shadow_capture.h"
