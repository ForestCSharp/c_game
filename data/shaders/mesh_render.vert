#version 450
#include "common.glsl.h"
#include "scene_uniforms.glsl.h"
#include "mesh_vertex.glsl.h"

layout(location = 0) out float view_depth;
layout(location = 1) out vec3 world_normal;
layout(location = 2) out vec4 color;

void main()
{
	uint index = index_buffer.data[gl_VertexIndex];
	StaticVertex vertex = vertex_buffer.data[index];
	mat4 model = mesh_transform(index);
	vec4 view_position = scene.view * model * vertex.position;
#ifdef ENABLE_RETRO_GEO
	view_position.xyz = floor(view_position.xyz * GEO_RES) / GEO_RES;
#endif
	gl_Position = scene.projection * view_position;
	view_depth = -view_position.z;
	world_normal = transpose(inverse(mat3(model))) * vertex.normal.xyz;
	color = vertex.color;
}
