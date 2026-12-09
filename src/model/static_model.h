#pragma once

#include "assert.h"

#include "gltf.h"
#include "gpu/gpu.h"
#include "basic_types.h"
#include "math/math_lib.h"
#include "memory/allocator.h"

typedef struct StaticVertex
{
    GpuVec4 position;
    GpuVec4 normal;
    GpuVec4 color;
    GpuVec2 uv;
	GpuVec2 padding;
} StaticVertex;

typedef struct StaticModel
{
    GltfAsset gltf_asset;

    i32 num_vertices;
    StaticVertex* vertices;

    i32 num_indices;
    u32* indices;

    GpuBuffer vertex_buffer;
    GpuBuffer index_buffer;

    Vec3 bounds_min;
    Vec3 bounds_max;
} StaticModel;

Mat4 compute_static_node_transform(GltfNode* target_node, GltfNode* nodes_array, i32 num_nodes)
{
	assert(target_node);

	const Mat4 parent_transform = target_node->parent != NULL 
								? compute_static_node_transform(target_node->parent, nodes_array, num_nodes) 
								: mat4_identity;

	const GltfTransform local_transform = target_node->transform;	
	const Mat4 local_transform_matrix = gltf_transform_to_mat4(&local_transform);
	const Mat4 computed_transform = mat4_mul_mat4(local_transform_matrix, parent_transform); 
	return computed_transform;
}

bool static_model_load(const char* gltf_path, GpuDevice* in_gpu_device, StaticModel* out_model)
{
    assert(out_model);
    memset(out_model, 0, sizeof(StaticModel));

    if (!gltf_load_asset(gltf_path, &out_model->gltf_asset))
    {
        printf("Failed to Load GLTF Asset\n");
        return false;
    }

	// First count up all vertices and indices
	for (i32 node_idx = 0; node_idx < out_model->gltf_asset.num_nodes; ++node_idx)
	{
        GltfNode* current_node = &out_model->gltf_asset.nodes[node_idx];
		GltfMesh* mesh = current_node->mesh;
        if (mesh)
		{
			// Count up total verts and indices so we can preallocate
			for (i32 prim_idx = 0; prim_idx < mesh->num_primitives; ++prim_idx)
			{
				GltfPrimitive* primitive = &mesh->primitives[prim_idx];
				out_model->num_vertices += primitive->positions->count;
				out_model->num_indices += primitive->indices->count;
			}
		}
	}

	if (out_model->num_vertices <= 0 || out_model->num_indices <= 0)
	{
		return false;
	}

	// Allocate + Zero storage for vertices + indices
	out_model->vertices = FCS_MEM_ALLOC_ZEROED(out_model->num_vertices * sizeof(StaticVertex));
	out_model->indices = FCS_MEM_ALLOC_ZEROED(out_model->num_indices * sizeof(u32));

	i32 vertex_offset = 0; // Incremented after each primitive
	i32 index_offset = 0; // Incremented after each primitive

    for (i32 node_idx = 0; node_idx < out_model->gltf_asset.num_nodes; ++node_idx)
	{
        GltfNode* current_node = &out_model->gltf_asset.nodes[node_idx];
		GltfMesh* mesh = current_node->mesh;
        if (mesh)
		{
			Mat4 transform = compute_static_node_transform(current_node, out_model->gltf_asset.nodes, out_model->gltf_asset.num_nodes);

			optional(Mat4) inverse = mat4_inverse(transform);
			Mat4 normal_transform = inverse.is_set ? mat4_transpose(inverse.value) : transform;

			// Flatten all primitives into a single vertex/index array pair
			for (i32 prim_idx = 0; prim_idx < mesh->num_primitives; ++prim_idx)
			{
				GltfPrimitive* primitive = &mesh->primitives[prim_idx];

				// Get all of the vertex-related buffers we'll need
				u8* positions_buffer = primitive->positions->buffer_view->buffer->data;
				positions_buffer += gltf_accessor_get_initial_offset(primitive->positions);
				u32 positions_byte_stride = gltf_accessor_get_stride(primitive->positions);

				u8* normals_buffer = primitive->normals->buffer_view->buffer->data;
				normals_buffer += gltf_accessor_get_initial_offset(primitive->normals);
				u32 normals_byte_stride = gltf_accessor_get_stride(primitive->normals);

				u8* uvs_buffer = NULL;
				u32 uvs_byte_stride = 0;
				if (primitive->texcoord0)
				{
					uvs_buffer = primitive->texcoord0->buffer_view->buffer->data;
					uvs_buffer += gltf_accessor_get_initial_offset(primitive->texcoord0);
					uvs_byte_stride = gltf_accessor_get_stride(primitive->texcoord0);
				}

				u32 primitive_vertices_count = primitive->positions->count;
				for (int i = 0; i < primitive_vertices_count; ++i)
				{
					// Compute index in our vertices array
					i32 out_index = i + vertex_offset;
					assert(out_index < out_model->num_vertices);

					GpuVec4 raw_pos = {0, 0, 0, 1.0f};
					memcpy(&raw_pos, positions_buffer, positions_byte_stride);
					Vec4 position = vec4_from_gpu(raw_pos);
					position.w = REAL_ONE;
					Vec4 transformed_pos = mat4_mul_vec4(transform, position);
					transformed_pos.w = REAL_ONE;
					out_model->vertices[out_index].position = gpu_vec4(transformed_pos);

					GpuVec4 raw_norm = {0, 0, 0, 0.0f};
					memcpy(&raw_norm, normals_buffer, normals_byte_stride);
					Vec4 normal = vec4_from_gpu(raw_norm);
					normal.w = REAL_ZERO;
					Vec4 transformed_norm = mat4_mul_vec4(normal_transform, normal);
					transformed_norm.w = REAL_ZERO;
					out_model->vertices[out_index].normal = gpu_vec4(transformed_norm);

					out_model->vertices[out_index].color = (GpuVec4){ .x = 0.8f, .y = 0.2f, .z = 0.2f, .w = 1.0f };
					if (uvs_buffer)
					{
						memcpy(&out_model->vertices[out_index].uv, uvs_buffer, uvs_byte_stride);
						uvs_buffer += uvs_byte_stride;
					}

					positions_buffer += positions_byte_stride;
					normals_buffer += normals_byte_stride;
					// colors_buffer += colors_byte_stride; //FCS TODO: Load real colors
				}

				u8* indices_buffer = primitive->indices->buffer_view->buffer->data;
				indices_buffer += gltf_accessor_get_initial_offset(primitive->indices);
				u32 indices_byte_stride = gltf_accessor_get_stride(primitive->indices);

				u32 primitive_indices_count = primitive->indices->count;
				for (int i = 0; i < primitive_indices_count; ++i)
				{
					// Compute index in our indices array
					i32 out_index = i + index_offset;
					assert(out_index < out_model->num_indices);
					memcpy(&out_model->indices[out_index], indices_buffer, indices_byte_stride);
					// Offset our current index by number of vertices before this primitive
					out_model->indices[out_index] += vertex_offset;

					indices_buffer += indices_byte_stride;
				}

				// Update our offsets that we use to flatten our primitives into one pair of vertices + indices
				vertex_offset += primitive_vertices_count;
				index_offset += primitive_indices_count;
			}
		}
	}


    // Compute local-space AABB for editor picking and selection bounds
    if (out_model->num_vertices > 0)
    {
        Vec3 bmin = vec3_from_gpu((GpuVec3){
            out_model->vertices[0].position.x,
            out_model->vertices[0].position.y,
            out_model->vertices[0].position.z,
        });
        Vec3 bmax = bmin;
        for (i32 i = 1; i < out_model->num_vertices; ++i)
        {
            const Vec3 p = vec3_from_gpu((GpuVec3){
                out_model->vertices[i].position.x,
                out_model->vertices[i].position.y,
                out_model->vertices[i].position.z,
            });
            bmin.x = real_min(bmin.x, p.x); bmin.y = real_min(bmin.y, p.y); bmin.z = real_min(bmin.z, p.z);
            bmax.x = real_max(bmax.x, p.x); bmax.y = real_max(bmax.y, p.y); bmax.z = real_max(bmax.z, p.z);
        }
        out_model->bounds_min = bmin;
        out_model->bounds_max = bmax;
    }

    // GPU Data Setup
    {
		GpuBufferCreateInfo vertex_buffer_create_info = {
			.usage = GPU_BUFFER_USAGE_STORAGE_BUFFER,
			.is_cpu_visible = true,
			.size = sizeof(StaticVertex) * out_model->num_vertices,
			.data = out_model->vertices,
		};
		gpu_create_buffer(in_gpu_device, &vertex_buffer_create_info, &out_model->vertex_buffer);

		GpuBufferCreateInfo index_buffer_create_info = {
			.usage = GPU_BUFFER_USAGE_STORAGE_BUFFER,
			.is_cpu_visible = true,
			.size = sizeof(u32) * out_model->num_indices,
			.data = out_model->indices,
		};
		GpuBuffer index_buffer;
		gpu_create_buffer(in_gpu_device, &index_buffer_create_info, &out_model->index_buffer);
    }


    return true;
}

void static_model_free(GpuDevice* in_gpu_device, StaticModel* in_model)
{
    assert(in_model);
    gltf_free_asset(&in_model->gltf_asset);
    FCS_MEM_FREE(in_model->vertices);
    FCS_MEM_FREE(in_model->indices);
	gpu_destroy_buffer(in_gpu_device, &in_model->vertex_buffer);	
	gpu_destroy_buffer(in_gpu_device, &in_model->index_buffer);
}
