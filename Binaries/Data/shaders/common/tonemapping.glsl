#ifndef TF3D_TONEMAPPING_GLSL
#define TF3D_TONEMAPPING_GLSL

uniform float u_Exposure;
uniform int u_ToneMapper;
uniform float u_Contrast;
uniform float u_Saturation;

#include "common/color.glsl"

const int TF3D_TONEMAPPER_AGX = 0;
const int TF3D_TONEMAPPER_ACES = 1;

vec3 TF3D_SceneToDisplay(vec3 color)
{
	color = max(color, vec3(0.0)) * u_Exposure;
	if (u_ToneMapper == TF3D_TONEMAPPER_AGX) color = tf3d_tonemap_agx(color);
	else if (u_ToneMapper == TF3D_TONEMAPPER_ACES) color = tf3d_tonemap_aces(color);
	else color = tf3d_linear_to_display(min(color, vec3(1.0)));

	color = clamp(tf3d_saturate_color(color, u_Saturation), 0.0, 1.0);
	return tf3d_contrast(color, u_Contrast);
}

#endif
