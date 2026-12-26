#ifndef TF3D_TONEMAPPING_GLSL
#define TF3D_TONEMAPPING_GLSL

uniform float u_Exposure;
uniform int u_ToneMapper;
uniform float u_Contrast;
uniform float u_Saturation;
uniform float u_BlackPoint;
uniform float u_WhitePoint;
uniform float u_Midtones;
uniform float u_Shadows;
uniform float u_Highlights;
uniform float u_Temperature;
uniform float u_Tint;
uniform float u_HueShift;
uniform float u_Vibrance;
uniform vec3 u_Lift;
uniform vec3 u_Gamma;
uniform vec3 u_Gain;
uniform vec3 u_ShadowTint;
uniform vec3 u_HighlightTint;
uniform float u_SplitStrength;
uniform float u_SplitBalance;

#include "common/color.glsl"

const int TF3D_TONEMAPPER_AGX  = 0;
const int TF3D_TONEMAPPER_ACES = 1;

vec3 TF3D_SceneToDisplay(vec3 color)
{
    color = max(color, vec3(0.0)) * u_Exposure;
    if (u_Temperature != 0.0 || u_Tint != 0.0)
        color = tf3d_white_balance(color, u_Temperature, u_Tint);

    if (u_ToneMapper == TF3D_TONEMAPPER_AGX)
        color = tf3d_tonemap_agx(color);
    else if (u_ToneMapper == TF3D_TONEMAPPER_ACES)
        color = tf3d_tonemap_aces(color);
    else
        color = tf3d_linear_to_display(min(color, vec3(1.0)));

    color = tf3d_levels(color, u_BlackPoint, u_WhitePoint, u_Midtones);
    color = tf3d_shadows_highlights(color, u_Shadows, u_Highlights);
    color = tf3d_lift_gamma_gain(color, u_Lift, u_Gamma, u_Gain);

    color = tf3d_shift_hue(color, u_HueShift);
    color = tf3d_vibrance(color, u_Vibrance);
    color = clamp(tf3d_saturate_color(color, u_Saturation), 0.0, 1.0);
    color = tf3d_contrast(color, u_Contrast);

    vec3 toned = tf3d_split_tone(color, u_ShadowTint, u_HighlightTint, u_SplitBalance);
    return clamp(mix(color, toned, u_SplitStrength), 0.0, 1.0);
}

#endif
