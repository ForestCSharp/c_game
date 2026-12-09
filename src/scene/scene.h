#pragma once

#include <stdio.h>
#include <string.h>

#include "basic_types.h"
#include "game_object/game_object.h"
#include "gpu/gpu.h"
#include "memory/arena.h"
#include "model/animated_model.h"
#include "model/static_model.h"
#include "scene/scene_eval.h"
#include "stretchy_buffer.h"

typedef struct SceneStaticModelEntry
{
	const char* path;
	StaticModel model;
} SceneStaticModelEntry;

typedef struct SceneAnimatedModelEntry
{
	const char* path;
	AnimatedModel model;
} SceneAnimatedModelEntry;

typedef struct SceneNamedEntity
{
	const char* name;
	GameObjectHandle handle;
} SceneNamedEntity;

typedef struct SceneJointBufferEntry
{
	GameObjectHandle owner;
	GpuBuffer buffer;
} SceneJointBufferEntry;

typedef struct Scene
{
	Arena* arena;
	char source_path[512];
	Vec3 sun_direction;
	u64 seed;

	sbuffer(SceneStaticModelEntry) static_models;
	sbuffer(SceneAnimatedModelEntry) animated_models;
	sbuffer(SceneNamedEntity) named_entities;
	sbuffer(SceneJointBufferEntry) joint_buffers;
} Scene;

static void scene_destroy(Scene* scene, GpuDevice* gpu_device)
{
	if (!scene) { return; }

	if (gpu_device)
	{
		for (i32 i = 0; i < sb_count(scene->joint_buffers); ++i)
		{
			gpu_destroy_buffer(gpu_device, &scene->joint_buffers[i].buffer);
		}
		for (i32 i = 0; i < sb_count(scene->static_models); ++i)
		{
			static_model_free(gpu_device, &scene->static_models[i].model);
		}
		for (i32 i = 0; i < sb_count(scene->animated_models); ++i)
		{
			animated_model_free(gpu_device, &scene->animated_models[i].model);
		}
	}

	sb_free(scene->joint_buffers);
	sb_free(scene->static_models);
	sb_free(scene->animated_models);
	sb_free(scene->named_entities);
	if (scene->arena)
	{
		arena_destroy(&scene->arena);
		scene->arena = NULL;
	}
	*scene = (Scene){0};
}

static optional(GameObjectHandle) scene_find_entity(const Scene* scene, const char* name)
{
	optional(GameObjectHandle) result = optional_none();
	if (!scene || !name) { return result; }
	for (i32 i = 0; i < sb_count(scene->named_entities); ++i)
	{
		if (strcmp(scene->named_entities[i].name, name) == 0)
		{
			optional_set(result, scene->named_entities[i].handle);
			return result;
		}
	}
	return result;
}

static const char* scene_find_entity_name(const Scene* scene, GameObjectHandle handle)
{
	if (!scene) { return NULL; }
	for (i32 i = 0; i < sb_count(scene->named_entities); ++i)
	{
		if (scene->named_entities[i].handle.idx == handle.idx)
		{
			return scene->named_entities[i].name;
		}
	}
	return NULL;
}

static void scene_remove_named_entity(Scene* scene, GameObjectHandle handle)
{
	if (!scene) { return; }
	for (i32 i = sb_count(scene->named_entities) - 1; i >= 0; --i)
	{
		if (scene->named_entities[i].handle.idx == handle.idx)
		{
			sb_del(scene->named_entities, i);
		}
	}
}

static void scene_destroy_entity_joint_buffer(Scene* scene, GpuDevice* gpu_device, GameObjectHandle handle)
{
	if (!scene || !gpu_device) { return; }
	for (i32 i = sb_count(scene->joint_buffers) - 1; i >= 0; --i)
	{
		if (scene->joint_buffers[i].owner.idx == handle.idx)
		{
			gpu_destroy_buffer(gpu_device, &scene->joint_buffers[i].buffer);
			sb_del(scene->joint_buffers, i);
		}
	}
}

static SceneStaticModelEntry* scene_get_or_load_static_model_entry(Scene* scene, GpuDevice* gpu_device, const char* path)
{
	for (i32 i = 0; i < sb_count(scene->static_models); ++i)
	{
		if (strcmp(scene->static_models[i].path, path) == 0)
		{
			return &scene->static_models[i];
		}
	}

	StaticModel loaded = {0};
	if (!static_model_load(path, gpu_device, &loaded))
	{
		return NULL;
	}

	SceneStaticModelEntry entry = {
		.path = scene_arena_strndup(scene->arena, path, strlen(path)),
		.model = loaded,
	};
	sb_push(scene->static_models, entry);
	return &scene->static_models[sb_count(scene->static_models) - 1];
}

static StaticModel* scene_get_or_load_static_model(Scene* scene, GpuDevice* gpu_device, const char* path)
{
	SceneStaticModelEntry* entry = scene_get_or_load_static_model_entry(scene, gpu_device, path);
	return entry ? &entry->model : NULL;
}

static SceneAnimatedModelEntry* scene_get_or_load_animated_model_entry(Scene* scene, GpuDevice* gpu_device, const char* path)
{
	for (i32 i = 0; i < sb_count(scene->animated_models); ++i)
	{
		if (strcmp(scene->animated_models[i].path, path) == 0)
		{
			return &scene->animated_models[i];
		}
	}

	AnimatedModel loaded = {0};
	if (!animated_model_load(path, gpu_device, &loaded))
	{
		return NULL;
	}

	SceneAnimatedModelEntry entry = {
		.path = scene_arena_strndup(scene->arena, path, strlen(path)),
		.model = loaded,
	};
	sb_push(scene->animated_models, entry);
	return &scene->animated_models[sb_count(scene->animated_models) - 1];
}

static AnimatedModel* scene_get_or_load_animated_model(Scene* scene, GpuDevice* gpu_device, const char* path)
{
	SceneAnimatedModelEntry* entry = scene_get_or_load_animated_model_entry(scene, gpu_device, path);
	return entry ? &entry->model : NULL;
}

// ---- Array & Scatter Expansion ---- //

static GameObjectHandle scene_clone_entity_subtree(GameObjectManager* manager, Scene* scene,
	GpuDevice* gpu_device, GpuBindGroupLayout* per_object_layout,
	GameObjectHandle src_root, GameObjectHandle generated_by,
	Vec3 world_offset, bool override_color, GpuVec3 color_override,
	bool override_anim_rate, real anim_rate_override)
{
	assert(OBJECT_IS_VALID(manager, src_root));

	// Collect src_root and all authored descendants via BFS.
	sbuffer(GameObjectHandle) src_nodes = NULL;
	sb_push(src_nodes, src_root);
	for (i32 i = 0; i < sb_count(src_nodes); ++i)
	{
		const i64 parent_idx = src_nodes[i].idx;
		for (i64 idx = 0; idx < sb_count(manager->game_object_array); ++idx)
		{
			const GameObjectHandle cand = { .idx = idx };
			if (!OBJECT_IS_VALID(manager, cand) || game_object_is_generated(manager, cand)) { continue; }
			TransformComponent* t = OBJECT_GET_COMPONENT(TransformComponent, manager, cand);
			if (!t || !optional_is_set(t->parent)) { continue; }
			if (optional_get(t->parent).object_handle.idx != parent_idx) { continue; }

			bool seen = false;
			for (i32 j = 0; j < sb_count(src_nodes); ++j)
			{
				if (src_nodes[j].idx == idx) { seen = true; break; }
			}
			if (!seen) { sb_push(src_nodes, cand); }
		}
	}

	const i32 count = sb_count(src_nodes);
	sbuffer(GameObjectHandle) dst_nodes = NULL;
	sb_reserve(dst_nodes, count);

	for (i32 i = 0; i < count; ++i)
	{
		const GameObjectHandle dst = ADD_OBJECT(manager);
		manager->game_object_array[dst.idx].generated_by = generated_by;
		sb_push(dst_nodes, dst);
	}

	const u32 swapchain_count = gpu_device ? gpu_get_swapchain_count(gpu_device) : 1;

	for (i32 i = 0; i < count; ++i)
	{
		const GameObjectHandle src = src_nodes[i];
		const GameObjectHandle dst = dst_nodes[i];

		TransformComponent* src_t = OBJECT_GET_COMPONENT(TransformComponent, manager, src);
		if (src_t)
		{
			TransformComponent copy = *src_t;
			if (i == 0)
			{
				copy.trs.translation = vec3_add(copy.trs.translation, world_offset);
			}
			else if (optional_is_set(copy.parent))
			{
				const i64 old_parent_idx = optional_get(copy.parent).object_handle.idx;
				for (i32 j = 0; j < count; ++j)
				{
					if (src_nodes[j].idx == old_parent_idx)
					{
						copy.parent.value.object_handle = dst_nodes[j];
						break;
					}
				}
			}
			OBJECT_CREATE_COMPONENT(TransformComponent, manager, dst, copy);
		}

		PhysicsBodyComponent* src_pb = OBJECT_GET_COMPONENT(PhysicsBodyComponent, manager, src);
		if (src_pb && src_pb->body)
		{
			PhysicsBody body = *src_pb->body;
			body.position = vec3_add(body.position, world_offset);
			body.linear_velocity = vec3_zero;
			body.angular_velocity = vec3_zero;
			body.mover.elapsed = REAL_ZERO;
			if (override_color) { body.debug_color = color_override; }
			if (body.shape.type == SHAPE_TYPE_CONVEX)
			{
				body.shape.convex = convex_shape_create(
					src_pb->body->shape.convex.hull.points,
					sb_count(src_pb->body->shape.convex.hull.points)
				);
			}
			OBJECT_CREATE_COMPONENT(PhysicsBodyComponent, manager, dst, &body);
		}

		StaticModelComponent* src_sm = OBJECT_GET_COMPONENT(StaticModelComponent, manager, src);
		if (src_sm)
		{
			OBJECT_CREATE_COMPONENT(StaticModelComponent, manager, dst, *src_sm);
		}

		AnimatedModelComponent* src_am = OBJECT_GET_COMPONENT(AnimatedModelComponent, manager, src);
		if (src_am && gpu_device)
		{
			GpuBufferCreateInfo joints_info = {
				.usage = GPU_BUFFER_USAGE_STORAGE_BUFFER,
				.is_cpu_visible = true,
				.size = src_am->animated_model.joints_buffer_size * swapchain_count,
				.data = NULL,
			};
			GpuBuffer joint_buffer;
			gpu_create_buffer(gpu_device, &joints_info, &joint_buffer);
			sb_push(scene->joint_buffers, ((SceneJointBufferEntry){ .owner = dst, .buffer = joint_buffer }));

			AnimatedModelComponent copy = *src_am;
			copy.joint_matrices_buffer = joint_buffer;
			copy.mapped_buffer_data = (GpuMat4*)gpu_map_buffer(gpu_device, &joint_buffer);
			if (override_anim_rate) { copy.animation_rate = anim_rate_override; }
			OBJECT_CREATE_COMPONENT(AnimatedModelComponent, manager, dst, copy);
		}

		CameraComponent* src_cam = OBJECT_GET_COMPONENT(CameraComponent, manager, src);
		if (src_cam) { OBJECT_CREATE_COMPONENT(CameraComponent, manager, dst, *src_cam); }

		PlayerControlComponent* src_pc = OBJECT_GET_COMPONENT(PlayerControlComponent, manager, src);
		if (src_pc) { OBJECT_CREATE_COMPONENT(PlayerControlComponent, manager, dst, *src_pc); }

		if (per_object_layout && gpu_device && (src_sm || src_am))
		{
			game_object_render_data_setup(manager, gpu_device, dst, per_object_layout);
		}
	}

	const GameObjectHandle cloned_root = dst_nodes[0];
	sb_free(src_nodes);
	sb_free(dst_nodes);
	return cloned_root;
}

static void scene_clear_generated_for(GameObjectManager* manager, Scene* scene,
	GpuDevice* gpu_device, GameObjectHandle template_handle)
{
	sbuffer(GameObjectHandle) to_remove = NULL;
	for (i64 idx = 0; idx < sb_count(manager->game_object_array); ++idx)
	{
		const GameObjectHandle h = { .idx = idx };
		if (!OBJECT_IS_VALID(manager, h)) { continue; }
		if (manager->game_object_array[idx].generated_by.idx == template_handle.idx)
		{
			sb_push(to_remove, h);
		}
	}
	if (sb_count(to_remove) == 0)
	{
		sb_free(to_remove);
		return;
	}
	if (gpu_device) { gpu_device_wait_idle(gpu_device); }
	for (i32 i = 0; i < sb_count(to_remove); ++i)
	{
		const GameObjectHandle h = to_remove[i];
		if (gpu_device)
		{
			scene_destroy_entity_joint_buffer(scene, gpu_device, h);
			game_object_render_data_destroy(manager, gpu_device, h);
		}
		REMOVE_OBJECT(manager, h);
	}
	sb_free(to_remove);
}

static void scene_expand_entity_generator(GameObjectManager* manager, Scene* scene,
	GpuDevice* gpu_device, GpuBindGroupLayout* per_object_layout, GameObjectHandle template_handle)
{
	if (!OBJECT_IS_VALID(manager, template_handle)) { return; }

	ArrayComponent* arr = OBJECT_GET_COMPONENT(ArrayComponent, manager, template_handle);
	if (arr)
	{
		const i32 cx = MAX(1, arr->count_x);
		const i32 cy = MAX(1, arr->count_y);
		const i32 cz = MAX(1, arr->count_z);
		const Vec3 step = arr->offset;
		const bool has_alt = arr->has_alt_color;
		const GpuVec3 alt_col = arr->alt_color;

		for (i32 iy = 0; iy < cy; ++iy)
		{
			for (i32 ix = 0; ix < cx; ++ix)
			{
				for (i32 iz = 0; iz < cz; ++iz)
				{
					if (ix == 0 && iy == 0 && iz == 0) { continue; }
					const Vec3 offset = vec3_new(
						real_mul_i32(step.x, ix),
						real_mul_i32(step.y, iy),
						real_mul_i32(step.z, iz)
					);
					const bool use_alt = has_alt && (((ix + iy + iz) & 1) != 0);
					scene_clone_entity_subtree(manager, scene, gpu_device, per_object_layout,
						template_handle, template_handle, offset, use_alt, alt_col, false, REAL_ZERO);
				}
			}
		}
		return;
	}

	ScatterComponent* sc = OBJECT_GET_COMPONENT(ScatterComponent, manager, template_handle);
	if (sc)
	{
		const i32 count = MAX(1, sc->count);
		const Vec3 bounds = sc->bounds;
		const bool has_rate = sc->has_anim_rate_range;
		const Vec2 rate_range = sc->anim_rate_range;
		u64 rng = sc->seed != 0 ? sc->seed : 1;

		if (has_rate)
		{
			AnimatedModelComponent* tmpl_am = OBJECT_GET_COMPONENT(AnimatedModelComponent, manager, template_handle);
			if (tmpl_am)
			{
				tmpl_am->animation_rate = scene_rng_range_real(&rng, rate_range.x, rate_range.y);
			}
		}

		for (i32 i = 1; i < count; ++i)
		{
			const Vec3 offset = vec3_new(
				scene_rng_range_real(&rng, real_neg(bounds.x), bounds.x),
				scene_rng_range_real(&rng, real_neg(bounds.y), bounds.y),
				scene_rng_range_real(&rng, real_neg(bounds.z), bounds.z)
			);
			const real rate = has_rate ? scene_rng_range_real(&rng, rate_range.x, rate_range.y) : REAL_ONE;
			scene_clone_entity_subtree(manager, scene, gpu_device, per_object_layout,
				template_handle, template_handle, offset, false, (GpuVec3){0}, has_rate, rate);
		}
	}
}

static void scene_rebuild_generated_for(GameObjectManager* manager, Scene* scene,
	GpuDevice* gpu_device, GpuBindGroupLayout* per_object_layout, GameObjectHandle template_handle)
{
	scene_clear_generated_for(manager, scene, gpu_device, template_handle);
	scene_expand_entity_generator(manager, scene, gpu_device, per_object_layout, template_handle);
}

static void scene_apply_generator(GameObjectManager* manager, GameObjectHandle template_handle)
{
	if (!OBJECT_IS_VALID(manager, template_handle)) { return; }
	for (i64 idx = 0; idx < sb_count(manager->game_object_array); ++idx)
	{
		if (manager->game_object_array[idx].is_valid &&
			manager->game_object_array[idx].generated_by.idx == template_handle.idx)
		{
			manager->game_object_array[idx].generated_by.idx = INVALID_INDEX;
		}
	}
	OBJECT_SET_COMPONENT(ArrayComponent, manager, template_handle, NULL);
	OBJECT_SET_COMPONENT(ScatterComponent, manager, template_handle, NULL);
}

// ---- Scene Instantiation ---- //

static bool scene_instantiate(const SceneData* data, GameObjectManager* manager, GpuDevice* gpu_device,
	Scene* out_scene, char* error_buf, size_t error_buf_size)
{
	assert(data && manager && gpu_device && out_scene);
	*out_scene = (Scene){0};
	out_scene->arena = arena_create(&(ArenaDesc){ .size = 8 KiB, .allow_growth = true });
	out_scene->sun_direction = data->sun_direction;
	out_scene->seed = data->seed;

	const u32 swapchain_count = gpu_get_swapchain_count(gpu_device);
	const i64 entity_count = sb_count(data->entities);

	sbuffer(GameObjectHandle) handles = NULL;
	sbuffer(PhysicsBody*) bodies = NULL;
	sb_reserve(handles, (i32)entity_count);
	sb_reserve(bodies, (i32)entity_count);

	for (i64 i = 0; i < entity_count; ++i)
	{
		GameObjectHandle handle = ADD_OBJECT(manager);
		sb_push(handles, handle);
		sb_push(bodies, (PhysicsBody*)NULL);

		if (data->entities[i].name)
		{
			SceneNamedEntity named = {
				.name = scene_arena_strndup(out_scene->arena, data->entities[i].name, strlen(data->entities[i].name)),
				.handle = handle,
			};
			sb_push(out_scene->named_entities, named);
		}
	}

	bool ok = true;
	for (i64 i = 0; i < entity_count && ok; ++i)
	{
		const SceneEntityDesc* desc = &data->entities[i];
		const GameObjectHandle handle = handles[i];

		if (desc->has_transform)
		{
			TransformComponent t = {
				.trs = desc->transform.trs,
				.parent = optional_none(),
			};
			if (desc->transform.parent_entity >= 0)
			{
				AttachmentPoint parent = {
					.object_handle = handles[desc->transform.parent_entity],
					.name = optional_none(),
					.ignore_translation = desc->transform.ignore_translation,
					.ignore_rotation = desc->transform.ignore_rotation,
					.ignore_scale = desc->transform.ignore_scale,
				};
				optional_set(t.parent, parent);
			}
			OBJECT_CREATE_COMPONENT(TransformComponent, manager, handle, t);
		}

		if (desc->has_static_model)
		{
			SceneStaticModelEntry* entry = scene_get_or_load_static_model_entry(out_scene, gpu_device, desc->static_model.path);
			if (!entry)
			{
				if (error_buf && error_buf_size > 0)
				{
					snprintf(error_buf, error_buf_size, "failed to load static model '%s'", desc->static_model.path);
				}
				ok = false;
				break;
			}
			StaticModelComponent comp = {
				.static_model = entry->model,
				.asset_path = entry->path,
				.disable_shadow_casting = desc->static_model.disable_shadow_casting,
			};
			OBJECT_CREATE_COMPONENT(StaticModelComponent, manager, handle, comp);
		}

		if (desc->has_animated_model)
		{
			SceneAnimatedModelEntry* entry = scene_get_or_load_animated_model_entry(out_scene, gpu_device, desc->animated_model.path);
			if (!entry)
			{
				if (error_buf && error_buf_size > 0)
				{
					snprintf(error_buf, error_buf_size, "failed to load animated model '%s'", desc->animated_model.path);
				}
				ok = false;
				break;
			}

			GpuBufferCreateInfo joints_buffer_create_info = {
				.usage = GPU_BUFFER_USAGE_STORAGE_BUFFER,
				.is_cpu_visible = true,
				.size = entry->model.joints_buffer_size * swapchain_count,
				.data = NULL,
			};
			GpuBuffer joint_matrices_buffer;
			gpu_create_buffer(gpu_device, &joints_buffer_create_info, &joint_matrices_buffer);
			sb_push(out_scene->joint_buffers, ((SceneJointBufferEntry){
				.owner = handle,
				.buffer = joint_matrices_buffer,
			}));

			AnimatedModelComponent comp = {
				.animated_model = entry->model,
				.asset_path = entry->path,
				.joint_matrices_buffer = joint_matrices_buffer,
				.mapped_buffer_data = (GpuMat4*)gpu_map_buffer(gpu_device, &joint_matrices_buffer),
				.animation_rate = desc->animated_model.animation_rate,
				.current_anim_time = desc->animated_model.current_anim_time,
				.disable_shadow_casting = desc->animated_model.disable_shadow_casting,
			};
			OBJECT_CREATE_COMPONENT(AnimatedModelComponent, manager, handle, comp);
		}

		if (desc->has_camera)
		{
			CameraComponent comp = {
				.camera_up = desc->camera.up,
				.camera_forward = desc->camera.forward,
				.fov = desc->camera.fov,
			};
			OBJECT_CREATE_COMPONENT(CameraComponent, manager, handle, comp);
		}

		if (desc->has_player_control)
		{
			PlayerControlComponent comp = {
				.move_speed = desc->player_control.move_speed,
			};
			OBJECT_CREATE_COMPONENT(PlayerControlComponent, manager, handle, comp);
		}

		if (desc->has_physics_body)
		{
			const PhysicsBody body_desc = scene_build_physics_body(&desc->physics_body);
			OBJECT_CREATE_COMPONENT(PhysicsBodyComponent, manager, handle, &body_desc);
			bodies[i] = OBJECT_GET_COMPONENT(PhysicsBodyComponent, manager, handle)->body;
		}

		if (desc->has_array)
		{
			ArrayComponent comp = {
				.count_x = desc->array.count_x,
				.count_y = desc->array.count_y,
				.count_z = desc->array.count_z,
				.offset = desc->array.offset,
				.has_alt_color = desc->array.has_alt_color,
				.alt_color = desc->array.alt_color,
			};
			OBJECT_CREATE_COMPONENT(ArrayComponent, manager, handle, comp);
		}

		if (desc->has_scatter)
		{
			ScatterComponent comp = {
				.count = desc->scatter.count,
				.bounds = desc->scatter.bounds,
				.seed = desc->scatter.seed,
				.has_anim_rate_range = desc->scatter.has_anim_rate_range,
				.anim_rate_range = desc->scatter.anim_rate_range,
			};
			OBJECT_CREATE_COMPONENT(ScatterComponent, manager, handle, comp);
		}
	}

	// Pass 3: add physics constraints in exact declaration order.
	if (ok)
	{
		for (i32 i = 0; i < sb_count(data->constraints); ++i)
		{
			const SceneConstraintDesc* c = &data->constraints[i];
			scene_add_constraint_to_physics_scene(&manager->physics_scene, c, bodies[c->entity_a], bodies[c->entity_b]);
		}
	}

	// Pass 4: expand ArrayComponent & ScatterComponent templates (after all authored children exist).
	if (ok)
	{
		for (i64 i = 0; i < entity_count; ++i)
		{
			if (data->entities[i].has_array || data->entities[i].has_scatter)
			{
				scene_expand_entity_generator(manager, out_scene, gpu_device, NULL, handles[i]);
			}
		}
	}

	sb_free(handles);
	sb_free(bodies);

	if (!ok)
	{
		scene_destroy(out_scene, gpu_device);
		return false;
	}
	return true;
}

static bool scene_load_file(const char* path, GameObjectManager* manager, GpuDevice* gpu_device,
	Scene* out_scene, char* error_buf, size_t error_buf_size)
{
	SceneData data = {0};
	if (!scene_parse_and_eval_file(path, &data, error_buf, error_buf_size))
	{
		return false;
	}
	const bool ok = scene_instantiate(&data, manager, gpu_device, out_scene, error_buf, error_buf_size);
	if (ok && path)
	{
		snprintf(out_scene->source_path, sizeof(out_scene->source_path), "%s", path);
	}
	scene_data_destroy(&data);
	return ok;
}
