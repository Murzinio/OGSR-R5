// SkeletonX.h: interface for the CSkeletonX class.
//
//////////////////////////////////////////////////////////////////////
// N6.1 accessors/hooks by Claude Sonnet 5.5 (Anthropic, claude-sonnet-5-5), 14 December 2026, ported from DX12 N6 M1 06b78850d.
// N6.2 skin accessors and replica handle by Claude Sonnet 5.5 (Anthropic, claude-sonnet-5-5), 14 December 2026, ported from DX12 N6 M2 070a99a90.
// N7 M1 retainRigidVertices1W() ownership accessor ported from DX12 fcef15e26 by Mistral Vibe (mistral-large-4-0), 14 December 2026.
#pragma once

#include "SkeletonCustom.h"
#include "SkeletonXVertRender.h"
#include "../xrCDB/cl_intersect.h"
#include "FVisual.h"

// refs
class CKinematics;

struct SEnumVerticesCallback;

class CSkeletonX
{
protected:
    enum
    {
        vertRenderFVF = D3DFVF_XYZ | D3DFVF_NORMAL | D3DFVF_TEX1
    };
    enum
    {
        RM_SKINNING_SOFT,
        RM_SINGLE,
        RM_SKINNING_1B,
        RM_SKINNING_2B,
        RM_SKINNING_3B,
        RM_SKINNING_4B
    };

    CKinematics* Parent; // setted up by parent
    ref_smem<vertBoned1W> Vertices1W; // shared
    ref_smem<vertBoned2W> Vertices2W; // shared
    ref_smem<vertBoned3W> Vertices3W; // shared
    ref_smem<vertBoned4W> Vertices4W; // shared
    ref_smem<u16> BonesUsed; // actual bones which have influence on vertices

    u16 RenderMode{};
    u16 ChildIDX;

    // _Render kill-switch, written by set_simple_visible.
    bool visible = true;

    // render-mode specifics
    union
    {
        struct
        { // soft-skinning only
            u32 cache_DiscardID;
            u32 cache_vCount;
            u32 cache_vOffset;
        };
        u32 RMS_boneid; // single-bone-rendering
        u32 RMS_bonecount; // skinning, maximal bone ID
    };

    void _Copy(CSkeletonX* V);
    void _Render(CBackend& cmd_list, ref_geom& hGeom, u32 vCount, u32 iOffset, u32 pCount);
    void _Load(const char* N, IReader* data, u32& dwVertCount);

    virtual void _Load_hw(Fvisual& V, void* data) = 0;
    virtual void _CollectBoneFaces(Fvisual* V, u32 iBase, u32 iCount) = 0;

    void _FillVerticesSoft1W(const Fmatrix& view, CSkeletonWallmark& wm, const Fvector& normal, float size, u16* indices, CBoneData::FacesVec& faces);
    void _FillVerticesSoft2W(const Fmatrix& view, CSkeletonWallmark& wm, const Fvector& normal, float size, u16* indices, CBoneData::FacesVec& faces);
    void _FillVerticesSoft3W(const Fmatrix& view, CSkeletonWallmark& wm, const Fvector& normal, float size, u16* indices, CBoneData::FacesVec& faces);
    void _FillVerticesSoft4W(const Fmatrix& view, CSkeletonWallmark& wm, const Fvector& normal, float size, u16* indices, CBoneData::FacesVec& faces);

    virtual void _FillVertices(const Fmatrix& view, CSkeletonWallmark& wm, const Fvector& normal, float size, Fvisual* V, u16 bone_id, u32 iBase, u32 iCount) = 0;

    BOOL _PickBoneSoft1W(IKinematics::pick_result& r, float range, const Fvector& S, const Fvector& D, u16* indices, CBoneData::FacesVec& faces) const;
    BOOL _PickBoneSoft2W(IKinematics::pick_result& r, float range, const Fvector& S, const Fvector& D, u16* indices, CBoneData::FacesVec& faces);
    BOOL _PickBoneSoft3W(IKinematics::pick_result& r, float range, const Fvector& S, const Fvector& D, u16* indices, CBoneData::FacesVec& faces);
    BOOL _PickBoneSoft4W(IKinematics::pick_result& r, float range, const Fvector& S, const Fvector& D, u16* indices, CBoneData::FacesVec& faces);

    virtual BOOL _PickBone(IKinematics::pick_result& r, float range, const Fvector& S, const Fvector& D, Fvisual* V, u16 bone_id, u32 iBase, u32 iCount) = 0;

public:
    CSkeletonX()
    {
        Parent = nullptr;
        ChildIDX = u16(-1);
    }

    virtual void SetParent(CKinematics* K) { Parent = K; }
    virtual void AfterLoad(CKinematics* parent, u16 child_idx) = 0;
    virtual void EnumBoneVertices(SEnumVerticesCallback& C, u16 bone_id) = 0;
    virtual BOOL PickBone(IKinematics::pick_result& r, float dist, const Fvector& start, const Fvector& dir, u16 bone_id) = 0;
    virtual void FillVertices(const Fmatrix& view, CSkeletonWallmark& wm, const Fvector& normal, float size, u16 bone_id) = 0;


    // -level_rigid (DX12) and -vk_rigid / -r4_rigid identity (ported from DX12 N6 M1 06b78850d).
    // Read-only, no side effects; published for
    // the independent R4 observer before the producer exists. rigidBone() is
    // meaningful only for RM_SINGLE and returns 0 otherwise, so a caller can
    // never read the overlapping skinning cache fields through it.
    bool rigidSingle() const { return RenderMode == RM_SINGLE; }
    u32 rigidChild() const { return ChildIDX; }
    u32 rigidBone() const { return RenderMode == RM_SINGLE ? RMS_boneid : 0; }
    // CPU replicas for the rigid producers: the whole loaded
    // local-space single-bone vertex block (position and normal live in the
    // records) and the whole u16 index replica built by _DuplicateIndices.
    // The reported sizes are the replica sizes the producer must match against
    // Fvisual::vCount / iCount before it reads a single element. Never a GPU
    // read; null when the visual was not loaded in that mode.
    const vertBoned1W* rigidVertices1W(u32& rows) { rows = Vertices1W.size(); return *Vertices1W; }
    // -level_deferred model producer ownership: retains (copies the
    // reference-counted handle, never the raw pointer) the same whole
    // single-bone vertex block rigidVertices1W reports, so the immutable
    // model geometry cache can never outlive - or alias the address of - a
    // freed replica.
    ref_smem<vertBoned1W> retainRigidVertices1W() const { return Vertices1W; }
    const u16* rigidIndices(u32& count) { count = m_Indices.size(); return *m_Indices; }
    // -level_sun model shadow and -r4_skin producer ownership: retains (copies
    // the reference-counted handle, never the raw pointer) the same whole
    // u16 index replica rigidIndices reports, so the immutable shadow or skin mesh
    // cache can never outlive - or alias the address of - a freed replica.
    ref_smem<u16> retainRigidIndices() const { return m_Indices; }
    CKinematics* rigidParent() const { return Parent; }

    // -level_skin and -vk_skin / -r4_skin identity and CPU replica handle
    // (DX12 N6 M2 070a99a90, DeepSeek V4.1 Flash 1017 and Muse Spark 1.3).
    // Published for the skin producers and the independent R4 observer.
    // skinInfluences() is the joint slot count per vertex (1..4) only for the
    // hardware multibone modes RM_SKINNING_1B..4B; every other render mode -
    // RM_SINGLE and the software fallback included - reports zero, so a caller
    // can never read a single-bone or software part as a skin mesh.
    // skinBones() is RMS_bonecount (the highest referenced joint index + 1,
    // never BonesUsed.size()) when such a mode is eligible, zero otherwise.
    // Both are read-only and have no side effects.
    u32 skinInfluences() const
    {
        switch (RenderMode)
        {
        case RM_SKINNING_1B: return 1;
        case RM_SKINNING_2B: return 2;
        case RM_SKINNING_3B: return 3;
        case RM_SKINNING_4B: return 4;
        default: return 0;
        }
    }
    u32 skinBones() const { return skinInfluences() != 0 ? RMS_bonecount : 0; }

    // CPU replica handle for the skin producers. One call retains
    // the reference-counted shared-memory blocks this part was loaded from, so
    // a producer cache that keeps the handle can never confuse a freed
    // replica's address with a later, unrelated block: real ownership instead
    // of a bare pointer. vertices points at the typed rows selected by
    // skinInfluences() and is never read through another type, rows counts
    // them, index is the whole u16 replica built by _DuplicateIndices, and
    // vertexBlock/indexBlock are the actual shared-memory block identities.
    // False when the part carries no hardware skin replica.
    struct SSkinReplica
    {
        u32 influences = 0;
        u32 rows = 0;
        const void* vertices = nullptr;
        u32 indexCount = 0;
        const u16* index = nullptr;
        const void* vertexBlock = nullptr;
        const void* indexBlock = nullptr;
        ref_smem<vertBoned1W> hold1W;
        ref_smem<vertBoned2W> hold2W;
        ref_smem<vertBoned3W> hold3W;
        ref_smem<vertBoned4W> hold4W;
        ref_smem<u16> holdIndices;
    };
    bool skinReplica(SSkinReplica& out);
    // True when the drawn bone, or any influencing bone, is visible on the parent kinematics.
    bool has_visible_bones();

    // the vertices' box in the pose the bones have now (skinned on the CPU from the vertex copy, model space): vertices of a hidden bone or of
    // one flagged in skip_bones left out. 3D models in UI frame still icons by it (an idle motion moves the mesh off its bind-pose box)
    void AddPosedBox(Fbox& box, const xr_vector<bool>* skip_bones);

	// Sets whether _Render draws this part.
	ICF void set_simple_visible(bool val) { visible = val; }
    // True when _Render draws this part.
    ICF bool get_simple_visible() const { return visible; }
    // True when the bone drives this part: the single bone id for RM_SINGLE, the first listed influence otherwise.
    ICF bool uses_bone(u16 bone_id) const
    {
        if (RM_SINGLE == RenderMode)
        {
            return (u16)RMS_boneid == bone_id;
        }
        return BonesUsed[0] == bone_id; // not sure that it 's correct, but it should be enough for now
    }

protected:
    void _DuplicateIndices(const char* N, IReader* data);

    //	Index buffer replica since we can't read from index buffer in DX10
    ref_smem<u16> m_Indices;
};

inline bool CSkeletonX::skinReplica(SSkinReplica& out)
{
    out = SSkinReplica{};
    const u32 influences = skinInfluences();
    if (influences == 0)
        return false;
    switch (influences)
    {
    case 1:
        out.hold1W = Vertices1W;
        out.vertexBlock = Vertices1W._get();
        out.vertices = *Vertices1W;
        out.rows = Vertices1W.size();
        break;
    case 2:
        out.hold2W = Vertices2W;
        out.vertexBlock = Vertices2W._get();
        out.vertices = *Vertices2W;
        out.rows = Vertices2W.size();
        break;
    case 3:
        out.hold3W = Vertices3W;
        out.vertexBlock = Vertices3W._get();
        out.vertices = *Vertices3W;
        out.rows = Vertices3W.size();
        break;
    default:
        out.hold4W = Vertices4W;
        out.vertexBlock = Vertices4W._get();
        out.vertices = *Vertices4W;
        out.rows = Vertices4W.size();
        break;
    }
    out.holdIndices = m_Indices;
    out.indexBlock = m_Indices._get();
    out.index = *m_Indices;
    out.indexCount = m_Indices.size();
    out.influences = influences;
    return out.vertices != nullptr && out.rows != 0 && out.index != nullptr && out.indexCount >= 3;
}

template <typename T_vertex, typename T_buffer>
BOOL pick_bone(T_buffer vertices, CKinematics* Parent, IKinematics::pick_result& r, float dist, const Fvector& S, const Fvector& D, u16* indices, CBoneData::FacesVec& faces)
{
    for (const unsigned short& face : faces)
    {
        const u32 idx = face * 3;
        for (u32 k = 0; k < 3; k++)
        {
            T_vertex& vert = vertices[indices[idx + k]];
            get_pos_bones(vert, r.tri[k], Parent);
        }
        float u, v;
        r.dist = flt_max;
        if (CDB::TestRayTri(S, D, r.tri, u, v, r.dist, true) && (r.dist < dist))
        {
            r.normal.mknormal(r.tri[0], r.tri[1], r.tri[2]);
            return TRUE;
        };
    }
    return FALSE;
}