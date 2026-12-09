#pragma once

#include <stdio.h>
#include <string.h>

#include "basic_types.h"
#include "game_object/game_object.h"
#include "scene/scene.h"
#include "scene/scene_writer.h"
#include "stretchy_buffer.h"

static void scene_save_visit_topo(GameObjectManager* manager, i64 idx, u8* visit_state, sbuffer(i64)* out_order)
{
	if (idx < 0 || idx >= sb_count(manager->game_object_array)) { return; }
	if (visit_state[idx] != 0) { return; }
	const GameObjectHandle h = { .idx = idx };
	if (!OBJECT_IS_VALID(manager, h) || game_object_is_generated(manager, h)) { return; }

	visit_state[idx] = 1; // visiting
	TransformComponent* t = OBJECT_GET_COMPONENT(TransformComponent, manager, h);
	if (t && optional_is_set(t->parent))
	{
		scene_save_visit_topo(manager, optional_get(t->parent).object_handle.idx, visit_state, out_order);
	}
	visit_state[idx] = 2; // done
	sb_push(*out_order, idx);
}

static bool scene_save_get_body_motion(const PhysicsScene* physics, const PhysicsBody* body,
	bool use_initial_pose, PhysicsBodyMotion* out_motion)
{
	if (use_initial_pose)
	{
		for (i32 i = 0; i < sb_count(physics->bodies); ++i)
		{
			if (physics->bodies[i] == body)
			{
				*out_motion = physics->initial_motion[i];
				return true;
			}
		}
	}
	*out_motion = (PhysicsBodyMotion){
		.position = body->position,
		.orientation = body->orientation,
		.linear_velocity = body->linear_velocity,
		.angular_velocity = body->angular_velocity,
	};
	return true;
}

static bool scene_save_file(const char* path, GameObjectManager* manager, const Scene* scene,
	bool use_initial_physics_pose, char* error_buf, size_t error_buf_size)
{
	assert(path && manager && scene);

	const i64 total_slots = sb_count(manager->game_object_array);
	u8* visit_state = total_slots > 0 ? (u8*)FCS_MEM_ALLOC_ZEROED((size_t)total_slots) : NULL;
	sbuffer(i64) ordered_objs = NULL;
	for (i64 idx = 0; idx < total_slots; ++idx)
	{
		scene_save_visit_topo(manager, idx, visit_state, &ordered_objs);
	}
	if (visit_state) { FCS_MEM_FREE(visit_state); }

	// Map GameObjectHandle.idx -> SceneData.entities index
	i64* obj_to_desc = total_slots > 0 ? (i64*)FCS_MEM_ALLOC((size_t)total_slots * sizeof(i64)) : NULL;
	for (i64 i = 0; i < total_slots; ++i) { obj_to_desc[i] = -1; }

	SceneData data = {0};
	data.arena = arena_create(&(ArenaDesc){ .size = 16 KiB, .allow_growth = true });
	data.sun_direction = scene->sun_direction;
	data.has_sun_direction = true;
	data.seed = scene->seed;

	const i32 num_authored = sb_count(ordered_objs);
	for (i32 i = 0; i < num_authored; ++i)
	{
		obj_to_desc[ordered_objs[i]] = (i64)i;
	}

	for (i32 i = 0; i < num_authored; ++i)
	{
		const GameObjectHandle h = { .idx = ordered_objs[i] };
		SceneEntityDesc desc = {0};
		desc.transform.parent_entity = -1;

		const char* name = scene_find_entity_name(scene, h);
		if (name) { desc.name = scene_arena_strndup(data.arena, name, strlen(name)); }

		TransformComponent* t = OBJECT_GET_COMPONENT(TransformComponent, manager, h);
		if (t)
		{
			desc.has_transform = true;
			desc.transform.trs = t->trs;
			if (optional_is_set(t->parent))
			{
				const AttachmentPoint* p = &optional_get(t->parent);
				if (p->object_handle.idx >= 0 && p->object_handle.idx < total_slots)
				{
					desc.transform.parent_entity = obj_to_desc[p->object_handle.idx];
				}
				desc.transform.ignore_translation = p->ignore_translation;
				desc.transform.ignore_rotation = p->ignore_rotation;
				desc.transform.ignore_scale = p->ignore_scale;
			}
		}

		StaticModelComponent* sm = OBJECT_GET_COMPONENT(StaticModelComponent, manager, h);
		if (sm && sm->asset_path)
		{
			desc.has_static_model = true;
			desc.static_model.path = scene_arena_strndup(data.arena, sm->asset_path, strlen(sm->asset_path));
			desc.static_model.disable_shadow_casting = sm->disable_shadow_casting;
		}

		AnimatedModelComponent* am = OBJECT_GET_COMPONENT(AnimatedModelComponent, manager, h);
		if (am && am->asset_path)
		{
			desc.has_animated_model = true;
			desc.animated_model.path = scene_arena_strndup(data.arena, am->asset_path, strlen(am->asset_path));
			desc.animated_model.animation_rate = am->animation_rate;
			desc.animated_model.current_anim_time = am->current_anim_time;
			desc.animated_model.disable_shadow_casting = am->disable_shadow_casting;
		}

		CameraComponent* cam = OBJECT_GET_COMPONENT(CameraComponent, manager, h);
		if (cam)
		{
			desc.has_camera = true;
			desc.camera.up = cam->camera_up;
			desc.camera.forward = cam->camera_forward;
			desc.camera.fov = cam->fov;
		}

		PlayerControlComponent* pc = OBJECT_GET_COMPONENT(PlayerControlComponent, manager, h);
		if (pc)
		{
			desc.has_player_control = true;
			desc.player_control.move_speed = pc->move_speed;
		}

		PhysicsBodyComponent* pb = OBJECT_GET_COMPONENT(PhysicsBodyComponent, manager, h);
		if (pb && pb->body)
		{
			const PhysicsBody* b = pb->body;
			PhysicsBodyMotion motion = {0};
			scene_save_get_body_motion(&manager->physics_scene, b, use_initial_physics_pose, &motion);

			desc.has_physics_body = true;
			desc.physics_body.position = motion.position;
			desc.physics_body.orientation = motion.orientation;
			desc.physics_body.linear_velocity = motion.linear_velocity;
			desc.physics_body.angular_velocity = motion.angular_velocity;
			desc.physics_body.inverse_mass = b->inverse_mass;
			desc.physics_body.elasticity = b->elasticity;
			desc.physics_body.friction = b->friction;
			desc.physics_body.debug_color = b->debug_color;
			desc.physics_body.hide_debug_draw = b->hide_debug_draw;
			desc.physics_body.mover = b->mover;
			desc.physics_body.mover.elapsed = REAL_ZERO;

			desc.physics_body.shape.type = b->shape.type;
			switch (b->shape.type)
			{
				case SHAPE_TYPE_SPHERE:
					desc.physics_body.shape.radius = b->shape.sphere.radius;
					break;
				case SHAPE_TYPE_BOX:
					desc.physics_body.shape.half_extents = bounds_get_half_extents(&b->shape.box.bounds);
					break;
				case SHAPE_TYPE_CONVEX:
				{
					const i32 npts = sb_count(b->shape.convex.hull.points);
					Vec3* pts = (Vec3*)scene_arena_alloc(data.arena, (u64)npts * sizeof(Vec3));
					memcpy(pts, b->shape.convex.hull.points, (size_t)npts * sizeof(Vec3));
					desc.physics_body.shape.convex_points = pts;
					desc.physics_body.shape.num_convex_points = npts;
					break;
				}
			}
		}

		ArrayComponent* arr = OBJECT_GET_COMPONENT(ArrayComponent, manager, h);
		if (arr)
		{
			desc.has_array = true;
			desc.array.count_x = arr->count_x;
			desc.array.count_y = arr->count_y;
			desc.array.count_z = arr->count_z;
			desc.array.offset = arr->offset;
			desc.array.has_alt_color = arr->has_alt_color;
			desc.array.alt_color = arr->alt_color;
		}

		ScatterComponent* sc = OBJECT_GET_COMPONENT(ScatterComponent, manager, h);
		if (sc)
		{
			desc.has_scatter = true;
			desc.scatter.count = sc->count;
			desc.scatter.bounds = sc->bounds;
			desc.scatter.seed = sc->seed;
			desc.scatter.has_anim_rate_range = sc->has_anim_rate_range;
			desc.scatter.anim_rate_range = sc->anim_rate_range;
		}

		sb_push(data.entities, desc);
	}

	// Map authored PhysicsBody* -> SceneData.entities index to export constraints cleanly.
	const PhysicsScene* phys = &manager->physics_scene;
	for (i32 ci = 0; ci < sb_count(phys->constraints); ++ci)
	{
		const PhysicsConstraint* c = &phys->constraints[ci];
		i64 ent_a = -1;
		i64 ent_b = -1;
		for (i32 i = 0; i < num_authored; ++i)
		{
			const GameObjectHandle h = { .idx = ordered_objs[i] };
			PhysicsBodyComponent* pb = OBJECT_GET_COMPONENT(PhysicsBodyComponent, manager, h);
			if (!pb || !pb->body) { continue; }
			if (pb->body == c->body_a) { ent_a = i; }
			if (pb->body == c->body_b) { ent_b = i; }
		}
		if (ent_a < 0 || ent_b < 0) { continue; }

		const Vec3 pos_a = data.entities[ent_a].physics_body.position;
		const Quat rot_a = data.entities[ent_a].physics_body.orientation;
		const Vec3 pivot_world = vec3_add(quat_rotate_vec3(rot_a, c->anchor_a), pos_a);

		SceneConstraintDesc cd = {
			.type = c->type,
			.entity_a = ent_a,
			.entity_b = ent_b,
		};

		if (c->type == PHYSICS_CONSTRAINT_TYPE_DISTANCE)
		{
			cd.has_anchors = true;
			cd.anchor_a = c->anchor_a;
			cd.anchor_b = c->anchor_b;
		}
		else if (c->type == PHYSICS_CONSTRAINT_TYPE_HINGE)
		{
			cd.has_pivot = true;
			cd.pivot = pivot_world;
			cd.axis = quat_rotate_vec3(rot_a, c->axis_a);
			cd.limited = c->hinge.limited;
			cd.limits = vec2_new(c->hinge.min_angle, c->hinge.max_angle);
			if (optional_is_set(c->hinge.initial_motor_speed))
			{
				cd.has_motor_speed = true;
				cd.motor_speed = optional_get(c->hinge.initial_motor_speed);
			}
		}
		else if (c->type == PHYSICS_CONSTRAINT_TYPE_CONSTANT_VELOCITY)
		{
			cd.has_pivot = true;
			cd.pivot = pivot_world;
			cd.axis = quat_rotate_vec3(rot_a, c->axis_a);
			cd.limited = c->cv.limited;
			cd.swing_u = quat_rotate_vec3(rot_a, c->cv.swing_u);
			cd.limits = c->cv.swing_limits;
		}

		sb_push(data.constraints, cd);
	}

	const bool ok = scene_write_data_file(path, &data, error_buf, error_buf_size);

	scene_data_destroy(&data);
	sb_free(ordered_objs);
	if (obj_to_desc) { FCS_MEM_FREE(obj_to_desc); }
	return ok;
}
