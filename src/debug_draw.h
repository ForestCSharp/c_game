#pragma once

#include "stretchy_buffer.h"
#include "math/math_lib.h"

//FCS TODO: Remove after we support buffer resizing
const u32 DEBUG_DRAW_MAX_VERTICES =	1000000;
const u32 DEBUG_DRAW_MAX_INDICES =	1000000;

typedef enum DebugDrawType
{
	DEBUG_DRAW_TYPE_WIREFRAME,
	DEBUG_DRAW_TYPE_SOLID,
	DEBUG_DRAW_TYPE_OVERLAY,
	_DEBUG_DRAW_TYPE_COUNT,
} DebugDrawType;

#define FOR_EACH_DRAW_LIST_TYPE(iter, ...) \
    for (DebugDrawType iter = 0; iter < _DEBUG_DRAW_TYPE_COUNT; ++iter) \
    { \
        __VA_ARGS__ \
    }

typedef struct DebugDrawVertex
{
    GpuVec4 position;
    GpuVec4 normal;
    GpuVec4 color;
} DebugDrawVertex;

typedef struct DebugDrawList
{
	sbuffer(DebugDrawVertex) vertices;
	GpuBuffer vertex_buffer;
	sbuffer(u32) indices;
	GpuBuffer index_buffer;
	GpuBindGroup bind_group;
} DebugDrawList;

DebugDrawList debug_draw_list_init(GpuDevice* in_gpu_device, GpuBindGroupLayout* in_bind_group_layout)
{	
	// vertex storage buffer create info
	const u32 max_vertices_size = sizeof(DebugDrawVertex) * DEBUG_DRAW_MAX_VERTICES;
	GpuBufferCreateInfo vertex_buffer_create_info = {
		.usage = GPU_BUFFER_USAGE_STORAGE_BUFFER,
		.is_cpu_visible = true,
		.size = max_vertices_size,
		.data = NULL,
	};
	GpuBuffer vertex_buffer;
	gpu_create_buffer(in_gpu_device, &vertex_buffer_create_info, &vertex_buffer);

	// index storage buffer create info
	const u32 max_indices_size = sizeof(u32) * DEBUG_DRAW_MAX_VERTICES;
	GpuBufferCreateInfo index_buffer_create_info = {
		.usage = GPU_BUFFER_USAGE_STORAGE_BUFFER,
		.is_cpu_visible = true,
		.size = max_indices_size,
		.data = NULL,
	};
	GpuBuffer index_buffer;
	gpu_create_buffer(in_gpu_device, &index_buffer_create_info, &index_buffer);

	// Create Global Bind Group per swapchain
	GpuBindGroupCreateInfo bind_group_create_info = {
		.layout = in_bind_group_layout,
	};
	GpuBindGroup bind_group;
	gpu_create_bind_group(in_gpu_device, &bind_group_create_info, &bind_group);

	const GpuBindGroupUpdateInfo bind_group_update_info = {
		.bind_group = &bind_group,
		.num_writes = 2,
		.writes = (GpuResourceWrite[2]){
			{
				.binding_index = 0,
				.type = GPU_BINDING_TYPE_BUFFER,
				.buffer_binding = {
					.buffer = &vertex_buffer,
				},
			},
			{
				.binding_index = 1,
				.type = GPU_BINDING_TYPE_BUFFER,
				.buffer_binding = {
					.buffer = &index_buffer,
				},
			},
		},
	};
	gpu_update_bind_group(in_gpu_device, &bind_group_update_info);

	return (DebugDrawList) {
		.vertices = NULL,
		.vertex_buffer = vertex_buffer,
		.indices = NULL,
		.index_buffer = index_buffer,
		.bind_group = bind_group,
	};
}

void debug_draw_list_reset(DebugDrawList* in_draw_list)
{
	assert(in_draw_list);
	sb_free(in_draw_list->vertices);
	sb_free(in_draw_list->indices);
}

void debug_draw_list_write_buffers(DebugDrawList* in_draw_list, GpuDevice* in_gpu_device)
{
		GpuBufferWriteInfo vertex_buffer_write_info = {
			.buffer = &in_draw_list->vertex_buffer,
			.size = sizeof(DebugDrawVertex) * sb_count(in_draw_list->vertices),
			.data = in_draw_list->vertices,
		};
		gpu_write_buffer(in_gpu_device, &vertex_buffer_write_info);

		GpuBufferWriteInfo index_buffer_write_info = {
			.buffer = &in_draw_list->index_buffer,
			.size = sizeof(u32) * sb_count(in_draw_list->indices),
			.data = in_draw_list->indices,
		};
		gpu_write_buffer(in_gpu_device, &index_buffer_write_info);
}

typedef struct DebugDrawData
{
	// Draw lists, one per draw type
	DebugDrawList draw_lists[_DEBUG_DRAW_TYPE_COUNT];
} DebugDrawData;

typedef struct DebugDrawContext
{
	i32 current_swapchain_index;
	sbuffer(DebugDrawData) draw_data;

	// Bind group layout common to all debug drawing operations
	GpuBindGroupLayout bind_group_layout;

} DebugDrawContext;

// Debug Drawing... essentially ImGui but for 3D Objects (all verts are in world space...)

void debug_draw_init(GpuDevice* in_gpu_device, DebugDrawContext* out_debug_draw_context)
{
	assert(in_gpu_device);
	assert(out_debug_draw_context);

	*out_debug_draw_context = (DebugDrawContext){};

	GpuResourceBinding bindings[] = {
		{GPU_BINDING_TYPE_BUFFER, GPU_SHADER_STAGE_VERTEX},
		{GPU_BINDING_TYPE_BUFFER, GPU_SHADER_STAGE_VERTEX},
	};
	gpu_create_bind_group_layout(in_gpu_device, &(GpuBindGroupLayoutCreateInfo){
		.index = 1, .num_bindings = ARRAY_COUNT(bindings), .bindings = bindings,
	}, &out_debug_draw_context->bind_group_layout);

	const u32 swapchain_count = gpu_get_swapchain_count(in_gpu_device);
	for (i32 i = 0; i < swapchain_count; ++i)
	{
		DebugDrawData new_draw_data = {};

		// Init draw type draw lists
		FOR_EACH_DRAW_LIST_TYPE(draw_type_idx,
			new_draw_data.draw_lists[draw_type_idx] = debug_draw_list_init(in_gpu_device, &out_debug_draw_context->bind_group_layout);
		);

		sb_push(out_debug_draw_context->draw_data, new_draw_data);
	}
}

void debug_draw_shutdown(GpuDevice* in_gpu_device, DebugDrawContext* debug_draw_context)
{
	for (i32 i = 0; i < sb_count(debug_draw_context->draw_data); ++i)
	{
		FOR_EACH_DRAW_LIST_TYPE(type,
			DebugDrawList* list = &debug_draw_context->draw_data[i].draw_lists[type];
			debug_draw_list_reset(list);
			gpu_destroy_bind_group(in_gpu_device, &list->bind_group);
			gpu_destroy_buffer(in_gpu_device, &list->vertex_buffer);
			gpu_destroy_buffer(in_gpu_device, &list->index_buffer);
		);
	}
	sb_free(debug_draw_context->draw_data);
	gpu_destroy_bind_group_layout(in_gpu_device, &debug_draw_context->bind_group_layout);
}

DebugDrawData* debug_draw_get_current_draw_data(DebugDrawContext* debug_draw_context)
{
	return &debug_draw_context->draw_data[debug_draw_context->current_swapchain_index];
}

DebugDrawList* debug_draw_get_current_draw_list(DebugDrawContext* debug_draw_context, DebugDrawType in_draw_type)
{
	assert(in_draw_type < _DEBUG_DRAW_TYPE_COUNT);
	DebugDrawData* draw_data = debug_draw_get_current_draw_data(debug_draw_context);
	return &draw_data->draw_lists[in_draw_type];
}

void debug_draw_begin_frame(DebugDrawContext* in_context, const i32 in_swapchain_index)
{
	in_context->current_swapchain_index = in_swapchain_index;
	DebugDrawData* current_draw_data = debug_draw_get_current_draw_data(in_context);

	FOR_EACH_DRAW_LIST_TYPE(draw_type_idx,
		debug_draw_list_reset(&current_draw_data->draw_lists[draw_type_idx]);
	);
}

void debug_draw_end_frame(DebugDrawContext* debug_draw_context, GpuDevice* in_gpu_device)
{
	DebugDrawData* current_draw_data = debug_draw_get_current_draw_data(debug_draw_context);

	FOR_EACH_DRAW_LIST_TYPE(draw_type_idx,
		debug_draw_list_write_buffers(&current_draw_data->draw_lists[draw_type_idx], in_gpu_device);
	);
}

void debug_draw_record_list(DebugDrawList* list, GpuRenderPass* pass, GpuRenderPipeline* pipeline, GpuBindGroup* view)
{
	if (sb_count(list->indices) == 0) return;
	gpu_render_pass_set_render_pipeline(pass, pipeline);
	gpu_render_pass_set_bind_group(pass, pipeline, view);
	gpu_render_pass_set_bind_group(pass, pipeline, &list->bind_group);
	gpu_render_pass_draw(pass, 0, sb_count(list->indices));
}

typedef struct DebugDrawSphere
{
	Vec3 center;
	Quat orientation;
	real radius;
	i32 latitudes;
	i32 longitudes;
	GpuVec4 color;
	DebugDrawType draw_type;
	bool shade;
} DebugDrawSphere;

void debug_draw_sphere(DebugDrawContext* debug_draw_context, const DebugDrawSphere* debug_draw_sphere)
{
	// Get the correct draw list based on our draw type
	DebugDrawList* draw_list = debug_draw_get_current_draw_list(debug_draw_context, debug_draw_sphere->draw_type);

	const GpuMat3 orientation_matrix = gpu_mat3(quat_to_mat3(debug_draw_sphere->orientation));

	//Figure out where our indices should start
	const u32 index_offset = sb_count(draw_list->vertices);

	const GpuVec3 center = gpu_vec3(debug_draw_sphere->center);
	const f32 radius = real_to_f32(debug_draw_sphere->radius);
	const i32 latitudes = MAX(2, debug_draw_sphere->latitudes);
	const i32 longitudes = MAX(3, debug_draw_sphere->longitudes);
	const f32 pi = 3.14159265358979323846f;
	const f32 delta_longitude = 2.0f * pi / longitudes;

	for (i32 i = 0; i <= latitudes; ++i)
	{
		const f32 v = (f32)i / latitudes;
		const f32 latitude = (0.5f - v) * pi;
		const f32 cos_lat = cosf(latitude);
		const f32 sin_lat = sinf(latitude);
		for (i32 j = 0; j <= longitudes; ++j)
		{
			const f32 longitude = j * delta_longitude;
			const GpuVec3 unit = {cos_lat * cosf(longitude), sin_lat, cos_lat * sinf(longitude)};
			const GpuVec3 direction = gpu_mat3_mul_vec3(orientation_matrix, unit);
			const GpuVec3 position = gpu_vec3_add(center, gpu_vec3_scale(direction, radius));
			const DebugDrawVertex vertex = {
				.position = gpu_vec4_from_vec3(position, 1.0f),
				.normal = debug_draw_sphere->shade ? gpu_vec4_from_vec3(direction, 0) : (GpuVec4){0},
				.color = debug_draw_sphere->color,
			};
			sb_push(draw_list->vertices, vertex);
		}
	}

	/*
	*  Indices
	*  k1--k1+1
	*  |  / |
	*  | /  |
	*  k2--k2+1
	*/
	unsigned int k1, k2;
	for(int i = 0; i < latitudes; ++i)
	{
		k1 = (i * (longitudes + 1));
		k2 = (k1 + longitudes + 1);
		// 2 Triangles per latitude block excluding the first and last longitudes blocks
		for(int j = 0; j < longitudes; ++j, ++k1, ++k2)
		{
			if (i != 0)
			{
				sb_push(draw_list->indices, index_offset + k1);
				sb_push(draw_list->indices, index_offset + k2);
				sb_push(draw_list->indices, index_offset + k1 + 1);
			}

			if (i != (latitudes - 1))
			{
				sb_push(draw_list->indices, index_offset + k1 + 1);
				sb_push(draw_list->indices, index_offset + k2);
				sb_push(draw_list->indices, index_offset + k2 + 1);
			}
		}
	}
}

typedef struct DebugDrawBox
{
	Vec3 center;
	Quat orientation;
	Vec3 half_extents;
	GpuVec4 color;
	DebugDrawType draw_type;
	bool shade;
} DebugDrawBox;

void debug_draw_box(DebugDrawContext* debug_draw_context, const DebugDrawBox* debug_draw_box)
{
    // Get the correct draw list based on our draw type
    DebugDrawList* draw_list = debug_draw_get_current_draw_list(debug_draw_context, debug_draw_box->draw_type);

    const GpuMat3 orientation_matrix = gpu_mat3(quat_to_mat3(debug_draw_box->orientation));
    const GpuVec3 center = gpu_vec3(debug_draw_box->center);
    const GpuVec3 half_extents = gpu_vec3(debug_draw_box->half_extents);
    const GpuVec4 color = debug_draw_box->color;

    // Calculate the 8 corners of the box in local space
    GpuVec3 local_corners[8] = {
        { -half_extents.x, -half_extents.y, -half_extents.z },
        {           half_extents.x,  -half_extents.y, -half_extents.z },
        {           half_extents.x,            half_extents.y,  -half_extents.z },
        { -half_extents.x,           half_extents.y,  -half_extents.z },
        { -half_extents.x, -half_extents.y,           half_extents.z  },
        {           half_extents.x,  -half_extents.y,           half_extents.z  },
        {           half_extents.x,            half_extents.y,            half_extents.z  },
        { -half_extents.x,           half_extents.y,            half_extents.z  },
    };

    // Transform corners to world space
    GpuVec3 world_corners[8];
    for (i32 i = 0; i < 8; ++i)
    {
        world_corners[i] = gpu_mat3_mul_vec3(orientation_matrix, local_corners[i]);
        world_corners[i] = gpu_vec3_add(center, world_corners[i]);
    }

    // Calculate normals for each face (in world space)
    GpuVec3 face_normals[6] = {
        { 0,    0,    -1 }, // front
        { 0,    0,    1     }, // back
        { -1, 0,    0    }, // left
        { 1,     0,    0    }, // right
        { 0,    -1, 0    }, // bottom
        { 0,    1,     0    }, // top
    };
    for (i32 i = 0; i < 6; ++i)
    {
        face_normals[i] = gpu_mat3_mul_vec3(orientation_matrix, face_normals[i]);
    }

    // Figure out where our indices should start
    u32 index_offset = sb_count(draw_list->vertices);

    // Face order: front, back, left, right, bottom, top
    const u32 face_corner_indices[6][4] = {
        {0, 1, 2, 3}, // front
        {4, 5, 6, 7}, // back
        {0, 3, 7, 4}, // left
        {1, 2, 6, 5}, // right
        {0, 1, 5, 4}, // bottom
        {3, 2, 6, 7}, // top
    };

    for (i32 face = 0; face < 6; ++face)
    {
        for (i32 i = 0; i < 4; ++i)
        {
            DebugDrawVertex vertex = {0};
            vertex.position = gpu_vec4_from_vec3(world_corners[face_corner_indices[face][i]], 1);
            if (debug_draw_box->shade) vertex.normal = gpu_vec4_from_vec3(face_normals[face], 0);
            vertex.color = color;
            sb_push(draw_list->vertices, vertex);
        }

        // Two triangles per face
        sb_push(draw_list->indices, index_offset + 0);
        sb_push(draw_list->indices, index_offset + 1);
        sb_push(draw_list->indices, index_offset + 2);
        sb_push(draw_list->indices, index_offset + 0);
        sb_push(draw_list->indices, index_offset + 2);
        sb_push(draw_list->indices, index_offset + 3);
        index_offset += 4;
    }
}

typedef struct DebugDrawMesh
{	
	Vec3 center;
	Quat orientation;

	Vec3* vertex_positions;
	i32 num_vertex_positions;

	i32* indices;
	i32 num_indices;

	GpuVec4 color;
	DebugDrawType draw_type;
	bool shade;
} DebugDrawMesh;

void debug_draw_mesh(DebugDrawContext* debug_draw_context, const DebugDrawMesh* debug_draw_mesh)
{
    DebugDrawList* draw_list = debug_draw_get_current_draw_list(debug_draw_context, debug_draw_mesh->draw_type);

	const GpuMat3 orientation_matrix = gpu_mat3(quat_to_mat3(debug_draw_mesh->orientation));

    const GpuVec3 center = gpu_vec3(debug_draw_mesh->center);
    u32 index_offset = sb_count(draw_list->vertices);

	for (i32 v = 0; v < debug_draw_mesh->num_vertex_positions; ++v)
	{
		DebugDrawVertex vertex = {0};
		const GpuVec3 offset = gpu_mat3_mul_vec3(orientation_matrix, gpu_vec3(debug_draw_mesh->vertex_positions[v]));
		const f32 length = hypotf(hypotf(offset.x, offset.y), offset.z);
		const GpuVec3 normal = length > 0.0f ? gpu_vec3_scale(offset, 1.0f / length) : offset;
		vertex.position = gpu_vec4_from_vec3(gpu_vec3_add(center, offset), 1.0f);
		if (debug_draw_mesh->shade) vertex.normal = gpu_vec4_from_vec3(normal, 0.0f);
		vertex.color = debug_draw_mesh->color;
		sb_push(draw_list->vertices, vertex);	
	}

	for (i32 i = 0; i < debug_draw_mesh->num_indices; ++i)
	{	
        sb_push(draw_list->indices, index_offset + debug_draw_mesh->indices[i]);
	}
}

static void debug_draw_ortho_basis(GpuVec3 axis, GpuVec3* out_u, GpuVec3* out_v)
{
	const GpuVec3 ref = fabsf(axis.y) < 0.9f ? (GpuVec3){0, 1, 0} : (GpuVec3){1, 0, 0};
	// u = normalize(cross(ref, axis))
	GpuVec3 u = {
		ref.y * axis.z - ref.z * axis.y,
		ref.z * axis.x - ref.x * axis.z,
		ref.x * axis.y - ref.y * axis.x,
	};
	const f32 u_len = hypotf(hypotf(u.x, u.y), u.z);
	if (u_len > 1e-6f) { u = gpu_vec3_scale(u, 1.0f / u_len); }
	const GpuVec3 v = {
		axis.y * u.z - axis.z * u.y,
		axis.z * u.x - axis.x * u.z,
		axis.x * u.y - axis.y * u.x,
	};
	*out_u = u;
	*out_v = v;
}

static void debug_draw_cylinder(DebugDrawContext* ctx, Vec3 start, Vec3 end, real radius,
	i32 segments, GpuVec4 color, DebugDrawType draw_type)
{
	DebugDrawList* draw_list = debug_draw_get_current_draw_list(ctx, draw_type);
	const GpuVec3 p0 = gpu_vec3(start);
	const GpuVec3 p1 = gpu_vec3(end);
	const GpuVec3 diff = gpu_vec3(vec3_sub(end, start));
	const f32 len = hypotf(hypotf(diff.x, diff.y), diff.z);
	if (len <= 1e-6f) { return; }

	const GpuVec3 axis = gpu_vec3_scale(diff, 1.0f / len);
	GpuVec3 u, v;
	debug_draw_ortho_basis(axis, &u, &v);

	const f32 r = real_to_f32(radius);
	const i32 segs = MAX(6, segments);
	const f32 two_pi = 6.28318530717958647692f;
	const u32 base_idx = sb_count(draw_list->vertices);

	for (i32 i = 0; i <= segs; ++i)
	{
		const f32 angle = (f32)i * two_pi / (f32)segs;
		const f32 c = cosf(angle);
		const f32 s = sinf(angle);
		const GpuVec3 n = gpu_vec3_add(gpu_vec3_scale(u, c), gpu_vec3_scale(v, s));
		const GpuVec3 off = gpu_vec3_scale(n, r);

		sb_push(draw_list->vertices, ((DebugDrawVertex){
			.position = gpu_vec4_from_vec3(gpu_vec3_add(p0, off), 1.0f),
			.normal = gpu_vec4_from_vec3(n, 0.0f),
			.color = color,
		}));
		sb_push(draw_list->vertices, ((DebugDrawVertex){
			.position = gpu_vec4_from_vec3(gpu_vec3_add(p1, off), 1.0f),
			.normal = gpu_vec4_from_vec3(n, 0.0f),
			.color = color,
		}));
	}

	for (i32 i = 0; i < segs; ++i)
	{
		const u32 a = base_idx + (u32)(i * 2);
		const u32 b = a + 1;
		const u32 c = a + 2;
		const u32 d = a + 3;
		sb_push(draw_list->indices, a);
		sb_push(draw_list->indices, c);
		sb_push(draw_list->indices, b);
		sb_push(draw_list->indices, b);
		sb_push(draw_list->indices, c);
		sb_push(draw_list->indices, d);
	}
}

static void debug_draw_cone(DebugDrawContext* ctx, Vec3 base, Vec3 tip, real radius,
	i32 segments, GpuVec4 color, DebugDrawType draw_type)
{
	DebugDrawList* draw_list = debug_draw_get_current_draw_list(ctx, draw_type);
	const GpuVec3 p0 = gpu_vec3(base);
	const GpuVec3 p1 = gpu_vec3(tip);
	const GpuVec3 diff = gpu_vec3(vec3_sub(tip, base));
	const f32 len = hypotf(hypotf(diff.x, diff.y), diff.z);
	if (len <= 1e-6f) { return; }

	const GpuVec3 axis = gpu_vec3_scale(diff, 1.0f / len);
	GpuVec3 u, v;
	debug_draw_ortho_basis(axis, &u, &v);

	const f32 r = real_to_f32(radius);
	const i32 segs = MAX(6, segments);
	const f32 two_pi = 6.28318530717958647692f;
	const u32 tip_idx = sb_count(draw_list->vertices);
	sb_push(draw_list->vertices, ((DebugDrawVertex){
		.position = gpu_vec4_from_vec3(p1, 1.0f),
		.normal = gpu_vec4_from_vec3(axis, 0.0f),
		.color = color,
	}));
	const u32 base_center_idx = sb_count(draw_list->vertices);
	sb_push(draw_list->vertices, ((DebugDrawVertex){
		.position = gpu_vec4_from_vec3(p0, 1.0f),
		.normal = gpu_vec4_from_vec3(gpu_vec3_scale(axis, -1.0f), 0.0f),
		.color = color,
	}));

	const u32 ring_start = sb_count(draw_list->vertices);
	for (i32 i = 0; i <= segs; ++i)
	{
		const f32 angle = (f32)i * two_pi / (f32)segs;
		const f32 c = cosf(angle);
		const f32 s = sinf(angle);
		const GpuVec3 n = gpu_vec3_add(gpu_vec3_scale(u, c), gpu_vec3_scale(v, s));
		const GpuVec3 pos = gpu_vec3_add(p0, gpu_vec3_scale(n, r));
		sb_push(draw_list->vertices, ((DebugDrawVertex){
			.position = gpu_vec4_from_vec3(pos, 1.0f),
			.normal = gpu_vec4_from_vec3(n, 0.0f),
			.color = color,
		}));
	}

	for (i32 i = 0; i < segs; ++i)
	{
		const u32 a = ring_start + (u32)i;
		const u32 b = ring_start + (u32)i + 1;
		sb_push(draw_list->indices, a);
		sb_push(draw_list->indices, b);
		sb_push(draw_list->indices, tip_idx);

		sb_push(draw_list->indices, b);
		sb_push(draw_list->indices, a);
		sb_push(draw_list->indices, base_center_idx);
	}
}

static void debug_draw_ring(DebugDrawContext* ctx, Vec3 center, Vec3 normal, real radius,
	real thickness, i32 segments, GpuVec4 color, DebugDrawType draw_type)
{
	DebugDrawList* draw_list = debug_draw_get_current_draw_list(ctx, draw_type);
	const GpuVec3 c = gpu_vec3(center);
	GpuVec3 n = gpu_vec3(normal);
	const f32 n_len = hypotf(hypotf(n.x, n.y), n.z);
	if (n_len <= 1e-6f) { return; }
	n = gpu_vec3_scale(n, 1.0f / n_len);

	GpuVec3 u, v;
	debug_draw_ortho_basis(n, &u, &v);

	const f32 r = real_to_f32(radius);
	const f32 t = real_to_f32(thickness);
	const i32 segs = MAX(12, segments);
	const f32 two_pi = 6.28318530717958647692f;
	const u32 base_idx = sb_count(draw_list->vertices);

	// 4-sided tubular cross-section so the ring stays clearly visible even edge-on.
	const f32 profile_rad[4] = { t, 0.0f, -t, 0.0f };
	const f32 profile_axi[4] = { 0.0f, t, 0.0f, -t };

	for (i32 i = 0; i <= segs; ++i)
	{
		const f32 angle = (f32)i * two_pi / (f32)segs;
		const GpuVec3 radial = gpu_vec3_add(gpu_vec3_scale(u, cosf(angle)), gpu_vec3_scale(v, sinf(angle)));
		const GpuVec3 ring_pt = gpu_vec3_add(c, gpu_vec3_scale(radial, r));
		for (i32 p = 0; p < 4; ++p)
		{
			const GpuVec3 pos = gpu_vec3_add(ring_pt,
				gpu_vec3_add(gpu_vec3_scale(radial, profile_rad[p]), gpu_vec3_scale(n, profile_axi[p])));
			sb_push(draw_list->vertices, ((DebugDrawVertex){
				.position = gpu_vec4_from_vec3(pos, 1.0f),
				.normal = gpu_vec4_from_vec3(radial, 0.0f),
				.color = color,
			}));
		}
	}

	for (i32 i = 0; i < segs; ++i)
	{
		const u32 curr = base_idx + (u32)(i * 4);
		const u32 next = curr + 4;
		for (u32 p = 0; p < 4; ++p)
		{
			const u32 p_next = (p + 1) & 3;
			sb_push(draw_list->indices, curr + p);
			sb_push(draw_list->indices, next + p);
			sb_push(draw_list->indices, curr + p_next);
			sb_push(draw_list->indices, curr + p_next);
			sb_push(draw_list->indices, next + p);
			sb_push(draw_list->indices, next + p_next);
		}
	}
}
