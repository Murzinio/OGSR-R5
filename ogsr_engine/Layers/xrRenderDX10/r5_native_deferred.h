#pragma once
#include "../../Include/r5_fix_switches.h"
#include "../../Include/r5_diag_gate.h"

// r5_native_deferred.h — deferred-lighting pass.
//
// Author — Muse Spark 1.3 (T3 Code harness).
//
// Standalone header-only unit. No PCH, no engine includes — only the
// Windows SDK, WRL and the C++ standard library, plus the real target,
// shader and lighting headers (r5_native_light_targets.h,
// level_deferred_shader.h, level_lighting.h, level_gbuffer_shader.h).
// C++20, NOMINMAX, namespace r5::native. CPU-recorded D3D12 work only;
// no waits, no CPU or GPU readbacks here, no exceptions escape.
//
// One DeferredPass is owned per view alongside that view's LightTargets.
// The caller invokes record() on an active validated
// level_lighting::Stream, independently per retired frame slot AND view.
// The caller owns the extent (taken from the ID texture), retirement,
// and the per-slot-per-view Upload lifetime and resizing. All resources
// start and end in D3D12_RESOURCE_STATE_RENDER_TARGET; record()
// transitions only the inputs each pass reads to
// PIXEL_SHADER_RESOURCE and restores everything to RENDER_TARGET before
// returning, so no pass binds an SRV against a live RTV of the same
// texture. The caller restores viewport, root signature, PSO and heaps
// after record() returns.
//
// Per record(): bind the full viewport/scissor, bind
// LightTargets::srvHeap() once with t0..t4 plus t6..t13 plus t15 as one
// table of three ranges (t5 and t14 stay root SRVs, so the table skips
// them), root CBVs for b0 at VA+0 and LevelReceiver b1 at VA+512 in a
// 1024-byte upload, a root SRV for t5 lightWords at lights VA+0 and a
// root SRV for t14 localWords at lights VA+65536 (one upload of
// 65536 + 11536 bytes, both uploads map write-only with an explicit
// empty read range, never read), static linear-clamp s0,
// comparison-clamp s1 and far-border comparison s2 samplers, fresh
// TextureCube SRVs at heap slots 5/6 for the two required environment
// cubemaps (non-owned; the caller keeps the WeatherPass::Upload alive;
// never transitioned here), receiver depth maps (owned by ShadowTargets,
// sampled only by PSAccum and null when inactive, plus camera t11),
// local depth array at slot 11 and cookies at slots 12/13 (all
// non-owned, sampled only by PSAccum, null when local shadowing is off
// or the second cookie is unused; both cookies stay ModelCache-resident
// and are never transitioned here), one single-target
// OMSetRenderTargets per
// pass (no depth, no blend, no cull, no clears), then DrawInstanced(3,
// 1, 0, 0) per pixel shader in order: PSAccum into the Accum plane,
// PSResolve into the Scene plane (sky is prepopulated there; ID 0
// pixels are discarded so the sky survives), PSDisplay into the
// caller-owned RGBA8_UNORM displayRtv (a distinct resource). Between
// Resolve and Display the sampled Lit/Transparent/BloomInput boundaries
// bracket scene particles and the distortion mask
// clear/draw/capture/combine into Scene before BloomInput. Between the
// shadow/camera restore and the Accum-to-Resolve transition, the
// Emissive and lamp draws run into the Accum plane (plus the main-view bloom
// plane) via the caller's EmissivePass: on sampled views the pre-emission
// Accum is captured first, then the pass records, then the main view
// captures bloom. The deferred heap/root, triangle list and
// viewport/scissor are restored before Resolve rebinds its constants and
// tables. The emissive stream rides on forwardView (a null pass skips it).
// The transparent stream rides on forwardView->transparent with its pass,
// per-view target and shared cache (all null when inactive): begin runs
// once after the forward draws using the emissive ShadowModels and the
// Resolve environment0, both particle calls interleave the sorted (phase
// 2) and glass (phase 3) meshes by ordinal with UINT_MAX flushes, glass
// alone still triggers the distortion combine, and the target must
// report complete() before BloomInput. The local depth array rides on
// forwardView->local (trailing, null when inactive): the caller-owned
// profile-sized R24G8_TYPELESS 80-slice array, validated with the volume
// stream; the projected cookies are borrowed from models and never
// transitioned.
//
// Shaders compile once per device (strictness + O3, SM5) from
// std::string(level_gbuffer::source) + "\n" + level_deferred::source,
// and every entry point is D3DReflect-validated against the exact
// frozen registers (b0 288 bytes incl. fogNear/fogFar plus the Direct
// response/unscaledSun tail; t5 raw light words over the first 64 KiB of
// the lights upload and t14 raw local words over the trailing 11536 bytes;
// PSResolve additionally requires t6/t7 TextureCubes and the s0
// sampler) and single-SV_Target0 signatures.
// FXC thins entry-local dead bindings under O3, so each entry is
// checked for its required subset (Accum: b0/b1 t0/t1/t2/t5/t8/t9/t10/t11
// t12/t13/t14/t15 s1/s2; Resolve: b0 t0/t1/t2/t3/t6/t7 s0; Display: t4).
// The receiver and local resources are forbidden in Resolve/Display.
// Every reflected binding must match a
// frozen register exactly — no fallback, fail closed. A
// second device is rejected until reset() (call it only while the
// queue is idle for this instance). No D3D11 calls. No counters.

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <bit>
#include <windows.h>
#include <shellapi.h>
#include <cwchar>
#include <d3d12.h>
#include <d3dcompiler.h>
#include <wrl/client.h>

#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

#include "../../Include/level_catalog.h"
#include "../../Include/level_checked.h"
#include "../../Include/level_deferred_shader.h"
#include "../../Include/r5_audit.h"
#include "../../Include/r5_fix_switches.h"
#include "../../Include/level_gbuffer_shader.h"
#include "../../Include/level_lamp_mask.h"
#include "../../Include/level_emissive.h"
#include "../../Include/level_forward.h"
#include "../../Include/level_lighting.h"
#include "../../Include/level_local.h"
#include "../../Include/level_receiver.h"
#include "../../Include/level_texture.h"
#include "../../Include/level_transparent.h"
#include "../../Include/level_view.h"
#include "r5_native_cones.h"
#include "r5_native_timers.h"
#include "r5_native_distortion.h"
#include "r5_native_emissive.h"
#include "r5_native_emissive_target.h"
#include <optional>

#include "r5_native_forward.h"
#include "r5_native_fx_capture.h"
#include "r5_native_light_targets.h"
#include "r5_native_models.h"
#include "r5_native_particles.h"
#include "r5_native_shadow_models.h"
#include "r5_native_shadow_targets.h"
#include "r5_native_storm.h"
#include "r5_native_sun_volume.h"
#include "r5_native_transparent.h"
#include "r5_native_transparent_cache.h"
#include "r5_native_volumetric.h"
#include "r5_native_wet.h"
#include "r5_native_puddle.h"
#include "r5_native_ssr.h"

#include "r5_native_fail.h"
#include "../../Include/r5_shader.h"

namespace r5::native
{

// Redraws the local shadow slices of lamp batch k (lead 413).
struct LocalBatchDraw
{
    void* context;
    HRESULT (*render)(void* context, std::uint32_t batch);
};

// Records the native deferred light and display passes that consume the view's G-buffer.
// R4 performs the corresponding accumulation and resolve in accum_direct, accum_spot and phase_combine.
class DeferredPass
{
public:
    // Per-slot-per-view upload pair, kept alive by the caller until the
    // submission that references it retires. Buffers are UPLOAD heaps
    // (constants: 1024 bytes, b0 at VA+0 using 288/512 bytes and b1 at
    // VA+512 using 400/512 bytes, both zero-padded; lights: 65536 + 16
    // + 64*144 bytes, count*64 used for t5 and one 16-byte header plus
    // one 144-byte row per local volume for t14 at VA+65536); refilled
    // on every
    // record(), mapped write-only with an explicit empty read range and
    // never mapped for reading.
    // Check mode only (-r5_lamp_mask_check): what PSAccum counts for one view and frame slot, read
    // by drainCheck once the GPU has finished with it.
    struct LampCheck
    {
        Microsoft::WRL::ComPtr<ID3D12Resource> counts, zero, read; // kCheckBytes each
        std::vector<level_lighting::Light> rows; // batch 0's rows of the counted view
        level_lighting::Light control{};         // the lamp that lit the most pixels of it
        bool hasControl = false;
        bool pending = false; // counts are on their way to `read`
        bool pip = false;
        int cleared = -1; // the row cleared in the counted view's masks
        std::uint32_t batches = 0;
        unsigned csvFrame = 0;
    };

    struct Upload
    {
        // Starts with no mapped upload memory. The upload owner is unique per frame slot.
        Upload() = default;
        Upload(const Upload&) = delete;
        Upload& operator=(const Upload&) = delete;
        // Transfers the upload mappings to a new slot owner.
        Upload(Upload&& other) noexcept { *this = std::move(other); }
        Upload& operator=(Upload&& other) noexcept
        {
            if (this != &other)
            {
                constants_ = std::move(other.constants_);
                lights_ = std::move(other.lights_);
                masks_ = std::move(other.masks_);
                maskBuilder_ = std::move(other.maskBuilder_);
                maskWords_ = std::move(other.maskWords_);
                std::memcpy(maskOffset_, other.maskOffset_, sizeof(maskOffset_));
                check_ = std::move(other.check_);
                device_ = other.device_;
                other.device_ = nullptr;
            }
            return *this;
        }
        // Unmaps slot storage when its owner releases it.
        ~Upload() = default;

    private:
        friend class DeferredPass;
        Microsoft::WRL::ComPtr<ID3D12Resource> constants_;
        Microsoft::WRL::ComPtr<ID3D12Resource> lights_;
        // Lamp masks of each batch (level_lamp_mask.h), t17 at masks_ + maskOffset_[batch] bytes.
        Microsoft::WRL::ComPtr<ID3D12Resource> masks_;
        level_lamp_mask::Builder maskBuilder_;
        std::vector<std::uint32_t> maskWords_;
        UINT64 maskOffset_[level_local::kBatchSlots]{};
        std::unique_ptr<LampCheck> check_; // made only in check mode
        ID3D12Device* device_ = nullptr; // creating device; non-owned
    };

    // Keeps the device-bound pipelines under one owner.
    DeferredPass() = default;
    DeferredPass(const DeferredPass&) = delete;
    DeferredPass& operator=(const DeferredPass&) = delete;
    // Releases the device-bound pipeline state.
    ~DeferredPass() = default;

    // Check mode: reads the counts this slot's view is waiting for. The GPU has finished the slot.
    void drainCheck(Upload& upload) noexcept
    try
    {
        if (upload.check_ && upload.check_->pending)
            readCheck(*upload.check_);
    }
    catch (...)
    {
    }

    // The counts were recorded on a list that is not submitted: there is nothing to read.
    static void dropCheck(Upload& upload) noexcept
    {
        if (upload.check_)
            upload.check_->pending = false;
    }

    // Logs what was summed since the last line, before the slots go.
    void flushCheck() noexcept
    try
    {
        for (unsigned view = 0; view < 2; ++view)
            if (checkSum_[view].since != 0)
                logCheck(view);
    }
    catch (...)
    {
    }

    // Records Accum -> Resolve -> Display for one view. All pointers
    // and handles must be live through submission; the Upload must
    // outlive it too. The caller passes view.atmosphere fog endpoints
    // (fogNear, fogFar, in view-depth units); they are validated here
    // against the level_atmosphere rules (finite, fogNear >= 0,
    // fogFar > fogNear) and written onto the returned constants before
    // upload. env0/env1 are the required environment cubemaps (square
    // Texture2D x6, single mip, weather UNORM formats, edge <= 4096);
    // both are validated, bound as fresh TextureCube SRVs at heap slots
    // 5/6, and never transitioned. direct is the view's
    // level_lighting::Direct terms: record requires direct.active plus a
    // passing validateDirect, then bit-copies direct.response onto the
    // constants.response tail and direct.sun onto constants.unscaledSun.
    // Fails closed (E_INVALIDARG on bad input, E_UNEXPECTED on
    // state/identity mismatch, device status on creation failure); never
    // throws.
    // Rest-of-M1: when true, the display draw writes linear colour
    // (PSDisplayLinear) because the 1I grade pass applies the single
    // display map later; default keeps the provisional SDR map.
    void setDisplayLinear(bool linear) { displayLinear_ = linear; }
    // N9 fix resolve_copy: the caller reads Scene itself and overwrites the colour hub later, so the
    // display draw, which only copies Scene there, is left out. Scene stays in RENDER_TARGET.
    void setSkipDisplay(bool skip) { skipDisplay_ = skip; }
    // Native-only: forward draws and water blend into the encoded Scene, as in R4.
    void setForwardEncoded(bool encoded) { forwardEncoded_ = encoded; }
    // PiP views resolve only inside the published
    // sampling bounds; nullptr restores the full-target scissor.
    void setScissorOverride(const D3D12_RECT* rect)
    {
        scissorOverrideActive_ = rect != nullptr;
        if (rect)
            scissorOverride_ = *rect;
    }

    // Records lighting and resolve into caller-owned targets. Returns the first failed resource, binding or recording operation.
    HRESULT record(ID3D12Device* device, ID3D12GraphicsCommandList* list,
        LightTargets& targets, ID3D12Resource* id,
        D3D12_CPU_DESCRIPTOR_HANDLE displayRtv,
        const level_lighting::Stream& stream, Upload& upload,
        float fogNear, float fogFar, ID3D12Resource* env0,
        ID3D12Resource* env1,
        const level_lighting::Direct& direct,
        const level_receiver::Stream& receiver,
        const ShadowTargets* shadow, ID3D12Resource* cameraDepth,
        FxCapture* fxCapture,
        FrameArena* arena = nullptr,
        ParticlePass* particlePass = nullptr,
        ParticlePass::Target* particleTarget = nullptr,
        const level_particles::Stream* particles = nullptr,
        const float* particleViewProjection = nullptr,
        const ModelCache* models = nullptr,
        D3D12_GPU_DESCRIPTOR_HANDLE positionData = {},
        D3D12_CPU_DESCRIPTOR_HANDLE cameraDsv = {},
        DistortionPass* distortionPass = nullptr,
        DistortionPass::Target* distortionTarget = nullptr,
        ForwardPass* forwardPass = nullptr,
        ForwardPass::Target* forwardTarget = nullptr,
        const level_view::View* forwardView = nullptr,
        WaterPipeline* waterPipeline = nullptr,
        ID3D12Resource* sky0 = nullptr,
        ID3D12Resource* sky1 = nullptr,
        EmissivePass* emissivePass = nullptr,
        EmissiveTarget* emissiveTarget = nullptr,
        std::vector<std::uint32_t>* emissiveIssued = nullptr,
        ShadowModels* emissiveMeshes = nullptr,
        TransparentPass* transparentPass = nullptr,
        TransparentPass::Target* transparentTarget = nullptr,
        const TransparentCache* transparentCache = nullptr,
        ID3D12Resource* localDepth = nullptr,
        bool pointRaw = false, bool heightFog = false,
        bool skyBlend = false, const LocalBatchDraw* batchDraw = nullptr,
        bool zeroLamps = false /* the view's, taken at collection */,
        bool pip = false /* the scope view */) noexcept
    {
        try
        {
            if (device == nullptr || list == nullptr || id == nullptr)
                return E_INVALIDARG;
            if (displayRtv.ptr == 0)
                return E_INVALIDARG;
            if (!std::isfinite(fogNear) || fogNear < 0.0f ||
                !std::isfinite(fogFar) || !(fogFar > fogNear))
            {
                return E_INVALIDARG;
            }

            if (!ready_)
            {
                const HRESULT hr = ensure(device);
                if (FAILED(hr))
                    return hr;
            }
            else if (device_ != device)
            {
                return R5_UNEXPECTED; // second device: reset() first
            }

            if (!level_lighting::validate(stream) || !stream.active)
                return E_INVALIDARG;
            if (!direct.active || !level_lighting::validateDirect(direct))
                return E_INVALIDARG;
            if (!level_receiver::validate(receiver) ||
                receiver.active != (shadow != nullptr))
            {
                return E_INVALIDARG;
            }
            if (stream.lights.size() > 1024)
                return E_INVALIDARG;
            if ((forwardPass == nullptr) != (forwardTarget == nullptr) ||
                (forwardPass == nullptr) != (forwardView == nullptr))
            {
                return E_INVALIDARG;
            }
            if (forwardPass != nullptr &&
                (!forwardView->forward.active ||
                    !ForwardPass::validateView(*forwardView, level_checked::recheck()) ||
                    !forwardTarget->prepared() ||
                    forwardTarget->generation() !=
                        forwardView->forward.generation))
            {
                return E_INVALIDARG;
            }
            const bool forwardWater = forwardPass != nullptr &&
                ForwardPass::hasWater(forwardView->forward);
            if (forwardWater &&
                (waterPipeline == nullptr || sky0 == nullptr ||
                    sky1 == nullptr || arena == nullptr ||
                    models == nullptr || forwardTarget == nullptr ||
                    !forwardTarget->hasWater()))
            {
                return E_INVALIDARG;
            }
            if (!forwardWater &&
                (waterPipeline != nullptr || sky0 != nullptr ||
                    sky1 != nullptr))
            {
                return E_INVALIDARG;
            }
            // A missing pass cannot silently skip: emission is armed
            // exactly when the forward stream is active on forwardView.
            // Inactive views keep a null pass and skip below, preserving
            // all inactive behavior.
            const bool forwardEmissiveContext = forwardView != nullptr &&
                forwardView->forward.active;
            if ((emissivePass != nullptr) != forwardEmissiveContext)
                return E_INVALIDARG;
            if ((emissivePass == nullptr) != (emissiveTarget == nullptr) ||
                (emissivePass == nullptr) != (emissiveIssued == nullptr) ||
                (emissivePass == nullptr) != (emissiveMeshes == nullptr))
            {
                return E_INVALIDARG;
            }
            // The transparent pass, per-view target and shared cache
            // travel together and only with an active particle context
            // (transparent implies forward implies particles, enforced by
            // the live gates; the particle calls below own both flushes).
            if ((transparentPass == nullptr) !=
                    (transparentTarget == nullptr) ||
                (transparentPass == nullptr) !=
                    (transparentCache == nullptr))
            {
                return E_INVALIDARG;
            }
            if (transparentPass != nullptr && particlePass == nullptr)
                return E_INVALIDARG;
            // The emissive stream rides on forwardView and is real
            // exactly when the forward stream is active with a matching
            // generation. Validated here (inspect false, inactive too) so
            // a stale view fails closed before anything is recorded; the
            // target was prepared against this view's Accum with bloom
            // exactly on the main view.
            const level_emissive::Stream* emissiveStream = nullptr;
            if (emissivePass != nullptr)
            {
                if (models == nullptr || forwardView == nullptr)
                    return E_INVALIDARG;
                emissiveStream = &forwardView->emissive;
                if (!emissiveStream->active ||
                    (level_checked::recheck() && !level_emissive::validate(*emissiveStream,
                        forwardView->viewProjection, false)))
                {
                    return E_INVALIDARG;
                }
                if (!forwardView->forward.active ||
                    emissiveStream->generation !=
                        forwardView->forward.generation)
                {
                    return E_INVALIDARG;
                }
                if (forwardPass == nullptr || forwardTarget == nullptr)
                    return E_INVALIDARG;
                const bool emissivePip = forwardView->pip;
                if (emissivePip ? emissiveTarget->bloomRtv().ptr != 0
                                : emissiveTarget->bloomRtv().ptr == 0)
                {
                    return E_INVALIDARG;
                }
            }
            // The stream rides on forwardView trailing
            // View::transparent and is real exactly when the emissive
            // stream is active with a matching generation. Validated here
            // (inspect false, active only — inactive views keep nulls and
            // skip below) so a stale view fails closed before anything is
            // recorded; begin() runs after the forward draws below.
            const level_transparent::Stream* transparentStream = nullptr;
            if (transparentPass != nullptr)
            {
                if (models == nullptr || forwardView == nullptr ||
                    transparentTarget == nullptr ||
                    transparentCache == nullptr || emissiveMeshes == nullptr)
                {
                    return E_INVALIDARG;
                }
                transparentStream = &forwardView->transparent;
                if (!transparentStream->active ||
                    (level_checked::recheck() && !level_transparent::validate(*transparentStream,
                        forwardView->viewProjection,
                        level_catalog::instance(),
                        level_texture::instance(), false)))
                {
                    return E_INVALIDARG;
                }
                if (emissivePass == nullptr || emissiveStream == nullptr ||
                    transparentStream->generation !=
                        emissiveStream->generation)
                {
                    return E_INVALIDARG;
                }
            }
            // Local light: the stream rides on forwardView trailing
            // View::local and is armed exactly with the emissive context
            // (forward active). Validated here (inspect false, inactive
            // too) so a stale view fails closed before anything records.
            // Inactive or missing views imply no localDepth; an active but
            // empty stream binds the same null local SRVs with no
            // transitions and a header of active=1, count=0; a nonempty
            // stream needs the profile-sized 80-slice R24G8_TYPELESS depth
            // array plus the borrowed cookie(s).
            const level_local::Stream* localStream = nullptr;
            const bool localActive = forwardView != nullptr &&
                forwardView->local.active;
            if (localActive != forwardEmissiveContext)
                return E_INVALIDARG;
            ID3D12Resource* localCookieRes = nullptr;
            ID3D12Resource* localCookie2Res = nullptr;
            if (!localActive)
            {
                if (localDepth != nullptr)
                    return E_INVALIDARG;
            }
            else
            {
                localStream = &forwardView->local;
                const std::uint32_t imageCount = static_cast<std::uint32_t>(
                    level_texture::instance().names.size());
                if (level_checked::recheck() && !level_local::validate(*localStream, stream,
                        level_catalog::instance(), imageCount, false))
                {
                    return E_INVALIDARG;
                }
                if (localStream->volumes.size() >
                    level_local::kMaxTotalVolumes)
                {
                    return E_INVALIDARG;
                }
                if (localStream->volumes.empty())
                {
                    if (localDepth != nullptr)
                        return E_INVALIDARG;
                }
                else
                {
                    if (localDepth == nullptr)
                        return E_INVALIDARG;
                    if (FAILED(validateLocalDepth(localDepth, localStream->sizes.array)))
                        return E_INVALIDARG;
                    if (localStream->cookie != nullptr)
                    {
                        if (models == nullptr)
                            return E_INVALIDARG;
                        if (FAILED(models->borrow(
                                localStream->cookie.get(),
                                &localCookieRes)) ||
                            localCookieRes == nullptr)
                        {
                            return E_INVALIDARG;
                        }
                        if (FAILED(validateLocalCookie(localCookieRes,
                                *localStream->cookie)))
                        {
                            return E_INVALIDARG;
                        }
                    }
                    // Second projected cookie: borrowed and validated with
                    // the same ModelCache lookup and typed-desc check as
                    // the first; null when the view uses a single cookie.
                    if (localStream->cookie2 != nullptr)
                    {
                        if (models == nullptr)
                            return E_INVALIDARG;
                        if (FAILED(models->borrow(
                                localStream->cookie2.get(),
                                &localCookie2Res)) ||
                            localCookie2Res == nullptr)
                        {
                            return E_INVALIDARG;
                        }
                        if (FAILED(validateLocalCookie(localCookie2Res,
                                *localStream->cookie2)))
                        {
                            return E_INVALIDARG;
                        }
                    }
                    // A nonzero mask without its image fails closed: the
                    // shader would otherwise sample a null t15.
                    if (localStream->cookie2Mask.any() &&
                        localStream->cookie2 == nullptr)
                    {
                        return E_INVALIDARG;
                    }
                }
            }

            const D3D12_RESOURCE_DESC idDesc = id->GetDesc();
            if (idDesc.Dimension != D3D12_RESOURCE_DIMENSION_TEXTURE2D ||
                idDesc.Format != DXGI_FORMAT_R32_UINT ||
                idDesc.DepthOrArraySize != 1 || idDesc.MipLevels != 1 ||
                idDesc.SampleDesc.Count != 1 ||
                idDesc.SampleDesc.Quality != 0 || idDesc.Width == 0 ||
                idDesc.Height == 0)
            {
                return E_INVALIDARG;
            }
            if (idDesc.Flags & D3D12_RESOURCE_FLAG_DENY_SHADER_RESOURCE)
                return E_INVALIDARG;
            const UINT width = static_cast<UINT>(idDesc.Width);
            const UINT height = idDesc.Height;
            if (width > LightTargets::kMaxDimension ||
                height > LightTargets::kMaxDimension)
            {
                return E_INVALIDARG;
            }
            if (static_cast<UINT64>(width) * static_cast<UINT64>(height) >
                LightTargets::kMaxPixels)
            {
                return E_INVALIDARG;
            }

            // Owned planes must exist with the ID extent and RT-capable
            // formats; the SRV heap must be shader-visible with all five
            // contiguous slots; both write RTVs must be present and the
            // display RTV must name a distinct resource.
            const DXGI_FORMAT wantFormat[LightTargets::kPlaneCount] = {
                DXGI_FORMAT_R8G8B8A8_UNORM, DXGI_FORMAT_R16G16B16A16_FLOAT,
                DXGI_FORMAT_R16G16B16A16_FLOAT,
                DXGI_FORMAT_R16G16B16A16_FLOAT,
            };
            const LightTargets::Plane planes[LightTargets::kPlaneCount] = {
                LightTargets::Plane::Albedo, LightTargets::Plane::Position,
                LightTargets::Plane::Accum, LightTargets::Plane::Scene,
            };
            for (unsigned i = 0; i < LightTargets::kPlaneCount; ++i)
            {
                ID3D12Resource* plane = targets.texture(planes[i]);
                if (plane == nullptr)
                    return R5_UNEXPECTED;
                const D3D12_RESOURCE_DESC planeDesc = plane->GetDesc();
                if (planeDesc.Dimension !=
                        D3D12_RESOURCE_DIMENSION_TEXTURE2D ||
                    planeDesc.Width != width || planeDesc.Height != height ||
                    planeDesc.DepthOrArraySize != 1 || planeDesc.MipLevels != 1 ||
                    planeDesc.Format != wantFormat[i] ||
                    planeDesc.SampleDesc.Count != 1)
                {
                    return E_INVALIDARG;
                }
                if (!(planeDesc.Flags &
                        D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET))
                {
                    return E_INVALIDARG;
                }
            }
            ID3D12DescriptorHeap* srvHeap = targets.srvHeap();
            if (srvHeap == nullptr ||
                srvHeap->GetDesc().Type !=
                    D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV ||
                !(srvHeap->GetDesc().Flags &
                    D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE) ||
                srvHeap->GetDesc().NumDescriptors < LightTargets::kSrvCount)
            {
                return R5_UNEXPECTED;
            }
            for (unsigned i = 0; i < LightTargets::kSrvCount; ++i)
            {
                if (targets.srv(i).ptr == 0)
                    return R5_UNEXPECTED;
            }
            // Both environment cubemaps are required; the caller keeps
            // the WeatherPass::Upload textures alive through submission.
            // They are sampled read-only here and never transitioned.
            if (FAILED(validateEnv(env0)) || FAILED(validateEnv(env1)))
                return E_INVALIDARG;
            if (shadow != nullptr && FAILED(validateShadow(*shadow)))
                return E_INVALIDARG;
            if (receiver.active &&
                FAILED(validateCameraDepth(cameraDepth, width, height)))
            {
                return E_INVALIDARG;
            }
            targets.clearStandIn();
            const D3D12_CPU_DESCRIPTOR_HANDLE accumRtv =
                targets.rtv(LightTargets::Plane::Accum);
            const D3D12_CPU_DESCRIPTOR_HANDLE sceneRtv =
                targets.rtv(LightTargets::Plane::Scene);
            if (accumRtv.ptr == 0 || sceneRtv.ptr == 0)
                return R5_UNEXPECTED;
            if (displayRtv.ptr == accumRtv.ptr ||
                displayRtv.ptr == sceneRtv.ptr ||
                displayRtv.ptr ==
                    targets.rtv(LightTargets::Plane::Albedo).ptr ||
                displayRtv.ptr ==
                    targets.rtv(LightTargets::Plane::Position).ptr)
            {
                return E_INVALIDARG;
            }

            HRESULT hr = ensureUpload(device, upload);
            if (FAILED(hr))
                return hr;
            hr = fillUpload(
                stream, width, height, fogNear, fogFar, direct, receiver,
                upload, localStream, pointRaw, heightFog, skyBlend, zeroLamps);
            if (FAILED(hr))
                return hr;
            // N9 candidate 9: one choice for all lamp batches of this view. Without masks the view is
            // drawn with the loop over every row; they never refuse the pass.
            const bool masksOff = r5_fix_switches::off(r5_fix_switches::Fix::lamp_masks);
            // Check mode: without its counters a view can't be checked and takes the loop over every row.
            LampCheck* const check = maskCheckOn() && !masksOff ? beginCheck(device, upload) : nullptr;
            const bool masks = !masksOff && (!maskCheckOn() || check != nullptr) &&
                fillMasks(device, stream, width, height, upload, localStream, zeroLamps, check);
            if (!masks && maskCheckOn())
                logUnchecked(masksOff);

            // Fresh environment TextureCube SRVs on every record. The
            // resources stay non-owned (WeatherPass::Upload lifetime)
            // and are never transitioned: they are already readable.
            writeEnvSrv(device, targets, LightTargets::kEnvSrvStart, env0);
            writeEnvSrv(device, targets, LightTargets::kEnvSrvStart + 1,
                env1);
            writeShadowSrvs(device, targets, shadow);
            writeCameraDepthSrv(device, targets,
                receiver.active ? cameraDepth : nullptr);
            // Local slots: real depth array + borrowed cookies only
            // on an active nonempty stream, initialized nulls otherwise.
            // Both cookies stay ModelCache-resident: never transitioned.
            writeLocalDepthSrv(device, targets, localDepth);
            writeLocalCookieSrv(device, targets, localCookieRes);
            writeLocalCookie2Srv(device, targets, localCookie2Res);

            ID3D12Resource* albedo =
                targets.texture(LightTargets::Plane::Albedo);
            ID3D12Resource* position =
                targets.texture(LightTargets::Plane::Position);
            ID3D12Resource* accum =
                targets.texture(LightTargets::Plane::Accum);
            ID3D12Resource* scene =
                targets.texture(LightTargets::Plane::Scene);

            // R4 draw_rain: wet the G-buffer before anything reads it.
            if (forwardView != nullptr && forwardView->storm && forwardView->storm->wet)
            {
                D3D12_VIEWPORT whole{};
                whole.Width = static_cast<float>(width);
                whole.Height = static_cast<float>(height);
                whole.MaxDepth = 1.0f;
                const D3D12_RECT inside = scissorOverrideActive_
                    ? scissorOverride_
                    : D3D12_RECT{ 0, 0, static_cast<LONG>(width),
                        static_cast<LONG>(height) };
                const PassScope pass(list, r5_gpu::Pass::wet);
                const HRESULT wetHr = wet_.apply(device, list, position,
                    targets.rtv(LightTargets::Plane::Position), albedo,
                    targets.rtv(LightTargets::Plane::Albedo), whole, inside,
                    *forwardView->storm->wet);
                if (FAILED(wetHr))
                    return wetHr;
            }

            // Enter: the Accum pass inputs leave RT. The Accum shader
            // samples the albedoGloss plane (t1) for the direct BRDF, so
            // Albedo joins ID and Position here, ahead of the Accum draw,
            // and stays readable through Resolve; everything returns to RT
            // in the leave barriers below. The local depth array joins
            // only around PSAccum, exactly like the camera depth.
            // Pass times of the record, in its order; the cones, the sun volume and the emissive
            // draws take their part out of the lights.
            PassScope stage(list, r5_gpu::Pass::lights, 0);
            D3D12_RESOURCE_BARRIER enter[8]{};
            enter[0] = detail::transition(
                id, D3D12_RESOURCE_STATE_RENDER_TARGET,
                D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
            enter[1] = detail::transition(
                position, D3D12_RESOURCE_STATE_RENDER_TARGET,
                D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
            enter[2] = detail::transition(
                albedo, D3D12_RESOURCE_STATE_RENDER_TARGET,
                D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
            UINT enterCount = 3;
            if (shadow != nullptr)
            {
                for (unsigned i = 0; i < ShadowTargets::kMapCount; ++i)
                {
                    enter[enterCount++] = detail::transition(
                        shadow->texture(i),
                        D3D12_RESOURCE_STATE_DEPTH_WRITE,
                        D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
                }
                enter[enterCount++] = detail::transition(
                    cameraDepth, D3D12_RESOURCE_STATE_DEPTH_WRITE,
                    D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
            }
            // Non-null only on an active nonempty local stream (validated
            // above); neither cookie is ever transitioned here.
            const bool localBound = localDepth != nullptr;
            if (localBound)
            {
                enter[enterCount++] = detail::transition(
                    localDepth, D3D12_RESOURCE_STATE_DEPTH_WRITE,
                    D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
            }
            list->ResourceBarrier(enterCount, enter);

            ID3D12DescriptorHeap* heaps[1] = { srvHeap };
            list->SetDescriptorHeaps(1, heaps);
            list->SetGraphicsRootSignature(root_.Get());

            D3D12_VIEWPORT viewport{};
            viewport.Width = static_cast<float>(width);
            viewport.Height = static_cast<float>(height);
            viewport.MaxDepth = 1.0f;
            list->RSSetViewports(1, &viewport);
            const D3D12_RECT scissor = scissorOverrideActive_
                ? scissorOverride_
                : D3D12_RECT{ 0, 0, static_cast<LONG>(width),
                    static_cast<LONG>(height) };
            list->RSSetScissorRects(1, &scissor);
            list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

            if (masks && check != nullptr) // the counters start at zero
            {
                list->CopyResource(check->counts.Get(), check->zero.Get());
                const D3D12_RESOURCE_BARRIER count = detail::transition(check->counts.Get(),
                    D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
                list->ResourceBarrier(1, &count);
            }

            // Accum: reads t0 (id) + t1 (albedoGloss) + t2 (position) +
            // t5 (lights) + t12/t13/t14/t15 (local words and cookies).
            list->SetPipelineState(masks ? psoAccum_.Get() : psoAccumLoop_.Get());
            list->SetGraphicsRootConstantBufferView(0,
                upload.constants_->GetGPUVirtualAddress());
            list->SetGraphicsRootConstantBufferView(3,
                upload.constants_->GetGPUVirtualAddress() + 512);
            list->SetGraphicsRootShaderResourceView(1,
                upload.lights_->GetGPUVirtualAddress());
            list->SetGraphicsRootShaderResourceView(4,
                upload.lights_->GetGPUVirtualAddress() + kLightsBytes);
            if (masks) // the loop over every row does not read root 5
                list->SetGraphicsRootShaderResourceView(5,
                    upload.masks_->GetGPUVirtualAddress() + upload.maskOffset_[0]);
            if (masks && check != nullptr)
                list->SetGraphicsRootUnorderedAccessView(6, check->counts->GetGPUVirtualAddress());
            list->SetGraphicsRootDescriptorTable(2, targets.srv(0));
            list->OMSetRenderTargets(1, &accumRtv, FALSE, nullptr);
            list->DrawInstanced(3, 1, 0, 0);

            // Further lamp batches (Claude Sonnet 5.6): the caller redraws the shadow slices, then
            // their light is added. Constants and t14 rows are per batch, so nothing the list still
            // reads is overwritten.
            level_local::Batches batches;
            if (localStream != nullptr && localBound &&
                !level_local::planBatches(localStream->volumes, batches))
                return E_INVALIDARG;
            // Light cones (Claude Opus 5.6): summed apart while the slices still hold the batch's lamps.
            const auto addCones = [&](std::uint32_t batch) -> HRESULT
            {
                if (arena == nullptr)
                    return E_INVALIDARG;
                const PassScope pass(list, r5_gpu::Pass::cones);
                const HRESULT coneHr = conePass_.record(device, list, *arena, *cones_, *localStream,
                    stream.lights, batches.first(batch), batches.end[batch], targets.srv(2),
                    targets.srv(LightTargets::kLocalDepthSrv));
                list->SetGraphicsRootSignature(root_.Get());
                return coneHr;
            };
            if (cones_ != nullptr && batches.count != 0)
            {
                const HRESULT coneHr = addCones(0);
                if (FAILED(coneHr))
                    return coneHr;
            }
            for (std::uint32_t k = 1; k < batches.count; ++k)
            {
                if (batchDraw == nullptr)
                    return E_INVALIDARG;
                stage.batch(k);
                const D3D12_RESOURCE_BARRIER toWrite = detail::transition(localDepth,
                    D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_DEPTH_WRITE);
                list->ResourceBarrier(1, &toWrite);
                const HRESULT batchHr = batchDraw->render(batchDraw->context, k);
                if (FAILED(batchHr))
                    return batchHr;
                const D3D12_RESOURCE_BARRIER toRead = detail::transition(localDepth,
                    D3D12_RESOURCE_STATE_DEPTH_WRITE, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
                list->ResourceBarrier(1, &toRead);
                list->SetDescriptorHeaps(1, heaps);
                list->SetGraphicsRootSignature(root_.Get());
                list->RSSetViewports(1, &viewport);
                list->RSSetScissorRects(1, &scissor);
                list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
                list->SetPipelineState(masks ? psoAccumAdd_.Get() : psoAccumLoopAdd_.Get());
                list->SetGraphicsRootConstantBufferView(0,
                    upload.constants_->GetGPUVirtualAddress() + kBatchConstantsOff + (k - 1) * 512);
                list->SetGraphicsRootConstantBufferView(3,
                    upload.constants_->GetGPUVirtualAddress() + 512);
                list->SetGraphicsRootShaderResourceView(1,
                    upload.lights_->GetGPUVirtualAddress() + batches.first(k) * sizeof(level_lighting::Light));
                list->SetGraphicsRootShaderResourceView(4,
                    upload.lights_->GetGPUVirtualAddress() + kLightsBytes + k * kLocalBlockStride);
                if (masks)
                    list->SetGraphicsRootShaderResourceView(5,
                        upload.masks_->GetGPUVirtualAddress() + upload.maskOffset_[k]);
                if (masks && check != nullptr)
                    list->SetGraphicsRootUnorderedAccessView(6,
                        check->counts->GetGPUVirtualAddress() + k * level_lamp_mask::kCheckStride);
                list->SetGraphicsRootDescriptorTable(2, targets.srv(0));
                list->OMSetRenderTargets(1, &accumRtv, FALSE, nullptr);
                list->DrawInstanced(3, 1, 0, 0);
                if (cones_ != nullptr)
                {
                    const HRESULT coneHr = addCones(k);
                    if (FAILED(coneHr))
                        return coneHr;
                }
            }

            if (masks && check != nullptr)
                endCheck(list, *check, (std::max)(batches.count, 1u), pip);

            stage.batch(r5_gpu::kNoBatch); // what follows is `lights` of no batch
            // R4 accum_direct_volumetric: the far cascade is still readable here.
            if (sunPass_ != nullptr && sunTarget_ != nullptr && sunInputs_ != nullptr && shadow != nullptr)
            {
                if (arena == nullptr)
                    return E_INVALIDARG;
                const PassScope pass(list, r5_gpu::Pass::sun_volumetric);
                const HRESULT sunHr = sunPass_->record(device, list, *arena, *sunTarget_, *sunInputs_, receiver,
                    stream.projection, targets.srv(2), targets.srv(LightTargets::kShadowSrvStart + 2));
                if (FAILED(sunHr))
                    return sunHr;
                list->SetGraphicsRootSignature(root_.Get());
            }

            if (shadow != nullptr)
            {
                D3D12_RESOURCE_BARRIER restoreShadow[
                    ShadowTargets::kMapCount]{};
                for (unsigned i = 0; i < ShadowTargets::kMapCount; ++i)
                {
                    restoreShadow[i] = detail::transition(
                        shadow->texture(i),
                        D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,
                        D3D12_RESOURCE_STATE_DEPTH_WRITE);
                }
                list->ResourceBarrier(ShadowTargets::kMapCount,
                    restoreShadow);
                const D3D12_RESOURCE_BARRIER restoreCamera =
                    detail::transition(cameraDepth,
                        D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,
                        D3D12_RESOURCE_STATE_DEPTH_WRITE);
                list->ResourceBarrier(1, &restoreCamera);
            }
            if (localBound)
            {
                const D3D12_RESOURCE_BARRIER restoreLocal =
                    detail::transition(localDepth,
                        D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,
                        D3D12_RESOURCE_STATE_DEPTH_WRITE);
                list->ResourceBarrier(1, &restoreLocal);
            }

            // Emissive and lamp draws run into Accum (plus the
            // main-view bloom plane) between the shadow/camera restore
            // and Resolve. The viewport/scissor are the caller's, Accum
            // is still a render target and the camera depth is
            // DEPTH_WRITE, matching the pass contract. On sampled views
            // the pre-emission Accum is captured first, then the pass
            // records on every active view, then the sampled main view
            // captures bloom.
            if (emissivePass != nullptr)
            {
                if (emissiveTarget == nullptr || emissiveIssued == nullptr ||
                    emissiveMeshes == nullptr || emissiveStream == nullptr ||
                    models == nullptr || arena == nullptr ||
                    cameraDsv.ptr == 0)
                {
                    return E_INVALIDARG;
                }
                const PassScope pass(list, r5_gpu::Pass::emissive);
                const bool emissiveSampled =
                    !forwardView->directory.empty();
                if (emissiveSampled)
                {
                    const HRESULT directHr =
                        emissiveTarget->captureDirect(list);
                    if (FAILED(directHr))
                        return directHr;
                }
                const HRESULT emissiveHr = emissivePass->record(device, list,
                    arena, *emissiveMeshes, *models, *emissiveStream,
                    forwardView->viewProjection, forwardView->pip, accumRtv,
                    emissiveTarget->bloomRtv(), cameraDsv, emissiveSampled,
                    *emissiveIssued, viewport);
                if (FAILED(emissiveHr))
                    return emissiveHr;
                if (emissiveSampled && !forwardView->pip)
                {
                    const HRESULT bloomHr =
                        emissiveTarget->captureBloom(list);
                    if (FAILED(bloomHr))
                        return bloomHr;
                }
                // Restore the deferred descriptor heap, root signature,
                // viewport/scissor and topology before Resolve rebinds
                // its constants and tables.
                ID3D12DescriptorHeap* restoreEmissiveHeaps[1] = { srvHeap };
                list->SetDescriptorHeaps(1, restoreEmissiveHeaps);
                list->SetGraphicsRootSignature(root_.Get());
                list->RSSetViewports(1, &viewport);
                list->RSSetScissorRects(1, &scissor);
                list->IASetPrimitiveTopology(
                    D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
            }

            // Resolve inputs join SRV (Albedo is already readable from
            // the Accum enter barriers); Accum leaves RT after its write.
            stage.next(r5_gpu::Pass::resolve);
            const D3D12_RESOURCE_BARRIER toResolve = detail::transition(
                accum, D3D12_RESOURCE_STATE_RENDER_TARGET,
                D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
            list->ResourceBarrier(1, &toResolve);

            if (skyBlend)
            {
                // Scene still holds the sky only: copy it for PSResolve.
                ID3D12Resource* skyCopy = targets.skyCopy();
                if (skyCopy == nullptr)
                    return R5_UNEXPECTED;
                D3D12_RESOURCE_BARRIER copy[2] = {
                    detail::transition(scene, D3D12_RESOURCE_STATE_RENDER_TARGET,
                        D3D12_RESOURCE_STATE_COPY_SOURCE),
                    detail::transition(skyCopy, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,
                        D3D12_RESOURCE_STATE_COPY_DEST)};
                list->ResourceBarrier(2, copy);
                list->CopyResource(skyCopy, scene);
                copy[0] = detail::transition(scene, D3D12_RESOURCE_STATE_COPY_SOURCE,
                    D3D12_RESOURCE_STATE_RENDER_TARGET);
                copy[1] = detail::transition(skyCopy, D3D12_RESOURCE_STATE_COPY_DEST,
                    D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
                list->ResourceBarrier(2, copy);
            }

            // Resolve: reads t0 t1 t2 t3 (accum), writes Scene.
            list->SetPipelineState(psoResolve_.Get());
            list->SetGraphicsRootConstantBufferView(0,
                upload.constants_->GetGPUVirtualAddress());
            list->SetGraphicsRootConstantBufferView(3,
                upload.constants_->GetGPUVirtualAddress() + 512);
            list->SetGraphicsRootShaderResourceView(1,
                upload.lights_->GetGPUVirtualAddress());
            list->SetGraphicsRootShaderResourceView(4,
                upload.lights_->GetGPUVirtualAddress() + kLightsBytes);
            list->SetGraphicsRootDescriptorTable(2, targets.srv(0));
            list->OMSetRenderTargets(1, &sceneRtv, FALSE, nullptr);
            list->DrawInstanced(3, 1, 0, 0);

            if ((particlePass == nullptr) != (distortionPass == nullptr) ||
                (particleTarget == nullptr) != (distortionTarget == nullptr))
            {
                return E_INVALIDARG;
            }
            // Lit, transparent and bloom-input readbacks capture the
            // FP16 Scene boundary independently. Every copy returns Scene
            // to RENDER_TARGET before the next insertion point. Live
            // phase 1/2 particles run between Lit and Transparent on all
            // active views, sampled or not; particle distortion runs between
            // Transparent and BloomInput into the dedicated mask and is
            // combined into Scene before BloomInput.
            if (fxCapture != nullptr)
            {
                HRESULT captureHr = fxCapture->capture(
                    list, FxCapture::Stage::Lit);
                if (FAILED(captureHr))
                    return captureHr;
            }
            // R4 phase_combine: screen-space reflections on the resolved scene,
            // before any forward draw.
            if (ssr_ != nullptr && ssr_->active && (arena == nullptr || !puddleSky_[0] || !puddleSky_[1]))
            {
                // Running number of views left without reflections; logged at 1, 2, 4, 8...
                if (std::has_single_bit(++ssrOmits_) && ssr_->log)
                {
                    char line[96];
                    std::snprintf(line, sizeof(line), "R5OMIT %u ssr reason=%s count=%llu",
                        ssrFrame_, arena == nullptr ? "no_arena" : "no_sky_cube", ssrOmits_);
                    ssr_->log(line);
                }
            }
            else if (ssr_ != nullptr && ssr_->active)
            {
                const PassScope pass(list, r5_gpu::Pass::ssr);
                const HRESULT ssrHr = ssrPass_.record(device, list, *arena, scene, sceneRtv, position, albedo,
                    puddleSky_[0], puddleSky_[1], viewport, scissor, *ssr_, stream.view, stream.projection,
                    ssrPip_);
                if (FAILED(ssrHr))
                    return ssrHr;
                ID3D12DescriptorHeap* ssrRestore[1] = { srvHeap };
                list->SetDescriptorHeaps(1, ssrRestore);
                list->SetGraphicsRootSignature(root_.Get());
                list->RSSetViewports(1, &viewport);
                list->RSSetScissorRects(1, &scissor);
                list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
            }
            // Priority-one Vertex + Water forward draws run after the
            // Lit capture and before the phase 1 particle draws, on every FX
            // view sampled or not. When water draws are present Scene is
            // snapshotted once (COPY_SOURCE, then restored to RT and the
            // snapshot to PS_RESOURCE) before ANY forward draw so water
            // samples pre-forward Lit and never reads writable Scene in the
            // vertex pass loop. The following particle pass rebinds its own
            // state.
            // Priority-1 static forward and water write R4's encoded values
            // and blend in that domain. The scope covers them, the particles
            // and the sorted glass, and ends before distortion.
            stage.next(r5_gpu::Pass::forward);
            std::optional<ParticlePass::GammaScope> forwardGamma;
            // Where the draws inside the scope go: the scene, or an image beside it (GammaScope).
            ID3D12Resource* drawScene = scene;
            D3D12_CPU_DESCRIPTOR_HANDLE drawRtv = sceneRtv;
            if (forwardPass != nullptr)
            {
                if (forwardTarget == nullptr || forwardView == nullptr ||
                    cameraDsv.ptr == 0)
                {
                    return E_INVALIDARG;
                }
                // Rain splashes, streaks, bolt and puddles blend in the same
                // domain and share this scope.
                const bool stormDraws = forwardView->storm &&
                    (!forwardView->storm->draws.empty() || forwardView->storm->puddles);
                if (stormDraws && (arena == nullptr || particlePass == nullptr || particleTarget == nullptr))
                    return E_INVALIDARG;
                if (stormDraws || (forwardEncoded_ && particlePass != nullptr && particleTarget != nullptr &&
                    !forwardView->forward.draws.empty()))
                {
                    forwardGamma.emplace();
                    const HRESULT gammaHr = forwardGamma->begin(*particlePass, list,
                        *particleTarget, scene, sceneRtv, viewport, scissor);
                    if (FAILED(gammaHr))
                        return gammaHr;
                    drawScene = forwardGamma->drawScene;
                    drawRtv = forwardGamma->drawRtv;
                }
                if (forwardWater)
                {
                    const HRESULT snapshotHr = forwardTarget->captureScene(
                        list, drawScene);
                    if (FAILED(snapshotHr))
                        return snapshotHr;
                }
                // R4 RenderLast order: rain splashes and thunderbolt come first
                // in render_forward; water above keeps the pre-rain copy.
                if (stormDraws)
                {
                    const level_storm::Frame& storm = *forwardView->storm;
                    if (storm.puddles)
                    {
                        const HRESULT copyHr = puddle_.snapshot(device, list, drawScene);
                        if (FAILED(copyHr))
                            return copyHr;
                    }
                    if (!storm.draws.empty())
                    {
                        const HRESULT stormHr = storm_.record(device, list, *arena,
                            drawScene, drawRtv, position, cameraDsv, viewport, scissor,
                            forwardView->viewProjection, storm, accum, stormBlur_, stormOmitStreaks_);
                        if (FAILED(stormHr))
                            return stormHr;
                    }
                    if (storm.puddles)
                    {
                        const HRESULT puddleHr = puddle_.record(device, list, *arena,
                            drawRtv, position, cameraDsv, viewport, scissor,
                            forwardView->viewProjection, *storm.puddles, env0, env1,
                            puddleSky_[0], puddleSky_[1]);
                        if (FAILED(puddleHr))
                            return puddleHr;
                    }
                }
                const HRESULT forwardHr = forwardPass->record(list,
                    *forwardView, *forwardTarget, drawRtv, cameraDsv,
                    viewport, scissor, waterPipeline, arena, position,
                    accum, models, sky0, sky1);
                if (FAILED(forwardHr))
                    return forwardHr;
            }
            // Begin once after the forward draws and
            // before the particle calls below, on every active view
            // (sampled or not). The pass resolves staged assets through
            // the shared ModelCache, the emissive ShadowModels and the
            // shared TransparentCache with the same environment0 as the
            // Resolve above; inactive views keep nulls and skip.
            stage.next(r5_gpu::Pass::particles);
            if (transparentPass != nullptr)
            {
                if (transparentStream == nullptr ||
                    transparentTarget == nullptr ||
                    transparentCache == nullptr || models == nullptr ||
                    emissiveMeshes == nullptr || forwardView == nullptr)
                {
                    return E_INVALIDARG;
                }
                const bool transparentSampled =
                    !forwardView->directory.empty();
                const HRESULT beginHr = transparentPass->begin(device,
                    *forwardView, *transparentStream, *models,
                    *emissiveMeshes, *transparentCache, env0,
                    *transparentTarget, transparentSampled);
                if (FAILED(beginHr))
                    return beginHr;
            }
            if (particlePass != nullptr)
            {
                if (arena == nullptr || particleTarget == nullptr ||
                    particles == nullptr ||
                    particleViewProjection == nullptr || models == nullptr ||
                    cameraDsv.ptr == 0 || distortionPass == nullptr ||
                    distortionTarget == nullptr)
                {
                    return E_INVALIDARG;
                }
                const D3D12_CPU_DESCRIPTOR_HANDLE particleSceneRtv =
                    forwardGamma.has_value() ? drawRtv : targets.rtv(LightTargets::Plane::Scene);
                if (particleSceneRtv.ptr == 0)
                    return R5_UNEXPECTED;
                const HRESULT particleHr = particlePass->record(list,
                    arena, *particles, particleViewProjection, *models,
                    positionData, *particleTarget, particleSceneRtv,
                    cameraDsv, viewport, scissor, drawScene, transparentPass,
                    transparentTarget, forwardGamma.has_value());
                if (FAILED(particleHr))
                    return particleHr;
            }
            // R4 phase_combine_volumetric: volumetric light joins the encoded scene before distortion.
            ID3D12Resource* const sunRays = sunTarget_ != nullptr && sunTarget_->drawn() ? sunTarget_->texture() : nullptr;
            ID3D12Resource* const lampCones = cones_ != nullptr && cones_->drawn() != 0 ? cones_->texture() : nullptr;
            if (sunRays != nullptr || lampCones != nullptr)
            {
                if (arena == nullptr || particlePass == nullptr || particleTarget == nullptr)
                    return E_INVALIDARG;
                const PassScope pass(list, r5_gpu::Pass::volumetric_combine);
                if (!forwardGamma.has_value())
                {
                    forwardGamma.emplace();
                    const HRESULT gammaHr = forwardGamma->begin(*particlePass, list,
                        *particleTarget, scene, sceneRtv, viewport, scissor);
                    if (FAILED(gammaHr))
                        return gammaHr;
                    drawScene = forwardGamma->drawScene;
                    drawRtv = forwardGamma->drawRtv;
                }
                const HRESULT volumeHr = volumetric_.record(device, list, *arena, sunRays, lampCones, drawRtv);
                if (FAILED(volumeHr))
                    return volumeHr;
            }
            stage.next(r5_gpu::Pass::forward);
            forwardGamma.reset(); // decode
            if (forwardPass != nullptr || particlePass != nullptr)
            {
                // Restore the deferred descriptor heap, root signature,
                // viewport/scissor and topology before the remaining
                // boundaries and PSDisplay. Display rebinds root params.
                ID3D12DescriptorHeap* restoreHeaps[1] = { srvHeap };
                list->SetDescriptorHeaps(1, restoreHeaps);
                list->SetGraphicsRootSignature(root_.Get());
                list->RSSetViewports(1, &viewport);
                list->RSSetScissorRects(1, &scissor);
                list->IASetPrimitiveTopology(
                    D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
            }
            if (fxCapture != nullptr)
            {
                HRESULT captureHr = fxCapture->capture(
                    list, FxCapture::Stage::Transparent);
                if (FAILED(captureHr))
                    return captureHr;
            }
            stage.next(r5_gpu::Pass::distortion);
            // Transparent glass (family 6) enters this cleared mask
            // merged by ordinal with particlePass->recordDistortion()
            // below, before capture/combine and BloomInput; the pass
            // pointers ride both particle calls. Particle distortion rows
            // issue here in stream order alongside the glass meshes.
            if (particlePass != nullptr)
            {
                HRESULT distHr = distortionPass->clearMask(
                    list, *distortionTarget);
                if (FAILED(distHr))
                    return distHr;
                UINT distortionIssued = 0;
                distHr = particlePass->recordDistortion(list, *particleTarget,
                    distortionTarget->maskRtv(), cameraDsv, *models,
                    positionData, viewport, scissor, distortionIssued,
                    transparentPass, transparentTarget);
                if (FAILED(distHr))
                    return distHr;
                // Sampled views capture tight RGBA8 .distort.raw even when
                // the mask is clear only; unsampled targets reject capture.
                if (distortionTarget->sampled())
                {
                    distHr = distortionTarget->captureMask(list);
                    if (FAILED(distHr))
                        return distHr;
                }
                // No-distortion stays bit-exact: combine only when a Phase
                // 3 particle sprite or a glass mesh drew. Glass alone (no
                // particle distortion) must still combine.
                const bool glassDrew = transparentStream != nullptr &&
                    !transparentStream->distort.empty();
                if (distortionIssued != 0 || glassDrew)
                {
                    const bool standIn = !r5_fix_switches::off(r5_fix_switches::Fix::gpu_scene);
                    distHr = distortionPass->combine(list, *distortionTarget,
                        scene, position, standIn);
                    if (FAILED(distHr))
                        return distHr;
                    if (standIn)
                    {
                        // From here the combined image is the scene: nothing is copied back.
                        distHr = targets.standIn(device, distortionTarget->scratchTexture());
                        if (FAILED(distHr))
                            return distHr;
                        scene = targets.texture(LightTargets::Plane::Scene);
                        if (fxCapture != nullptr)
                            fxCapture->retarget(scene);
                    }
                }
                // Both transparent phases flushed above (sorted in record,
                // glass in recordDistortion); a live target must report
                // complete before BloomInput. Inactive views skip.
                if (transparentPass != nullptr &&
                    (transparentTarget == nullptr ||
                        !transparentTarget->complete()))
                {
                    return R5_UNEXPECTED;
                }
                // Restore the deferred descriptor heap, root signature,
                // viewport/scissor and topology before BloomInput and
                // PSDisplay.
                ID3D12DescriptorHeap* restoreHeaps[1] = { srvHeap };
                list->SetDescriptorHeaps(1, restoreHeaps);
                list->SetGraphicsRootSignature(root_.Get());
                list->RSSetViewports(1, &viewport);
                list->RSSetScissorRects(1, &scissor);
                list->IASetPrimitiveTopology(
                    D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
            }
            if (fxCapture != nullptr)
            {
                HRESULT captureHr = fxCapture->capture(
                    list, FxCapture::Stage::BloomInput);
                if (FAILED(captureHr))
                    return captureHr;
            }

            // Display reads t4 (scene) only; the just-written Scene
            // leaves RT, everything else is already a readable input.
            stage.next(r5_gpu::Pass::resolve); // the display draw
            if (!skipDisplay_)
            {
                const D3D12_RESOURCE_BARRIER toDisplay = detail::transition(
                    scene, D3D12_RESOURCE_STATE_RENDER_TARGET,
                    D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
                list->ResourceBarrier(1, &toDisplay);

                list->SetPipelineState(displayLinear_
                    ? psoDisplayLinear_.Get() : psoDisplay_.Get());
                list->SetGraphicsRootConstantBufferView(0,
                    upload.constants_->GetGPUVirtualAddress());
                list->SetGraphicsRootConstantBufferView(3,
                    upload.constants_->GetGPUVirtualAddress() + 512);
                list->SetGraphicsRootShaderResourceView(1,
                    upload.lights_->GetGPUVirtualAddress());
                list->SetGraphicsRootShaderResourceView(4,
                    upload.lights_->GetGPUVirtualAddress() + kLightsBytes);
                list->SetGraphicsRootDescriptorTable(2, targets.displaySrv());
                list->OMSetRenderTargets(1, &displayRtv, FALSE, nullptr);
                list->DrawInstanced(3, 1, 0, 0);
            }

            // Leave: every resource back to RT for the caller. Scene, the last, only left it for the
            // display draw.
            const D3D12_RESOURCE_BARRIER leave[5] = {
                detail::transition(
                    id, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,
                    D3D12_RESOURCE_STATE_RENDER_TARGET),
                detail::transition(
                    albedo, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,
                    D3D12_RESOURCE_STATE_RENDER_TARGET),
                detail::transition(
                    position, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,
                    D3D12_RESOURCE_STATE_RENDER_TARGET),
                detail::transition(
                    accum, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,
                    D3D12_RESOURCE_STATE_RENDER_TARGET),
                detail::transition(
                    scene, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,
                    D3D12_RESOURCE_STATE_RENDER_TARGET),
            };
            list->ResourceBarrier(skipDisplay_ ? 4 : 5, leave);
            return S_OK;
        }
        catch (...)
        {
            return E_FAIL;
        }
    }

    // The live renderer records the rain map into this before record().
    WetPass& wet() noexcept { return wet_; }

    // Weather sky cubes for puddle reflections (needed without level water too).
    void setPuddleSky(ID3D12Resource* sky0, ID3D12Resource* sky1) noexcept
    {
        puddleSky_[0] = sky0;
        puddleSky_[1] = sky1;
    }

    // Wet reflections for the next record(); null or inactive: none. sky cubes from setPuddleSky.
    void setSsr(const level_view::Ssr* ssr, bool pip, uint32_t frame) noexcept
    {
        ssr_ = ssr;
        ssrFrame_ = frame;
        ssrPip_ = pip;
    }

    // Previous frame's blur_4 for the rain streaks, in PIXEL_SHADER_RESOURCE;
    // null reads black. The caller keeps it alive for the recorded list.
    void setStormBlur(ID3D12Resource* blur, bool omitStreaks = false) noexcept
    {
        stormBlur_ = blur;
        stormOmitStreaks_ = omitStreaks;
    }

    // The volumetric sun of the next record; any null draws none. Borrowed.
    void setSunVolume(SunVolumePass* pass, SunVolumeTarget* target,
        const level_post_shafts::VolumetricInputs* inputs) noexcept
    {
        sunPass_ = pass;
        sunTarget_ = target;
        sunInputs_ = inputs;
    }
    // With the sun mode selected, this pass owns its combine pipeline before the first ray.
    HRESULT prepareVolumetric(ID3D12Device* device) { return volumetric_.ensure(device); }

    // Where the next record sums the lamps' light cones; null draws none.
    void setCones(ConeTarget* cones) noexcept { cones_ = cones; }
    // With the option on, this pass owns its cone and combine pipelines before the first cone.
    HRESULT prepareCones(ID3D12Device* device)
    {
        const HRESULT hr = conePass_.ensure(device);
        return FAILED(hr) ? hr : volumetric_.ensure(device);
    }

    // Releases every compiled object and forgets the device. Call only
    // while the queue is idle for this instance. Idempotent.
    // Verified idle only: the passes that carry the level sampler.
    void resetSamplers() noexcept
    {
        storm_.reset();
        wet_.reset();
        puddle_.reset();
        stormBlur_ = nullptr;
    }

    // Drops all deferred PSOs and shared state after the caller has retired their use.
    void reset() noexcept
    {
        psoAccum_.Reset();
        psoAccumAdd_.Reset();
        psoAccumLoop_.Reset();
        psoAccumLoopAdd_.Reset();
        psoResolve_.Reset();
        psoDisplay_.Reset();
        psoDisplayLinear_.Reset();
        root_.Reset();
        vs_.Reset();
        psAccum_.Reset();
        psResolve_.Reset();
        psDisplay_.Reset();
        psDisplayLinear_.Reset();
        storm_.reset();
        wet_.reset();
        puddle_.reset();
        ssrPass_.reset();
        conePass_.reset();
        volumetric_.reset();
        cones_ = nullptr;
        setSunVolume(nullptr, nullptr, nullptr);
        ssrOmits_ = 0;
        ssr_ = nullptr;
        stormBlur_ = nullptr;
        device_ = nullptr;
        ready_ = false;
    }

private:
    struct detail
    {
        // Transitions the entire resource at a lighting pass's producer-consumer boundary.
        static D3D12_RESOURCE_BARRIER transition(ID3D12Resource* resource,
            D3D12_RESOURCE_STATES before, D3D12_RESOURCE_STATES after)
        {
            D3D12_RESOURCE_BARRIER barrier{};
            barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
            barrier.Transition.pResource = resource;
            barrier.Transition.StateBefore = before;
            barrier.Transition.StateAfter = after;
            barrier.Transition.Subresource =
                D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
            return barrier;
        }

        // One frozen shader binding: exact register, class, shape and
        // byte size. The contract pins SRV
        // registers, not their spellings, so only cbuffer names match.
        struct FrozenBinding
        {
            const char* name; // null: match register only
            UINT type; // D3D_SHADER_INPUT_TYPE
            UINT slot;
            UINT count;
            UINT dimension; // D3D_SRV_DIMENSION, 0 for cbuffers
            UINT bytes; // cbuffer size, 0 for SRVs
        };

        static constexpr FrozenBinding kFrozen[] = {
            { "DeferredConstants", 0 /*CBUFFER*/, 0, 1, 0, 288 },
            { nullptr, 2 /*TEXTURE*/, 0, 1,
                4 /*TEXTURE2D*/, 0 }, // t0 objectId
            { nullptr, 2 /*TEXTURE*/, 1, 1,
                4 /*TEXTURE2D*/, 0 }, // t1 albedoGloss
            { nullptr, 2 /*TEXTURE*/, 2, 1,
                4 /*TEXTURE2D*/, 0 }, // t2 positionData
            { nullptr, 2 /*TEXTURE*/, 3, 1,
                4 /*TEXTURE2D*/, 0 }, // t3 accumulated
            { nullptr, 2 /*TEXTURE*/, 4, 1,
                4 /*TEXTURE2D*/, 0 }, // t4 scene
            { nullptr, 7 /*BYTEADDRESS*/, 5, 1,
                1 /*BUFFER*/, 0 }, // t5 lightWords (raw 64 KiB)
            { nullptr, 2 /*TEXTURE*/, 6, 1,
                9 /*TEXTURECUBE*/, 0 }, // t6 environment 0
            { nullptr, 2 /*TEXTURE*/, 7, 1,
                9 /*TEXTURECUBE*/, 0 }, // t7 environment 1
            { nullptr, 3 /*SAMPLER*/, 0, 1,
                0 /*UNKNOWN*/, 0 }, // s0 environment sampler
            { "LevelReceiver", 0 /*CBUFFER*/, 1, 1, 0, 400 },
            { nullptr, 2 /*TEXTURE*/, 8, 1,
                4 /*TEXTURE2D*/, 0 }, // t8 near receiver
            { nullptr, 2 /*TEXTURE*/, 9, 1,
                4 /*TEXTURE2D*/, 0 }, // t9 middle receiver
            { nullptr, 2 /*TEXTURE*/, 10, 1,
                4 /*TEXTURE2D*/, 0 }, // t10 far receiver
            { nullptr, 3 /*SAMPLER*/, 1, 1,
                0 /*UNKNOWN*/, 0 }, // s1 receiver comparison
            { nullptr, 3 /*SAMPLER*/, 2, 1,
                0 /*UNKNOWN*/, 0 }, // s2 far receiver comparison
            { nullptr, 2 /*TEXTURE*/, 11, 1,
                4 /*TEXTURE2D*/, 0 }, // t11 camera depth
            { nullptr, 2 /*TEXTURE*/, 12, 1,
                5 /*TEXTURE2DARRAY*/, 0 }, // t12 local depth array
            { nullptr, 2 /*TEXTURE*/, 13, 1,
                4 /*TEXTURE2D*/, 0 }, // t13 local cookie
            { nullptr, 7 /*BYTEADDRESS*/, 14, 1,
                1 /*BUFFER*/, 0 }, // t14 local words (raw 11536 B tail)
            { nullptr, 2 /*TEXTURE*/, 15, 1,
                4 /*TEXTURE2D*/, 0 }, // t15 second local cookie
            { nullptr, 2 /*TEXTURE*/, 16, 1,
                4 /*TEXTURE2D*/, 0 }, // t16 sky copy (Resolve, M3)
            { nullptr, 7 /*BYTEADDRESS*/, 17, 1,
                1 /*BUFFER*/, 0 }, // t17 lamp masks of the batch (Accum, N9)
            { nullptr, 8 /*UAV_RWBYTEADDRESS*/, 1, 1,
                1 /*BUFFER*/, 0 }, // u1 lamp counters (Accum, check mode, N9)
        };

        // Looks up an allowed shader binding by resource kind and register index.
        static const FrozenBinding* find(UINT type, UINT slot) noexcept
        {
            for (const FrozenBinding& frozen : kFrozen)
            {
                if (frozen.type == type && frozen.slot == slot)
                    return &frozen;
            }
            return nullptr;
        }

        // Every reflected binding must match a frozen register exactly
        // (thinned entries simply reflect fewer of them); each required
        // mask bit must be present. requiredMask bit i = kFrozen[i].
        static HRESULT checkBindings(ID3D11ShaderReflection* reflection,
            UINT requiredMask, UINT forbiddenMask = 0) noexcept
        {
            try
            {
                if (reflection == nullptr)
                    return E_INVALIDARG;
                D3D11_SHADER_DESC desc{};
                if (FAILED(reflection->GetDesc(&desc)))
                    return E_FAIL;
                const UINT type = (desc.Version >> 16) & 0xFFFF;
                if (type != 0) // pixel shader
                    return E_INVALIDARG;
                if ((((desc.Version >> 4) & 0xF) != 5) ||
                    ((desc.Version & 0xF) != 0))
                {
                    return HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED);
                }
                UINT seenMask = 0;
                for (UINT i = 0; i < desc.BoundResources; ++i)
                {
                    D3D11_SHADER_INPUT_BIND_DESC bind{};
                    if (FAILED(reflection->GetResourceBindingDesc(i, &bind)) ||
                        bind.Name == nullptr)
                    {
                        return E_FAIL;
                    }
                    const FrozenBinding* frozen = find(
                        static_cast<UINT>(bind.Type), bind.BindPoint);
                    if (frozen == nullptr || bind.BindCount != frozen->count)
                        return E_INVALIDARG;
                    if (bind.Type == D3D_SIT_CBUFFER)
                    {
                        if (frozen->name == nullptr ||
                            std::strcmp(bind.Name, frozen->name) != 0)
                        {
                            return E_INVALIDARG;
                        }
                        ID3D11ShaderReflectionConstantBuffer* buffer =
                            reflection->GetConstantBufferByName(bind.Name);
                        if (buffer == nullptr)
                            return E_FAIL;
                        D3D11_SHADER_BUFFER_DESC bufferDesc{};
                        if (FAILED(buffer->GetDesc(&bufferDesc)))
                            return E_FAIL;
                        if (bufferDesc.Size != frozen->bytes)
                            return E_INVALIDARG;
                        if (bind.Dimension != 0)
                            return E_INVALIDARG;
                    }
                    else if (bind.Type == D3D_SIT_TEXTURE)
                    {
                        // t0..t4/t13/t15 are TEXTURE2D, t6/t7 TEXTURECUBE,
                        // t12 TEXTURE2DARRAY: each entry is checked
                        // against its own frozen shape.
                        if (bind.Dimension != frozen->dimension)
                        {
                            return E_INVALIDARG;
                        }
                    }
                    else if (bind.Type == D3D_SIT_BYTEADDRESS || bind.Type == D3D_SIT_UAV_RWBYTEADDRESS)
                    {
                        // t5 lightWords (64 KiB at kLightsBytes) and t14
                        // localWords (11536 B tail) only: raw buffer views,
                        // no size in reflection (sizes enforced above).
                        if (bind.Dimension != D3D_SRV_DIMENSION_BUFFER)
                        {
                            return E_INVALIDARG;
                        }
                    }
                    else if (bind.Type == D3D_SIT_SAMPLER)
                    {
                        // s0 environment sampler only: FXC reports
                        // D3D_SRV_DIMENSION_UNKNOWN for samplers.
                        if (bind.Dimension != D3D_SRV_DIMENSION_UNKNOWN)
                        {
                            return E_INVALIDARG;
                        }
                    }
                    else
                    {
                        return E_INVALIDARG; // other UAVs rejected
                    }
                    const auto index = static_cast<UINT>(frozen - kFrozen);
                    if (seenMask & (1u << index))
                        return E_FAIL; // duplicate register
                    seenMask |= (1u << index);
                }
                if ((seenMask & requiredMask) != requiredMask)
                    return E_INVALIDARG;
                if (seenMask & forbiddenMask)
                    return E_INVALIDARG;
                return S_OK;
            }
            catch (...)
            {
                return E_FAIL;
            }
        }

        // Checks the reflected shader signature for the required system-value semantic.
        static bool hasSystemValue(ID3D11ShaderReflection* reflection,
            bool input, const char* semantic, UINT semanticIndex) noexcept
        {
            try
            {
                if (reflection == nullptr || semantic == nullptr)
                    return false;
                D3D11_SHADER_DESC desc{};
                if (FAILED(reflection->GetDesc(&desc)))
                    return false;
                const UINT count =
                    input ? desc.InputParameters : desc.OutputParameters;
                for (UINT i = 0; i < count; ++i)
                {
                    D3D11_SIGNATURE_PARAMETER_DESC param{};
                    const HRESULT hr = input
                        ? reflection->GetInputParameterDesc(i, &param)
                        : reflection->GetOutputParameterDesc(i, &param);
                    if (FAILED(hr) || param.SemanticName == nullptr)
                        return false;
                    if (std::strcmp(param.SemanticName, semantic) == 0 &&
                        param.SemanticIndex == semanticIndex)
                    {
                        return true;
                    }
                }
                return false;
            }
            catch (...)
            {
                return false;
            }
        }

        // Exactly one render target at slot 0.
        static bool singleTarget0(
            ID3D11ShaderReflection* reflection) noexcept
        {
            try
            {
                if (reflection == nullptr)
                    return false;
                D3D11_SHADER_DESC desc{};
                if (FAILED(reflection->GetDesc(&desc)))
                    return false;
                if (desc.OutputParameters != 1)
                    return false;
                D3D11_SIGNATURE_PARAMETER_DESC param{};
                if (FAILED(reflection->GetOutputParameterDesc(0, &param)) ||
                    param.SemanticName == nullptr)
                {
                    return false;
                }
                return std::strcmp(param.SemanticName, "SV_Target") == 0 &&
                    param.SemanticIndex == 0 && param.Register == 0;
            }
            catch (...)
            {
                return false;
            }
        }
    };

    // Builds and validates the deferred pipeline suite for a single device on first use.
    HRESULT ensure(ID3D12Device* device)
    {
        if (device == nullptr)
            return E_INVALIDARG;
        if (ready_)
            return device_ == device ? S_OK : R5_UNEXPECTED;

        Microsoft::WRL::ComPtr<ID3DBlob> vs;
        Microsoft::WRL::ComPtr<ID3DBlob> psAccum;
        Microsoft::WRL::ComPtr<ID3DBlob> psAccumLoop;
        Microsoft::WRL::ComPtr<ID3DBlob> psResolve;
        Microsoft::WRL::ComPtr<ID3DBlob> psDisplay;
        Microsoft::WRL::ComPtr<ID3DBlob> psDisplayLinear;
        HRESULT hr = compile(vs, psAccum, psAccumLoop, psResolve, psDisplay,
            psDisplayLinear);
        if (FAILED(hr))
            return hr;
        hr = reflect(vs.Get(), psAccum.Get(), psAccumLoop.Get(), psResolve.Get(), psDisplay.Get());
        if (FAILED(hr))
            return hr;

        Microsoft::WRL::ComPtr<ID3D12RootSignature> root;
        hr = createRootSignature(device, root);
        if (FAILED(hr))
            return hr;

        Microsoft::WRL::ComPtr<ID3D12PipelineState> accum;
        Microsoft::WRL::ComPtr<ID3D12PipelineState> resolve;
        Microsoft::WRL::ComPtr<ID3D12PipelineState> display;
        Microsoft::WRL::ComPtr<ID3D12PipelineState> displayLinear;
        Microsoft::WRL::ComPtr<ID3D12PipelineState> accumAdd;
        Microsoft::WRL::ComPtr<ID3D12PipelineState> accumLoop;
        Microsoft::WRL::ComPtr<ID3D12PipelineState> accumLoopAdd;
        hr = createPipelines(device, root.Get(), vs.Get(), psAccum.Get(), psAccumLoop.Get(),
            psResolve.Get(), psDisplay.Get(), psDisplayLinear.Get(),
            accum, accumLoop, resolve, display, displayLinear, accumAdd, accumLoopAdd);
        if (FAILED(hr))
        {
            if (device->GetDeviceRemovedReason() != S_OK)
                return device->GetDeviceRemovedReason();
            return hr;
        }

        vs_ = std::move(vs);
        psAccum_ = std::move(psAccum);
        psResolve_ = std::move(psResolve);
        psDisplay_ = std::move(psDisplay);
        psDisplayLinear_ = std::move(psDisplayLinear);
        root_ = std::move(root);
        psoAccum_ = std::move(accum);
        psoAccumAdd_ = std::move(accumAdd);
        psoAccumLoop_ = std::move(accumLoop);
        psoAccumLoopAdd_ = std::move(accumLoopAdd);
        psoResolve_ = std::move(resolve);
        psoDisplay_ = std::move(display);
        psoDisplayLinear_ = std::move(displayLinear);
        device_ = device;
        ready_ = true;
        return S_OK;
    }

    // N9 candidate 9 (Claude Sonnet 5.6): the two lamp loops. The fix switch lamp_masks picks one
    // per view; off is the loop as it was before N9. The switches below are fixed at start and need
    // -r5_diag. -r5_lamp_early_off compiles the masked loop without the early range test.
    // -r5_lamp_mask_check makes it run over every lamp and count, per view, the lamp hits that its
    // masks miss; the picture is unchanged. -r5_lamp_mask_clear, with the check, clears the masks of
    // the lamp that lit the most pixels of the last checked view, which the count must then find.
    static bool maskCheckOn()
    {
        static const bool on = r5_diag_gate::has("-r5_lamp_mask_check");
        return on;
    }
    static std::string maskedDefines()
    {
        std::string out = r5_diag_gate::has("-r5_lamp_early_off") ? "" : "#define N7_LAMP_EARLY 1\n";
        out += "#define N7_LAMP_MASK 1\n";
        if (maskCheckOn())
            out += "#define N7_LAMP_MASK_CHECK 1\n";
        return out;
    }

    // The checking mode says which views it did not check: the first, then every 600th.
    void logUnchecked(bool switchedOff)
    {
        if (uncheckedViews_++ % 600 != 0)
            return;
        char text[160];
        _snprintf_s(text, sizeof(text), _TRUNCATE, "R5LAMPMASK unchecked views=%u reason=%s", uncheckedViews_,
            switchedOff ? "lamp_masks is off" : "no masks for this view");
        r5_timing::log(text);
    }

    static constexpr UINT64 kCheckBytes = UINT64(level_local::kBatchSlots) * level_lamp_mask::kCheckStride;

    // The slot's counters, made on first use. Null without memory.
    LampCheck* beginCheck(ID3D12Device* device, Upload& upload) noexcept
    try
    {
        if (upload.check_)
            return upload.check_.get();
        auto check = std::make_unique<LampCheck>();
        const auto buffer = [device](D3D12_HEAP_TYPE type, D3D12_RESOURCE_STATES state, D3D12_RESOURCE_FLAGS flags,
                                Microsoft::WRL::ComPtr<ID3D12Resource>& out)
        {
            D3D12_HEAP_PROPERTIES heap{};
            heap.Type = type;
            D3D12_RESOURCE_DESC desc{};
            desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
            desc.Width = kCheckBytes;
            desc.Height = 1;
            desc.DepthOrArraySize = 1;
            desc.MipLevels = 1;
            desc.SampleDesc.Count = 1;
            desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
            desc.Flags = flags;
            return SUCCEEDED(device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc, state, nullptr,
                       IID_PPV_ARGS(&out))) && out;
        };
        if (!buffer(D3D12_HEAP_TYPE_DEFAULT, D3D12_RESOURCE_STATE_COMMON,
                D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS, check->counts) ||
            !buffer(D3D12_HEAP_TYPE_UPLOAD, D3D12_RESOURCE_STATE_GENERIC_READ, D3D12_RESOURCE_FLAG_NONE, check->zero) ||
            !buffer(D3D12_HEAP_TYPE_READBACK, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_FLAG_NONE, check->read))
        {
            return nullptr;
        }
        void* cpu = nullptr;
        const D3D12_RANGE readNone{ 0, 0 };
        if (FAILED(check->zero->Map(0, &readNone, &cpu)) || cpu == nullptr)
            return nullptr;
        std::memset(cpu, 0, static_cast<std::size_t>(kCheckBytes));
        check->zero->Unmap(0, nullptr);
        upload.check_ = std::move(check);
        return upload.check_.get();
    }
    catch (...)
    {
        return nullptr;
    }

    // After the last batch: the counts go to the readback buffer.
    static void endCheck(ID3D12GraphicsCommandList* list, LampCheck& check, std::uint32_t batches, bool pip) noexcept
    {
        const D3D12_RESOURCE_BARRIER toCopy = detail::transition(check.counts.Get(),
            D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_COPY_SOURCE);
        list->ResourceBarrier(1, &toCopy);
        list->CopyResource(check.read.Get(), check.counts.Get());
        const D3D12_RESOURCE_BARRIER done = detail::transition(check.counts.Get(),
            D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_COMMON);
        list->ResourceBarrier(1, &done);
        check.batches = batches;
        check.pip = pip;
        check.csvFrame = r5_timing::csvFrame();
        check.pending = true;
    }

    // The counts of one checked view: into the CSV row of its frame, into the log (the first view,
    // the first with a miss, then sums over 600 views), and the lamp for the next control.
    void readCheck(LampCheck& check)
    {
        check.pending = false;
        const unsigned view = check.pip ? 1u : 0u;
        void* cpu = nullptr;
        const D3D12_RANGE all{ 0, static_cast<SIZE_T>(kCheckBytes) };
        const HRESULT mapped = check.read->Map(0, &all, &cpu);
        if (FAILED(mapped) || cpu == nullptr)
        {
            char failed[128];
            _snprintf_s(failed, sizeof(failed), _TRUNCATE, "R5LAMPMASK read failed view=%s frame=%u hr=%08lx",
                check.pip ? "scope" : "main", check.csvFrame, static_cast<unsigned long>(mapped));
            r5_timing::log(failed);
            return;
        }
        const auto* const words = static_cast<const std::uint32_t*>(cpu);
        std::uint64_t missed = 0;
        for (std::uint32_t k = 0; k < check.batches; ++k)
            missed += words[k * (level_lamp_mask::kCheckStride / 4)];
        const auto rows = static_cast<std::uint32_t>(
            (std::min)(check.rows.size(), std::size_t(level_lamp_mask::kCheckRows)));
        const std::uint32_t* const lit = words + 1; // of batch 0
        std::uint32_t most = 0, litRows = 0, mostRow = 0;
        std::string listed;
        for (std::uint32_t r = 0; r < rows; ++r)
        {
            if (lit[r] == 0)
                continue;
            ++litRows;
            if (lit[r] > most)
            {
                most = lit[r];
                mostRow = r;
            }
            if (listed.size() < 1500)
                listed += " " + std::to_string(r) + ":" + std::to_string(lit[r]);
        }
        const std::uint32_t clearedLit =
            check.cleared >= 0 && std::uint32_t(check.cleared) < rows ? lit[check.cleared] : 0u;
        const D3D12_RANGE wroteNone{ 0, 0 };
        check.read->Unmap(0, &wroteNone);
        check.hasControl = most > 0;
        if (check.hasControl)
            check.control = check.rows[mostRow];

        r5_timing::csvCountAt(check.csvFrame, view, r5_csv::Count::lamp_checked, 1);
        r5_timing::csvCountAt(check.csvFrame, view, r5_csv::Count::lamp_missed_hits, missed);
        CheckSum& sum = checkSum_[view];
        const bool firstMiss = missed != 0 && !sum.everMissed;
        sum.everMissed = sum.everMissed || missed != 0;
        ++sum.views;
        ++sum.since;
        sum.hits += missed;
        sum.missedViews += missed != 0 ? 1u : 0u;
        sum.most = (std::max)(sum.most, missed);
        // The control proves something only where the cleared lamp lit pixels: every one of them is a miss.
        sum.controlViews += clearedLit > 0 ? 1u : 0u;
        sum.controlCaught += clearedLit > 0 && missed >= clearedLit ? 1u : 0u;
        sum.cleared = check.cleared;
        sum.clearedLit = clearedLit;
        sum.rows = rows;
        sum.litRows = litRows;
        sum.listed = std::move(listed);
        if (sum.views == 1 || sum.since >= 600 || firstMiss)
            logCheck(view);
    }

    // The sums since the last line of one view, and the rows of its last checked view.
    void logCheck(unsigned view)
    {
        CheckSum& sum = checkSum_[view];
        const char* const name = view != 0 ? "scope" : "main";
        char control[96]{};
        if (r5_diag_gate::has("-r5_lamp_mask_clear"))
        {
            _snprintf_s(control, sizeof(control), _TRUNCATE, " control_views=%u control_caught=%u control=%s",
                sum.controlViews, sum.controlCaught,
                sum.controlViews == 0 ? "inconclusive" : sum.controlCaught == sum.controlViews ? "found" : "MISSED");
        }
        char text[448];
        _snprintf_s(text, sizeof(text), _TRUNCATE,
            "R5LAMPMASK check view=%s checked=%u views=%u missed_hits=%llu max_in_view=%llu views_with_misses=%u "
            "cleared_row=%d cleared_row_lit=%u rows=%u rows_lit=%u%s",
            name, sum.views, sum.since, static_cast<unsigned long long>(sum.hits),
            static_cast<unsigned long long>(sum.most), sum.missedViews, sum.cleared, sum.clearedLit, sum.rows,
            sum.litRows, control);
        r5_timing::log(text);
        const std::string line = std::string("R5LAMPMASK lit view=") + name + " row:pixels" + sum.listed;
        r5_timing::log(line.c_str());
        sum.since = sum.missedViews = sum.controlViews = sum.controlCaught = 0;
        sum.hits = sum.most = 0;
    }

    // The mask buffer is made on first use and is optional: without it the view has no masks.
    static bool ensureMasks(ID3D12Device* device, Upload& upload) noexcept
    {
        if (upload.masks_)
            return true;
        D3D12_HEAP_PROPERTIES heap{};
        heap.Type = D3D12_HEAP_TYPE_UPLOAD;
        D3D12_RESOURCE_DESC desc{};
        desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        desc.Width = kMaskBytes;
        desc.Height = 1;
        desc.DepthOrArraySize = 1;
        desc.MipLevels = 1;
        desc.SampleDesc.Count = 1;
        desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        return SUCCEEDED(device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc,
                   D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&upload.masks_))) &&
            upload.masks_;
    }

    // One mask block per lamp batch, over the same rows as the batch's constants. The masks go to
    // their own upload buffer; the CPU time is logged every 600 records under -r5_diag. False when
    // there is no memory or no room for them.
    bool fillMasks(ID3D12Device* device, const level_lighting::Stream& stream, UINT width, UINT height,
        Upload& upload, const level_local::Stream* local, bool zeroLamps, LampCheck* check) noexcept
    try
    {
        level_local::Batches batches;
        batches.count = 1;
        if (local != nullptr && local->active && !level_local::planBatches(local->volumes, batches))
            return false;
        if (!ensureMasks(device, upload))
            return false;
        const auto start = std::chrono::steady_clock::now();
        const auto total = static_cast<std::uint32_t>(stream.lights.size());
        const level_lamp_mask::Screen screen{ stream.view, stream.projection, width, height };
        constexpr std::size_t capacity = kMaskBytes / 4;
        // The smallest block any batch can have: one tile, 32 words of 32 lamps.
        constexpr std::size_t smallest = level_lamp_mask::kHeaderWords + (level_lamp_mask::kDepthBins + 1) * 32 + 4;
        upload.maskWords_.clear();
        for (std::uint32_t k = 0; k < batches.count; ++k)
        {
            const std::uint32_t first = batches.count > 1 ? batches.first(k) : 0u;
            std::uint32_t rows = batches.count > 1 && k + 1 < batches.count ? batches.end[k] - first : total - first;
            if (zeroLamps)
                rows = 0;
            upload.maskOffset_[k] = static_cast<UINT64>(upload.maskWords_.size()) * 4;
            const std::size_t room = capacity - upload.maskWords_.size() - (batches.count - 1 - k) * smallest;
            if (!upload.maskBuilder_.append(upload.maskWords_, stream.lights.data() + first, rows, screen, room))
                return false;
        }
        if (check != nullptr)
        {
            // The counters are 32 bit, one per batch: a count can wrap above 2^32 lamp hits.
            std::uint32_t largest = total;
            for (std::uint32_t k = 0; batches.count > 1 && k < batches.count; ++k)
            {
                const std::uint32_t first = batches.first(k);
                const std::uint32_t in = k + 1 < batches.count ? batches.end[k] - first : total - first;
                largest = k == 0 ? in : (std::max)(largest, in);
            }
            if (!overflowLogged_ && std::uint64_t(width) * height * largest > 0xffffffffull)
            {
                overflowLogged_ = true;
                char text[128];
                _snprintf_s(text, sizeof(text), _TRUNCATE, "R5LAMPMASK may overflow: pixels=%llu lamps=%u",
                    static_cast<unsigned long long>(std::uint64_t(width) * height), largest);
                r5_timing::log(text);
            }
            const std::uint32_t rows = zeroLamps ? 0u : batches.count > 1 ? batches.end[0] : total;
            check->rows.assign(stream.lights.begin(), stream.lights.begin() + rows);
            check->cleared = -1;
            static const bool clear = r5_diag_gate::has("-r5_lamp_mask_clear");
            if (clear && check->hasControl) // the positive control, in the first batch
            {
                check->cleared = level_lamp_mask::sameLamp(check->rows.data(), rows, check->control);
                if (check->cleared >= 0)
                    level_lamp_mask::clearRow(upload.maskWords_.data(), static_cast<std::uint32_t>(check->cleared));
            }
        }
        void* cpu = nullptr;
        const D3D12_RANGE readNone{ 0, 0 };
        if (FAILED(upload.masks_->Map(0, &readNone, &cpu)) || cpu == nullptr)
            return false;
        const std::size_t bytes = upload.maskWords_.size() * 4;
        std::memcpy(cpu, upload.maskWords_.data(), bytes);
        const D3D12_RANGE wrote{ 0, static_cast<SIZE_T>(bytes) };
        upload.masks_->Unmap(0, &wrote);
        if (r5_diag_gate::process().unlocked)
            logMasks(upload, height, total, batches.count,
                std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
        return true;
    }
    catch (...)
    {
        return false;
    }

    // Build and upload time, and how many rows a tile keeps (first batch, before the depth bins).
    void logMasks(const Upload& upload, UINT height, std::uint32_t rows, std::uint32_t batches, double ms)
    {
        maskMs_ += ms;
        maskMsMax_ = (std::max)(maskMsMax_, ms);
        if (++maskRecords_ < 600)
            return;
        const std::uint32_t* const block = upload.maskWords_.data();
        const std::uint32_t edge = block[0], across = block[1], words = block[2];
        const std::size_t tiles = static_cast<std::size_t>(across) * ((height + edge - 1) / edge);
        const std::uint32_t* const masks = block + level_lamp_mask::kHeaderWords + level_lamp_mask::kDepthBins * std::size_t(words);
        std::uint64_t kept = 0;
        for (std::size_t i = 0; i < tiles * words; ++i)
            kept += std::popcount(masks[i]);
        char text[240];
        _snprintf_s(text, sizeof(text), _TRUNCATE,
            "R5LAMPMASK records=%u cpu_ms_mean=%.4f cpu_ms_max=%.4f rows=%u batches=%u tile=%u across=%u kept_per_tile=%.2f",
            maskRecords_, maskMs_ / maskRecords_, maskMsMax_, rows, batches, edge, across,
            double(kept) / double(tiles));
        r5_timing::log(text);
        maskRecords_ = 0;
        maskMs_ = 0.0;
        maskMsMax_ = 0.0;
    }

    // Compiles each entry with strict checks and level-three optimization.
    // The source prepends the shared G-buffer declarations and constants to
    // the deferred shader source, with an optional native-only self-lit define.
    static HRESULT compile(Microsoft::WRL::ComPtr<ID3DBlob>& vs,
        Microsoft::WRL::ComPtr<ID3DBlob>& psAccum,
        Microsoft::WRL::ComPtr<ID3DBlob>& psAccumLoop,
        Microsoft::WRL::ComPtr<ID3DBlob>& psResolve,
        Microsoft::WRL::ComPtr<ID3DBlob>& psDisplay,
        Microsoft::WRL::ComPtr<ID3DBlob>& psDisplayLinear)
    {
        try
        {
            // Self-lit term is native-only: hybrid keeps its M1 output.
            const std::string defines =
                r5_audit::nativeOnlyRequested() ? "#define N7_SELF_LIT 1\n" : "";
            const std::string body = std::string(level_gbuffer::source) + "\n" + level_deferred::source;
            // Only PSAccum differs: every lamp row as before N9 (loop), or the set bits of the masks
            // with the early range test (masked).
            const std::string loop = defines + body;
            const std::string masked = defines + maskedDefines() + body;
            constexpr UINT flags = D3DCOMPILE_ENABLE_STRICTNESS |
                D3DCOMPILE_OPTIMIZATION_LEVEL3;
            // Names a shader entry, its target profile and the destination bytecode pointer.
            struct Job
            {
                const std::string& source;
                const char* entry;
                const char* target;
                Microsoft::WRL::ComPtr<ID3DBlob>* out;
            };
            const Job jobs[6] = {
                { loop, "VSMain", "vs_5_0", &vs },
                { masked, "PSAccum", "ps_5_0", &psAccum },
                { loop, "PSAccum", "ps_5_0", &psAccumLoop },
                { loop, "PSResolve", "ps_5_0", &psResolve },
                { loop, "PSDisplay", "ps_5_0", &psDisplay },
                { loop, "PSDisplayLinear", "ps_5_0", &psDisplayLinear },
            };
            for (const Job& job : jobs)
            {
                Microsoft::WRL::ComPtr<ID3DBlob> code;
                Microsoft::WRL::ComPtr<ID3DBlob> errors;
                const HRESULT hr = r5_shader::compile(job.source.c_str(), job.source.size(),
                    "r5_deferred", nullptr, nullptr, job.entry, job.target,
                    flags, 0, code.GetAddressOf(), errors.GetAddressOf());
                if (FAILED(hr) || !code || code->GetBufferSize() == 0)
                    return FAILED(hr) ? hr : E_FAIL;
                *job.out = std::move(code);
            }
            return S_OK;
        }
        catch (...)
        {
            return E_FAIL;
        }
    }

    // VS: no bindings, SV_VertexID in, SV_Position out. Accum needs b0/b1
    // t0/t1/t2/t5/t8/t9/t10/t11/t12/t13/t14/t15/s1/s2; Resolve needs b0
    // t0/t1/t2/t3/t6/t7/s0; Display needs t4. Every entry writes exactly
    // one SV_Target0.
    static HRESULT reflect(ID3DBlob* vs, ID3DBlob* psAccum, ID3DBlob* psAccumLoop,
        ID3DBlob* psResolve, ID3DBlob* psDisplay)
    {
        if (vs == nullptr || psAccum == nullptr || psAccumLoop == nullptr ||
            psResolve == nullptr || psDisplay == nullptr)
        {
            return E_INVALIDARG;
        }
        try
        {
            Microsoft::WRL::ComPtr<ID3D11ShaderReflection> vsRefl;
            HRESULT hr = D3DReflect(vs->GetBufferPointer(),
                vs->GetBufferSize(), IID_PPV_ARGS(&vsRefl));
            if (FAILED(hr) || !vsRefl)
                return FAILED(hr) ? hr : E_FAIL;
            D3D11_SHADER_DESC vsDesc{};
            if (FAILED(vsRefl->GetDesc(&vsDesc)))
                return E_FAIL;
            if (((vsDesc.Version >> 16) & 0xFFFF) != 1 || // vertex
                (((vsDesc.Version >> 4) & 0xF) != 5) ||
                ((vsDesc.Version & 0xF) != 0) || vsDesc.BoundResources != 0)
            {
                return E_INVALIDARG;
            }
            if (!detail::hasSystemValue(
                    vsRefl.Get(), true, "SV_VertexID", 0) ||
                !detail::hasSystemValue(
                    vsRefl.Get(), false, "SV_Position", 0))
            {
                return E_INVALIDARG;
            }

            // Pairs a compiled shader with the required and forbidden masks for reflection checks.
            struct Entry
            {
                ID3DBlob* code;
                UINT requiredMask;
                UINT forbiddenMask;
            };
            // Mask bits: 0 b0, 1 t0, 2 t1, 3 t2, 4 t3, 5 t4, 6 t5,
            // 7 t6, 8 t7, 9 s0, 10 b1, 11 t8, 12 t9, 13 t10, 14 s1,
            // 15 s2, 16 t11, 17 t12, 18 t13, 19 t14, 20 t15, 21 t16, 22 t17.
            constexpr UINT receiverMask =
                (1u << 10) | (1u << 11) | (1u << 12) |
                (1u << 13) | (1u << 14) | (1u << 15) | (1u << 16);
            constexpr UINT localMask =
                (1u << 17) | (1u << 18) | (1u << 19) | (1u << 20);
            constexpr UINT accumOnlyMask = receiverMask | localMask;
            constexpr UINT lampMaskBit = 1u << 22;
            constexpr UINT lampCheckBit = 1u << 23;
            const UINT checkBit = maskCheckOn() ? lampCheckBit : 0u;
            constexpr UINT accumMask =
                (1u << 0) | (1u << 1) | (1u << 2) | (1u << 3) | (1u << 6) | accumOnlyMask;
            const Entry entries[4] = {
                { psAccum, accumMask | lampMaskBit | checkBit, lampCheckBit & ~checkBit },
                { psAccumLoop, accumMask, lampMaskBit | lampCheckBit },
                { psResolve,
                    (1u << 0) | (1u << 1) | (1u << 2) | (1u << 3) |
                        (1u << 4) | (1u << 7) | (1u << 8) | (1u << 9) | (1u << 21),
                    accumOnlyMask | lampMaskBit | lampCheckBit },
                { psDisplay, (1u << 5), accumOnlyMask | lampMaskBit | lampCheckBit },
            };
            for (const Entry& entry : entries)
            {
                Microsoft::WRL::ComPtr<ID3D11ShaderReflection> refl;
                hr = D3DReflect(entry.code->GetBufferPointer(),
                    entry.code->GetBufferSize(), IID_PPV_ARGS(&refl));
                if (FAILED(hr) || !refl)
                    return FAILED(hr) ? hr : E_FAIL;
                hr = detail::checkBindings(refl.Get(), entry.requiredMask,
                    entry.forbiddenMask);
                if (FAILED(hr))
                    return hr;
                if (!detail::hasSystemValue(
                        refl.Get(), true, "SV_Position", 0) ||
                    !detail::singleTarget0(refl.Get()))
                {
                    return E_INVALIDARG;
                }
            }
            return S_OK;
        }
        catch (...)
        {
            return E_FAIL;
        }
    }

    // Creates the root signature shared by the accumulation, resolve and display draws.
    static HRESULT createRootSignature(ID3D12Device* device,
        Microsoft::WRL::ComPtr<ID3D12RootSignature>& root)
    {
        if (device == nullptr)
            return E_INVALIDARG;
        try
        {
            D3D12_ROOT_PARAMETER params[7]{};
            params[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
            params[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
            params[0].Descriptor.ShaderRegister = 0;
            params[0].Descriptor.RegisterSpace = 0;
            // Slot 1 is the t5 raw light-word buffer; b1 is retained for
            // LevelReceiver at root slot 3; slot 4 is the t14 raw
            // local-word buffer at lights VA+65536.
            params[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_SRV;
            params[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
            params[1].Descriptor.ShaderRegister = 5;
            params[1].Descriptor.RegisterSpace = 0;
            // Table index 2 binds t0..t4 at heap offset 0, contiguous
            // t6..t13 at offset 5 and t15 at offset 13. t5/t14 stay root
            // SRVs (slots 1/4).
            D3D12_DESCRIPTOR_RANGE ranges[4]{};
            ranges[0].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
            ranges[0].NumDescriptors = 5; // t0..t4
            ranges[0].BaseShaderRegister = 0;
            ranges[0].RegisterSpace = 0;
            ranges[0].OffsetInDescriptorsFromTableStart = 0;
            ranges[1].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
            ranges[1].NumDescriptors = 8; // t6..t13
            ranges[1].BaseShaderRegister = 6;
            ranges[1].RegisterSpace = 0;
            ranges[1].OffsetInDescriptorsFromTableStart = 5;
            ranges[2].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
            ranges[2].NumDescriptors = 1; // t15
            ranges[2].BaseShaderRegister = 15;
            ranges[2].RegisterSpace = 0;
            ranges[2].OffsetInDescriptorsFromTableStart = 13;
            ranges[3].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
            ranges[3].NumDescriptors = 1; // t16
            ranges[3].BaseShaderRegister = 16;
            ranges[3].RegisterSpace = 0;
            ranges[3].OffsetInDescriptorsFromTableStart = 14;
            params[2].ParameterType =
                D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
            params[2].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
            params[2].DescriptorTable.NumDescriptorRanges = 4;
            params[2].DescriptorTable.pDescriptorRanges = ranges;
            params[3].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
            params[3].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
            params[3].Descriptor.ShaderRegister = 1;
            params[3].Descriptor.RegisterSpace = 0;
            params[4].ParameterType = D3D12_ROOT_PARAMETER_TYPE_SRV;
            params[4].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
            params[4].Descriptor.ShaderRegister = 14;
            params[4].Descriptor.RegisterSpace = 0;
            // The t17 lamp masks of the batch (N9).
            params[5].ParameterType = D3D12_ROOT_PARAMETER_TYPE_SRV;
            params[5].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
            params[5].Descriptor.ShaderRegister = 17;
            params[5].Descriptor.RegisterSpace = 0;
            // The u1 lamp counters of the checking mode; not part of the signature otherwise.
            params[6].ParameterType = D3D12_ROOT_PARAMETER_TYPE_UAV;
            params[6].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
            params[6].Descriptor.ShaderRegister = 1;
            params[6].Descriptor.RegisterSpace = 0;

            D3D12_STATIC_SAMPLER_DESC samplers[3]{};
            samplers[0].Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
            samplers[0].AddressU = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
            samplers[0].AddressV = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
            samplers[0].AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
            samplers[0].MipLODBias = 0.0f;
            samplers[0].MaxAnisotropy = 1;
            samplers[0].ComparisonFunc = D3D12_COMPARISON_FUNC_NEVER;
            samplers[0].BorderColor =
                D3D12_STATIC_BORDER_COLOR_TRANSPARENT_BLACK;
            samplers[0].MinLOD = 0.0f;
            samplers[0].MaxLOD = 0.0f;
            samplers[0].ShaderRegister = 0;
            samplers[0].RegisterSpace = 0;
            samplers[0].ShaderVisibility =
                D3D12_SHADER_VISIBILITY_PIXEL;
            samplers[1].Filter =
                D3D12_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT;
            samplers[1].AddressU = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
            samplers[1].AddressV = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
            samplers[1].AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
            samplers[1].MipLODBias = 0.0f;
            samplers[1].MaxAnisotropy = 1;
            samplers[1].ComparisonFunc =
                D3D12_COMPARISON_FUNC_LESS_EQUAL;
            samplers[1].BorderColor =
                D3D12_STATIC_BORDER_COLOR_TRANSPARENT_BLACK;
            samplers[1].MinLOD = 0.0f;
            samplers[1].MaxLOD = 0.0f;
            samplers[1].ShaderRegister = 1;
            samplers[1].RegisterSpace = 0;
            samplers[1].ShaderVisibility =
                D3D12_SHADER_VISIBILITY_PIXEL;
            samplers[2] = samplers[1];
            samplers[2].BorderColor =
                D3D12_STATIC_BORDER_COLOR_OPAQUE_WHITE;
            samplers[2].ShaderRegister = 2;

            D3D12_ROOT_SIGNATURE_DESC desc{};
            desc.NumParameters = maskCheckOn() ? 7 : 6;
            desc.pParameters = params;
            desc.NumStaticSamplers = 3;
            desc.pStaticSamplers = samplers;
            desc.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT |
                D3D12_ROOT_SIGNATURE_FLAG_DENY_HULL_SHADER_ROOT_ACCESS |
                D3D12_ROOT_SIGNATURE_FLAG_DENY_DOMAIN_SHADER_ROOT_ACCESS |
                D3D12_ROOT_SIGNATURE_FLAG_DENY_GEOMETRY_SHADER_ROOT_ACCESS;

            Microsoft::WRL::ComPtr<ID3DBlob> blob;
            Microsoft::WRL::ComPtr<ID3DBlob> errors;
            HRESULT hr = D3D12SerializeRootSignature(&desc,
                D3D_ROOT_SIGNATURE_VERSION_1_0, blob.GetAddressOf(),
                errors.GetAddressOf());
            if (FAILED(hr) || !blob || blob->GetBufferSize() == 0)
                return FAILED(hr) ? hr : E_FAIL;
            hr = device->CreateRootSignature(0, blob->GetBufferPointer(),
                blob->GetBufferSize(), IID_PPV_ARGS(&root));
            if (FAILED(hr) || !root)
                return FAILED(hr) ? hr : E_FAIL;
            return S_OK;
        }
        catch (...)
        {
            return E_FAIL;
        }
    }

    // Populates the common full-screen graphics PSO fields; callers select the shader and target formats.
    static void fillDesc(D3D12_GRAPHICS_PIPELINE_STATE_DESC& desc,
        ID3D12RootSignature* root, ID3DBlob* vs, ID3DBlob* ps,
        DXGI_FORMAT rtv)
    {
        desc = D3D12_GRAPHICS_PIPELINE_STATE_DESC{};
        desc.pRootSignature = root;
        desc.VS.pShaderBytecode = vs->GetBufferPointer();
        desc.VS.BytecodeLength = vs->GetBufferSize();
        desc.PS.pShaderBytecode = ps->GetBufferPointer();
        desc.PS.BytecodeLength = ps->GetBufferSize();
        desc.BlendState.AlphaToCoverageEnable = FALSE;
        desc.BlendState.IndependentBlendEnable = FALSE;
        for (int i = 0; i < 8; ++i)
        {
            desc.BlendState.RenderTarget[i].BlendEnable = FALSE;
            desc.BlendState.RenderTarget[i].LogicOpEnable = FALSE;
            desc.BlendState.RenderTarget[i].SrcBlend = D3D12_BLEND_ONE;
            desc.BlendState.RenderTarget[i].DestBlend = D3D12_BLEND_ZERO;
            desc.BlendState.RenderTarget[i].BlendOp = D3D12_BLEND_OP_ADD;
            desc.BlendState.RenderTarget[i].SrcBlendAlpha = D3D12_BLEND_ONE;
            desc.BlendState.RenderTarget[i].DestBlendAlpha = D3D12_BLEND_ZERO;
            desc.BlendState.RenderTarget[i].BlendOpAlpha = D3D12_BLEND_OP_ADD;
            desc.BlendState.RenderTarget[i].LogicOp = D3D12_LOGIC_OP_NOOP;
            desc.BlendState.RenderTarget[i].RenderTargetWriteMask =
                D3D12_COLOR_WRITE_ENABLE_ALL;
        }
        desc.SampleMask = UINT_MAX;
        desc.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
        desc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
        desc.RasterizerState.FrontCounterClockwise = FALSE;
        desc.RasterizerState.DepthBias = 0;
        desc.RasterizerState.DepthBiasClamp = 0.0f;
        desc.RasterizerState.SlopeScaledDepthBias = 0.0f;
        desc.RasterizerState.DepthClipEnable = TRUE;
        desc.RasterizerState.MultisampleEnable = FALSE;
        desc.RasterizerState.AntialiasedLineEnable = FALSE;
        desc.RasterizerState.ForcedSampleCount = 0;
        desc.RasterizerState.ConservativeRaster =
            D3D12_CONSERVATIVE_RASTERIZATION_MODE_OFF;
        desc.DepthStencilState.DepthEnable = FALSE;
        desc.DepthStencilState.DepthWriteMask =
            D3D12_DEPTH_WRITE_MASK_ALL;
        desc.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS;
        desc.DepthStencilState.StencilEnable = FALSE;
        desc.DepthStencilState.StencilReadMask =
            D3D12_DEFAULT_STENCIL_READ_MASK;
        desc.DepthStencilState.StencilWriteMask =
            D3D12_DEFAULT_STENCIL_WRITE_MASK;
        desc.DepthStencilState.FrontFace.StencilFailOp =
            D3D12_STENCIL_OP_KEEP;
        desc.DepthStencilState.FrontFace.StencilDepthFailOp =
            D3D12_STENCIL_OP_KEEP;
        desc.DepthStencilState.FrontFace.StencilPassOp =
            D3D12_STENCIL_OP_KEEP;
        desc.DepthStencilState.FrontFace.StencilFunc =
            D3D12_COMPARISON_FUNC_ALWAYS;
        desc.DepthStencilState.BackFace.StencilFailOp =
            D3D12_STENCIL_OP_KEEP;
        desc.DepthStencilState.BackFace.StencilDepthFailOp =
            D3D12_STENCIL_OP_KEEP;
        desc.DepthStencilState.BackFace.StencilPassOp =
            D3D12_STENCIL_OP_KEEP;
        desc.DepthStencilState.BackFace.StencilFunc =
            D3D12_COMPARISON_FUNC_ALWAYS;
        desc.IBStripCutValue =
            D3D12_INDEX_BUFFER_STRIP_CUT_VALUE_DISABLED;
        desc.PrimitiveTopologyType =
            D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        desc.NumRenderTargets = 1;
        desc.RTVFormats[0] = rtv;
        desc.DSVFormat = DXGI_FORMAT_UNKNOWN;
        desc.SampleDesc.Count = 1;
    }

    // Creates the PSOs used by the lighting, resolve and display stages.
    static HRESULT createPipelines(ID3D12Device* device,
        ID3D12RootSignature* root, ID3DBlob* vs, ID3DBlob* psAccum, ID3DBlob* psAccumLoop,
        ID3DBlob* psResolve, ID3DBlob* psDisplay, ID3DBlob* psDisplayLinear,
        Microsoft::WRL::ComPtr<ID3D12PipelineState>& accum,
        Microsoft::WRL::ComPtr<ID3D12PipelineState>& accumLoop,
        Microsoft::WRL::ComPtr<ID3D12PipelineState>& resolve,
        Microsoft::WRL::ComPtr<ID3D12PipelineState>& display,
        Microsoft::WRL::ComPtr<ID3D12PipelineState>& displayLinear,
        Microsoft::WRL::ComPtr<ID3D12PipelineState>& accumAdd,
        Microsoft::WRL::ComPtr<ID3D12PipelineState>& accumLoopAdd)
    {
        if (device == nullptr || root == nullptr || vs == nullptr ||
            psAccum == nullptr || psAccumLoop == nullptr || psResolve == nullptr ||
            psDisplay == nullptr || psDisplayLinear == nullptr)
        {
            return E_INVALIDARG;
        }
        try
        {
            D3D12_GRAPHICS_PIPELINE_STATE_DESC desc{};
            // One pair per lamp loop: the first batch writes, further batches add their direct light.
            const auto accumPair = [&](ID3DBlob* ps, Microsoft::WRL::ComPtr<ID3D12PipelineState>& first,
                Microsoft::WRL::ComPtr<ID3D12PipelineState>& further) -> HRESULT
            {
                fillDesc(desc, root, vs, ps, DXGI_FORMAT_R16G16B16A16_FLOAT);
                HRESULT made = r5_shader::graphicsPipeline(device, &desc, IID_PPV_ARGS(&first));
                if (FAILED(made) || !first)
                    return FAILED(made) ? made : E_FAIL;
                desc.BlendState.RenderTarget[0].BlendEnable = TRUE;
                desc.BlendState.RenderTarget[0].DestBlend = D3D12_BLEND_ONE;
                desc.BlendState.RenderTarget[0].DestBlendAlpha = D3D12_BLEND_ONE;
                made = r5_shader::graphicsPipeline(device, &desc, IID_PPV_ARGS(&further));
                if (FAILED(made) || !further)
                    return FAILED(made) ? made : E_FAIL;
                return S_OK;
            };
            HRESULT hr = accumPair(psAccum, accum, accumAdd);
            if (FAILED(hr))
                return hr;
            hr = accumPair(psAccumLoop, accumLoop, accumLoopAdd);
            if (FAILED(hr))
                return hr;
            fillDesc(desc, root, vs, psResolve,
                DXGI_FORMAT_R16G16B16A16_FLOAT);
            hr = r5_shader::graphicsPipeline(device,
                &desc, IID_PPV_ARGS(&resolve));
            if (FAILED(hr) || !resolve)
                return FAILED(hr) ? hr : E_FAIL;
            fillDesc(desc, root, vs, psDisplay,
                DXGI_FORMAT_R8G8B8A8_UNORM);
            hr = r5_shader::graphicsPipeline(device,
                &desc, IID_PPV_ARGS(&display));
            if (FAILED(hr) || !display)
                return FAILED(hr) ? hr : E_FAIL;
            // FP16 fix: under -level_grade_present the linear
            // display write stays FP16 until the grade conversion.
            // Exact argv token, never substring: the backend and the
            // bridge must never disagree about the mode (round 5).
            static const bool gradePresent = [] {
                int argc = 0;
                LPWSTR* const argv =
                    r5_diag_gate::argv(&argc);
                if (!argv)
                    return false;
                bool found = false;
                for (int i = 1; i < argc; ++i)
                    if (std::wcscmp(argv[i],
                            L"-level_grade_present") == 0)
                        found = true;
                LocalFree(argv);
                return found;
            }();
            fillDesc(desc, root, vs, psDisplayLinear,
                gradePresent
                    ? DXGI_FORMAT_R16G16B16A16_FLOAT
                    : DXGI_FORMAT_R8G8B8A8_UNORM);
            hr = r5_shader::graphicsPipeline(device,
                &desc, IID_PPV_ARGS(&displayLinear));
            if (FAILED(hr) || !displayLinear)
                return FAILED(hr) ? hr : E_FAIL;
            return S_OK;
        }
        catch (...)
        {
            return E_FAIL;
        }
    }

    // 1024-byte constants upload: b0 at 0 (288 used), b1 at 512 (400
    // used), both zero-padded to 512. The light table keeps the fixed
    // 64 KiB t5 prefix; the t14 local tail follows at +65536: one
    // 16-byte header [active,volumeCount,arrayEdge,0], then one 144-byte
    // row per shadowed-prefix volume: [edge,hasGeometry,useCookie2,0]
    // at +0, the shadow matrix COLUMNS (4 float4s, matching the shader's
    // dot(P4, Load4) row-vector products) at +16, and the lmap matrix
    // COLUMNS at +80. Uploaded column j holds CPU row-major words
    // [j, 4+j, 8+j, 12+j]; the shader's dot(P4, columnJ) then equals the
    // row-vector product's component j.
    // b0 and b1 of the first batch, then one b0 copy per further batch.
    static constexpr UINT64 kBatchConstantsOff = 1024;
    static constexpr UINT64 kConstantsBytes = kBatchConstantsOff + (level_local::kBatchSlots - 1) * 512;
    static constexpr UINT64 kLightsBytes = 65536;
    // Room for the lamp masks of all batches; a batch that would not fit gets larger tiles.
    static constexpr UINT64 kMaskBytes = 1u << 20;
    static constexpr UINT64 kLocalHeaderBytes = 16;
    static constexpr UINT64 kLocalRowBytes = 144;
    static constexpr UINT64 kLocalRowEdgeOff = 0;
    static constexpr UINT64 kLocalRowShadowOff = 16;
    static constexpr UINT64 kLocalRowLmapOff = 80;
    static constexpr UINT64 kLocalBytes = kLocalHeaderBytes +
        level_local::kMaxVolumes * kLocalRowBytes; // 11536
    // One t14 tail per batch; the light rows are shared and only offset.
    static constexpr UINT64 kLocalBlockStride = (kLocalBytes + 255) / 256 * 256;
    static constexpr UINT64 kUploadLightsBytes = kLightsBytes + level_local::kBatchSlots * kLocalBlockStride;
    static_assert(kLocalBytes == 11536,
        "t14 tail must be 16 + 80*144 bytes");
    // level_deferred_shader.h bounds the volume rows with the same number.
    static_assert(level_local::kMaxVolumes == 80);
    static_assert(kLocalRowShadowOff + 64 == kLocalRowLmapOff &&
            kLocalRowLmapOff + 64 == kLocalRowBytes,
        "t14 row must pack edge, shadow columns and lmap columns");
    // Carries the receiver-side lighting and shadow parameters uploaded for one view.
    struct ReceiverConstants
    {
        float volume[3][16];
        float shadow[3][16];
        std::uint32_t active;
        std::uint32_t samples;
        std::uint32_t pad[2];
    };
    static_assert(sizeof(ReceiverConstants) == 400);
    static_assert(offsetof(ReceiverConstants, volume) == 0);
    static_assert(offsetof(ReceiverConstants, shadow) == 192);
    static_assert(offsetof(ReceiverConstants, active) == 384);
    static_assert(offsetof(ReceiverConstants, samples) == 388);

    // Reuses or allocates the mapped upload and descriptor storage needed by this recording slot.
    static HRESULT ensureUpload(ID3D12Device* device, Upload& upload)
    {
        if (device == nullptr)
            return E_INVALIDARG;
        try
        {
            if (upload.device_ == device && upload.constants_ &&
                upload.lights_)
            {
                return S_OK;
            }
            upload.constants_.Reset();
            upload.lights_.Reset();
            upload.masks_.Reset();
            upload.device_ = nullptr;

            D3D12_HEAP_PROPERTIES heap{};
            heap.Type = D3D12_HEAP_TYPE_UPLOAD;
            D3D12_RESOURCE_DESC desc{};
            desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
            desc.Height = 1;
            desc.DepthOrArraySize = 1;
            desc.MipLevels = 1;
            desc.Format = DXGI_FORMAT_UNKNOWN;
            desc.SampleDesc.Count = 1;
            desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;

            desc.Width = kConstantsBytes;
            HRESULT hr = device->CreateCommittedResource(&heap,
                D3D12_HEAP_FLAG_NONE, &desc,
                D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
                IID_PPV_ARGS(&upload.constants_));
            if (FAILED(hr) || !upload.constants_)
                return FAILED(hr) ? hr : E_FAIL;

            desc.Width = kUploadLightsBytes;
            hr = device->CreateCommittedResource(&heap,
                D3D12_HEAP_FLAG_NONE, &desc,
                D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
                IID_PPV_ARGS(&upload.lights_));
            if (FAILED(hr) || !upload.lights_)
            {
                upload.constants_.Reset();
                return FAILED(hr) ? hr : E_FAIL;
            }
            upload.device_ = device;
            return S_OK;
        }
        catch (...)
        {
            return E_FAIL;
        }
    }

    // Environment cubemaps arrive in default-heap textures from
    // validated level_weather cube images, so the caps
    // mirror that validation: square, weather image edge cap (4096),
    // single mip, no MSAA, six faces, shader-readable, and one of the
    // UNORM formats the weather pass samples (BC1/2/3, RGBA8, BGRA8).
    // BC edges must stay multiples of 4, exactly like the image check.
    // Null or mismatched resources fail closed with E_INVALIDARG.
    static constexpr UINT kMaxEnvEdge = 4096;

    // Checks that the environment image matches the expected cube-map resource shape.
    static HRESULT validateEnv(ID3D12Resource* env) noexcept
    {
        if (env == nullptr)
            return E_INVALIDARG;
        const D3D12_RESOURCE_DESC desc = env->GetDesc();
        if (desc.Dimension != D3D12_RESOURCE_DIMENSION_TEXTURE2D ||
            desc.Width != desc.Height || desc.Width == 0 ||
            desc.Width > kMaxEnvEdge ||
            desc.DepthOrArraySize != 6 || desc.MipLevels != 1 ||
            desc.SampleDesc.Count != 1 || desc.SampleDesc.Quality != 0)
        {
            return E_INVALIDARG;
        }
        switch (desc.Format)
        {
        case DXGI_FORMAT_BC1_UNORM:
        case DXGI_FORMAT_BC2_UNORM:
        case DXGI_FORMAT_BC3_UNORM:
            if ((desc.Width % 4u) != 0u)
                return E_INVALIDARG;
            break;
        case DXGI_FORMAT_R8G8B8A8_UNORM:
        case DXGI_FORMAT_B8G8R8A8_UNORM:
            break;
        default:
            return E_INVALIDARG;
        }
        if (desc.Flags & D3D12_RESOURCE_FLAG_DENY_SHADER_RESOURCE)
            return E_INVALIDARG;
        return S_OK;
    }

    // Validates the sun shadow maps before binding them for receiver sampling.
    static HRESULT validateShadow(const ShadowTargets& shadow) noexcept
    {
        for (UINT i = 0; i < ShadowTargets::kMapCount; ++i)
        {
            ID3D12Resource* texture = shadow.texture(i);
            const UINT extent = shadow.mapEdge(i);
            if (texture == nullptr || extent == 0)
                return E_INVALIDARG;
            const D3D12_RESOURCE_DESC desc = texture->GetDesc();
            if (desc.Dimension != D3D12_RESOURCE_DIMENSION_TEXTURE2D ||
                desc.Width != extent || desc.Height != extent ||
                desc.DepthOrArraySize != 1 || desc.MipLevels != 1 ||
                desc.Format != DXGI_FORMAT_R24G8_TYPELESS ||
                desc.SampleDesc.Count != 1 || desc.SampleDesc.Quality != 0 ||
                !(desc.Flags & D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL) ||
                (desc.Flags & D3D12_RESOURCE_FLAG_DENY_SHADER_RESOURCE))
            {
                return E_INVALIDARG;
            }
        }
        return S_OK;
    }

    // Checks that camera depth can supply a sampleable image at the active render extent.
    static HRESULT validateCameraDepth(ID3D12Resource* cameraDepth,
        UINT width, UINT height) noexcept
    {
        if (cameraDepth == nullptr || width == 0 || height == 0)
            return E_INVALIDARG;
        const D3D12_RESOURCE_DESC desc = cameraDepth->GetDesc();
        if (desc.Dimension != D3D12_RESOURCE_DIMENSION_TEXTURE2D ||
            desc.Width != width || desc.Height != height ||
            desc.DepthOrArraySize != 1 || desc.MipLevels != 1 ||
            desc.Format != DXGI_FORMAT_R32_TYPELESS ||
            desc.SampleDesc.Count != 1 || desc.SampleDesc.Quality != 0 ||
            !(desc.Flags & D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL) ||
            (desc.Flags & D3D12_RESOURCE_FLAG_DENY_SHADER_RESOURCE))
        {
            return E_INVALIDARG;
        }
        return S_OK;
    }

    // (Re)writes one environment TextureCube SRV into the LightTargets
    // heap slot. Call only after validateEnv() accepted the resource.
    static void writeEnvSrv(ID3D12Device* device, LightTargets& targets,
        UINT slot, ID3D12Resource* env)
    {
        D3D12_SHADER_RESOURCE_VIEW_DESC view{};
        view.Format = env->GetDesc().Format; // UNORM, set at creation
        view.Shader4ComponentMapping =
            D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        view.ViewDimension = D3D12_SRV_DIMENSION_TEXTURECUBE;
        view.TextureCube.MostDetailedMip = 0;
        view.TextureCube.MipLevels = 1;
        view.TextureCube.ResourceMinLODClamp = 0.0f;
        device->CreateShaderResourceView(env, &view, targets.srvCpu(slot));
    }

    // Writes the depth-only SRVs for the sun shadow maps into the caller's descriptor heap.
    static void writeShadowSrvs(ID3D12Device* device, LightTargets& targets,
        const ShadowTargets* shadow)
    {
        D3D12_SHADER_RESOURCE_VIEW_DESC view{};
        view.Format = DXGI_FORMAT_R24_UNORM_X8_TYPELESS;
        view.Shader4ComponentMapping =
            D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        view.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
        view.Texture2D.MipLevels = 1;
        for (UINT i = 0; i < ShadowTargets::kMapCount; ++i)
        {
            ID3D12Resource* texture =
                shadow == nullptr ? nullptr : shadow->texture(i);
            device->CreateShaderResourceView(texture, &view,
                targets.srvCpu(LightTargets::kShadowSrvStart + i));
        }
    }

    // Writes the shader-readable view of the native camera-depth plane.
    static void writeCameraDepthSrv(ID3D12Device* device,
        LightTargets& targets, ID3D12Resource* cameraDepth)
    {
        D3D12_SHADER_RESOURCE_VIEW_DESC view{};
        view.Format = DXGI_FORMAT_R32_FLOAT;
        view.Shader4ComponentMapping =
            D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        view.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
        view.Texture2D.MipLevels = 1;
        device->CreateShaderResourceView(cameraDepth, &view,
            targets.srvCpu(LightTargets::kCameraDepthSrv));
    }

    // Maps a level texture format to the DXGI format required for a local cookie.
    static DXGI_FORMAT toLocalDxgi(level_texture::Format format) noexcept
    {
        switch (format)
        {
        case level_texture::Format::BC1:
            return DXGI_FORMAT_BC1_UNORM;
        case level_texture::Format::BC2:
            return DXGI_FORMAT_BC2_UNORM;
        case level_texture::Format::BC3:
            return DXGI_FORMAT_BC3_UNORM;
        case level_texture::Format::RGBA8:
            return DXGI_FORMAT_R8G8B8A8_UNORM;
        case level_texture::Format::BGRA8:
            return DXGI_FORMAT_B8G8R8A8_UNORM;
        case level_texture::Format::BGRX8:
            return DXGI_FORMAT_B8G8R8X8_UNORM;
        default:
            return DXGI_FORMAT_UNKNOWN;
        }
    }

    // Checks the caller-owned profile-sized R24G8_TYPELESS depth array before deferred lighting:
    // level_local::kMaxVolumes (80) single-mip slices at arrayEdge; requires depth-stencil
    // and shader-resource access for the t12 view.
    static HRESULT validateLocalDepth(ID3D12Resource* depth, UINT arrayEdge) noexcept
    {
        if (depth == nullptr)
            return E_INVALIDARG;
        const D3D12_RESOURCE_DESC desc = depth->GetDesc();
        if (desc.Dimension != D3D12_RESOURCE_DIMENSION_TEXTURE2D ||
            desc.Width != arrayEdge ||
            desc.Height != arrayEdge ||
            desc.DepthOrArraySize != level_local::kMaxVolumes ||
            desc.MipLevels != 1 ||
            desc.Format != DXGI_FORMAT_R24G8_TYPELESS ||
            desc.SampleDesc.Count != 1 || desc.SampleDesc.Quality != 0 ||
            !(desc.Flags & D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL) ||
            (desc.Flags & D3D12_RESOURCE_FLAG_DENY_SHADER_RESOURCE))
        {
            return E_INVALIDARG;
        }
        return S_OK;
    }

    // The borrowed cookie must name the exact ModelCache texture uploaded
    // from this image: same dimensions, level count and UNORM format, so
    // the typed mip-0 SampleLevel below reads the validated texels.
    static HRESULT validateLocalCookie(ID3D12Resource* cookie,
        const level_model_surface::Image& image) noexcept
    {
        if (cookie == nullptr || image.width == 0 || image.height == 0 ||
            image.levels == 0)
        {
            return E_INVALIDARG;
        }
        const DXGI_FORMAT want = toLocalDxgi(image.format);
        if (want == DXGI_FORMAT_UNKNOWN)
            return E_INVALIDARG;
        const D3D12_RESOURCE_DESC desc = cookie->GetDesc();
        if (desc.Dimension != D3D12_RESOURCE_DIMENSION_TEXTURE2D ||
            desc.Width != image.width || desc.Height != image.height ||
            desc.DepthOrArraySize != 1 || desc.MipLevels != image.levels ||
            desc.Format != want || desc.SampleDesc.Count != 1 ||
            desc.SampleDesc.Quality != 0 ||
            (desc.Flags & D3D12_RESOURCE_FLAG_DENY_SHADER_RESOURCE))
        {
            return E_INVALIDARG;
        }
        return S_OK;
    }

    // (Re)writes the t12 depth-array SRV: the real 80-slice array on an
    // active nonempty stream, the initialized null array otherwise.
    static void writeLocalDepthSrv(ID3D12Device* device,
        LightTargets& targets, ID3D12Resource* depth)
    {
        D3D12_SHADER_RESOURCE_VIEW_DESC view{};
        view.Format = DXGI_FORMAT_R24_UNORM_X8_TYPELESS;
        view.Shader4ComponentMapping =
            D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        view.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2DARRAY;
        view.Texture2DArray.MostDetailedMip = 0;
        view.Texture2DArray.MipLevels = 1;
        view.Texture2DArray.FirstArraySlice = 0;
        view.Texture2DArray.ArraySize = level_local::kMaxVolumes;
        view.Texture2DArray.PlaneSlice = 0;
        view.Texture2DArray.ResourceMinLODClamp = 0.0f;
        device->CreateShaderResourceView(depth, &view,
            targets.srvCpu(LightTargets::kLocalDepthSrv));
    }

    // (Re)writes the t13 cookie SRV with the borrowed texture's exact
    // typed desc (mip 0, sampled via s0), or the initialized null 2D
    // SRV when no cookie is staged. Never transitioned: the ModelCache
    // keeps the texture resident.
    static void writeLocalCookieSrv(ID3D12Device* device,
        LightTargets& targets, ID3D12Resource* cookie)
    {
        D3D12_SHADER_RESOURCE_VIEW_DESC view{};
        view.Shader4ComponentMapping =
            D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        view.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
        if (cookie != nullptr)
        {
            const D3D12_RESOURCE_DESC desc = cookie->GetDesc();
            view.Format = desc.Format;
            view.Texture2D.MostDetailedMip = 0;
            view.Texture2D.MipLevels = desc.MipLevels;
        }
        else
        {
            view.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
            view.Texture2D.MipLevels = 1;
        }
        view.Texture2D.ResourceMinLODClamp = 0.0f;
        device->CreateShaderResourceView(cookie, &view,
            targets.srvCpu(LightTargets::kLocalCookieSrv));
    }

    // (Re)writes the t15 second-cookie SRV with the borrowed texture's
    // exact typed desc (mip 0, sampled via s0), or the initialized null
    // 2D SRV when no second cookie is staged. Never transitioned: the
    // ModelCache keeps the texture resident.
    static void writeLocalCookie2Srv(ID3D12Device* device,
        LightTargets& targets, ID3D12Resource* cookie)
    {
        D3D12_SHADER_RESOURCE_VIEW_DESC view{};
        view.Shader4ComponentMapping =
            D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        view.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
        if (cookie != nullptr)
        {
            const D3D12_RESOURCE_DESC desc = cookie->GetDesc();
            view.Format = desc.Format;
            view.Texture2D.MostDetailedMip = 0;
            view.Texture2D.MipLevels = desc.MipLevels;
        }
        else
        {
            view.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
            view.Texture2D.MipLevels = 1;
        }
        view.Texture2D.ResourceMinLODClamp = 0.0f;
        device->CreateShaderResourceView(cookie, &view,
            targets.srvCpu(LightTargets::kLocalCookie2Srv));
    }

    // Copies the frozen b0 constants (288 bytes, slot-padded to 512),
    // LevelReceiver b1 at +512 (400 bytes, slot-padded to 512), the
    // light rows (count*64, rest zeroed) and the t14 local tail at
    // +65536 (16-byte header plus one 144-byte row per volume, rest
    // zeroed; cleared header and no stale rows when idle). Both
    // resources map write-only with an explicit empty read range; the
    // memory is never read back here.
    static HRESULT fillUpload(const level_lighting::Stream& stream,
        UINT width, UINT height, float fogNear, float fogFar,
        const level_lighting::Direct& direct,
        const level_receiver::Stream& receiver, Upload& upload,
        const level_local::Stream* local, bool pointRaw, bool heightFog, bool skyBlend,
        bool zeroLamps)
    {
        if (!upload.constants_ || !upload.lights_ ||
            upload.device_ == nullptr)
        {
            return R5_UNEXPECTED;
        }
        if (!level_lighting::validate(stream) || !stream.active)
            return E_INVALIDARG;
        if (!direct.active || !level_lighting::validateDirect(direct))
            return E_INVALIDARG;
        if (!level_receiver::validate(receiver))
            return E_INVALIDARG;
        if (!std::isfinite(fogNear) || fogNear < 0.0f ||
            !std::isfinite(fogFar) || !(fogFar > fogNear))
        {
            return E_INVALIDARG;
        }
        try
        {
            static_assert(sizeof(level_deferred::Constants) == 288,
                "level_deferred::Constants must be 288 bytes");
            static_assert(offsetof(level_deferred::Constants, fogNear) ==
                    240,
                "level_deferred::Constants::fogNear must sit at offset 240");
            static_assert(offsetof(level_deferred::Constants, response) ==
                    256,
                "level_deferred::Constants::response must sit at offset 256");
            static_assert(
                offsetof(level_deferred::Constants, unscaledSun) == 272,
                "level_deferred::Constants::unscaledSun must sit at offset 272");
            level_deferred::Constants constants =
                level_deferred::constants(stream, width, height);
            constants.pointRaw = pointRaw ? 1u : 0u;
            constants.fogNear = fogNear;
            constants.fogFar = fogFar;
            constants.heightFog = heightFog ? 1u : 0u;
            constants.skyBlend = skyBlend ? 1u : 0u;
            static_assert(sizeof(constants.response) ==
                    sizeof(direct.response),
                "Direct::response must fill Constants::response exactly");
            static_assert(sizeof(constants.unscaledSun) ==
                    sizeof(direct.sun),
                "Direct::sun must fill Constants::unscaledSun exactly");
            std::memcpy(constants.response, direct.response,
                sizeof(constants.response));
            std::memcpy(constants.unscaledSun, direct.sun,
                sizeof(constants.unscaledSun));

            void* cpu = nullptr;
            const D3D12_RANGE readNone{ 0, 0 }; // write-only: no CPU read
            HRESULT hr =
                upload.constants_->Map(0, &readNone, &cpu);
            if (FAILED(hr) || cpu == nullptr)
                return FAILED(hr) ? hr : E_FAIL;
            // Lamp batches (Claude Sonnet 5.6). With one batch these bytes are the unbatched ones.
            level_local::Batches batches;
            batches.count = 1;
            if (local != nullptr && local->active &&
                !level_local::planBatches(local->volumes, batches))
            {
                const D3D12_RANGE wroteNone{ 0, 0 };
                upload.constants_->Unmap(0, &wroteNone);
                return E_INVALIDARG;
            }
            const std::uint32_t rowCount = constants.count;
            for (std::uint32_t k = batches.count; k-- > 1;)
            {
                level_deferred::Constants batch = constants;
                batch.count = (k + 1 == batches.count ? rowCount : batches.end[k]) - batches.first(k);
                batch.sunActive = 0u; // the sun is added once, by the first batch
                if (zeroLamps)
                    batch.count = 0u;
                BYTE* at = static_cast<BYTE*>(cpu) + kBatchConstantsOff + (k - 1) * 512;
                std::memset(at, 0, 512);
                std::memcpy(at, &batch, sizeof(batch));
            }
            if (batches.count > 1)
                constants.count = batches.end[0];
            if (zeroLamps)
                constants.count = 0u;
            std::memcpy(cpu, &constants, sizeof(constants));
            BYTE* constantsCpu = static_cast<BYTE*>(cpu);
            std::memset(constantsCpu + sizeof(constants), 0,
                512 - sizeof(constants));
            ReceiverConstants receiverConstants{};
            std::memcpy(receiverConstants.volume, receiver.volume,
                sizeof(receiverConstants.volume));
            std::memcpy(receiverConstants.shadow, receiver.shadow,
                sizeof(receiverConstants.shadow));
            receiverConstants.active = receiver.active ? 1u : 0u;
            receiverConstants.samples = receiver.active ? level_receiver::sunSamples(receiver.quality) : 0u;
            std::memcpy(constantsCpu + 512, &receiverConstants,
                sizeof(receiverConstants));
            std::memset(constantsCpu + 512 + sizeof(receiverConstants), 0,
                512 - sizeof(receiverConstants));
            const D3D12_RANGE wroteConstants{
                0, static_cast<SIZE_T>(kConstantsBytes),
            };
            upload.constants_->Unmap(0, &wroteConstants);

            hr = upload.lights_->Map(0, &readNone, &cpu);
            if (FAILED(hr) || cpu == nullptr)
                return FAILED(hr) ? hr : E_FAIL;
            std::memset(cpu, 0, static_cast<size_t>(kUploadLightsBytes));
            const size_t rows =
                stream.lights.size() * sizeof(level_lighting::Light);
            if (rows > static_cast<size_t>(kLightsBytes))
            {
                const D3D12_RANGE wroteNone{ 0, 0 };
                upload.lights_->Unmap(0, &wroteNone);
                return E_INVALIDARG;
            }
            if (rows > 0)
            {
                std::memcpy(cpu, stream.lights.data(), rows);
            }
            // t14 local tail directly after the fixed t5 prefix: header
            // plus one row per volume, contiguous memcpy only, no read
            // of the write-combined memory. Idle streams keep the zeroed
            // header and no stale rows from the memset above. Each row
            // carries [edge,hasGeometry,useCookie2,0] at +0, where
            // useCookie2 is cookie2Mask bit i (0/1, single-cookie views
            // keep the old zero). Both matrices upload TRANSPOSED: the
            // shader dots P4 against each uploaded float4, so each float4
            // must hold one COLUMN of the CPU row-major matrix (column j
            // = words j/4+j/8+j/12+j), matching C's dot(P4, Load4)
            // linkage exactly.
            for (std::uint32_t batch = 0; batch < batches.count; ++batch)
            {
                BYTE* localBase = static_cast<BYTE*>(cpu) + kLightsBytes + batch * kLocalBlockStride;
                std::size_t firstRow = 0;
                std::uint32_t header[4] = {};
                std::size_t localRows = 0;
                level_local::CookieMask cookie2Mask{};
                if (local != nullptr && local->active)
                {
                    firstRow = batches.first(batch);
                    localRows = batches.end[batch] - firstRow;
                    if (localRows > level_local::kMaxVolumes)
                    {
                        const D3D12_RANGE wroteNone{ 0, 0 };
                        upload.lights_->Unmap(0, &wroteNone);
                        return E_INVALIDARG;
                    }
                    cookie2Mask = local->cookie2Mask;
                    // No cookie2 image with a nonzero mask, and no mask bit
                    // past the last row: either would make the shader sample
                    // a null t15 or read a stale flag. The full kind/shape
                    // rules stay in level_local::validate (called by record).
                    if ((cookie2Mask.any() && local->cookie2 == nullptr) ||
                        (cookie2Mask >> local->volumes.size()).any())
                    {
                        const D3D12_RANGE wroteNone{ 0, 0 };
                        upload.lights_->Unmap(0, &wroteNone);
                        return E_INVALIDARG;
                    }
                    header[0] = 1u;
                    header[1] = static_cast<std::uint32_t>(localRows);
                    header[2] = localRows == 0 ? 0u : local->sizes.array;
                }
                std::memcpy(localBase, header, sizeof(header));
                for (std::size_t i = 0; i < localRows; ++i)
                {
                    const level_local::Volume& volume = local->volumes[firstRow + i];
                    BYTE* row = localBase + kLocalHeaderBytes +
                        i * kLocalRowBytes;
                    const bool hasGeometry =
                        !volume.graph.statics.empty() ||
                        volume.graph.treeBatches != 0 ||
                        volume.graph.dynamic != 0;
                    const std::uint32_t useCookie2 =
                        cookie2Mask.test(firstRow + i) ? 1u : 0u;
                    const std::uint32_t edge[4] = { volume.edge,
                        hasGeometry ? 1u : 0u, useCookie2, 0u };
                    std::memcpy(row + kLocalRowEdgeOff, edge, sizeof(edge));
                    float shadowCols[16]{};
                    float lmapCols[16]{};
                    for (int col = 0; col < 4; ++col)
                    {
                        for (int r = 0; r < 4; ++r)
                        {
                            shadowCols[col * 4 + r] =
                                volume.shadow[r * 4 + col];
                            lmapCols[col * 4 + r] =
                                volume.lmap[r * 4 + col];
                        }
                    }
                    std::memcpy(row + kLocalRowShadowOff, shadowCols,
                        sizeof(shadowCols));
                    std::memcpy(row + kLocalRowLmapOff, lmapCols,
                        sizeof(lmapCols));
                }
            }
            const D3D12_RANGE wroteLights{
                0, static_cast<SIZE_T>(kUploadLightsBytes),
            };
            upload.lights_->Unmap(0, &wroteLights);
            return S_OK;
        }
        catch (...)
        {
            return E_FAIL;
        }
    }

    std::uint32_t maskRecords_ = 0;
    std::uint32_t uncheckedViews_ = 0;
    bool overflowLogged_ = false;
    // The checked views of the main and the scope view since the last log line.
    struct CheckSum
    {
        std::uint32_t views = 0, since = 0, missedViews = 0;
        std::uint32_t controlViews = 0, controlCaught = 0; // views where the cleared lamp lit pixels
        std::uint64_t hits = 0, most = 0;
        bool everMissed = false;
        int cleared = -1; // these four and `listed`: the last checked view
        std::uint32_t clearedLit = 0, rows = 0, litRows = 0;
        std::string listed;
    };
    CheckSum checkSum_[2];
    double maskMs_ = 0.0;
    double maskMsMax_ = 0.0;
    Microsoft::WRL::ComPtr<ID3DBlob> vs_;
    Microsoft::WRL::ComPtr<ID3DBlob> psAccum_;
    Microsoft::WRL::ComPtr<ID3DBlob> psResolve_;
    Microsoft::WRL::ComPtr<ID3DBlob> psDisplay_;
    Microsoft::WRL::ComPtr<ID3DBlob> psDisplayLinear_;
    Microsoft::WRL::ComPtr<ID3D12RootSignature> root_;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> psoAccum_;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> psoAccumAdd_;
    // The loop over every lamp row, for the fix switch lamp_masks.
    Microsoft::WRL::ComPtr<ID3D12PipelineState> psoAccumLoop_;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> psoAccumLoopAdd_;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> psoResolve_;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> psoDisplay_;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> psoDisplayLinear_;
    ID3D12Device* device_ = nullptr; // compiling device; non-owned
    StormPass storm_;
    WetPass wet_;
    PuddlePass puddle_;
    SsrPass ssrPass_;
    ConePass conePass_;
    VolumetricCombine volumetric_;
    SunVolumePass* sunPass_ = nullptr; // these three borrowed, set before each record
    SunVolumeTarget* sunTarget_ = nullptr;
    const level_post_shafts::VolumetricInputs* sunInputs_ = nullptr;
    ConeTarget* cones_ = nullptr; // borrowed, set before each record
    const level_view::Ssr* ssr_ = nullptr;
    bool ssrPip_ = false;
    uint32_t ssrFrame_ = 0;
    unsigned long long ssrOmits_ = 0;
    ID3D12Resource* puddleSky_[2]{};
    ID3D12Resource* stormBlur_ = nullptr; // borrowed, set before each record
    bool stormOmitStreaks_ = false;       // set with it
    bool ready_ = false;
    bool displayLinear_ = false;
    bool skipDisplay_ = false;
    bool forwardEncoded_ = false;
    bool scissorOverrideActive_ = false;
    D3D12_RECT scissorOverride_{};
};

} // namespace r5::native
