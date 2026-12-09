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

typedef struct Scene
{
	Arena* arena;
	Vec3 sun_direction;

	sbuffer(SceneStaticModelEntry) static_models;
	sbuffer(SceneAnimatedModelEntry) animated_models;
	sbuffer(SceneNamedEntity) named_entities;
	sbuffer(GpuBuffer) joint_buffers;
} Scene;

static void scene_destroy(Scene* scene, GpuDevice* gpu_device)
{
	if (!scene) { return; }

	if (gpu_device)
	{
		for (i32 i = 0; i < sb_count(scene->joint_buffers); ++i)
		{
			gpu_destroy_buffer(gpu_device, &scene->joint_buffers[i]);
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

static StaticModel* scene_get_or_load_static_model(Scene* scene, GpuDevice* gpu_device, const char* path)
{
	for (i32 i = 0; i < sb_count(scene->static_models); ++i)
	{
		if (strcmp(scene->static_models[i].path, path) == 0)
		{
			return &scene->static_models[i].model;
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
	return &scene->static_models[sb_count(scene->static_models) - 1].model;
}

static AnimatedModel* scene_get_or_load_animated_model(Scene* scene, GpuDevice* gpu_device, const char* path)
{
	for (i32 i = 0; i < sb_count(scene->animated_models); ++i)
	{
		if (strcmp(scene->animated_models[i].path, path) == 0)
		{
			return &scene->animated_models[i].model;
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
	return &scene->animated_models[sb_count(scene->animated_models) - 1].model;
}

static bool scene_instantiate(const SceneData* data, GameObjectManager* manager, GpuDevice* gpu_device,
	Scene* out_scene, char* error_buf, size_t error_buf_size)
{
	assert(data && manager && gpu_device && out_scene);
	*out_scene = (Scene){0};
	out_scene->arena = arena_create(&(ArenaDesc){ .size = 8 KiB, .allow_growth = true });
	out_scene->sun_direction = data->sun_direction;

	const u32 swapchain_count = gpu_get_swapchain_count(gpu_device);
	const i64 entity_count = sb_count(data->entities);

	sbuffer(GameObjectHandle) handles = NULL;
	sbuffer(PhysicsBody*) bodies = NULL;
	sb_reserve(handles, (i32)entity_count);
	sb_reserve(bodies, (i32)entity_count);

	// Pass 1: allocate all GameObjects so parenting works cleanly in declaration order.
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

	// Pass 2: attach components and load/cache referenced models.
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
			StaticModel* model = scene_get_or_load_static_model(out_scene, gpu_device, desc->static_model.path);
			if (!model)
			{
				if (error_buf && error_buf_size > 0)
				{
					snprintf(error_buf, error_buf_size, "failed to load static model '%s'", desc->static_model.path);
				}
				ok = false;
				break;
			}
			StaticModelComponent comp = {
				.static_model = *model,
				.disable_shadow_casting = desc->static_model.disable_shadow_casting,
			};
			OBJECT_CREATE_COMPONENT(StaticModelComponent, manager, handle, comp);
		}

		if (desc->has_animated_model)
		{
			AnimatedModel* model = scene_get_or_load_animated_model(out_scene, gpu_device, desc->animated_model.path);
			if (!model)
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
				.size = model->joints_buffer_size * swapchain_count,
				.data = NULL,
			};
			GpuBuffer joint_matrices_buffer;
			gpu_create_buffer(gpu_device, &joints_buffer_create_info, &joint_matrices_buffer);
			sb_push(out_scene->joint_buffers, joint_matrices_buffer);

			AnimatedModelComponent comp = {
				.animated_model = *model,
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
	scene_data_destroy(&data);
	return ok;
}
