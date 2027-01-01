// Old Vulkan drawing route removed here by Claude Sonnet 5.6 (claude-sonnet-5-6), 1 January 2027.
#include "stdafx.h"
// Collection backend boundary: gpt-6.2-sol.
#include "../../Include/level_backend.h"
#include "../../Include/r5_diag_gate.h"

#if defined(RENDER) && defined(R_R4) && RENDER == R_R4
#include "../xrRenderPC_R4/r4_draw_capture.h"
#include "../xrRenderPC_R4/r4_casters.h"
#include "../xrRenderPC_R4/r4_density.h"
#include "../../xr_3da/xr_object.h" // CObject::ID for DYNINV, same as LightTrack
#include "../xrRenderPC_R4/r4_pass_inventory.h" // R4SORTINV view + draw totals
#include "../xrRenderPC_R4/level_live_bridge.h"
#include "../../Include/level_peaks.h"
#include "../xrRenderPC_R4/r4_rigid_issue.h" // N6 M1 independent R4 issue observer hooks
#include "../../Include/level_hand_identity.h" // N6 M3 player-hand identity (levelHandSlot)
#include "../../Include/level_object_lifetime.h" // N6 M1 gameplay object lifetime
#include "../xrRenderDX10/level_live_mode.h"
#include "FVisual.h"
#include "FSkinned.h" // N6 M1 rigid producer: CSkeletonX CPU replicas
#include "FTreeVisual.h"
#include "../xrRenderPC_R4/level_model_bridge.h" // N7 M1 D deferred animated model scratch
#include "../xrRenderPC_R4/level_preview_bridge.h"
#include "../xrRenderPC_R4/level_fog_plane.h"
#include "../xrRenderPC_R4/level_equipment_bridge.h" // N7 M4 B primary HUD equipment producer
#include "LightTrack.h" // N6 M2 corrective: CROS_impl::update_smooth parity
#include <cstdio>
#include <cstring>
#endif

#include "../../xr_3da/render.h"
#include "../../xr_3da/CustomHUD.h"
#include "../../xrGame/ImmersionReplay.h"

#include "FBasicVisual.h"
#include "HUDInitializer.h"

extern float psHUD_FOV;
extern float ps_r__LOD_k;

using namespace R_dsgraph;

void R_dsgraph_structure::r_dsgraph_render_graph_static(const u32 _priority, const bool skip_tree_branches)
{
    Device.Statistic->RenderDUMP.Begin();

#if defined(RENDER) && defined(R_R4) && RENDER == R_R4
    // Immediate context before the native-live decision and before any producer
    // call. Deferred shadow workers keep the original draws and never touch it.
    bool nativeLiveStatic = false;
    if (context_id == CHW::IMM_CTX_ID)
        nativeLiveStatic = level_backend::collecting() && _priority == 0 && phase == CRender::PHASE_NORMAL;
#else
    constexpr bool nativeLiveStatic = false;
#endif

    if (!nativeLiveStatic)
        cmd_list.set_xform_world(Fidentity);

    // **************************************************** NORMAL
    {
        ZoneScopedN("dsgraph_render_static");

        PIX_EVENT_CTX(cmd_list, dsgraph_render_static);

#if defined(RENDER) && defined(R_R4) && RENDER == R_R4
        // Immediate context first: deferred shadow graphs overlap this call and must not
        // read the live producer or reject its scope.
        if (context_id == CHW::IMM_CTX_ID &&
            level_live_bridge::collecting() &&
            (_priority != 0 || phase != CRender::PHASE_NORMAL))
            level_live_bridge::rejectScope();
#endif

#if defined(RENDER) && defined(R_R4) && RENDER == R_R4
        // R5 native live keeps the sort and the selection and draws nothing: no D3D11 bind,
        // shader, world matrix, visual Render or tree/instance draw.
        if (nativeLiveStatic)
        {
            collect_graph_static();
            return;
        }
#endif

        // Render several passes
        for (u32 iPass = 0; iPass < SHADER_PASSES_MAX; ++iPass)
        {
            auto& map = mapNormalPasses[_priority][iPass];

            if (map.empty())
                continue;

            ID3DState* state{};
            STextureList* textures{};

            normalSorted.reserve(map.size());
            for (auto it = map.cbegin(); it != map.cend(); ++it)
            {
                normalSorted.push_back(it);
            }

            if (ImmersionReplay::ReferenceActive())
            {
                // Reference recording needs a repeatable pass order. Equal ssa
                // falls back to build creation order, never to map (pointer)
                // order. The default path below is unchanged.
                std::ranges::sort(normalSorted, [](const auto& a, const auto& b) {
                    if (a->second.ssa > b->second.ssa)
                        return true;
                    if (b->second.ssa > a->second.ssa)
                        return false;
                    return a->second.refOrder < b->second.refOrder;
                });
            }
            else
                std::ranges::sort(normalSorted, [](const auto& a, const auto& b) { return a->second.ssa > b->second.ssa; });

            for (auto& it : normalSorted)
            {
                if (it->second.items->empty() && it->second.trees->empty())
                    continue;

                const mapNormalItems& items = it->second;
                auto& normal_items = *items.items;
                // sort by SSA before any per-batch D3D11 binding; same comparator, one sort
                std::ranges::sort(normal_items, [](const auto& lhs, const auto& rhs) {
                    return lhs.ssa > rhs.ssa;
                });

#if defined(RENDER) && defined(R_R4) && RENDER == R_R4
                // R4's reference control harvests the group it is about to draw.
                if (context_id == CHW::IMM_CTX_ID &&
                    level_live_bridge::collecting() &&
                    _priority == 0 && iPass == 0)
                    levelCollectStaticGroup(context_id, it->first, items, skip_tree_branches, false);
#endif

                cmd_list.set_VS(it->first->vs);
                cmd_list.set_GS(it->first->gs);
                cmd_list.set_PS(it->first->ps);
                cmd_list.set_HS(it->first->hs);
                cmd_list.set_DS(it->first->ds);

                cmd_list.set_Constants(it->first->constants);
                if (it->first->state._get()->state != state)
                {
                    cmd_list.set_States(state = it->first->state._get()->state);
                }
                if (it->first->T._get() != textures)
                {
                    cmd_list.set_Textures(textures = it->first->T._get());
                    cmd_list.apply_lmaterial();
                }

                for (const auto& item : normal_items)
                {
                    const float lod = calcLOD(item.ssa);
                    cmd_list.lod.set_lod(lod);

                    {
                        ZoneScopedN("render_static_visual");

#if defined(RENDER) && defined(R_R4) && RENDER == R_R4
                        if (r4density::active)
                            r4density::active->normal = item.pVisual->Type == MT_NORMAL;
                        // Deferred contexts must not alter immediate-context capture state.
                        if (context_id == CHW::IMM_CTX_ID) {
                            r4draw::leaf(item.pVisual, it->first, iPass, item.pVisual->Type == MT_NORMAL);
                            if (r4draw::boundsEnabled()) {
                                const vis_data& vis = item.pVisual->getVisData();
                                r4draw::leafBounds(vis.box.min.x, vis.box.min.y, vis.box.min.z,
                                    vis.box.max.x, vis.box.max.y, vis.box.max.z);
                            }
                        }
                        else
                            r4casters::leaf(context_id, item.pVisual, it->first, iPass, item.pVisual->Type == MT_NORMAL);
#endif
                        item.pVisual->Render(cmd_list, clampr(1.f - (1.f - lod) * ps_r__LOD_k, 0.01f, 1.f), phase != CRender::PHASE_NORMAL);
#if defined(RENDER) && defined(R_R4) && RENDER == R_R4
                        if (context_id == CHW::IMM_CTX_ID)
                            r4draw::endLeaf();
                        else
                            r4casters::endLeaf(context_id);
                        if (r4density::active)
                            r4density::active->normal = false;
#endif
                    }
                }

                if (!items.trees->empty())
                {
                    if (ps_r2_ls_flags_ext.test(R2FLAGEXT_SSFX_INTER_BRANCHES))
                    {
                        // The branch VS (G-buffer and shadow, render_PLAN_alpha_test.md A7) bend from the bend map (render_PLAN_bend_map.md).
                        // Only sun cascade 0 (the nearest) and local lights get it: benders are actors near the camera, the far cascades and
                        // the rain map draw millions of tree vertices and would not show the bending (both maps marked empty, no fetches)
                        // SIMP: для теней отключено! В новом dx12 рендере уже пусть отсекается по каскадно, тут не не вижу смысла возиться.
                        const bool far_smap = phase != CRender::PHASE_NORMAL; /*phase != CRender::PHASE_NORMAL && (sun_cascade > 0 || skip_tree_branches);*/

                        constexpr const char* bm_cur{"bm_cur"}, *bm_old{"bm_old"};
                        Fvector4 cur{}, old{};
                        if (!far_smap)
                            RImplementation.Target->benders_map_constants(cur, old);
                        cmd_list.set_c(bm_cur, cur);
                        cmd_list.set_c(bm_old, old);
                    }

                    const float lod = 1.f; // fixed lod for shaders
                    cmd_list.lod.set_lod(lod);

                    for (const auto& tree : *items.trees)
                    {
                        {
                            ZoneScopedN("render_static_visual_trees");

                            if (skip_tree_branches && tree.second.pVisual->GetShaderFlags(SE_R2_SHADOW).bTreeBranch)
                                continue;

                            tree.second.pVisual->RenderInstanced(cmd_list, tree.second.data);
                        }
                    }
                }

                items.items->clear();
                items.trees->clear();
            }
            normalSorted.clear();
            map.clear();
        }
    }
}

#if defined(RENDER) && defined(R_R4) && RENDER == R_R4
namespace {
// Gameplay object id for DYNINV: the same smart_cast<CObject*> the render
// layer's LightTrack uses. Null, failed-cast and 0xFFFF ids report unknown.
unsigned gameplayObjectId(IRenderable* p) {
    if (!p)
        return r4dyninv::kUnknown;
    const CObject* o = smart_cast<CObject*>(p);
    if (!o || o->ID() == u16(-1))
        return r4dyninv::kUnknown;
    return o->ID();
}
}
#endif

void R_dsgraph_structure::r_dsgraph_render_graph_dynamic(u32 _priority)
{
#if defined(RENDER) && defined(R_R4) && RENDER == R_R4
    // Rigid producer. The harvest reads the same sorted list this loop
    // renders, in the same order, at priority 0, pass 0, phase NORMAL on the
    // immediate context. Native rigid mode renders nothing here: every D3D11
    // call of this graph, state sets included, is skipped and only the list is
    // harvested and cleared. The bypass follows the view request, not the
    // producer's health, so a failure can never fall back to D3D11. Control
    // mode renders the original graph and offers each pass-0 item to the
    // independent issue observer.
    // The context test comes first: deferred shadow workers short-circuit
    // before requested()/native()/control() are ever touched.
    const bool rigidRequest = context_id == CHW::IMM_CTX_ID && _priority == 0 && phase == CRender::PHASE_NORMAL &&
                              level_rigid_bridge::requested();
    const bool nativeRigid = rigidRequest && level_rigid_bridge::native();
    const bool rigidLeaf = rigidRequest && level_rigid_bridge::control();
    // Reference recording: the rigid view (R4 control and
    // native alike) walks the dynamic pass maps in stable first-insertion
    // order instead of SPass* order, so both sides render the same group
    // sequence. Every other mode keeps the map order below.
    const bool rigidOrder = rigidRequest && ImmersionReplay::ReferenceActive();
#else
    constexpr bool rigidRequest = false;
    constexpr bool nativeRigid = false;
    constexpr bool rigidLeaf = false;
    constexpr bool rigidOrder = false;
#endif

    // **************************************************** MATRIX
    // Perform sorting based on ScreenSpaceArea
    // Sorting by SSA and changes minimizations
    {
        ZoneScopedN("dsgraph_render_dynamic");

        PIX_EVENT_CTX(cmd_list, dsgraph_render_dynamic);

#if defined(RENDER) && defined(R_R4) && RENDER == R_R4
        // Native rigid mode renders nothing here: every D3D11 call of this graph, state
        // sets included, is skipped and the list is only harvested and cleared.
        if (nativeRigid)
        {
            collect_graph_dynamic();
            Device.Statistic->RenderDUMP.End();
            return;
        }
#endif

#if defined(RENDER) && defined(R_R4) && RENDER == R_R4
        // Pointer scratch for rigidOrder; never filled outside those passes.
        xr_vector<const mapMatrix_T::value_type*> rigidGroupOrder;
#endif

        // Render several passes
        for (u32 iPass = 0; iPass < SHADER_PASSES_MAX; ++iPass)
        {
            auto& map = mapMatrixPasses[_priority][iPass];

            ID3DState* state{};
            STextureList* textures{};

            // Candidates are the pass-0 list only; higher passes never join.
            const bool harvestPass = rigidRequest && iPass == 0;

            const auto renderGroup = [&](const mapMatrix_T::value_type& it)
            {
                if (it.second.items->empty())
                    return;

                // cmd_list.set_Pass(it->first);

                cmd_list.set_VS(it.first->vs);
                cmd_list.set_GS(it.first->gs);
                cmd_list.set_PS(it.first->ps);
                cmd_list.set_HS(it.first->hs);
                cmd_list.set_DS(it.first->ds);

                cmd_list.set_Constants(it.first->constants);
                if (it.first->state._get()->state != state)
                {
                    cmd_list.set_States(state = it.first->state._get()->state);
                }
                if (it.first->T._get() != textures)
                {
                    cmd_list.set_Textures(textures = it.first->T._get());
                    cmd_list.apply_lmaterial();
                }

                const mapMatrixItems& items = it.second;
                for (auto& item : *items.items)
                {
#if defined(RENDER) && defined(R_R4) && RENDER == R_R4
                    // R4's rigid control harvests the item before it draws it.
                    if (rigidRequest)
                        levelCollectDynamicItem(it.first, item, harvestPass, false);
#endif
                    // The near-camera override must not replace a shadow light's projection
                    // or viewport, which subsequent casters and details also inherit.
                    const bool need_near_projection = phase == CRender::PHASE_NORMAL && item.pObject && item.pObject->renderable_ForceNearProjection();

                    if (need_near_projection)
                    {
                        cmd_list.set_xform_project(Device.mProjectNear);
                        RImplementation.rmNear(cmd_list);
                    }

                    cmd_list.set_xform_world(item.Matrix);
                    RImplementation.apply_object(cmd_list, item.pObject, phase == CRender::PHASE_NORMAL);
                    cmd_list.apply_lmaterial();

                    const float lod = calcLOD(item.ssa);
                    cmd_list.lod.set_lod(lod);
#if defined(RENDER) && defined(R_R4) && RENDER == R_R4
                    // Narrow dynamic bracket: lets the R4DRAW/R4CAST hooks attach
                    // stable identity (object, type, model, material, pass, LOD,
                    // transform) to the actual submission. The object id uses the
                    // same smart_cast<CObject*> the render layer's LightTrack uses.
                    // Classifications are untouched (no leaf/endLeaf here).
                    // r4level::active, not levelInventory(): that parses the command
                    // line, which is unsafe on deferred worker threads.
                    const bool dynInv = r4level::active;
                    r4dyninv::Begin dynBegin;
                    if (dynInv) {
                        const shared_str dynModel = item.pVisual->getDebugName();
                        dynBegin.object = gameplayObjectId(item.pObject);
                        dynBegin.type = item.pVisual->Type;
                        dynBegin.model = dynModel.c_str();
                        dynBegin.material = item.pVisual->getLevelShaderId();
                        dynBegin.pass = iPass;
                        dynBegin.lod = lod;
                        dynBegin.matrix16 = reinterpret_cast<const float*>(&item.Matrix);
                        if (context_id == CHW::IMM_CTX_ID)
                            r4draw::dynamicLeaf(dynBegin);
                        else
                            r4casters::dynamicLeaf(context_id, dynBegin);
                    }
                    // Independent issue observer bracket, pass 0 only.
                    if (rigidLeaf)
                        r4rigid::leaf(item.pObject, item.pVisual);
#endif
                    item.pVisual->Render(cmd_list, lod, phase != CRender::PHASE_NORMAL);
#if defined(RENDER) && defined(R_R4) && RENDER == R_R4
                    if (rigidLeaf)
                        r4rigid::endLeaf();
                    if (dynInv) {
                        if (context_id == CHW::IMM_CTX_ID)
                            r4draw::endDynamicLeaf();
                        else
                            r4casters::endDynamicLeaf(context_id);
                    }
#endif

                    if (need_near_projection)
                    {
                        cmd_list.set_xform_project(Device.mProject);
                        RImplementation.rmNormal(cmd_list);
                    }
                }
                items.items->clear();
            };

#if defined(RENDER) && defined(R_R4) && RENDER == R_R4
            if (rigidOrder)
            {
                // Stable first-insertion order for the rigid reference view:
                // sort pointers to the map entries, no copy and no ownership
                // change, and keep the grouping as is.
                rigidGroupOrder.clear();
                rigidGroupOrder.reserve(map.size());
                for (const auto& it : map)
                    rigidGroupOrder.push_back(&it);
                std::ranges::sort(rigidGroupOrder, [](const auto* lhs, const auto* rhs) {
                    return lhs->second.refOrder < rhs->second.refOrder;
                });
                for (const auto* it : rigidGroupOrder)
                    renderGroup(*it);
                rigidGroupOrder.clear();
            }
            else
#endif
            {
                for (const auto& it : map)
                    renderGroup(it);
            }
            map.clear();
        }
    }

    Device.Statistic->RenderDUMP.End();
}

void R_dsgraph_structure::r_dsgraph_render_graph(const u32 _priority, const bool skip_tree_branches)
{    
    PIX_EVENT_CTX(cmd_list, dsgraph_render_graph);

    r_dsgraph_render_graph_static(_priority, skip_tree_branches);
    r_dsgraph_render_graph_dynamic(_priority);
}

namespace
{
template <class T>
void render_item(u32 context_id, const T& item)
{
    auto& dsgraph = RImplementation.get_context(context_id);

    dxRender_Visual* V = item.second.pVisual;
    VERIFY(V && V->shader._get());

    dsgraph.cmd_list.set_Element(item.second.se);

    dsgraph.cmd_list.set_xform_world(item.second.Matrix);
    RImplementation.apply_object(dsgraph.cmd_list, item.second.pObject, dsgraph.phase == CRender::PHASE_NORMAL);
    dsgraph.cmd_list.apply_lmaterial();

    // Change culling mode if HUD meshes were flipped
    // if (cullMode != CULL_NONE)
    //{
    //     cmd_list.set_CullMode(cullMode == CULL_CW ? CULL_CCW : CULL_CW);
    // }

    // item.first is the sort key (squared distance), the item keeps its SSA
    const float lod = calcLOD(item.second.ssa);
    dsgraph.cmd_list.lod.set_lod(lod); // !!!
    V->Render(dsgraph.cmd_list, lod, dsgraph.phase != CRender::PHASE_NORMAL);
}

template <class T>
ICF void sort_front_to_back_render_and_clean(u32 context_id, T& vec)
{
    vec.traverse_left_right(context_id, render_item);
    vec.clear();
}

template <class T>
ICF void sort_back_to_front_render_and_clean(u32 context_id, T& vec)
{
    vec.traverse_right_left(context_id, render_item);
    vec.clear();
}

#if defined(RENDER) && defined(R_R4) && RENDER == R_R4
// R4SORTINV tracing state. Set only around the two traversals in
// r_dsgraph_render_sorted (strict-sorted geoms) on active R4 frames; the
// traversal callback cannot carry extra parameters, so the state is
// thread_local and is never touched on the inactive path.
thread_local const char* sortInvScope = nullptr;
thread_local unsigned sortInvOrd = 0;

const char* sortInvView(unsigned v) { return v == r4pass::kMain ? "main" : v == r4pass::kPip ? "pip" : "frame"; }

// Traced render_item for sort_back_to_front_render_and_clean_tagged below:
// emits one R4SORTINV line per item in traversal (render) order, then renders
// exactly as render_item. Gate reads only (no init): zero cost otherwise.
template <class T>
void render_item_sortinv(u32 context_id, const T& item) {
    bool trace = sortInvScope && r4pass::active() && r4level::active;
    unsigned view = r4pass::kFrame, before = 0;
    if (trace) {
        view = r4pass::st().view.load(std::memory_order_relaxed);
        if (context_id < r4pass::kMaxCtx)
            before = r4pass::st().total[view][context_id].load(std::memory_order_relaxed);
        else
            trace = false;
    }
    render_item(context_id, item);
    if (!trace)
        return;
    const unsigned after = r4pass::st().total[view][context_id].load(std::memory_order_relaxed);
    dxRender_Visual* const visual = item.second.pVisual;
    char typeTok[16], objTok[16], drawsTok[16];
    if (visual)
        std::snprintf(typeTok, sizeof typeTok, "%u", visual->Type);
    else
        std::strcpy(typeTok, "unknown");
    const unsigned obj = gameplayObjectId(item.second.pObject);
    if (obj == r4dyninv::kUnknown)
        std::strcpy(objTok, "unknown");
    else
        std::snprintf(objTok, sizeof objTok, "%u", obj);
    std::snprintf(drawsTok, sizeof drawsTok, "%u", after - before);
    const char* model = "unknown";
    shared_str modelName;
    if (visual) {
        modelName = visual->getDebugName();
        if (modelName.c_str() && *modelName.c_str())
            model = modelName.c_str();
    }
    // position: visual world-matrix translation; key: traversal sort key as
    // stored; draws: backend Render calls issued while rendering this item.
    Msg("R4SORTINV item %s %s %u %u %u %s %s %.9g %.3f %.3f %.3f %s %.63s",
        sortInvScope, sortInvView(view), Device.dwFrame, context_id, sortInvOrd,
        typeTok, objTok, item.first,
        item.second.Matrix.c.x, item.second.Matrix.c.y, item.second.Matrix.c.z,
        drawsTok, model);
    ++sortInvOrd;
}

template <class T>
ICF void sort_back_to_front_render_and_clean_tagged(u32 context_id, T& vec, const char* scope) {
    if (!r4pass::active() || !r4level::active) {
        sort_back_to_front_render_and_clean(context_id, vec);
        return;
    }
    sortInvScope = scope;
    sortInvOrd = 0;
    vec.traverse_right_left(context_id, render_item_sortinv);
    vec.clear();
    sortInvScope = nullptr;
}
#endif

void render_large_map(const u32 context_id, mapSortedLarge_T& map)
{
    auto& dsgraph = RImplementation.get_context(context_id);

    ID3DState* state{};
    STextureList* textures{};

    for (const auto& it : map)
    {
        if (it.second.items->empty())
            continue;

        // cmd_list.set_Pass(it->first);

        dsgraph.cmd_list.set_VS(it.first->vs);
        dsgraph.cmd_list.set_GS(it.first->gs);
        dsgraph.cmd_list.set_PS(it.first->ps);
        dsgraph.cmd_list.set_HS(it.first->hs);
        dsgraph.cmd_list.set_DS(it.first->ds);

        dsgraph.cmd_list.set_Constants(it.first->constants);
        if (it.first->state._get()->state != state)
        {
            dsgraph.cmd_list.set_States(state = it.first->state._get()->state);
        }
        if (it.first->T._get() != textures)
        {
            dsgraph.cmd_list.set_Textures(textures = it.first->T._get());
            dsgraph.cmd_list.apply_lmaterial();
        }

        const mapMatrixItems& items = it.second;
        for (auto& item : *items.items)
        {
            dsgraph.cmd_list.set_xform_world(item.Matrix);
            RImplementation.apply_object(dsgraph.cmd_list, item.pObject, dsgraph.phase == CRender::PHASE_NORMAL);
            dsgraph.cmd_list.apply_lmaterial();

            const float lod = calcLOD(item.ssa);
            dsgraph.cmd_list.lod.set_lod(lod);
            item.pVisual->Render(dsgraph.cmd_list, lod, dsgraph.phase != CRender::PHASE_NORMAL);
        }
        items.items->clear();
    }
    map.clear();
}
} // namespace

#if defined(RENDER) && defined(R_R4) && RENDER == R_R4
namespace {
// R4 opaque-control hand draw for one mapHUD item inside the frozen r4hands bracket.
void levelHandsItemDraw(u32 context_id, const R_dsgraph::mapSorted_T::value_type& item)
{
    if (!level_hands_bridge::collecting())
        return;
    bool omitted = false;
    if (!levelHandsAcceptItem(item, &omitted))
    {
        // Control path: R4 still draws it, outside the compared bracket.
        if (omitted)
            render_item(context_id, item);
        return;
    }
    // The real hand submission of the R4 opaque-control path: the frozen
    // r4hands bracket around exactly the item render_item issues, inside the
    // HUD transform and the rmNear viewport established by the caller.
    dxRender_Visual* V = item.second.pVisual; // non-null: acceptance above
    r4hands::leaf(V);
    render_item(context_id, item);
    r4hands::endLeaf();
}
} // namespace

// R4 control: the collected hand items, drawn under the HUD transform inside the r4hands bracket.
void levelHandsDrawControl(R_dsgraph_structure& dsgraph)
{
    CBackend& cmd_list = dsgraph.cmd_list;
    CHUDTransformHelper initializer(cmd_list, true, true);
    RImplementation.rmNear(cmd_list);
    r4hands::begin(Device.dwFrame);
    dsgraph.mapHUD.traverse_left_right(dsgraph.context_id, levelHandsItemDraw);
    r4hands::end();
    RImplementation.rmNormal(cmd_list);
}
#endif

//////////////////////////////////////////////////////////////////////////
// HUD render
void R_dsgraph_structure::r_dsgraph_render_hud()
{
    if (!mapHUD.empty())
    {
        ZoneScoped;

        PIX_EVENT_CTX(cmd_list, dsgraph_render_hud);

        CHUDTransformHelper initializer(cmd_list, true, true);

        RImplementation.rmNear(cmd_list);

        sort_front_to_back_render_and_clean(context_id, mapHUD);

        RImplementation.rmNormal(cmd_list);
    }
}

void R_dsgraph_structure::r_dsgraph_render_hud_scope_depth()
{
    if (!mapScopeHUD.empty())
    {
        ZoneScoped;

        PIX_EVENT_CTX(cmd_list, dsgraph_render_hud_scope_depth);

        CHUDTransformHelper initializer(cmd_list, true, true);

        RImplementation.rmNormal(cmd_list);

        sort_front_to_back_render_and_clean(context_id, mapScopeHUD);
    }
}

void R_dsgraph_structure::r_dsgraph_render_hud_ui()
{
    ZoneScoped;

    PIX_EVENT_CTX(cmd_list, dsgraph_render_hud_ui);

    CHUDTransformHelper initializer(cmd_list,true, true);

    RImplementation.rmNear(cmd_list);
    g_hud->RenderActiveItemUI();
    RImplementation.rmNormal(cmd_list);
}

// 3D models in UI (CUIModels::render): the tile's G-buffer (0) and forward (1) passes, then its strict sorted elements
void R_dsgraph_structure::r_dsgraph_render_ui(const u32 _priority)
{
    PIX_EVENT_CTX(cmd_list, r_dsgraph_render_ui);

    if (!mapUI[_priority].empty())
    {
        sort_front_to_back_render_and_clean(context_id, mapUI[_priority]);
    }
}

void R_dsgraph_structure::r_dsgraph_render_ui_sorted_emissive()
{
    PIX_EVENT_CTX(cmd_list, r_dsgraph_render_ui_sorted_emissive);

    if (!mapUISorted.empty())
    {
        sort_back_to_front_render_and_clean(context_id, mapUISorted);
    }
}

//////////////////////////////////////////////////////////////////////////
// strict-sorted render
void R_dsgraph_structure::r_dsgraph_render_sorted()
{
    ZoneScoped;

    if (!mapSorted.empty())
    {
        PIX_EVENT_CTX(cmd_list, dsgraph_render_sorted);

#if defined(RENDER) && defined(R_R4) && RENDER == R_R4
        sort_back_to_front_render_and_clean_tagged(context_id, mapSorted, "sorted");
#else
        sort_back_to_front_render_and_clean(context_id, mapSorted);
#endif
    }

    if (!mapHUDSorted.empty())
    {
        PIX_EVENT_CTX(cmd_list, dsgraph_render_hud_sorted);

        CHUDTransformHelper initializer(cmd_list,true, true);

        RImplementation.rmNear(cmd_list);

#if defined(RENDER) && defined(R_R4) && RENDER == R_R4
        sort_back_to_front_render_and_clean_tagged(context_id, mapHUDSorted, "hud_sorted");
#else
        sort_back_to_front_render_and_clean(context_id, mapHUDSorted);
#endif

        RImplementation.rmNormal(cmd_list);
    }
}

//////////////////////////////////////////////////////////////////////////
// strict-sorted render
void R_dsgraph_structure::r_dsgraph_render_scope_sorted(const bool upscaled)
{
    ZoneScoped;

    PIX_EVENT_CTX(cmd_list, dsgraph_render_scope_sorted);

    CHUDTransformHelper initializer(cmd_list, true, true);

    RImplementation.rmNear(cmd_list);

    sort_back_to_front_render_and_clean(context_id, upscaled ? mapScopeHUDSorted2 : mapScopeHUDSorted);

    RImplementation.rmNormal(cmd_list);
}

//////////////////////////////////////////////////////////////////////////
// strict-sorted render
void R_dsgraph_structure::r_dsgraph_render_emissive(bool clear)
{
    ZoneScoped;

    if (!mapEmissive.empty())
    {
        PIX_EVENT_CTX(cmd_list, dsgraph_render_emissive);

        // sort_front_to_back_render_and_clean(context_id, mapEmissive);
        mapEmissive.traverse_left_right(context_id, render_item);
        if (clear)
            mapEmissive.clear();
    }

    if (!mapHUDEmissive.empty())
    {
        PIX_EVENT_CTX(cmd_list, dsgraph_render_hud_emissive);

        CHUDTransformHelper initializer(cmd_list, true, true);

        RImplementation.rmNear(cmd_list);

        //sort_front_to_back_render_and_clean(context_id, mapHUDEmissive);
        mapHUDEmissive.traverse_left_right(context_id, render_item);
        if (clear)
            mapHUDEmissive.clear();

        RImplementation.rmNormal(cmd_list);
    }
}

//////////////////////////////////////////////////////////////////////////
// strict-sorted render
void R_dsgraph_structure::r_dsgraph_render_wmarks()
{
    if (!mapWmark.empty())
    {
        ZoneScoped;

        PIX_EVENT_CTX(cmd_list, dsgraph_render_wmarks);

        // Sorted (back to front)
        sort_front_to_back_render_and_clean(context_id, mapWmark);
    }
}

//////////////////////////////////////////////////////////////////////////
// strict-sorted render
void R_dsgraph_structure::r_dsgraph_render_distort()
{
    ZoneScoped;

    PIX_EVENT_CTX(cmd_list, dsgraph_render_distort);

    // Sorted (back to front)
    render_large_map(context_id, mapDistort);
}
