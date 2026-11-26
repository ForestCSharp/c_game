#version 450
#include "debug_vertex.glsl.h"

layout(std430, set = 0, binding = 0) readonly buffer ShadowView { mat4 light_clip; };

void main()
{
	gl_Position = light_clip * vertex_buffer.data[index_buffer.data[gl_VertexIndex]].position;
}
