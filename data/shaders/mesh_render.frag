#version 450
layout(location = 0) in float view_depth;
layout(location = 1) in vec3 world_normal;
layout(location = 2) in vec4 color;

layout(location = 0) out vec4 albedo;
layout(location = 1) out vec4 normal_depth;

void main()
{
	albedo = color;
	float len = length(world_normal);
	normal_depth = vec4(len > 0.0 ? world_normal / len : vec3(0.0), view_depth);
}
