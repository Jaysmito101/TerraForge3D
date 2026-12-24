#ifndef TF3D_CLOUD_VOLUME_GLSL
#define TF3D_CLOUD_VOLUME_GLSL

// Density of the cloud layer, shared by the visible clouds and their shadows.
uniform sampler3D u_CloudNoise;
uniform float u_CloudCoverage;
uniform float u_CloudExtinction;
uniform float u_CloudSize;
uniform float u_CloudBottom;
uniform float u_CloudTop;
uniform float u_CloudExtent;
uniform vec3 u_CloudOffset;

float TF3D_CloudDensity(vec3 position, bool detailed)
{
	float height = (position.y - u_CloudBottom) / (u_CloudTop - u_CloudBottom);
	if (height <= 0.0 || height >= 1.0) return 0.0;
	float edge = 1.0 - smoothstep(0.55, 1.0, length(position.xz) / u_CloudExtent);
	if (edge <= 0.0) return 0.0;

	vec3 samplePosition = (position + u_CloudOffset) / (u_CloudSize * 4.0);
	float group = textureLod(u_CloudNoise, vec3(samplePosition.x, 0.37, samplePosition.z) * 0.43, 0.0).r;
	float shape = textureLod(u_CloudNoise, samplePosition, 0.0).r;
	float cloudTop = mix(0.45, 1.0, smoothstep(0.25, 0.7, group));
	float profile = smoothstep(0.0, 0.22, height) * (1.0 - smoothstep(0.35 * cloudTop, cloudTop, height));

	float field = mix(shape, group, 0.45) * (0.55 + 0.45 * profile);
	float threshold = mix(0.72, 0.16, u_CloudCoverage * edge);
	float density = clamp((field - threshold) / 0.28, 0.0, 1.0) * profile;
	if (density <= 0.0) return 0.0;
	if (detailed)
	{
		float detail = textureLod(u_CloudNoise, samplePosition * 3.7 + vec3(0.13, 0.41, 0.77), 0.0).g;
		float erosion = (1.0 - detail) * 0.55 * (1.0 - density);
		density = clamp((density - erosion) / (1.0 - erosion), 0.0, 1.0);
	}
	return density * u_CloudExtinction;
}

#endif
