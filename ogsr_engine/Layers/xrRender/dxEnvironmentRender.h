#pragma once

#include "../../Include/xrRender/EnvironmentRender.h"
#include "../../Include/level_weather.h"

#include <string>

class CEnvironment;

class dxEnvDescriptorRender : public IEnvDescriptorRender
{
    friend class dxEnvDescriptorMixerRender;

public:
    virtual void OnDeviceCreate(CEnvDescriptor& owner);
    virtual void OnDeviceDestroy();

    virtual void OnPrepare(CEnvDescriptor& owner);
    virtual void OnUnload(CEnvDescriptor& owner);

    virtual void Copy(IEnvDescriptorRender& _in);

private:
    ref_texture sky_texture;
    ref_texture sky_texture_env;
    ref_texture clouds_texture;

    bool b_textures_loaded{};
};

class dxEnvDescriptorMixerRender : public IEnvDescriptorMixerRender
{
public:
    virtual void Copy(IEnvDescriptorMixerRender& _in);

    virtual void Destroy();
    virtual void Clear();
    virtual void lerp(IEnvDescriptorRender* inA, IEnvDescriptorRender* inB);
    // private:
public:
    STextureList sky_r_textures;
    STextureList sky_r_textures_env;
    STextureList clouds_r_textures;
};

class dxEnvironmentRender : public IEnvironmentRender
{
public:
    dxEnvironmentRender();
    virtual void Copy(IEnvironmentRender& _in);

    // Native weather slice 1. CPU packet builder for the portable weather stream:
    // fills active/time/wind/sky/dome from the live engine state (active mixer slots
    // for DX12, the descriptor pair env.Current[0]/[1] for Vulkan, whose mixer is a
    // stub), with no GPU calls and no boot/legacy/R4 draws. Generation is left 0 for
    // the caller, which sets it from lighting and validates. Returns false with a token
    // in error on any invalid input; logs nothing.
    // DX12 worker D (Muse Spark, Meta, T3 Code); Vulkan mirror by
    // mistral-large-4-0 (Mistral Vibe, T3 Code).
    static bool BuildWeatherStream(CEnvironment& env, level_weather::Stream& stream, std::string& error);

    virtual void OnFrame(CEnvironment& env);
    virtual void RenderSky(CBackend& cmd_list, CEnvironment& env);
    virtual void RenderClouds(CBackend& cmd_list, CEnvironment& env);
    virtual void OnDeviceCreate();
    virtual void OnDeviceDestroy();

private:
    ref_shader skybox_sh;
    ref_geom skybox_geom;

    ref_shader clouds_sh;
    ref_geom clouds_geom;

    ref_texture tsky0, tsky1;
};
