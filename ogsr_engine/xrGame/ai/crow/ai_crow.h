////////////////////////////////////////////////////////////////////////////
//	Module 		: ai_crow.h
//	Description : AI Behaviour for monster "Crow"
////////////////////////////////////////////////////////////////////////////

#pragma once

#include "../../entity_alive.h"
#include "../../../Include/xrRender/KinematicsAnimated.h"

class CMotionDef;
class CBlend;

class CAI_Crow : public CEntity
{
    typedef CEntity inherited;
    enum ECrowStates
    {
        eUndef = -1,
        eDeathFall = 0,
        eDeathDead,
        eFlyIdle,
        eFlyUp
    };

    // constants and types
    enum
    {
        MAX_ANIM_COUNT = 8
    };
    enum
    {
        MAX_SND_COUNT = 8
    };

    // animations
    struct SAnim
    {
        typedef svector<MotionID, MAX_ANIM_COUNT> MotionSVec;
        MotionSVec m_Animations;
        const MotionID& GetRandom() { return m_Animations[Random.randI(0, m_Animations.size())]; }
        void Load(IKinematicsAnimated* visual, LPCSTR prefix);
    };

    struct SSound
    {
        typedef svector<ref_sound, MAX_SND_COUNT> SoundSVec;
        SoundSVec m_Sounds;
        ref_sound& GetRandom() { return m_Sounds[Random.randI(0, m_Sounds.size())]; }
        void Load(LPCSTR prefix);
        void SetPosition(const Fvector& pos);
        void Unload();
    };

public:
    void OnHitEndPlaying(CBlend* B);

private:
    // Reference replay separates goal and timer draws from animation and sound draws so render order cannot shift the flight stream.
    u32 m_crow_ref_sim_seed{};
    u32 m_crow_ref_sim_calls{};
    u32 m_crow_ref_fx_seed{};
    u32 m_crow_ref_fx_calls{};
    // Initializes both reference streams from the network ID and resets their draw counts.
    void crow_ref_seed(u16 id);
    // Returns a stream draw and advances that stream's ordinal.
    u32 crow_ref_draw(u32& calls, u32 seed);
    // Maps a stream draw into the half-open integer range used by the live crow behavior.
    int crow_ref_randI(u32& calls, u32 seed, int mn, int mx);
    // Maps stream draws to a unit float or to the caller's requested float range.
    float crow_ref_randF(u32& calls, u32 seed);
    float crow_ref_randF(u32& calls, u32 seed, float mn, float mx);
    // Selects from the available crow animations using the reference effects stream when active.
    const MotionID& crow_anim_pick(SAnim& anims);
    // Selects from the available crow sounds using the reference effects stream when active.
    ref_sound& crow_sound_pick(SSound& sounds);

protected:
    struct SCrowAnimations
    {
        SAnim m_idle;
        SAnim m_fly;
        SAnim m_death;
        SAnim m_death_idle;
        SAnim m_death_dead;
    };
    SCrowAnimations m_Anims;
    struct SCrowSounds
    {
        SSound m_idle;
    };
    SCrowSounds m_Sounds;

    Fvector vOldPosition;
    ECrowStates st_current, st_target;
    // parameters block
    Fvector vGoalDir;
    Fvector vCurrentDir;
    Fvector vHPB;
    float fDHeading;

    // constants
    float fGoalChangeDelta;
    float fSpeed;
    float fASpeed;
    float fMinHeight;
    Fvector vVarGoal;
    float fIdleSoundDelta;

    // variables
    float fGoalChangeTime;
    float fIdleSoundTime;

    //
    bool bPlayDeathIdle;

    void switch2_FlyUp();
    void switch2_FlyIdle();
    void switch2_DeathFall();
    void switch2_DeathDead();

    void state_DeathFall();
    void state_Flying(float dt);

    void CreateSkeleton();

    void UpdateWorkload(float DT);

    // -r5_crow (supplemental replay comparison, needs -r5_sfresh and reference
    // mode): R5CrowStep advances living crows, rendering does not.
    // Checks whether the frame diagnostic owns this crow's flight updates.
    bool r5_step_owned();

public:
    // Advances flight and updates spatial registration before any view traversal.
    void r5_step(float dt);
    std::atomic_uint o_workload_frame;
    std::atomic_uint o_workload_rframe;

public:
    CAI_Crow();
    virtual ~CAI_Crow();
    virtual void Load(LPCSTR section);
    void init();
    virtual BOOL net_Spawn(CSE_Abstract* DC);
    virtual void net_Destroy();
    virtual BOOL renderable_ShadowReceive() { return FALSE; }
    virtual void renderable_Render(u32 context_id, IRenderable* root) override;
    virtual void shedule_Update(u32 DT);
    virtual void UpdateCL();

    virtual CEntity* cast_entity() { return this; }

    virtual void net_Export(CSE_Abstract* E);

    virtual void g_fireParams(CHudItem* /**pHudItem/**/, Fvector& /**P/**/, Fvector& /**D/**/, const bool for_cursor = false) override {}
    virtual void g_WeaponBones(int& /**L/**/, int& /**R1/**/, int& /**R2/**/){};

    virtual void HitSignal(float HitAmount, Fvector& local_dir, CObject* who, s16 element);
    virtual void Hit(SHit* pHDS);
    virtual void Die(CObject* who);
    virtual float ffGetFov() const { return 150.f; }
    virtual float ffGetRange() const { return 30.f; }

    virtual BOOL IsVisibleForHUD() { return FALSE; }
    virtual bool IsVisibleForZones() { return false; }
    virtual BOOL UsedAI_Locations();
    virtual void create_physic_shell();
};

// Main thread, before the frame's first view, sun or light traversal.
void R5CrowStep();
