#version 450
#extension GL_EXT_samplerless_texture_functions : require
#include "scene_uniforms.glsl.h"

layout(set = 1, binding = 0) uniform texture2D albedo_map;
layout(set = 1, binding = 1) uniform texture2D normal_depth_map;
layout(set = 1, binding = 2) uniform texture2D shadow0;
layout(set = 1, binding = 3) uniform texture2D shadow1;
layout(set = 1, binding = 4) uniform texture2D shadow2;
layout(set = 1, binding = 5) uniform texture2D shadow3;
layout(set = 1, binding = 6) uniform samplerShadow shadow_sampler;
layout(location = 0) in vec2 ndc;
layout(location = 0) out vec4 out_color;

float shadow_visibility(texture2D map, int cascade, vec3 position, float cosine)
{
	vec3 clip = (scene.light_clip[cascade] * vec4(position, 1.0)).xyz;
	vec2 uv = clip.xy * vec2(0.5, -0.5) + 0.5;
	if (any(lessThan(uv, vec2(0))) || any(greaterThan(uv, vec2(1))) || clip.z <= 0.0 || clip.z >= 1.0)
		return 1.0;

	// Cover the receiver's depth change across the 3x3 footprint, including
	// the half-texel offset from nearest sampling.
	float slope = sqrt(max(1.0 - cosine * cosine, 0.0)) / max(cosine, 0.1);
	float depth = clip.z - scene.cascade_bias[cascade] * (0.15 + 2.15 * slope);
	vec2 texel = 1.0 / vec2(textureSize(sampler2DShadow(map, shadow_sampler), 0));
	float visibility = 0.0;
	for (int y = -1; y <= 1; ++y)
		for (int x = -1; x <= 1; ++x)
			visibility += textureLod(sampler2DShadow(map, shadow_sampler), vec3(uv + vec2(x, y) * texel, depth), 0.0);
	return visibility / 9.0;
}

void main()
{
	ivec2 pixel = ivec2(gl_FragCoord.xy);
	vec4 surface = texelFetch(normal_depth_map, pixel, 0);
	float depth = surface.w;
	if (depth == 0.0)
	{
		out_color = vec4(0.392, 0.584, 0.929, 1.0);
		return;
	}

	vec3 albedo = texelFetch(albedo_map, pixel, 0).rgb;
	if (dot(surface.xyz, surface.xyz) == 0.0)
	{
		out_color = vec4(albedo, 1.0);
		return;
	}
	float cosine = max(dot(surface.xyz, scene.light_dir.xyz), 0.0);
	float visibility = 1.0;
	// A zero shadow distance disables cascades for every surface.
	if (cosine > 0.0 && depth <= scene.cascade_ends.w)
	{
		vec3 view_position = vec3(ndc / vec2(scene.projection[0][0], scene.projection[1][1]), -1.0) * depth;
		vec3 position = scene.eye.xyz + transpose(mat3(scene.view)) * view_position;
		if (depth <= scene.cascade_ends.x)      visibility = shadow_visibility(shadow0, 0, position, cosine);
		else if (depth <= scene.cascade_ends.y) visibility = shadow_visibility(shadow1, 1, position, cosine);
		else if (depth <= scene.cascade_ends.z) visibility = shadow_visibility(shadow2, 2, position, cosine);
		else                                    visibility = shadow_visibility(shadow3, 3, position, cosine);
	}
	out_color = vec4(albedo * (0.23 + 0.77 * cosine * visibility), 1.0);
}
