struct StaticVertex
{
	vec4 position;
	vec4 normal;
	vec4 color;
	vec2 uv;
	uint padding[2];
};

struct SkinnedVertex
{
    vec4 joint_indices;
    vec4 joint_weights;
};

// Set 1 is per draw data
layout(std430, set = 1, binding = 0) readonly buffer PerDrawUniformBuffer {
    mat4 model;
	bool is_skinned;
	uint joint_offset;
	uint padding[2];
} object_ubo;

layout(std430, set = 1, binding = 1) readonly buffer VertexBuffer {
	StaticVertex data[];
} vertex_buffer;

layout(std430, set = 1, binding = 2) readonly buffer IndexBuffer {
	uint data[];
} index_buffer;

// Resources Below only used by animated models
layout(std430, set = 1, binding = 3) readonly buffer SkinnedVertexBuffer {
	SkinnedVertex data[];
} skinned_vertex_buffer;

layout(std430, set = 1, binding = 4) readonly buffer JointTransforms {
	mat4 data[];
} inverse_bind_matrices;

layout(std430, set = 1, binding = 5) readonly buffer JointBuffer {
	mat4 data[];
} joint_transforms;

mat4 mesh_transform(uint vertex_index)
{
	mat4 skin_matrix = mat4(1.0);
	if (object_ubo.is_skinned)
	{
		SkinnedVertex skinned_vertex = skinned_vertex_buffer.data[vertex_index];

		//Skin matrix is identity if joint weights are all zero
		if (any(greaterThan(skinned_vertex.joint_weights, vec4(0.0))))
		{
			skin_matrix = mat4(0.0);
			for (int i=0; i<4; ++i)
			{
				int joint_idx = int(skinned_vertex.joint_indices[i]);
				skin_matrix += (joint_transforms.data[object_ubo.joint_offset + joint_idx] * inverse_bind_matrices.data[joint_idx] * skinned_vertex.joint_weights[i]);
			}
		}
	}

	return object_ubo.model * skin_matrix;
}
