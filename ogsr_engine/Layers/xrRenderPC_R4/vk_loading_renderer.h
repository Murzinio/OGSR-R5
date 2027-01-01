// GPU ownership lives in renderer_r5_vk.dll. This adapter implements only the loading subset:
// stub factories plus a loading-only renderer the -vk_collect adapter extends.
#pragma once
#include "../../Include/vk_game_api.h"
#include "vk_loading_services.h"
#include "vk_world.h"

IRenderDeviceRender* CreateVkDeviceRender();
void DestroyVkDeviceRender(IRenderDeviceRender*);

namespace
{
// Creates one loading stub per render interface; each Destroy deletes it.
// The device pair routes to CreateVkDeviceRender/DestroyVkDeviceRender.
class VkLoadingFactory : public IRenderFactory
{
    IUIShader* CreateUIShader() override { return VkCreateShader(); }
    void DestroyUIShader(IUIShader* shader) override { VkDestroyShader(shader); }
    IFontRender* CreateFontRender() override { return VkCreateFont(); }
    void DestroyFontRender(IFontRender* font) override { VkDestroyFont(font); }
    IWallMarkArray* CreateWallMarkArray() override { return xr_new<LoadingMarks>(); }
    void DestroyWallMarkArray(IWallMarkArray* object) override { xr_delete(object); }
    IEnvironmentRender* CreateEnvironmentRender() override { return xr_new<LoadingEnvironment>(); }
    void DestroyEnvironmentRender(IEnvironmentRender* object) override { xr_delete(object); }
    IEnvDescriptorRender* CreateEnvDescriptorRender() override { return xr_new<LoadingDescriptor>(); }
    void DestroyEnvDescriptorRender(IEnvDescriptorRender* object) override { xr_delete(object); }
    IEnvDescriptorMixerRender* CreateEnvDescriptorMixerRender() override { return xr_new<LoadingMixer>(); }
    void DestroyEnvDescriptorMixerRender(IEnvDescriptorMixerRender* object) override { xr_delete(object); }
    IRainRender* CreateRainRender() override { return xr_new<LoadingRain>(); }
    void DestroyRainRender(IRainRender* object) override { xr_delete(object); }
    ILensFlareRender* CreateLensFlareRender() override { return xr_new<LoadingLens>(); }
    void DestroyLensFlareRender(ILensFlareRender* object) override { xr_delete(object); }
    IFlareRender* CreateFlareRender() override { return xr_new<LoadingFlare>(); }
    void DestroyFlareRender(IFlareRender* object) override { xr_delete(object); }
    IThunderboltRender* CreateThunderboltRender() override { return xr_new<LoadingThunder>(); }
    void DestroyThunderboltRender(IThunderboltRender* object) override { xr_delete(object); }
    IThunderboltDescRender* CreateThunderboltDescRender() override { return xr_new<LoadingThunderDesc>(); }
    void DestroyThunderboltDescRender(IThunderboltDescRender* object) override { xr_delete(object); }
    IStatsRender* CreateStatsRender() override { return xr_new<LoadingStats>(); }
    void DestroyStatsRender(IStatsRender* object) override { xr_delete(object); }
    IUISequenceVideoItem* CreateUISequenceVideoItem() override { return xr_new<LoadingVideo>(); }
    void DestroyUISequenceVideoItem(IUISequenceVideoItem* object) override { xr_delete(object); }
    IRenderDeviceRender* CreateRenderDeviceRender() override { return CreateVkDeviceRender(); }
    void DestroyRenderDeviceRender(IRenderDeviceRender* device) override { DestroyVkDeviceRender(device); }
};

// Loading-only renderer: eligible live model calls forward to RImplementation;
// level load, world render and frame begin/end drive the module, and game-save
// screenshots queue flat readback. Other operations fail or remain no-ops/zero queries.
class VkLoadingRenderer : public IRender_interface
{
protected:
    // Fails the run with a named message for operations with no loading implementation.
    static void unsupported(const char* operation)
    {
        Msg("! R5VK unsupported renderer operation %s", operation);
        vk_game::failed = true;
    }

    // Creates the CPU model pool and PS library for live runs; no-op otherwise.
    void create() override
    {
        if (!vk_game::live) return;
        // The CPU skeleton and hierarchy loaders use this same pool for
        // shader-independent metadata, child duplication and bone overrides.
        R_ASSERT(!RImplementation.Models);
        RImplementation.Models = xr_new<CModelPool>();
        RImplementation.PSLibrary.OnCreate();
        Msg("R5VK live CPU visual services ready");
    }
    // Tears down the pool and flat UI caches; safe on a never-created renderer.
    void destroy() override
    {
        if (vk_game::live && RImplementation.Models)
        {
            xr_delete(RImplementation.Models);
            RImplementation.PSLibrary.OnDestroy();
        }
        VkClearFlatUiCache(); // drop flat collector images before the UI textures go
        VkReleaseUi();
    }
    void reset_begin() override {}
    void reset_end() override {}
    VkLevelWorld world;
    // Loads the level once the game world and Vulkan API are ready; repeats are refused.
    void level_Load(IReader* stream) override
    {
        if (!stream || !stream->length() || !g_pGameLevel || !vk_game::api || vk_game::frameOpen || vk_game::reachedLevel)
        {
            unsupported(__FUNCTION__);
            return;
        }
        Msg("R5VK level_Load level=%s bytes=%u frame=%u", g_pGameLevel->name().c_str(), stream->length(), Device.dwFrame);
        if (vk_startup::options.world && !world.load(*stream, g_pGameLevel->name().c_str()))
        {
            vk_game::failed = true;
            return;
        }
        vk_game::reachedLevel = true;
    }
    // Retires flat UI and cache state, then unloads the world.
    void level_Unload() override
    {
        if (vk_game::live)
        {
            vk_flat::retire(); // a save still pending here can never be satisfied
            VkRetireUiCache();
        }
        world.unload();
        Msg("R5VK level_Unload frame=%u", Device.dwFrame);
    }
    HRESULT shader_compile(LPCSTR, const DWORD*, UINT, LPCSTR, LPCSTR, DWORD, void*&) override
    {
        unsupported(__FUNCTION__);
        return E_NOTIMPL;
    }
    LPCSTR getShaderPath() override { return "r3\\"; }
    IRenderVisual* getVisual(int) override { unsupported(__FUNCTION__); return nullptr; }
    u32 getVisualCount() override { return 0; }
    // Last live sector, or invalid before the first camera update.
    IRender_Sector::sector_id_t get_camera_sector_id() const override
    {
        return vk_game::live ? RImplementation.last_sector_id : IRender_Sector::INVALID_SECTOR_ID;
    }
    LoadingTarget target;
    IRender_Target* getTarget() override { return &target; }
    Ivector2 get_view_extent() override { return Ivector2().set(int(Device.dwWidth), int(Device.dwHeight)); }
    // Forwards to the real collector only inside the main view's rigid CPU dynamic walk.
    void add_Visual(u32 context, IRenderable* root, IRenderVisual* visual, Fmatrix& xform) override
    {
        // -vk_rigid: only inside the main view's CPU dynamic walk, where
        // it reaches the same add_leafs_dynamic as R4 and ends at the rigid
        // harvest before any shader lookup. Anywhere else it stays unsupported.
        if (vk_game::live && cordon_rigid::collecting)
        {
            RImplementation.add_Visual(context, root, visual, xform);
            return;
        }
        unsupported(__FUNCTION__);
    }
    void add_StaticWallmark(const wm_shader&, const Fvector&, float, CDB::TRI*, Fvector*) override { unsupported(__FUNCTION__); }
    void add_StaticWallmark(IWallMarkArray*, const Fvector&, float, CDB::TRI*, Fvector*) override { unsupported(__FUNCTION__); }
    void add_SkeletonWallmark(Fmatrix*, IKinematics*, IWallMarkArray*, Fvector&, Fvector&, float) override { unsupported(__FUNCTION__); }
    void clear_static_wallmarks() override {}
    IRender_ObjectSpecific* ros_create(IRenderable* owner) override
    {
        if (vk_game::live) return RImplementation.ros_create(owner);
        unsupported(__FUNCTION__); return nullptr;
    }
    void ros_destroy(IRender_ObjectSpecific*& value) override { if (value) RImplementation.ros_destroy(value); }
    IRender_Light* light_create() override
    {
        if (vk_game::live) return RImplementation.light_create();
        unsupported(__FUNCTION__); return nullptr;
    }
    void ParticleEffectFillName(xr_vector<shared_str>& names) override { if (vk_game::live) RImplementation.ParticleEffectFillName(names); }
    void ParticleGroupFillName(xr_vector<shared_str>& names) override { if (vk_game::live) RImplementation.ParticleGroupFillName(names); }
    float GetParticlesTimeLimit(LPCSTR name) override
    {
        if (vk_game::live) return RImplementation.GetParticlesTimeLimit(name);
        unsupported(__FUNCTION__); return 0;
    }
    IRenderVisual* model_CreateParticles(LPCSTR name, BOOL noPool) override
    {
        if (vk_game::live) return RImplementation.model_CreateParticles(name, noPool);
        unsupported(__FUNCTION__); return nullptr;
    }
    IRenderVisual* model_Create(LPCSTR name, IReader* reader) override
    {
        if (vk_game::live) return RImplementation.model_Create(name, reader);
        unsupported(__FUNCTION__); return nullptr;
    }
    IRenderVisual* model_CreateChild(LPCSTR name, IReader* reader) override
    {
        if (vk_game::live) return RImplementation.model_CreateChild(name, reader);
        unsupported(__FUNCTION__); return nullptr;
    }
    IRenderVisual* model_Duplicate(IRenderVisual* visual) override
    {
        if (vk_game::live) return RImplementation.model_Duplicate(visual);
        unsupported(__FUNCTION__); return nullptr;
    }
    void model_Delete(IRenderVisual*& visual, BOOL discard) override { if (visual && vk_game::live) RImplementation.model_Delete(visual, discard); }
    void model_Logging(BOOL enabled) override { if (vk_game::live) RImplementation.model_Logging(enabled); }
    void models_Prefetch() override { Msg("R5VK skipping world model prefetch during loading"); }
    void models_Clear(BOOL all) override { if (vk_game::live && RImplementation.Models) RImplementation.models_Clear(all); }
    void models_savePrefetch() override {}
    void models_begin_prefetch1(bool) override {}
    // Paused-menu prelude tolerance: the stock CMainMenu::OnRender prelude calls Calculate() and
    // Render() before its dialog draws. With the menu active there is no world to calculate or
    // submit (the flat menu frame is submitted separately), so both are no-ops, driven by the
    // real menu state. In every other case they behave exactly as before.
    void Calculate() override
    {
        if (vk_startup::options.flat && IsMainMenuActive()) return;
        unsupported(__FUNCTION__);
    }
    void Render() override
    {
        if (vk_startup::options.flat && IsMainMenuActive()) return;
        if (!vk_game::live || !world.frame()) unsupported(__FUNCTION__);
    }
    // Vulkan uses the flat UI path. A zero tile lets callers fall back to their 2D assets.
    u32 ui_model_tile_alloc(u32, u32) override { return 0; }
    u32 ui_model_tile_shared(u64, u32, u32) override { return 0; }
    u32 ui_model_tile_rekey(u32, u64) override { return 0; }
    void ui_model_tile_free(u32, bool) override {}
    bool ui_model_tile_alive(u32) override { return false; }
    bool ui_model_tile_texture(u32, shared_str&, Frect&) override { return false; }
    void ui_model_render(u32, const ui_model_view&, IUIModelSource&) override {}
    void ui_model_get_stats(ui_model_stats& stats) override { stats = {}; }
    void ui_model_get_tiles(xr_vector<ui_model_tile_info>& tiles) override { tiles.clear(); }
    void ui_model_invalidate_all() override {}
    u32 ui_model_evict_cached() override { return 0; }
    void ui_model_imgui_page(u32, bool, const Fvector2&, const Fvector2&, const Fvector2&, bool) override {}
    void ui_model_imgui_rig() override {}
    void ui_model_outline(const Fcolor&, float, float) override {}

    void AfterWorldRender() override {}
    void AfterUIRender() override {}
    void SetupDisplayBackbuffer() override {}
    // Queues a console save thumbnail only on the opt-in live + flat run.
    // A genuine console save reaches here from CMainMenu::OnFrame before the frame renders.
    // The bridge owns the name and writes the thumbnail from the next game world frame's
    // flat readback. Interactive collection cannot read back normal screenshots.
    // Keep diagnostic runs strict.
    void Screenshot(ScreenshotMode mode, LPCSTR name) override
    {
        if (mode == SM_NORMAL && vk_startup::options.collect && vk_startup::options.interactive)
        {
            Msg("R5VK collect NOT DRAWN screenshot");
            return;
        }
        if (mode == SM_FOR_GAMESAVE && vk_game::live && vk_startup::options.flat)
        {
            if (!vk_flat::queueSave(name)) vk_game::failed = true;
            return;
        }
        unsupported(__FUNCTION__);
    }
    void ScreenshotImpl(ScreenshotMode, LPCSTR) override { unsupported(__FUNCTION__); }
    void rmNear(CBackend&) override { unsupported(__FUNCTION__); }
    void rmFar(CBackend&) override { unsupported(__FUNCTION__); }
    void rmNormal(CBackend&) override { unsupported(__FUNCTION__); }
    u32 memory_usage() override { return 0; }
    u32 GetCacheStatPolys() override { return 0; }
    // Opens the game frame and syncs the device size; flags failure without a frame.
    void Begin() override
    {
        uint32_t width = 0, height = 0;
        if (!vk_game::api || vk_game::frameOpen || !vk_game::api->begin(&width, &height))
        {
            vk_game::failed = true;
            return;
        }
        if (!width || !height)
            return;
        vk_game::frameOpen = true;
        if (width != Device.dwWidth || height != Device.dwHeight)
        {
            Device.dwWidth = width;
            Device.dwHeight = height;
            Device.fWidth_2 = width * .5f;
            Device.fHeight_2 = height * .5f;
            Device.seqResolutionChanged.Process(rp_ScreenResolutionChanged);
        }
    }
    void Clear() override {}
    // Closes the game frame; flags failure when none is open.
    void End() override
    {
        if (!vk_game::frameOpen || !vk_game::api->end())
            vk_game::failed = true;
        vk_game::frameOpen = false;
    }
    void ClearTarget() override {}
    void SetCacheXform(Fmatrix&, Fmatrix&) override {}
    void SetCacheXformOld(Fmatrix&, Fmatrix&) override {}
    CBackend& get_imm_command_list() override
    {
        unsupported(__FUNCTION__);
        // A D3D command list cannot be emulated by a reference to an unrelated object.
        std::abort();
    }
    // Refreshes the gameplay frustum from the device transform for live IK updates.
    void OnCameraUpdated(bool) override
    {
        // Keep the active IRender_interface gameplay frustum current for IK updates (vk_world.h updates RImplementation.ViewBase).
        if (vk_game::live) ViewBase.CreateFromMatrix(Device.mFullTransform, FRUSTUM_P_LRTB + FRUSTUM_P_FAR);
    }
    void CaptureMainRTTexture() override { unsupported(__FUNCTION__); }
    void DrawMainRTTexture(float, float) override { unsupported(__FUNCTION__); }
    void DrawRTTextures() override { unsupported(__FUNCTION__); }
};

LoadingDebug loadingDebug;
VkLoadingFactory loadingFactory;
VkLoadingRenderer loadingRenderer;
}

#include "vk_collect_renderer.h"

// Installs the loading (or collect) renderer pair and binds console, debug and UI services.
void AttachVkRender()
{
    const bool collect = vk_startup::options.collect;
    ::Render = collect ? static_cast<IRender_interface*>(&collectRenderer) : &loadingRenderer;
    ::RenderFactory = collect ? static_cast<IRenderFactory*>(&collectFactory) : &loadingFactory;
    ::DU = nullptr;
    DRender = &loadingDebug;
    UIRender = VkUiRender();
    xrRender_initconsole();
    Msg("R5VK loading only, deferring weather, video, world, HUD and post-processing resources");
    Msg("R5VK bound loading renderer before device connection, debug and editor drawing disabled");
}
