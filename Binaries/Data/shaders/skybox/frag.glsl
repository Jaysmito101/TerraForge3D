#version 430 core

in vec3 localPosition;

out vec4 FragColor;

uniform samplerCube u_Skybox;
uniform float u_SkyScale;
uniform bool u_DrawSunDisc;
uniform vec3 u_ToSun;
uniform vec3 u_SunRadiance;
uniform float u_SunAngularRadius;
uniform bool u_DisplayReferred;
uniform bool u_StudioBackdrop;
uniform vec3 u_StudioColor;

#include "common/tonemapping.glsl"

void main()
{
    vec3 envVector = normalize(localPosition);
    vec3 color     = u_StudioBackdrop ? u_StudioColor : textureLod(u_Skybox, envVector, 0.0).rgb * u_SkyScale;
    if (!u_StudioBackdrop && u_DrawSunDisc && envVector.y > -0.01) {
        float angle = length(envVector - u_ToSun);
        float disc  = 1.0 - smoothstep(u_SunAngularRadius * 0.92, u_SunAngularRadius * 1.08, angle);
        color += u_SunRadiance * disc;
    }
    FragColor = vec4(u_DisplayReferred ? TF3D_SceneToDisplay(color) : color, 1.0);
}
