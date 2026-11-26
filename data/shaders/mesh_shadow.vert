#version 450
#include "mesh_vertex.glsl.h"

layout(std430, set = 0, binding = 0) readonly buffer ShadowView { mat4 light_clip; };

void main()
{
	uint index = index_buffer.data[gl_VertexIndex];
	gl_Position = light_clip * mesh_transform(index) * vertex_buffer.data[index].position;
}
