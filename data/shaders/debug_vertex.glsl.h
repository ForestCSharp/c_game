struct DebugDrawVertex
{
	vec4 position;
	vec4 normal;
	vec4 color;
};

layout(set = 1, binding = 0) readonly buffer VertexBuffer {
	DebugDrawVertex data[];
} vertex_buffer;

layout(set = 1, binding = 1) readonly buffer IndexBuffer {
	uint data[];
} index_buffer;
