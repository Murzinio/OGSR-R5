#pragma once

// Generic DX12 reticle fallback. Reads the collector's clip-space vertices
// and keeps the ordinary mark projection, zoom, and scene sampling in linear
// colour for postprocessing. Native-only rendering uses the separate scope
// depth pass until it can depth-test 3DSS colour.

namespace level_reticle_shader
{

// VSMain passes the collected clip-space lens geometry to the rasterizer.
// PSMain reconstructs the projected mark and samples the scene, using the local tangent frame and zoom controls for the lens mapping.
inline constexpr char body[] = R"(
cbuffer ReticleConstants : register(b0)
{
    float4 s3ds_param_1;
    float4 s3ds_param_2;
    float4 s3ds_param_3;
    float4 s3ds_param_4;
    // Keep the remaining slots aligned with the per-draw upload layout.
    float4 reserved_c4;
    float4 mark_number;
    float4 mark_color;
    float4 m_hud_params;
    float4 reserved_c8;
    float4 screen_res;
    float4 reserved_c10;
    float4 misc_params;  // x=ogse_c_screen.x (FOV), z=hasScope, w=hasBase
    float4 misc_params2; // x=hasInside
};

Texture2D<float4> t_base   : register(t0);
Texture2D<float4> t_scope  : register(t1);
Texture2D<float4> t_scene  : register(t2);
Texture2D<float4> t_inside : register(t3);

SamplerState smp_base     : register(s0);
SamplerState smp_rtlinear : register(s1);

#define PI 3.1415926f

#define RT_NONE       0
#define RT_LED        1
#define RT_LED_MASKED 2
#define RT_ACOG       3
#define RT_SPECTER    4
#define RT_GIPERON    5
#define RT_SCREEN     6
#define RT_ADDITIVE   7

#define ST_PARALLAX_SHADOW 1
#define ST_SEE_THROUGH     2
#define ST_CHROMATISM      4

#define SETTING(settings, shift) ((settings) & (1 << (shift)))

struct VSInput
{
    float4 hpos : POSITION0;
    float2 tc0  : TEXCOORD0;
    float3 w_P  : POSITION1;
    float3 w_T  : TANGENT0;
    float3 w_B  : BINORMAL0;
    float3 w_N  : NORMAL0;
    float3 v_P  : POSITION2;
    float3 v_T  : TANGENT1;
    float3 v_B  : BINORMAL1;
    float3 v_N  : NORMAL1;
};

struct PSInput
{
    float4 hpos : SV_Position;
    float2 tc0  : TEXCOORD0;
    float3 w_P  : POSITION0;
    float3 w_T  : TANGENT0;
    float3 w_B  : BINORMAL0;
    float3 w_N  : NORMAL0;
    float3 v_P  : POSITION1;
    float3 v_T  : TANGENT1;
    float3 v_B  : BINORMAL1;
    float3 v_N  : NORMAL1;
};

PSInput VSMain(VSInput input)
{
    PSInput o;
    o.hpos = input.hpos;
    o.tc0  = input.tc0;
    o.w_P  = input.w_P;
    o.w_T  = input.w_T;
    o.w_B  = input.w_B;
    o.w_N  = input.w_N;
    o.v_P  = input.v_P;
    o.v_T  = input.v_T;
    o.v_B  = input.v_B;
    o.v_N  = input.v_N;
    return o;
}

float3x3 cotangent_frame_dd(float3 N, float3 dp1, float3 dp2, float2 duv1, float2 duv2)
{
    float3 dp2perp = cross(dp2, N);
    float3 dp1perp = cross(N, dp1);
    float3 T = dp2perp * duv1.x + dp1perp * duv2.x;
    float3 B = dp2perp * duv1.y + dp1perp * duv2.y;

    float maxSq = max(dot(T, T), dot(B, B));
    if (!(maxSq > 1e-36f) || maxSq >= 1e36f)
        return float3x3(float3(0.0f, 0.0f, 0.0f), float3(0.0f, 0.0f, 0.0f), N);
    float invmax = rsqrt(maxSq);
    return float3x3(T * invmax, B * invmax, N);
}

float4 sample_shadow(float2 tc, float shadow_width)
{
    float a = smoothstep(0.5f - shadow_width, 0.5f, distance(tc, float2(0.5f, 0.5f)));
    return float4(0.0f, 0.0f, 0.0f, a);
}

float4 sample_zoom_switch_shadow(float2 tc, float min_zoom, float max_zoom, float fov)
{
    float shift = smoothstep(min_zoom, max_zoom, fov);
    float a = smoothstep(1.0f - 0.1f, 1.0f, distance(tc, float2(0.5f + shift * 3.0f, 0.5f)));
    float b = smoothstep(1.0f - 0.4f, 1.0f, distance(tc, float2(-2.5f + shift * 3.0f, 0.5f)));
    return float4(0.0f, 0.0f, 0.0f, a * b);
}

float2 project_uv(float2 tc, float2 tangent, float dist, float size)
{
    float safeSize = max(size, 1e-4f);
    float2 parallax_tc = tc - tangent * dist;
    parallax_tc.x = (parallax_tc.x + (safeSize - 1.0f) * 0.5f) / safeSize;
    parallax_tc.y = (parallax_tc.y + (safeSize - 1.0f) * 0.5f) / safeSize;
    return parallax_tc;
}

float2 fisheye_shift(float2 uv, float progress, float2 center)
{
    uv -= center;
    float pSum = uv.x * uv.x + uv.y * uv.y;
    float multiplier = 10.0f * (1.0f - progress);
    float strength = 1.0f - multiplier * pSum;
    uv *= strength;
    uv += center;
    return uv;
}

float2 fisheye(float2 tc, float2 tangent)
{
    float fish_power = 1.0f + (-0.3f) * length(tangent);
    float2 fished = fisheye_shift(tc, fish_power, project_uv(float2(0.5f, 0.5f), tangent, 2.0f, 1.0f));
    return fished - tc;
}

float4 rgba_blend(float4 b, float4 a)
{
    float na = a.a + b.a * (1.0f - a.a);
    float3 nc = na > 0.0f ? (a.rgb * a.a + b.rgb * b.a * (1.0f - a.a)) / na : float3(0.0f, 0.0f, 0.0f);
    return float4(nc, na);
}

float4 PSMain(PSInput I) : SV_Target0
{
    // Compute derivatives in uniform control flow before any discard/early-return.
    float2 body_dx = ddx(I.tc0);
    float2 body_dy = ddy(I.tc0);
    float3 vP_dx = ddx(I.v_P);
    float3 vP_dy = ddy(I.v_P);
    // Pass marked body UVs through to the base texture using the collector's encoding.
    if (I.tc0.x > 1.5f)
    {
        if (misc_params.w > 0.5f)
            return t_base.SampleGrad(smp_base, I.tc0 - float2(2.0f, 0.0f), body_dx, body_dy);
        discard;
    }

    float2 screen_tc = I.hpos.xy * screen_res.zw;
    float2 lens_tc = I.tc0;

    float RETICLE_SIZE = s3ds_param_1.x;
    float EYE_RELIEF = s3ds_param_1.y;
    float EXIT_PUPIL = s3ds_param_1.z;
    int FFP = (int)s3ds_param_1.w;

    float MIN_ZOOM_FOV = m_hud_params.w * 0.75f;
    float MAX_ZOOM_FOV = m_hud_params.y * 0.75f;
    int MIN_ZOOM_1X = (int)s3ds_param_2.z;
    float ZOOM_FACTOR = s3ds_param_2.w;

    int RETICLE_TYPE = (int)s3ds_param_3.y;
    float CHROMA_POWER = s3ds_param_3.w;

    float3 LENS_COLOR = s3ds_param_4.xyz;
    int SETTINGS = (int)s3ds_param_4.w;

    float fov = max(misc_params.x, 1.0f);
    float IMAGE_PROJECT = 0.8f * ZOOM_FACTOR - 0.8f;
    float IMAGE_SIZE = 0.2f * ZOOM_FACTOR + 0.8f;
    float RETICLE_PROJECT = 10.0f;
    float SHADOW_WIDTH = 0.15f;

    float3x3 TBN = cotangent_frame_dd(I.v_N, vP_dx, vP_dy, body_dx, body_dy);
    float3 V_tangent_raw = float3(dot(-I.v_P, TBN[0]), dot(-I.v_P, TBN[1]), dot(-I.v_P, TBN[2]));
    float vt_sq = dot(V_tangent_raw, V_tangent_raw);
    float3 V_tangent = (vt_sq > 1e-36f) ? (V_tangent_raw * rsqrt(vt_sq)) : float3(0.0f, 0.0f, 1.0f);

    float current_zoom = MIN_ZOOM_FOV > 0.0f ? max(MIN_ZOOM_FOV / fov, 1.0f) : 1.0f;
    float zoom_part = 0.0f;
    if (MAX_ZOOM_FOV != MIN_ZOOM_FOV)
        zoom_part = max(0.0f, (fov - MIN_ZOOM_FOV) / (MAX_ZOOM_FOV - MIN_ZOOM_FOV));

    if (MIN_ZOOM_1X != 0)
    {
        IMAGE_PROJECT *= zoom_part;
        IMAGE_SIZE = 1.0f + (IMAGE_SIZE - 1.0f) * zoom_part;
    }

    if (!SETTING(SETTINGS, ST_CHROMATISM))
        CHROMA_POWER = 0.0f;

    // Reticle mark UVs follow the stock view-space projection and zoom.
    float2 fish = fisheye(lens_tc, V_tangent.xy) / max(current_zoom, 1e-4f);
    float2 reticle_lens_tc = project_uv(lens_tc, V_tangent.xy, RETICLE_PROJECT, RETICLE_SIZE) + fish;
    float rSize = RETICLE_SIZE * ((FFP != 0 || RETICLE_TYPE == RT_GIPERON) ? current_zoom : 1.0f);
    float2 reticle_tc = project_uv(lens_tc, V_tangent.xy, RETICLE_PROJECT, rSize) + fish;

    float4 mark_texture = float4(0.0f, 0.0f, 0.0f, 0.0f);
    if (misc_params.w > 0.5f &&
        reticle_tc.x >= 0.0f && reticle_tc.x <= 1.0f &&
        reticle_tc.y >= 0.0f && reticle_tc.y <= 1.0f)
    {
        mark_texture = t_base.Sample(smp_base, clamp(reticle_tc, 0.0f, 1.0f));
    }

    float4 giperon_sfp = float4(0.0f, 0.0f, 0.0f, 0.0f);
    if (misc_params.w > 0.5f && RETICLE_TYPE == RT_GIPERON)
    {
        mark_texture = mark_texture.rrrr;
        float finder = t_base.Sample(smp_base, clamp(reticle_lens_tc, 0.0f, 1.0f)).g;
        float shift_3x = 0.053f;
        float angle = -PI * (zoom_part + shift_3x) / (1.0f + shift_3x);
        float2 tc = reticle_lens_tc - 0.5f;
        tc = float2(tc.x * cos(angle) - tc.y * sin(angle), tc.x * sin(angle) + tc.y * cos(angle)) + 0.5f;
        float2 gip_tc = tc + fisheye(lens_tc, V_tangent.xy);
        float numbers = t_base.Sample(smp_base, clamp(gip_tc, 0.0f, 1.0f)).b;
        giperon_sfp = float4(0.0f, 0.0f, 0.0f, max(finder, numbers));
    }

    if (RETICLE_TYPE == RT_ACOG)
    {
        float3 black = float3(0.0f, 0.0f, 0.0f);
        float3 text = float3(0.3f, 0.3f, 0.3f);
        float tritium_lum = 0.2f;
        mark_texture = rgba_blend(
            rgba_blend(float4(black, mark_texture.r), float4(mark_color.rgb * max(tritium_lum, 1.0f), mark_texture.g)),
            float4(text, mark_texture.b));
    }
    if (RETICLE_TYPE == RT_LED || RETICLE_TYPE == RT_GIPERON)
    {
        mark_texture = float4(mark_color.rgb, mark_texture.a);
        giperon_sfp = float4(mark_color.rgb, giperon_sfp.a);
    }
    if (RETICLE_TYPE == RT_SPECTER)
    {
        float3 black = float3(0.0f, 0.0f, 0.0f);
        float4 light = float4(0.0f, 0.0f, 0.0f, 0.0f);
        if (mark_number.x == 1.0f)
            light = float4(mark_color.rgb, mark_texture.g);
        if (mark_number.x == 2.0f)
            light = float4(mark_color.rgb, mark_texture.b);
        mark_texture = rgba_blend(float4(black, mark_texture.r), light);
    }
    if (RETICLE_TYPE == RT_LED_MASKED)
    {
        float3 black = float3(0.0f, 0.0f, 0.0f);
        mark_texture = rgba_blend(float4(black, mark_texture.r), float4(mark_color.rgb, mark_texture.g));
    }
    if (!SETTING(SETTINGS, ST_SEE_THROUGH))
    {
        mark_texture.rgb *= m_hud_params.x;
        giperon_sfp.rgb *= m_hud_params.x;
    }

    float4 zoom_switch_shadow = float4(0.0f, 0.0f, 0.0f, 0.0f);
    if (RETICLE_TYPE == RT_SPECTER)
        zoom_switch_shadow = sample_zoom_switch_shadow(reticle_lens_tc, MIN_ZOOM_FOV, MAX_ZOOM_FOV, fov);

    // Sight bound mask
    float4 mark_shadow = sample_shadow(reticle_lens_tc, 0.01f);
    float4 mark_shadow_blue = sample_shadow(reticle_lens_tc, CHROMA_POWER * 0.5f);
    mark_shadow_blue.rgb = float3(0.1f, 0.1f, 0.65f);
    if (RETICLE_TYPE == RT_SCREEN)
    {
        if (reticle_lens_tc.y < 0.0f || reticle_lens_tc.y > 1.0f || reticle_lens_tc.x < 0.0f || reticle_lens_tc.x > 1.0f)
            mark_shadow = float4(0.0f, 0.0f, 0.0f, 1.0f);
        else
            mark_shadow = float4(0.0f, 0.0f, 0.0f, 0.0f);
    }

    // Exit pupil parallax shadow (3dss_reticle.ps)
    float pupil_size = EXIT_PUPIL * (SETTING(SETTINGS, ST_SEE_THROUGH) ? 1.0f : m_hud_params.x);
    float2 exit_pupil_tc = project_uv(lens_tc, V_tangent.xy, -EYE_RELIEF, pupil_size);
    float4 shadow_texture = sample_shadow(exit_pupil_tc, SHADOW_WIDTH + 0.02f * (current_zoom - 1.0f));
    if (!SETTING(SETTINGS, ST_PARALLAX_SHADOW))
        shadow_texture *= 1.0f - m_hud_params.x;

    // LED-illuminated inside walls (3dss_reticle.ps:800-805)
    float4 inside = float4(0.0f, 0.0f, 0.0f, 0.0f);
    if (misc_params2.x > 0.5f &&
        !(RETICLE_TYPE == RT_SCREEN || RETICLE_TYPE == RT_SPECTER || RETICLE_TYPE == RT_ACOG || FFP != 0))
    {
        float2 inside_tc = clamp((reticle_lens_tc - 0.5f) * 0.62f + 0.5f, 0.0f, 1.0f);
        float4 inside_tex = t_inside.Sample(smp_base, inside_tc);
        inside = float4(mark_color.rgb * inside_tex.r, inside_tex.a);
    }
    // The back image uses the resolved second view when present, or the main scene.
    float3 back;
    if (misc_params.z > 0.5f)
    {
        float zoom = lerp(1.0f, IMAGE_SIZE, m_hud_params.x);
        float shift = lerp(0.0f, IMAGE_PROJECT, m_hud_params.x);
        float2 scope_tc = (1.0f / max(zoom, 0.01f)) * (screen_tc - 0.5f) + 0.5f;
        float2 vt_scaled = V_tangent.xy;
        vt_scaled.x = vt_scaled.x * screen_res.z * screen_res.y;
        scope_tc += vt_scaled * shift;
        if (RETICLE_TYPE == RT_SPECTER)
        {
            float smooth_zoom_part = smoothstep(0.0f, 1.0f, zoom_part);
            if (distance(lens_tc, float2(0.5f + smooth_zoom_part * 3.0f, 0.5f)) <= 1.0f)
                scope_tc.x -= 0.2f * smooth_zoom_part;
            if (distance(lens_tc, float2(-2.5f + smooth_zoom_part * 3.0f, 0.5f)) <= 1.0f)
                scope_tc.x += 0.2f * (1.0f - smooth_zoom_part);
        }
        back = t_scope.SampleLevel(smp_rtlinear, saturate(scope_tc), 0.0f).rgb;
        float lensLuma = LENS_COLOR.x + LENS_COLOR.y + LENS_COLOR.z;
        if (lensLuma > 1e-4f)
            back *= LENS_COLOR;
    }
    else
    {
        back = t_scene.SampleLevel(smp_rtlinear, saturate(screen_tc), 0.0f).rgb;
    }

    // Vignette
    float4 vignette = float4(0.0f, 0.0f, 0.0f, smoothstep(0.4f, 2.0f, 2.0f * length(lens_tc - float2(0.5f, 0.5f))));

    float4 final_scope_1 = float4(0.0f, 0.0f, 0.0f, 0.0f);
    if (RETICLE_TYPE != RT_SCREEN)
    {
        float bw = dot(back, float3(0.299f, 0.587f, 0.114f));
        float4 blue_shadow = mark_shadow_blue;
        blue_shadow.w *= saturate(bw);
        final_scope_1 = rgba_blend(final_scope_1, blue_shadow);
    }
    final_scope_1 = rgba_blend(final_scope_1, vignette);

    float4 final_scope_2 = float4(0.0f, 0.0f, 0.0f, 0.0f);
    if (RETICLE_TYPE != RT_ADDITIVE && (RETICLE_TYPE == RT_GIPERON || FFP != 0))
        final_scope_2 = rgba_blend(final_scope_2, mark_texture);
    final_scope_2 = rgba_blend(final_scope_2, mark_shadow);
    final_scope_2 = rgba_blend(final_scope_2, inside);
    if (RETICLE_TYPE != RT_SCREEN)
        final_scope_2 = rgba_blend(final_scope_2, shadow_texture);
    if (!(RETICLE_TYPE == RT_ADDITIVE || RETICLE_TYPE == RT_GIPERON || FFP != 0))
        final_scope_2 = rgba_blend(final_scope_2, mark_texture);
    if (RETICLE_TYPE == RT_GIPERON)
        final_scope_2 = rgba_blend(final_scope_2, giperon_sfp);
    final_scope_2 = rgba_blend(final_scope_2, zoom_switch_shadow);

    // NO duplicate tonemap/display curve: main target is FP16 working space
    // before recordPost / recordGrade.
    float3 final_scope = lerp(back, final_scope_1.rgb, final_scope_1.a);
    if (RETICLE_TYPE == RT_ADDITIVE)
        final_scope = saturate(final_scope + mark_texture.rgb * mark_texture.a);
    final_scope = lerp(final_scope, final_scope_2.rgb, final_scope_2.a);

    return float4(final_scope, 1.0f);
}
)";

inline constexpr auto& source = body;

} // namespace level_reticle_shader
