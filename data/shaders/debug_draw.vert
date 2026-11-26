#version 450
#include "common.glsl.h"
#include "scene_uniforms.glsl.h"
#include "debug_vertex.glsl.h"

layout(location = 0) out float view_depth;
layout(location = 1) out vec3 world_normal;
layout(location = 2) out vec4 color;

void main()
{
	DebugDrawVertex vertex = vertex_buffer.data[index_buffer.data[gl_VertexIndex]];
	vec4 view_position = scene.view * vertex.position;
#ifdef ENABLE_RETRO_GEO
	view_position.xyz = floor(view_position.xyz * GEO_RES) / GEO_RES;
#endif
	gl_Position = scene.projection * view_position;
	view_depth = -view_position.z;
	world_normal = vertex.normal.xyz;
	color = vertex.color;
}
