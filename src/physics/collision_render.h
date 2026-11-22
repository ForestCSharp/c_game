#pragma once

//Collision Render Data 
#include "collision.h"
#include "gpu/gpu.h"
#include "model/static_model.h"
#include "stretchy_buffer.h"

typedef struct PhysicsBodyRenderData
{
	bool is_valid;
	i32 num_vertices;
	GpuBuffer vertex_buffer;
	i32 num_indices;
	GpuBuffer index_buffer;
} PhysicsBodyRenderData;


//FCS TODO: move any basic shape generation to its own file
void append_uv_sphere(Vec3 offset, real radius, i32 longitudes, i32 latitudes, sbuffer(StaticVertex)* out_vertices, sbuffer(u32)* out_indices)
{
	//Figure out where our indices should start
	const u32 index_offset = sb_count(*out_vertices);

	latitudes = MAX(2, latitudes);
	longitudes = MAX(3, longitudes);

	real deltaLatitude = real_div_i32(PI, latitudes);
	real deltaLongitude = real_div_i32(REAL_TWO_PI, longitudes);
	const real lengthInv = real_div(REAL_ONE, radius);
	
	for (i32 i = 0; i <= latitudes; ++i)
	{
		real latitudeAngle = real_sub(REAL_HALF_PI, real_mul_i32(deltaLatitude, i));
		real sin_lat, cos_lat;
		real_sincos(latitudeAngle, &sin_lat, &cos_lat);
		real xz = real_mul(radius, cos_lat);
		real y = real_mul(radius, sin_lat);

		for (i32 j = 0; j <= longitudes; ++j)
		{
			real longitudeAngle = real_mul_i32(deltaLongitude, j);
			real sin_lon, cos_lon;
			real_sincos(longitudeAngle, &sin_lon, &cos_lon);

			StaticVertex vertex = {0};
			Vec3 pos = vec3_new(
				real_add(offset.x, real_mul(xz, cos_lon)),
				real_add(offset.y, y),
				real_add(offset.z, real_mul(xz, sin_lon))
			);
			vertex.position = gpu_vec4(vec4_from_vec3(pos, REAL_ONE));
			vertex.uv = gpu_vec2(vec2_new(real_from_ratio(j, longitudes), real_from_ratio(i, latitudes)));
			vertex.normal = gpu_vec4(vec4_from_vec3(vec3_scale(pos, lengthInv), REAL_ZERO));
			sb_push(*out_vertices, vertex);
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
				sb_push(*out_indices, index_offset + k1);
				sb_push(*out_indices, index_offset + k2);
				sb_push(*out_indices, index_offset + k1 + 1);
			}

			if (i != (latitudes - 1))
			{
				sb_push(*out_indices, index_offset + k1 + 1);
				sb_push(*out_indices, index_offset + k2);
				sb_push(*out_indices, index_offset + k2 + 1);
			}
		}
	}
}

//FCS TODO: Fix jagged edges on top and bottom of empty capsule...
void append_cylinder(Vec3 offset, real radius, real half_height, i32 longitudes, i32 latitudes, sbuffer(StaticVertex)* out_vertices, sbuffer(u32)* out_indices)
{
	//Figure out where our indices should start
	const u32 index_offset = sb_count(*out_vertices);

	latitudes = MAX(2, latitudes);
	longitudes = MAX(3, longitudes);

	real deltaLatitude = real_div_i32(PI, latitudes);
	real deltaLongitude = real_div_i32(REAL_TWO_PI, longitudes);
	const real lengthInv = real_div(REAL_ONE, radius);
	
	for (i32 i = 0; i <= latitudes; ++i)
	{
		real latitudeAngle = real_sub(REAL_HALF_PI, real_mul_i32(deltaLatitude, i));
		real xz = radius;
		real y = real_mul(half_height, real_sin(latitudeAngle));

		for (i32 j = 0; j <= longitudes; ++j)
		{
			real longitudeAngle = real_mul_i32(deltaLongitude, j);
			real sin_lon, cos_lon;
			real_sincos(longitudeAngle, &sin_lon, &cos_lon);

			StaticVertex vertex = {0};
			Vec3 pos = vec3_new(
				real_add(offset.x, real_mul(xz, cos_lon)),
				real_add(offset.y, y),
				real_add(offset.z, real_mul(xz, sin_lon))
			);
			vertex.position = gpu_vec4(vec4_from_vec3(pos, REAL_ONE));
			vertex.uv = gpu_vec2(vec2_new(real_from_ratio(j, longitudes), real_from_ratio(i, latitudes)));
			vertex.normal = gpu_vec4(vec4_from_vec3(vec3_scale(pos, lengthInv), REAL_ZERO));
			sb_push(*out_vertices, vertex);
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
				sb_push(*out_indices, index_offset + k1);
				sb_push(*out_indices, index_offset + k2);
				sb_push(*out_indices, index_offset + k1 + 1);
			}

			if (i != (latitudes - 1))
			{
				sb_push(*out_indices, index_offset + k1 + 1);
				sb_push(*out_indices, index_offset + k2);
				sb_push(*out_indices, index_offset + k2 + 1);
			}
		}
	}

}

void append_box(const Vec3 axes[3], const real half_extents[3], sbuffer(StaticVertex)* out_vertices, sbuffer(u32)* out_indices)
{
	u32 index_offset = sb_count(*out_vertices);

	for (i32 axis_idx = 0; axis_idx < 3; ++axis_idx)
	{
		Vec3 positive_quad_center = vec3_scale(axes[axis_idx], half_extents[axis_idx]);
		Vec3 negative_quad_center = vec3_scale(axes[axis_idx], real_neg(half_extents[axis_idx]));

		i32 other_axis_a = (axis_idx + 1) % 3;
		Vec3 offset_a = vec3_scale(axes[other_axis_a], half_extents[other_axis_a]);
		
		i32 other_axis_b = (axis_idx + 2) % 3;
		Vec3 offset_b = vec3_scale(axes[other_axis_b], half_extents[other_axis_b]);

		Vec3 positions[8] = 
		{
			vec3_add(vec3_add(positive_quad_center, offset_a), offset_b),
			vec3_add(vec3_sub(positive_quad_center, offset_a), offset_b),
			vec3_sub(vec3_add(positive_quad_center, offset_a), offset_b),
			vec3_sub(vec3_sub(positive_quad_center, offset_a), offset_b),
			vec3_add(vec3_add(negative_quad_center, offset_a), offset_b),
			vec3_add(vec3_sub(negative_quad_center, offset_a), offset_b),
			vec3_sub(vec3_add(negative_quad_center, offset_a), offset_b),
			vec3_sub(vec3_sub(negative_quad_center, offset_a), offset_b),
		};

		Vec2 uvs[8] = 
		{
			vec2_new(REAL_ONE,  REAL_ZERO),
			vec2_new(REAL_ONE,  REAL_ONE),
			vec2_new(REAL_ZERO, REAL_ONE),
			vec2_new(REAL_ZERO, REAL_ZERO),
			vec2_new(REAL_ONE,  REAL_ZERO),
			vec2_new(REAL_ONE,  REAL_ONE),
			vec2_new(REAL_ZERO, REAL_ONE),
			vec2_new(REAL_ZERO, REAL_ZERO),
		};

		for (i32 vtx_idx = 0; vtx_idx < 8; ++vtx_idx)
		{
			StaticVertex vtx = {
				.position = gpu_vec4(vec4_from_vec3(positions[vtx_idx], REAL_ONE)),
				.normal = gpu_vec4(vec4_from_vec3(axes[axis_idx], REAL_ZERO)),
				.uv = gpu_vec2(uvs[vtx_idx]),
			};
			sb_push(*out_vertices, vtx);
		}

		sb_push(*out_indices, index_offset + 0);
		sb_push(*out_indices, index_offset + 1);
		sb_push(*out_indices, index_offset + 2);
		sb_push(*out_indices, index_offset + 1);
		sb_push(*out_indices, index_offset + 2);
		sb_push(*out_indices, index_offset + 3);
		index_offset += 4;

		sb_push(*out_indices, index_offset + 0);
		sb_push(*out_indices, index_offset + 1);
		sb_push(*out_indices, index_offset + 2);
		sb_push(*out_indices, index_offset + 1);
		sb_push(*out_indices, index_offset + 2);
		sb_push(*out_indices, index_offset + 3);
		index_offset += 4;
	}
}

//FCS TODO: Draw Colliders using debug drawing framework
void physics_body_render_data_create(
	GpuDevice* in_gpu_device, 
	const PhysicsBody* in_body,
	PhysicsBodyRenderData* out_render_data
)
{
	assert(in_body && out_render_data);

	sbuffer(StaticVertex) vertices = NULL;
	sbuffer(u32) indices = NULL;

	switch(in_body->shape.type)
	{
		case SHAPE_TYPE_SPHERE:
		{
			//FCS TODO: 1 UV Sphere	
			append_uv_sphere(vec3_zero, in_body->shape.sphere.radius, 12, 12, &vertices, &indices);
			break;
		}
		//case SHAPE_TYPE_CAPSULE:
		//{
		//	LineSegment segment = capsule_segment(in_body->capsule);
		//	const Vec3 top_sphere_offset = vec3_sub(segment.start, in_body->capsule.center); 
		//	append_uv_sphere(top_sphere_offset, in_body->capsule.radius, 12, 12, &vertices, &indices);
		//	const Vec3 bottom_sphere_offset = vec3_sub(segment.end, in_body->capsule.center);
		//	append_uv_sphere(bottom_sphere_offset, in_body->capsule.radius, 12, 12, &vertices, &indices);
		//	const Vec3 capsule_offset = vec3_zero;
		//	append_cylinder(capsule_offset, in_body->capsule.radius, in_body->capsule.half_height, 12, 12, &vertices, &indices);
		//	break;
		//}
		//case SHAPE_TYPE_OBB:
		//{
		//	Vec3 obb_axes[3];
		//	obb_make_axes(in_body->obb, obb_axes);
		//	append_box(obb_axes, in_body->obb.halfwidths, &vertices, &indices);	
		//	break;
		//}
	}

	// GPU Data Setup
	GpuBufferCreateInfo vertex_buffer_create_info = {
		.usage = GPU_BUFFER_USAGE_STORAGE_BUFFER,
		.is_cpu_visible = true,
		.size = sizeof(StaticVertex) * sb_count(vertices),
		.data = vertices,
	};
	GpuBuffer vertex_buffer;
	gpu_create_buffer(in_gpu_device, &vertex_buffer_create_info, &vertex_buffer);

	GpuBufferCreateInfo index_buffer_create_info = {
		.usage = GPU_BUFFER_USAGE_STORAGE_BUFFER,
		.is_cpu_visible = true,
		.size = sizeof(u32) * sb_count(indices),
		.data = indices,
	};
	GpuBuffer index_buffer;
	gpu_create_buffer(in_gpu_device, &index_buffer_create_info, &index_buffer);

	*out_render_data = (PhysicsBodyRenderData) {
		.is_valid = true,
		.num_vertices = sb_count(vertices),
		.vertex_buffer = vertex_buffer,
		.num_indices = sb_count(indices),
		.index_buffer = index_buffer,
	};
}

void collider_render_data_free(GpuDevice* in_gpu_device, PhysicsBodyRenderData* in_render_data)
{
	assert(in_render_data);
	gpu_destroy_buffer(in_gpu_device, &in_render_data->vertex_buffer);
	gpu_destroy_buffer(in_gpu_device, &in_render_data->index_buffer);
}
