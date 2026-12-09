#pragma once

#include "model/static_model.h"
#include "gltf.h"
#include "basic_types.h"
#include "math/math_lib.h"
#include "assert.h"

// ---- Source Animation: References GLTF Hierarchy Directly... slow to compute poses ---- //
typedef struct SourceAnimationKeyframe
{
    real time;
	union
	{
		Vec3 scale;
		Quat rotation;
		Vec3 translation;
	} value;
} SourceAnimationKeyframe;

typedef struct SourceAnimationChannel
{
    GltfNode* node;
    GltfAnimationPath path;
	GltfInterpolation interpolation;

    i32 num_keyframes;
    SourceAnimationKeyframe* keyframes;
} SourceAnimationChannel;

typedef struct SourceAnimation
{
    i32 num_channels;
    SourceAnimationChannel* channels;
} SourceAnimation;

// ---- Baked Animation: created by precomputing all bone matrices for each keyframe from a source animation ---- //

typedef struct BakedAnimationKeyframe
{
    real time;
	GpuMat4* joint_matrices;
} BakedAnimationKeyframe;

typedef struct BakedAnimation
{
    real timestep; // baked frames all have equal timesteps, used for fast access
	real start_time;
	real end_time;

    i32 num_keyframes;
    BakedAnimationKeyframe* keyframes;
} BakedAnimation;


// ---- Animated Model ---- //
typedef struct SkinnedVertex
{
    GpuVec4 joint_indices;
    GpuVec4 joint_weights;
} SkinnedVertex;

typedef struct AnimatedModel
{
    GltfAsset gltf_asset;

    i32 num_vertices;
    StaticVertex* static_vertices;
	SkinnedVertex* skinned_vertices;

    i32 num_indices;
    u32* indices;

	i32 num_joints;
	GpuMat4* inverse_bind_matrices;
	BakedAnimation baked_animation;

	// GPU DATA
    GpuBuffer static_vertex_buffer;
	GpuBuffer skinned_vertex_buffer;
    GpuBuffer index_buffer;

	size_t joints_buffer_size;
	GpuBuffer inverse_bind_matrices_buffer;

	Vec3 bounds_min;
	Vec3 bounds_max;
} AnimatedModel;

typedef struct NodeAnimData 
{
	optional(Vec3) translation;
	optional(Quat) rotation;
	optional(Vec3) scale;
	optional(Mat4) cached_transform;
} NodeAnimData;

void anim_data_set(NodeAnimData* anim_data, GltfAnimationPath path, SourceAnimationKeyframe* in_keyframe)
{
	switch (path)
	{
		case GLTF_ANIMATION_PATH_SCALE:
		{
			optional_set(anim_data->scale, in_keyframe->value.scale);
			break;
		}
		case GLTF_ANIMATION_PATH_ROTATION:
		{
			optional_set(anim_data->rotation, in_keyframe->value.rotation);
			break;
		}
		case GLTF_ANIMATION_PATH_TRANSLATION:
		{
			optional_set(anim_data->translation, in_keyframe->value.translation);
			break;
		}
		default:
		break;
	}
}

void anim_data_lerp_and_set(
	NodeAnimData* anim_data, 
	GltfAnimationPath path, 
	SourceAnimationKeyframe* in_left_keyframe, 
	SourceAnimationKeyframe* in_right_keyframe, 
	real t
)
{
	switch (path)
	{
		case GLTF_ANIMATION_PATH_SCALE:
		{
			Vec3 lerped_scale = vec3_lerp(t, in_left_keyframe->value.scale, in_right_keyframe->value.scale);
			optional_set(anim_data->scale, lerped_scale);
			break;
		}
		case GLTF_ANIMATION_PATH_ROTATION:
		{
			Quat lerped_rotation = quat_nlerp(t, in_left_keyframe->value.rotation, in_right_keyframe->value.rotation);
			optional_set(anim_data->rotation, lerped_rotation);
			break;
		}
		case GLTF_ANIMATION_PATH_TRANSLATION:
		{
			Vec3 lerped_translation = vec3_lerp(t, in_left_keyframe->value.translation, in_right_keyframe->value.translation);
			optional_set(anim_data->translation, lerped_translation);
			break;
		}
		default:
		break;
	}
}

void anim_data_compute_from_channel(NodeAnimData* anim_data, SourceAnimationChannel* in_channel, real in_time)
{
    assert(in_channel->num_keyframes > 0);

    i32 last_keyframe_idx = in_channel->num_keyframes - 1;
    for (i32 keyframe_idx = 0; keyframe_idx < in_channel->num_keyframes; ++keyframe_idx)
	{
        SourceAnimationKeyframe* current_keyframe = &in_channel->keyframes[keyframe_idx];
		if (real_lt(in_time, current_keyframe->time) || keyframe_idx == last_keyframe_idx)
		{
			anim_data_set(anim_data, in_channel->path, current_keyframe);
			return;
		}

		SourceAnimationKeyframe* next_keyframe = &in_channel->keyframes[keyframe_idx + 1];
		if (real_ge(in_time, current_keyframe->time) && real_le(in_time, next_keyframe->time))
		{
			const real numerator = real_sub(in_time, current_keyframe->time);
			const real denominator = real_sub(next_keyframe->time, current_keyframe->time);
			const real t = denominator.raw != 0 ? real_div(numerator, denominator) : REAL_ZERO;

			switch (in_channel->interpolation)
			{
				case GLTF_INTERPOLATION_LINEAR:
					anim_data_lerp_and_set(anim_data, in_channel->path, current_keyframe, next_keyframe, t);
					break;
				case GLTF_INTERPOLATION_STEP:
					anim_data_set(anim_data, in_channel->path, current_keyframe);
					break;
				case GLTF_INTERPOLATION_CUBIC_SPLINE:
					//FCS TODO:
					assert(false);
					break;
			}
			return;
		}
	}
}

// nodes_array and anim_data_array are of length num_nodes 
Mat4 compute_animated_node_transform(GltfNode* target_node, GltfNode* nodes_array, NodeAnimData* anim_data_array, i32 num_nodes)
{
	const size_t node_index = (target_node - nodes_array);
	assert(node_index < num_nodes && &nodes_array[node_index] == target_node);

	NodeAnimData* anim_data = &anim_data_array[node_index];

	if (optional_is_set(anim_data->cached_transform))
	{
		return optional_get(anim_data->cached_transform);
	}
	else
	{
		// Compute Parent Transform
		Mat4 parent_transform = mat4_identity;
		if (target_node->parent)
		{
			parent_transform = compute_animated_node_transform(target_node->parent, nodes_array, anim_data_array, num_nodes);
		}

		// Compute Local Transform
		GltfTransform local_transform = target_node->transform;

		Mat4 animated_transform = mat4_identity; 
		if (optional_is_set(anim_data->scale))
		{
			assert(local_transform.type = GLTF_TRANSFORM_TYPE_TRS);
			local_transform.scale = optional_get(anim_data->scale);
		}
		if (optional_is_set(anim_data->rotation))
		{
			assert(local_transform.type = GLTF_TRANSFORM_TYPE_TRS);
			local_transform.rotation = quat_normalize(optional_get(anim_data->rotation));
		}
		if (optional_is_set(anim_data->translation))
		{
			assert(local_transform.type = GLTF_TRANSFORM_TYPE_TRS);
			local_transform.translation = optional_get(anim_data->translation);
		}
	
		Mat4 local_transform_matrix = gltf_transform_to_mat4(&local_transform); 
		Mat4 computed_transform = mat4_mul_mat4(local_transform_matrix, parent_transform); 
		optional_set(anim_data->cached_transform, computed_transform);
		return computed_transform;
	}
}

bool animated_model_load(const char* gltf_path, GpuDevice* in_gpu_device, AnimatedModel* out_model)
{
    assert(out_model);
    memset(out_model, 0, sizeof(AnimatedModel));

    if (!gltf_load_asset(gltf_path, &out_model->gltf_asset))
    {
        printf("Failed to Load GLTF Asset\n");
        return false;
    }

    // Find first animated node
    GltfNode* animated_node = NULL;
    for (i32 node_idx = 0; node_idx < out_model->gltf_asset.num_nodes; ++node_idx)
    {
        GltfNode* current_node = &out_model->gltf_asset.nodes[node_idx];
        if (current_node->mesh && current_node->skin)
        {
            animated_node = current_node;
            break;
        }
    }

    if (animated_node == NULL)
    {
        return false;
    }

    GltfMesh* mesh = animated_node->mesh;
    assert(mesh);

    // Count up total verts and indices so we can preallocate
    for (i32 prim_idx = 0; prim_idx < mesh->num_primitives; ++prim_idx)
    {
        GltfPrimitive* primitive = &mesh->primitives[prim_idx];
        out_model->num_vertices += primitive->positions->count;
        out_model->num_indices += primitive->indices->count;
    }
    if (out_model->num_vertices <= 0 || out_model->num_indices <= 0)
    {
        return false;
    }

    out_model->static_vertices = FCS_MEM_ALLOC_ZEROED(out_model->num_vertices * sizeof(StaticVertex));
    out_model->skinned_vertices = FCS_MEM_ALLOC_ZEROED(out_model->num_vertices * sizeof(SkinnedVertex));
    out_model->indices = FCS_MEM_ALLOC_ZEROED(out_model->num_indices * sizeof(u32));

    // Flatten all primitives into a single vertex/index array pair
    i32 vertex_offset = 0; // Incremented after each primitive
    i32 index_offset = 0; // Incremented after each primitive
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

		// FCS TODO: Re-enable, but this isn't guaranteed to exist
        //u8* uvs_buffer = primitive->texcoord0->buffer_view->buffer->data;
        //uvs_buffer += gltf_accessor_get_initial_offset(primitive->texcoord0);
        //u32 uvs_byte_stride = gltf_accessor_get_stride(primitive->texcoord0);

        u8* joint_indices_buffer = primitive->joint_indices->buffer_view->buffer->data;
        joint_indices_buffer += gltf_accessor_get_initial_offset(primitive->joint_indices);
        u32 joint_indices_byte_stride = gltf_accessor_get_stride(primitive->joint_indices);

        u8* joint_weights_buffer = primitive->joint_weights->buffer_view->buffer->data;
        joint_weights_buffer += gltf_accessor_get_initial_offset(primitive->joint_weights);
        u32 joint_weights_byte_stride = gltf_accessor_get_stride(primitive->joint_weights);

        u32 primitive_vertices_count = primitive->positions->count;
        for (int i = 0; i < primitive_vertices_count; ++i)
        {
			// Compute index in our vertices array
            i32 out_index = i + vertex_offset;
            assert(out_index < out_model->num_vertices);

            memcpy(&out_model->static_vertices[out_index].position, positions_buffer, positions_byte_stride);
			out_model->static_vertices[out_index].position.w = 1.0;
            memcpy(&out_model->static_vertices[out_index].normal, normals_buffer, normals_byte_stride);
			out_model->static_vertices[out_index].normal.w = 0.0;
            memcpy(&out_model->static_vertices[out_index].color, (float[4]){0.8f, 0.2f, 0.2f, 1.0f}, sizeof(float) * 4);

			// Joint Indices can't just be memcpy'd into a vec4 as they may be smaller than 32-bits
			const i32 joint_indices_component_size = gltf_component_type_size(primitive->joint_indices->component_type);
			for (i32 i = 0; i < 4; ++i)
			{
				i32 joint_idx = (i32) *(joint_indices_buffer + (joint_indices_component_size * i));
				float* vec_ptr = (float*)&out_model->skinned_vertices[out_index].joint_indices;
				vec_ptr[i] = (float) joint_idx; 
			}

            memcpy(&out_model->skinned_vertices[out_index].joint_weights, joint_weights_buffer, joint_weights_byte_stride);

            positions_buffer += positions_byte_stride;
            normals_buffer += normals_byte_stride;

            joint_indices_buffer += joint_indices_byte_stride;
            joint_weights_buffer += joint_weights_byte_stride;
        }

        u8* indices_buffer = primitive->indices->buffer_view->buffer->data;
        indices_buffer += gltf_accessor_get_initial_offset(primitive->indices);
        u32 indices_byte_stride = gltf_accessor_get_stride(primitive->indices);

        u32 primitive_indices_count = primitive->indices->count;
        for (int i = 0; i < primitive_indices_count; ++i)
        {
			// COmpute index in our indices array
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

    // Skeleton + Animation Setup
    {
        GltfSkin* skin = animated_node->skin;
        if (!skin || out_model->gltf_asset.num_animations <= 0)
        {
            FCS_MEM_FREE(out_model->static_vertices);
            FCS_MEM_FREE(out_model->skinned_vertices);
            FCS_MEM_FREE(out_model->indices);
            gltf_free_asset(&out_model->gltf_asset);
            memset(out_model, 0, sizeof(AnimatedModel));
            return false;
        }

        // FCS TODO: Load all anims...
        GltfAnimation* animation = &out_model->gltf_asset.animations[0];

        // Create Source Animation
        SourceAnimation source_animation = {};
        source_animation.num_channels = animation->num_channels;
        source_animation.channels = FCS_MEM_ALLOC_ZEROED(source_animation.num_channels * sizeof(SourceAnimationChannel));

		// Copy Inverse Bind Matrices
		out_model->num_joints = skin->num_joints;
		out_model->inverse_bind_matrices = FCS_MEM_ALLOC_ZEROED(out_model->num_joints * sizeof(GpuMat4));
		{
			 u8* bind_matrices_buffer = skin->inverse_bind_matrices->buffer_view->buffer->data;
			bind_matrices_buffer += gltf_accessor_get_initial_offset(skin->inverse_bind_matrices);
			u32 bind_matrices_buffer_byte_stride = gltf_accessor_get_stride(skin->inverse_bind_matrices);
			assert(bind_matrices_buffer_byte_stride == sizeof(GpuMat4));

			for (i32 joint_idx = 0; joint_idx < skin->num_joints; ++joint_idx)
			{
				memcpy(&out_model->inverse_bind_matrices[joint_idx], bind_matrices_buffer, bind_matrices_buffer_byte_stride);
				bind_matrices_buffer += bind_matrices_buffer_byte_stride;
			}
		}

        // Load Animation Channels and determine Animation Start and End Times
        optional(real) animation_start = {0};
        optional(real) animation_end = {0};

        for (i32 channel_idx = 0; channel_idx < animation->num_channels; ++channel_idx)
        {
            SourceAnimationChannel* source_channel = &source_animation.channels[channel_idx];

            GltfAnimationChannel* gltf_channel = &animation->channels[channel_idx];
            GltfAnimationSampler* gltf_sampler = gltf_channel->sampler;

			source_channel->interpolation = gltf_sampler->interpolation;
            source_channel->node = gltf_channel->target.node;
            source_channel->path = gltf_channel->target.path;

            u8* input_buffer = gltf_sampler->input->buffer_view->buffer->data;
            input_buffer += gltf_accessor_get_initial_offset(gltf_sampler->input);
            u32 input_buffer_byte_stride = gltf_accessor_get_stride(gltf_sampler->input);
            assert(input_buffer_byte_stride == sizeof(float));

            u8* output_buffer = gltf_sampler->output->buffer_view->buffer->data;
            output_buffer += gltf_accessor_get_initial_offset(gltf_sampler->output);
            u32 output_buffer_byte_stride = gltf_accessor_get_stride(gltf_sampler->output);

            source_channel->num_keyframes = gltf_sampler->input->count;
            source_channel->keyframes = FCS_MEM_ALLOC_ZEROED(source_channel->num_keyframes * sizeof(SourceAnimationKeyframe));
            for (i32 keyframe_idx = 0; keyframe_idx < source_channel->num_keyframes; ++keyframe_idx)
            {
                SourceAnimationKeyframe* source_keyframe = &source_channel->keyframes[keyframe_idx];

                float raw_time = 0.0f;
                memcpy(&raw_time, input_buffer, input_buffer_byte_stride);
                source_keyframe->time = real_from_f32(raw_time);
                input_buffer += input_buffer_byte_stride;

                float raw_vals[4] = {0};
                memcpy(raw_vals, output_buffer, output_buffer_byte_stride);
                if (source_channel->path == GLTF_ANIMATION_PATH_ROTATION)
                {
                    source_keyframe->value.rotation = (Quat){
                        .x = real_from_f32(raw_vals[0]),
                        .y = real_from_f32(raw_vals[1]),
                        .z = real_from_f32(raw_vals[2]),
                        .w = real_from_f32(raw_vals[3]),
                    };
                }
                else
                {
                    source_keyframe->value.translation = vec3_new(
                        real_from_f32(raw_vals[0]),
                        real_from_f32(raw_vals[1]),
                        real_from_f32(raw_vals[2])
                    );
                }
                output_buffer += output_buffer_byte_stride;

                if (!optional_is_set(animation_start) || real_gt(optional_get(animation_start), source_keyframe->time))
                {
                    optional_set(animation_start, source_keyframe->time);
                }
                if (!optional_is_set(animation_end) || real_lt(optional_get(animation_end), source_keyframe->time))
                {
                    optional_set(animation_end, source_keyframe->time);
                }
            }
        }

        assert(optional_is_set(animation_start) && optional_is_set(animation_end));
		const real animation_duration = real_sub(optional_get(animation_end), optional_get(animation_start));

        const real timestep = REAL_RATIO(1, 60);

		i32 num_keyframes = real_to_i32(real_ceil(real_div(animation_duration, timestep)));
		if (!real_nearly_equal(real_add(optional_get(animation_start), real_mul_i32(timestep, num_keyframes - 1)), optional_get(animation_end)))
		{
			++num_keyframes;
		}

		out_model->baked_animation = (BakedAnimation) {
			.timestep = timestep,
			.start_time = optional_get(animation_start),
			.end_time = optional_get(animation_end),
			.num_keyframes = num_keyframes,
			.keyframes = FCS_MEM_ALLOC_ZEROED(num_keyframes * sizeof(BakedAnimationKeyframe)),
		};

		for (i32 keyframe_idx = 0; keyframe_idx < num_keyframes; ++keyframe_idx)
		{
			const real current_time = real_min(real_add(optional_get(animation_start), real_mul_i32(timestep, keyframe_idx)), optional_get(animation_end));
			BakedAnimationKeyframe* keyframe = &out_model->baked_animation.keyframes[keyframe_idx];
			*keyframe = (BakedAnimationKeyframe) {
				.time = current_time,
				.joint_matrices = FCS_MEM_ALLOC_ZEROED(skin->num_joints * sizeof(GpuMat4)),
			};

			const i32 num_gltf_nodes = out_model->gltf_asset.num_nodes;
			NodeAnimData* node_anim_data_array = FCS_MEM_ALLOC_ZEROED(num_gltf_nodes * sizeof(NodeAnimData));	

            // 1. Compute all animation channel current values
            for (i32 channel_idx = 0; channel_idx < source_animation.num_channels; ++channel_idx)
            {
                SourceAnimationChannel* current_channel = &source_animation.channels[channel_idx];

				GltfNode* node = current_channel->node;
				const size_t node_index = (node - out_model->gltf_asset.nodes);
				assert(&out_model->gltf_asset.nodes[node_index] == node);

				NodeAnimData* node_anim_data = &node_anim_data_array[node_index];
				anim_data_compute_from_channel(node_anim_data, current_channel, current_time);
            }

            // 2. Iterate over Joints and compute their transforms 
			for (i32 joint_idx = 0; joint_idx < skin->num_joints; ++joint_idx)
			{
				GltfNode* joint = skin->joints[joint_idx];

				Mat4 global_joint_transform = compute_animated_node_transform(joint, out_model->gltf_asset.nodes, node_anim_data_array, num_gltf_nodes);
				keyframe->joint_matrices[joint_idx] = gpu_mat4(global_joint_transform);
			}

			FCS_MEM_FREE(node_anim_data_array);
		}	

		//FCS TODO: Free up or store SourceAnimation data...
    }

    // Compute local-space AABB from keyframe-0 skinned pose (falling back to bind pose)
    // so armature root transforms (e.g. Z-up to Y-up) are reflected accurately in bounds.
    if (out_model->num_vertices > 0)
    {
        Mat4* skin_mats = NULL;
        const bool use_kf0 = out_model->baked_animation.num_keyframes > 0
            && out_model->num_joints > 0
            && out_model->inverse_bind_matrices != NULL;
        if (use_kf0)
        {
            skin_mats = FCS_MEM_ALLOC_ZEROED((size_t)out_model->num_joints * sizeof(Mat4));
            const GpuMat4* kf0_joints = out_model->baked_animation.keyframes[0].joint_matrices;
            for (i32 j = 0; j < out_model->num_joints; ++j)
            {
                skin_mats[j] = mat4_mul_mat4(
                    mat4_from_gpu(out_model->inverse_bind_matrices[j]),
                    mat4_from_gpu(kf0_joints[j]));
            }
        }

        Vec3 bmin = vec3_zero;
        Vec3 bmax = vec3_zero;
        for (i32 i = 0; i < out_model->num_vertices; ++i)
        {
            const Vec4 bind_pos = vec4_new(
                real_from_f32(out_model->static_vertices[i].position.x),
                real_from_f32(out_model->static_vertices[i].position.y),
                real_from_f32(out_model->static_vertices[i].position.z),
                REAL_ONE);
            Vec3 p = vec3_new(bind_pos.x, bind_pos.y, bind_pos.z);

            if (skin_mats)
            {
                const SkinnedVertex sv = out_model->skinned_vertices[i];
                const f32 weights[4] = { sv.joint_weights.x, sv.joint_weights.y, sv.joint_weights.z, sv.joint_weights.w };
                const f32 jidx_f[4] = { sv.joint_indices.x, sv.joint_indices.y, sv.joint_indices.z, sv.joint_indices.w };
                if (weights[0] > 0.0f || weights[1] > 0.0f || weights[2] > 0.0f || weights[3] > 0.0f)
                {
                    Vec3 acc = vec3_zero;
                    for (i32 k = 0; k < 4; ++k)
                    {
                        if (weights[k] <= 0.0f) { continue; }
                        const i32 ji = (i32)jidx_f[k];
                        if (ji < 0 || ji >= out_model->num_joints) { continue; }
                        const Vec4 tp = mat4_mul_vec4(skin_mats[ji], bind_pos);
                        acc = vec3_add(acc, vec3_scale(vec3_new(tp.x, tp.y, tp.z), real_from_f32(weights[k])));
                    }
                    p = acc;
                }
            }

            if (i == 0)
            {
                bmin = p;
                bmax = p;
            }
            else
            {
                bmin.x = real_min(bmin.x, p.x); bmin.y = real_min(bmin.y, p.y); bmin.z = real_min(bmin.z, p.z);
                bmax.x = real_max(bmax.x, p.x); bmax.y = real_max(bmax.y, p.y); bmax.z = real_max(bmax.z, p.z);
            }
        }

        if (skin_mats) { FCS_MEM_FREE(skin_mats); }
        out_model->bounds_min = bmin;
        out_model->bounds_max = bmax;
    }

    // GPU Data Setup
    {
		GpuBufferCreateInfo static_vertex_buffer_create_info = {
				.usage = GPU_BUFFER_USAGE_STORAGE_BUFFER,
				.is_cpu_visible = true,
				.size = sizeof(StaticVertex) * out_model->num_vertices,
				.data = out_model->static_vertices,
			};
		gpu_create_buffer(in_gpu_device, &static_vertex_buffer_create_info, &out_model->static_vertex_buffer);

		GpuBufferCreateInfo skinned_vertex_buffer_create_info = {
				.usage = GPU_BUFFER_USAGE_STORAGE_BUFFER,
				.is_cpu_visible = true,
				.size = sizeof(SkinnedVertex) * out_model->num_vertices,
				.data = out_model->skinned_vertices,
			};
		gpu_create_buffer(in_gpu_device, &skinned_vertex_buffer_create_info, &out_model->skinned_vertex_buffer);

		GpuBufferCreateInfo index_buffer_create_info = {
				.usage = GPU_BUFFER_USAGE_STORAGE_BUFFER,
				.is_cpu_visible = true,
				.size = sizeof(u32) * out_model->num_indices,
				.data = out_model->indices,
			};
		gpu_create_buffer(in_gpu_device, &index_buffer_create_info, &out_model->index_buffer);


		// Size of our joint related matrices buffers
		out_model->joints_buffer_size = out_model->num_joints * sizeof(GpuMat4);

		GpuBufferCreateInfo joints_buffer_create_info = {
				.usage = GPU_BUFFER_USAGE_STORAGE_BUFFER,
				.is_cpu_visible = true,
				.size = out_model->joints_buffer_size,
				.data = out_model->inverse_bind_matrices,
			};
		gpu_create_buffer(in_gpu_device, &joints_buffer_create_info, &out_model->inverse_bind_matrices_buffer);

		// Animated joint buffers will be setup later
    }

    return true;
}

void animated_model_free(GpuDevice* in_gpu_device, AnimatedModel* in_model)
{
    assert(in_model);
    gltf_free_asset(&in_model->gltf_asset);
    FCS_MEM_FREE(in_model->static_vertices);
    FCS_MEM_FREE(in_model->skinned_vertices);
    FCS_MEM_FREE(in_model->indices);
	FCS_MEM_FREE(in_model->inverse_bind_matrices);

	// Unregister and destroy bindless resources
	gpu_destroy_buffer(in_gpu_device, &in_model->static_vertex_buffer);	
	gpu_destroy_buffer(in_gpu_device, &in_model->skinned_vertex_buffer);	
	gpu_destroy_buffer(in_gpu_device, &in_model->index_buffer);
	gpu_destroy_buffer(in_gpu_device, &in_model->inverse_bind_matrices_buffer);

	for (i32 keyframe_idx = 0; keyframe_idx < in_model->baked_animation.num_keyframes; ++keyframe_idx)
	{
		BakedAnimationKeyframe* keyframe = &in_model->baked_animation.keyframes[keyframe_idx]; 
		FCS_MEM_FREE(keyframe->joint_matrices);
	}
	FCS_MEM_FREE(in_model->baked_animation.keyframes);
}

void animated_model_update_animation(AnimatedModel* in_model, real in_anim_time, GpuMat4* out_joint_matrices)
{
	assert(out_joint_matrices); 

	BakedAnimation* animation = &in_model->baked_animation;

	i32 last_keyframe_idx = animation->num_keyframes - 1;
	for (i32 keyframe_idx = 0; keyframe_idx < animation->num_keyframes; ++keyframe_idx)
	{
	  	BakedAnimationKeyframe* keyframe = &animation->keyframes[keyframe_idx];

		const bool is_last_keyframe = keyframe_idx == last_keyframe_idx; 
		// If anim time is before or after all of our keyframes, clamp to first/last keyframe
		if (real_le(in_anim_time, keyframe->time) || is_last_keyframe)
		{
			memcpy(out_joint_matrices, keyframe->joint_matrices, in_model->num_joints * sizeof(*out_joint_matrices));
			break;
		}
		
		BakedAnimationKeyframe* next_keyframe = &animation->keyframes[keyframe_idx + 1];
		if (real_le(in_anim_time, next_keyframe->time))
		{
			const f32 elapsed = real_to_f32(real_sub(in_anim_time, keyframe->time));
			const f32 duration = real_to_f32(real_sub(next_keyframe->time, keyframe->time));
			const f32 t = elapsed / duration;

			// Matrix Lerp. Not ideal but should be acceptable at our sampling rate
			for (i32 joint_idx = 0; joint_idx < in_model->num_joints; ++joint_idx)
			{
				for (i32 col = 0; col < 4; ++col)
				{
					out_joint_matrices[joint_idx].columns[col] = gpu_vec4_lerp(t,
						keyframe->joint_matrices[joint_idx].columns[col],
						next_keyframe->joint_matrices[joint_idx].columns[col]);
				}
			}

			break;
		}
	}
}
