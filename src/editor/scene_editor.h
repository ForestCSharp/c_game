#pragma once

#include <stdio.h>
#include <string.h>

#include "app/app.h"
#include "basic_types.h"
#include "debug_draw.h"
#include "editor/gizmo.h"
#include "editor/picking.h"
#include "game_object/game_object.h"
#include "gpu/gpu.h"
#include "gui.h"
#include "math/math_lib.h"
#include "scene/scene.h"
#include "scene/scene_save.h"
#include "stretchy_buffer.h"

// ---- Debug Free-Cam ---- //

typedef struct DebugFreeCam
{
	Vec3 position;
	real yaw;   // radians around world Y (0 looks along -Z)
	real pitch; // radians clamped to [-85, +85] deg
	f32 fov;
	real move_speed;
} DebugFreeCam;

static inline void debug_free_cam_init(DebugFreeCam* cam)
{
	*cam = (DebugFreeCam){
		.position = vec3_new(REAL_ZERO, REAL_INT(120), REAL_INT(300)),
		.yaw = REAL_ZERO,
		.pitch = degrees_to_radians(REAL_INT(-18)),
		.fov = 60.0f,
		.move_speed = REAL_INT(180),
	};
}

static inline Vec3 debug_free_cam_forward(const DebugFreeCam* cam)
{
	real sin_y, cos_y, sin_p, cos_p;
	real_sincos(cam->yaw, &sin_y, &cos_y);
	real_sincos(cam->pitch, &sin_p, &cos_p);
	return vec3_normalize(vec3_new(
		real_mul(cos_p, sin_y),
		sin_p,
		real_neg(real_mul(cos_p, cos_y))
	));
}

static inline void debug_free_cam_sync_from_pose(DebugFreeCam* cam, Vec3 position, Vec3 forward, f32 fov)
{
	const Vec3 f = vec3_normalize(forward);
	const real limit = degrees_to_radians(REAL_INT(85));
	cam->position = position;
	cam->fov = fov;
	cam->pitch = real_clamp(real_asin(real_clamp(f.y, REAL_NEG_ONE, REAL_ONE)), real_neg(limit), limit);
	cam->yaw = real_atan2(f.x, real_neg(f.z));
}

static inline void debug_free_cam_update(DebugFreeCam* cam, Window* window, real dt, Vec2 mouse_delta,
	bool allow_look, bool allow_move)
{
	if (allow_look && (!real_nearly_zero(mouse_delta.x) || !real_nearly_zero(mouse_delta.y)))
	{
		const real sensitivity = REAL(0.004);
		const real limit = degrees_to_radians(REAL_INT(85));
		cam->yaw = real_add(cam->yaw, real_mul(mouse_delta.x, sensitivity));
		cam->pitch = real_clamp(real_sub(cam->pitch, real_mul(mouse_delta.y, sensitivity)), real_neg(limit), limit);
	}

	if (!allow_move) { return; }

	const Vec3 forward = debug_free_cam_forward(cam);
	const Vec3 world_up = vec3_new(REAL_ZERO, REAL_ONE, REAL_ZERO);
	const Vec3 right = vec3_normalize(vec3_cross(forward, world_up));

	Vec3 move = vec3_zero;
	if (window_input_pressed(window, 'W')) { move = vec3_add(move, forward); }
	if (window_input_pressed(window, 'S')) { move = vec3_sub(move, forward); }
	if (window_input_pressed(window, 'D')) { move = vec3_add(move, right); }
	if (window_input_pressed(window, 'A')) { move = vec3_sub(move, right); }
	if (window_input_pressed(window, 'E') || window_input_pressed(window, KEY_SPACE)) { move = vec3_add(move, world_up); }
	if (window_input_pressed(window, 'Q')) { move = vec3_sub(move, world_up); }

	if (!vec3_nearly_equal(move, vec3_zero))
	{
		move = vec3_normalize(move);
		real speed = cam->move_speed;
		if (window_input_pressed(window, KEY_SHIFT)) { speed = real_mul(speed, REAL(2.5)); }
		cam->position = vec3_add(cam->position, vec3_scale(move, real_mul(speed, dt)));
	}
}

// ---- Scene Editor State ---- //

typedef struct SceneEditor
{
	bool has_selection;
	GameObjectHandle selected;

	GizmoMode gizmo_mode;
	bool local_space;
	GizmoHandle hovered_handle;
	GizmoDragState drag;

	// Drag-start snapshot for the currently edited entity
	TRS drag_start_local_trs;
	TRS drag_start_parent_trs;
	Vec3 drag_start_world_pos;
	Quat drag_start_world_rot;
	Vec3 drag_start_pb_offset; // for entities with both Transform and PhysicsBody

	// Only the currently dragged physics body is paused during a drag
	PhysicsBody* dragged_body;
	real dragged_body_saved_inv_mass;
	PhysicsLinearMover dragged_body_saved_mover;
	real drag_start_sphere_radius;
	Vec3 drag_start_box_half_extents;
	sbuffer(Vec3) drag_start_convex_points;

	// Edge-trigger state for mouse and editor hotkeys
	bool lmb_was_down;
	bool key1_was_down;
	bool key2_was_down;
	bool key3_was_down;
	bool keyl_was_down;
	bool keyx_was_down;

	// Spawn mesh preset indices
	i32 static_mesh_preset;
	i32 animated_mesh_preset;

	// Persistent slider storage (gui_make_slider_f32 identifies sliders by pointer address)
	f32 inspector_elasticity;
	f32 inspector_friction;
	f32 inspector_anim_rate;
	f32 inspector_array_cx;
	f32 inspector_array_cy;
	f32 inspector_array_cz;
	f32 inspector_scatter_count;

	char status_text[64];

	// Editor UI windows
	GuiWindow editor_window;
	GuiWindow inspector_window;
} SceneEditor;

static const char* scene_editor_static_mesh_paths[] = {
	"data/meshes/monkey.glb",
	"data/meshes/cube.glb",
	"data/meshes/pica_pica_pallet.glb",
	"data/meshes/icosphere.glb",
	"data/meshes/StarterMech_Body.glb",
	"data/meshes/StarterMech_Head.glb",
};

static const char* scene_editor_static_mesh_labels[] = {
	"monkey",
	"cube",
	"pallet",
	"icosphere",
	"mech_body",
	"mech_head",
};

static const char* scene_editor_animated_mesh_paths[] = {
	"data/meshes/cesium_man.glb",
	"data/meshes/running.glb",
};

static const char* scene_editor_animated_mesh_labels[] = {
	"cesium_man",
	"running",
};

static void scene_editor_init(SceneEditor* editor)
{
	*editor = (SceneEditor){
		.gizmo_mode = GIZMO_MODE_TRANSLATE,
		.editor_window = {
			.name = "Scene Editor",
			.window_rect = { .position = { 12, 204 }, .size = { 248, 380 }, .z_order = 3 },
			.is_expanded = true, .is_open = true, .is_resizable = true, .is_movable = true,
		},
		.inspector_window = {
			.name = "Inspector",
			.window_rect = { .position = { 1020, 160 }, .size = { 248, 320 }, .z_order = 4 },
			.is_expanded = true, .is_open = true, .is_resizable = true, .is_movable = true,
		},
	};
}

static void scene_editor_end_drag(SceneEditor* editor, GameObjectManager* manager,
	Scene* scene, GpuDevice* gpu_device, GpuBindGroupLayout* per_object_layout)
{
	if (editor->dragged_body)
	{
		PhysicsBody* body = editor->dragged_body;
		body->inverse_mass = editor->dragged_body_saved_inv_mass;
		body->mover = editor->dragged_body_saved_mover;
		body->mover.elapsed = REAL_ZERO;
		body->linear_velocity = vec3_zero;
		body->angular_velocity = vec3_zero;
		physics_scene_update_initial_motion(&manager->physics_scene, body);
		editor->dragged_body = NULL;
	}
	sb_free(editor->drag_start_convex_points);
	editor->drag.active = false;
	editor->drag.handle = GIZMO_HANDLE_NONE;

	// If the edited entity (or its parent) has an Array or Scatter component, rebuild generated instances.
	if (editor->has_selection && OBJECT_IS_VALID(manager, editor->selected) && scene && gpu_device && per_object_layout)
	{
		GameObjectHandle target = editor->selected;
		if (OBJECT_GET_COMPONENT(ArrayComponent, manager, target) || OBJECT_GET_COMPONENT(ScatterComponent, manager, target))
		{
			scene_rebuild_generated_for(manager, scene, gpu_device, per_object_layout, target);
		}
		else
		{
			TransformComponent* t = OBJECT_GET_COMPONENT(TransformComponent, manager, target);
			if (t && optional_is_set(t->parent))
			{
				const GameObjectHandle parent = optional_get(t->parent).object_handle;
				if (OBJECT_IS_VALID(manager, parent) &&
					(OBJECT_GET_COMPONENT(ArrayComponent, manager, parent) || OBJECT_GET_COMPONENT(ScatterComponent, manager, parent)))
				{
					scene_rebuild_generated_for(manager, scene, gpu_device, per_object_layout, parent);
				}
			}
		}
	}
}

static void scene_editor_shutdown(SceneEditor* editor)
{
	sb_free(editor->drag_start_convex_points);
	*editor = (SceneEditor){0};
}

static TRS scene_editor_effective_parent_trs(GameObjectManager* manager, const TransformComponent* t)
{
	if (!t || !optional_is_set(t->parent)) { return trs_identity; }
	const AttachmentPoint* p = &optional_get(t->parent);
	if (!OBJECT_IS_VALID(manager, p->object_handle)) { return trs_identity; }
	TRS parent_trs = game_object_compute_global_transform(manager, p->object_handle);
	if (p->ignore_translation) { parent_trs.translation = vec3_zero; }
	if (p->ignore_rotation)    { parent_trs.rotation = quat_identity; }
	if (p->ignore_scale)       { parent_trs.scale = vec3_one; }
	return parent_trs;
}

static bool scene_editor_get_entity_pose(GameObjectManager* manager, GameObjectHandle handle,
	Vec3* out_pos, Quat* out_rot)
{
	if (!OBJECT_IS_VALID(manager, handle)) { return false; }
	TransformComponent* t = OBJECT_GET_COMPONENT(TransformComponent, manager, handle);
	PhysicsBodyComponent* pb = OBJECT_GET_COMPONENT(PhysicsBodyComponent, manager, handle);
	if (t)
	{
		const TRS world = game_object_compute_global_transform(manager, handle);
		*out_pos = world.translation;
		*out_rot = world.rotation;
		return true;
	}
	if (pb && pb->body)
	{
		*out_pos = pb->body->position;
		*out_rot = pb->body->orientation;
		return true;
	}
	return false;
}

// Deletes `root`, every descendant attached via TransformComponent.parent,
// and every generated copy created by ArrayComponent/ScatterComponent on any deleted entity.
// Calls `gpu_device_wait_idle` once before releasing GPU resources.
// Writes every deleted handle into optional `out_deleted` buffer (caller frees) if non-NULL.
static void scene_editor_delete_subtree(SceneEditor* editor, GameObjectManager* manager,
	Scene* scene, GpuDevice* gpu_device, GameObjectHandle root, sbuffer(GameObjectHandle)* out_deleted)
{
	if (!OBJECT_IS_VALID(manager, root)) { return; }

	if (editor && editor->drag.active)
	{
		scene_editor_end_drag(editor, manager, NULL, NULL, NULL);
	}

	sbuffer(GameObjectHandle) to_delete = NULL;
	sb_push(to_delete, root);

	for (i32 i = 0; i < sb_count(to_delete); ++i)
	{
		const i64 parent_idx = to_delete[i].idx;
		for (i64 idx = 0; idx < sb_count(manager->game_object_array); ++idx)
		{
			const GameObjectHandle cand = { .idx = idx };
			if (!OBJECT_IS_VALID(manager, cand)) { continue; }

			bool is_dep = (manager->game_object_array[idx].generated_by.idx == parent_idx);
			if (!is_dep)
			{
				TransformComponent* t = OBJECT_GET_COMPONENT(TransformComponent, manager, cand);
				if (t && optional_is_set(t->parent) && optional_get(t->parent).object_handle.idx == parent_idx)
				{
					is_dep = true;
				}
			}
			if (!is_dep) { continue; }

			bool already_listed = false;
			for (i32 j = 0; j < sb_count(to_delete); ++j)
			{
				if (to_delete[j].idx == idx) { already_listed = true; break; }
			}
			if (!already_listed) { sb_push(to_delete, cand); }
		}
	}

	if (gpu_device)
	{
		gpu_device_wait_idle(gpu_device);
	}

	for (i32 i = 0; i < sb_count(to_delete); ++i)
	{
		const GameObjectHandle h = to_delete[i];
		if (out_deleted) { sb_push(*out_deleted, h); }
		if (editor && editor->has_selection && editor->selected.idx == h.idx)
		{
			editor->has_selection = false;
		}
		if (gpu_device)
		{
			scene_destroy_entity_joint_buffer(scene, gpu_device, h);
			game_object_render_data_destroy(manager, gpu_device, h);
		}
		scene_remove_named_entity(scene, h);
		REMOVE_OBJECT(manager, h);
	}

	sb_free(to_delete);
}

static Vec3 scene_editor_spawn_position(Vec3 cam_pos, Vec3 cam_forward)
{
	Vec3 pos = vec3_add(cam_pos, vec3_scale(vec3_normalize(cam_forward), REAL_INT(65)));
	if (real_lt(pos.y, REAL_INT(10))) { pos.y = REAL_INT(10); }
	return pos;
}

static GameObjectHandle scene_editor_spawn_physics_box(SceneEditor* editor, GameObjectManager* manager,
	Vec3 pos, Vec3 half_extents, real inv_mass, GpuVec3 color, PhysicsLinearMover mover)
{
	const GameObjectHandle h = ADD_OBJECT(manager);
	const PhysicsBody body = {
		.position = pos,
		.orientation = quat_identity,
		.shape = { .type = SHAPE_TYPE_BOX, .box = box_shape_create(half_extents) },
		.inverse_mass = inv_mass,
		.elasticity = REAL(0.3),
		.friction = REAL(0.75),
		.debug_color = color,
		.mover = mover,
	};
	OBJECT_CREATE_COMPONENT(PhysicsBodyComponent, manager, h, &body);
	editor->has_selection = true;
	editor->selected = h;
	return h;
}

static GameObjectHandle scene_editor_spawn_physics_sphere(SceneEditor* editor, GameObjectManager* manager,
	Vec3 pos, real radius, real inv_mass, GpuVec3 color)
{
	const GameObjectHandle h = ADD_OBJECT(manager);
	const PhysicsBody body = {
		.position = pos,
		.orientation = quat_identity,
		.shape = { .type = SHAPE_TYPE_SPHERE, .sphere = { .radius = radius } },
		.inverse_mass = inv_mass,
		.elasticity = REAL_HALF,
		.friction = REAL_HALF,
		.debug_color = color,
	};
	OBJECT_CREATE_COMPONENT(PhysicsBodyComponent, manager, h, &body);
	editor->has_selection = true;
	editor->selected = h;
	return h;
}

static bool scene_editor_spawn_static_mesh(SceneEditor* editor, GameObjectManager* manager, Scene* scene,
	GpuDevice* gpu_device, GpuBindGroupLayout* per_object_layout, const char* path, Vec3 pos, Vec3 scale)
{
	SceneStaticModelEntry* entry = scene_get_or_load_static_model_entry(scene, gpu_device, path);
	if (!entry)
	{
		printf("Editor: failed to load static model '%s'\n", path);
		return false;
	}
	const GameObjectHandle h = ADD_OBJECT(manager);
	TransformComponent t = {
		.trs = { .scale = scale, .rotation = quat_identity, .translation = pos },
		.parent = optional_none(),
	};
	OBJECT_CREATE_COMPONENT(TransformComponent, manager, h, t);
	StaticModelComponent mc = { .static_model = entry->model, .asset_path = entry->path };
	OBJECT_CREATE_COMPONENT(StaticModelComponent, manager, h, mc);
	game_object_render_data_setup(manager, gpu_device, h, per_object_layout);

	editor->has_selection = true;
	editor->selected = h;
	return true;
}

static bool scene_editor_spawn_animated_mesh(SceneEditor* editor, GameObjectManager* manager, Scene* scene,
	GpuDevice* gpu_device, GpuBindGroupLayout* per_object_layout, const char* path, Vec3 pos, Vec3 scale)
{
	SceneAnimatedModelEntry* entry = scene_get_or_load_animated_model_entry(scene, gpu_device, path);
	if (!entry)
	{
		printf("Editor: failed to load animated model '%s'\n", path);
		return false;
	}
	const u32 swapchain_count = gpu_get_swapchain_count(gpu_device);
	const GameObjectHandle h = ADD_OBJECT(manager);

	GpuBufferCreateInfo joints_info = {
		.usage = GPU_BUFFER_USAGE_STORAGE_BUFFER,
		.is_cpu_visible = true,
		.size = entry->model.joints_buffer_size * swapchain_count,
		.data = NULL,
	};
	GpuBuffer joint_buffer;
	gpu_create_buffer(gpu_device, &joints_info, &joint_buffer);
	sb_push(scene->joint_buffers, ((SceneJointBufferEntry){ .owner = h, .buffer = joint_buffer }));

	TransformComponent t = {
		.trs = { .scale = scale, .rotation = quat_identity, .translation = pos },
		.parent = optional_none(),
	};
	OBJECT_CREATE_COMPONENT(TransformComponent, manager, h, t);

	AnimatedModelComponent ac = {
		.animated_model = entry->model,
		.asset_path = entry->path,
		.joint_matrices_buffer = joint_buffer,
		.mapped_buffer_data = (GpuMat4*)gpu_map_buffer(gpu_device, &joint_buffer),
		.animation_rate = REAL_ONE,
	};
	OBJECT_CREATE_COMPONENT(AnimatedModelComponent, manager, h, ac);
	game_object_render_data_setup(manager, gpu_device, h, per_object_layout);

	editor->has_selection = true;
	editor->selected = h;
	return true;
}

static bool scene_editor_duplicate_selected(SceneEditor* editor, GameObjectManager* manager, Scene* scene,
	GpuDevice* gpu_device, GpuBindGroupLayout* per_object_layout)
{
	if (!editor->has_selection || !OBJECT_IS_VALID(manager, editor->selected)) { return false; }

	const GameObjectHandle src = editor->selected;
	const Vec3 offset = vec3_new(REAL_INT(12), REAL_ZERO, REAL_ZERO);
	const GameObjectHandle dst = ADD_OBJECT(manager);

	TransformComponent* src_t = OBJECT_GET_COMPONENT(TransformComponent, manager, src);
	if (src_t)
	{
		TransformComponent copy = *src_t;
		copy.trs.translation = vec3_add(copy.trs.translation, offset);
		OBJECT_CREATE_COMPONENT(TransformComponent, manager, dst, copy);
	}

	PhysicsBodyComponent* src_pb = OBJECT_GET_COMPONENT(PhysicsBodyComponent, manager, src);
	if (src_pb && src_pb->body)
	{
		PhysicsBody body = *src_pb->body;
		body.position = vec3_add(body.position, offset);
		body.linear_velocity = vec3_zero;
		body.angular_velocity = vec3_zero;
		body.mover.elapsed = REAL_ZERO;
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
		game_object_render_data_setup(manager, gpu_device, dst, per_object_layout);
	}

	AnimatedModelComponent* src_am = OBJECT_GET_COMPONENT(AnimatedModelComponent, manager, src);
	if (src_am)
	{
		const u32 swapchain_count = gpu_get_swapchain_count(gpu_device);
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
		OBJECT_CREATE_COMPONENT(AnimatedModelComponent, manager, dst, copy);
		game_object_render_data_setup(manager, gpu_device, dst, per_object_layout);
	}

	editor->selected = dst;
	return true;
}

static bool scene_editor_pick_entity(GameObjectManager* manager, Ray ray, GameObjectHandle* out_handle)
{
	bool found = false;
	real best_t = REAL_INT(1000000);
	GameObjectHandle best = { .idx = -1 };

	for (i64 idx = 0; idx < sb_count(manager->game_object_array); ++idx)
	{
		const GameObjectHandle h = { .idx = idx };
		if (!OBJECT_IS_VALID(manager, h)) { continue; }

		real hit_t = REAL_ZERO;
		bool hit = false;

		PhysicsBodyComponent* pb = OBJECT_GET_COMPONENT(PhysicsBodyComponent, manager, h);
		if (pb && pb->body && !pb->body->hide_debug_draw)
		{
			hit = ray_intersect_physics_body(ray, pb->body, &hit_t);
		}

		if (!hit)
		{
			TransformComponent* tr = OBJECT_GET_COMPONENT(TransformComponent, manager, h);
			if (tr)
			{
				StaticModelComponent* sm = OBJECT_GET_COMPONENT(StaticModelComponent, manager, h);
				AnimatedModelComponent* am = OBJECT_GET_COMPONENT(AnimatedModelComponent, manager, h);
				if (sm)
				{
					const TRS world = game_object_compute_global_transform(manager, h);
					hit = ray_intersect_transformed_aabb(ray, world, sm->static_model.bounds_min, sm->static_model.bounds_max, &hit_t);
				}
				else if (am)
				{
					const TRS world = game_object_compute_global_transform(manager, h);
					hit = ray_intersect_transformed_aabb(ray, world, am->animated_model.bounds_min, am->animated_model.bounds_max, &hit_t);
				}
			}
		}

		if (hit && real_lt(hit_t, best_t))
		{
			best_t = hit_t;
			best = h;
			found = true;
		}
	}

	if (found && out_handle)
	{
		// Clicking any generated copy selects its template entity.
		*out_handle = game_object_resolve_authored(manager, best);
	}
	return found;
}

static void scene_editor_apply_drag(SceneEditor* editor, GameObjectManager* manager, Ray ray)
{
	if (!editor->drag.active || !editor->has_selection || !OBJECT_IS_VALID(manager, editor->selected))
	{
		return;
	}

	TransformComponent* t = OBJECT_GET_COMPONENT(TransformComponent, manager, editor->selected);
	PhysicsBodyComponent* pb = OBJECT_GET_COMPONENT(PhysicsBodyComponent, manager, editor->selected);
	PhysicsBody* body = pb ? pb->body : NULL;

	if (body)
	{
		body->linear_velocity = vec3_zero;
		body->angular_velocity = vec3_zero;
	}

	if (editor->drag.mode == GIZMO_MODE_TRANSLATE)
	{
		const Vec3 delta = gizmo_drag_compute_translation_delta(&editor->drag, ray);
		if (t)
		{
			const TRS p = editor->drag_start_parent_trs;
			const Vec3 unrot = quat_rotate_vec3(quat_inverse(p.rotation), delta);
			const Vec3 local_delta = vec3_new(
				real_gt(real_abs(p.scale.x), REAL(1e-5)) ? real_div(unrot.x, p.scale.x) : REAL_ZERO,
				real_gt(real_abs(p.scale.y), REAL(1e-5)) ? real_div(unrot.y, p.scale.y) : REAL_ZERO,
				real_gt(real_abs(p.scale.z), REAL(1e-5)) ? real_div(unrot.z, p.scale.z) : REAL_ZERO
			);
			t->trs.translation = vec3_add(editor->drag_start_local_trs.translation, local_delta);
			if (body)
			{
				const TRS world = game_object_compute_global_transform(manager, editor->selected);
				body->position = vec3_add(world.translation, editor->drag_start_pb_offset);
			}
		}
		else if (body)
		{
			body->position = vec3_add(editor->drag_start_world_pos, delta);
		}
	}
	else if (editor->drag.mode == GIZMO_MODE_ROTATE)
	{
		const Quat delta_rot = gizmo_drag_compute_rotation_delta(&editor->drag, ray);
		const Quat desired_world_rot = quat_normalize(quat_mul(delta_rot, editor->drag_start_world_rot));
		if (t)
		{
			t->trs.rotation = quat_normalize(quat_mul(quat_inverse(editor->drag_start_parent_trs.rotation), desired_world_rot));
		}
		if (body)
		{
			body->orientation = desired_world_rot;
		}
	}
	else if (editor->drag.mode == GIZMO_MODE_SCALE)
	{
		const Vec3 factors = gizmo_drag_compute_scale_factors(&editor->drag, ray);
		if (t)
		{
			const real min_s = REAL(0.05);
			const Vec3 scaled = vec3_mul_componentwise(editor->drag_start_local_trs.scale, factors);
			t->trs.scale = vec3_new(
				real_max(min_s, scaled.x),
				real_max(min_s, scaled.y),
				real_max(min_s, scaled.z)
			);
		}
		if (body)
		{
			switch (body->shape.type)
			{
				case SHAPE_TYPE_SPHERE:
				{
					real factor = factors.x;
					if (editor->drag.handle == GIZMO_HANDLE_Y) { factor = factors.y; }
					else if (editor->drag.handle == GIZMO_HANDLE_Z) { factor = factors.z; }
					physics_body_set_sphere_radius(body, real_mul(editor->drag_start_sphere_radius, factor));
					break;
				}
				case SHAPE_TYPE_BOX:
				{
					physics_body_set_box_half_extents(body, vec3_mul_componentwise(editor->drag_start_box_half_extents, factors));
					break;
				}
				case SHAPE_TYPE_CONVEX:
				{
					if (sb_count(editor->drag_start_convex_points) >= 4)
					{
						physics_body_scale_convex_from_points(body,
							editor->drag_start_convex_points, sb_count(editor->drag_start_convex_points), factors);
					}
					break;
				}
			}
		}
	}
}

static void scene_editor_update_viewport(SceneEditor* editor, GameObjectManager* manager, Scene* scene,
	GpuDevice* gpu_device, GpuBindGroupLayout* per_object_layout, Window* window, const GuiContext* gui,
	Vec3 cam_pos, Vec3 cam_forward, Vec3 cam_up, f32 cam_fov,
	i32 mouse_x, i32 mouse_y, i32 window_width, i32 window_height,
	bool active, sbuffer(GameObjectHandle)* out_deleted)
{
	if (!active)
	{
		if (editor->drag.active) { scene_editor_end_drag(editor, manager, scene, gpu_device, per_object_layout); }
		editor->hovered_handle = GIZMO_HANDLE_NONE;
		editor->lmb_was_down = window_input_pressed(window, KEY_LEFT_MOUSE);
		return;
	}

	if (editor->has_selection && !OBJECT_IS_VALID(manager, editor->selected))
	{
		if (editor->drag.active) { scene_editor_end_drag(editor, manager, scene, gpu_device, per_object_layout); }
		editor->has_selection = false;
	}

	// Editor mode hotkeys (edge-triggered)
	const bool k1 = window_input_pressed(window, '1');
	const bool k2 = window_input_pressed(window, '2');
	const bool k3 = window_input_pressed(window, '3');
	const bool kl = window_input_pressed(window, 'L');
	const bool kx = window_input_pressed(window, 'X');
	if (k1 && !editor->key1_was_down) { editor->gizmo_mode = GIZMO_MODE_TRANSLATE; }
	if (k2 && !editor->key2_was_down) { editor->gizmo_mode = GIZMO_MODE_ROTATE; }
	if (k3 && !editor->key3_was_down) { editor->gizmo_mode = GIZMO_MODE_SCALE; }
	if (kl && !editor->keyl_was_down) { editor->local_space = !editor->local_space; }
	if (kx && !editor->keyx_was_down && editor->has_selection)
	{
		scene_editor_delete_subtree(editor, manager, scene, gpu_device, editor->selected, out_deleted);
	}
	editor->key1_was_down = k1;
	editor->key2_was_down = k2;
	editor->key3_was_down = k3;
	editor->keyl_was_down = kl;
	editor->keyx_was_down = kx;

	const bool lmb_down = window_input_pressed(window, KEY_LEFT_MOUSE);
	const bool lmb_pressed = lmb_down && !editor->lmb_was_down;
	const bool lmb_released = !lmb_down && editor->lmb_was_down;
	editor->lmb_was_down = lmb_down;

	const Ray ray = ray_from_screen(cam_pos, cam_forward, cam_up, cam_fov,
		real_from_i32(mouse_x), real_from_i32(mouse_y),
		real_from_i32(window_width), real_from_i32(window_height));

	if (editor->drag.active)
	{
		if (lmb_released || !lmb_down)
		{
			scene_editor_end_drag(editor, manager, scene, gpu_device, per_object_layout);
		}
		else
		{
			scene_editor_apply_drag(editor, manager, ray);
		}
		return;
	}

	if (gui_wants_mouse(gui))
	{
		editor->hovered_handle = GIZMO_HANDLE_NONE;
		return;
	}

	// Hit-test gizmo handles if an entity is selected
	editor->hovered_handle = GIZMO_HANDLE_NONE;
	if (editor->has_selection)
	{
		Vec3 pos;
		Quat rot;
		if (scene_editor_get_entity_pose(manager, editor->selected, &pos, &rot))
		{
			const GizmoFrame frame = gizmo_build_frame(pos, rot, editor->gizmo_mode, editor->local_space, cam_pos, cam_fov);
			editor->hovered_handle = gizmo_hit_test(ray, editor->gizmo_mode, &frame);

			if (lmb_pressed && editor->hovered_handle != GIZMO_HANDLE_NONE)
			{
				if (gizmo_drag_begin(&editor->drag, ray, editor->gizmo_mode, editor->hovered_handle, &frame, cam_forward, cam_up))
				{
					editor->drag_start_world_pos = pos;
					editor->drag_start_world_rot = rot;

					TransformComponent* t = OBJECT_GET_COMPONENT(TransformComponent, manager, editor->selected);
					if (t)
					{
						editor->drag_start_local_trs = t->trs;
						editor->drag_start_parent_trs = scene_editor_effective_parent_trs(manager, t);
					}
					else
					{
						editor->drag_start_local_trs = trs_identity;
						editor->drag_start_parent_trs = trs_identity;
					}

					PhysicsBodyComponent* pb = OBJECT_GET_COMPONENT(PhysicsBodyComponent, manager, editor->selected);
					if (pb && pb->body)
					{
						PhysicsBody* body = pb->body;
						editor->dragged_body = body;
						editor->dragged_body_saved_inv_mass = body->inverse_mass;
						editor->dragged_body_saved_mover = body->mover;
						editor->drag_start_pb_offset = vec3_sub(body->position, pos);

						// Pause ONLY this edited body while dragging.
						body->inverse_mass = REAL_ZERO;
						body->mover.period = REAL_ZERO;
						body->linear_velocity = vec3_zero;
						body->angular_velocity = vec3_zero;

						if (body->shape.type == SHAPE_TYPE_SPHERE)
						{
							editor->drag_start_sphere_radius = body->shape.sphere.radius;
						}
						else if (body->shape.type == SHAPE_TYPE_BOX)
						{
							editor->drag_start_box_half_extents = bounds_get_half_extents(&body->shape.box.bounds);
						}
						else if (body->shape.type == SHAPE_TYPE_CONVEX)
						{
							sb_free(editor->drag_start_convex_points);
							sb_copy(editor->drag_start_convex_points, body->shape.convex.hull.points);
						}
					}
					return;
				}
			}
		}
	}

	// Otherwise left-click selects an entity in the viewport
	if (lmb_pressed)
	{
		GameObjectHandle picked;
		if (scene_editor_pick_entity(manager, ray, &picked))
		{
			editor->has_selection = true;
			editor->selected = picked;
		}
		else
		{
			editor->has_selection = false;
		}
	}
}

static void scene_editor_make_copy_path(const char* src, char* out, size_t out_size)
{
	const char* dot = strrchr(src, '.');
	if (dot && strcmp(dot, ".scene") == 0)
	{
		const size_t stem_len = (size_t)(dot - src);
		snprintf(out, out_size, "%.*s_saved.scene", (int)stem_len, src);
	}
	else
	{
		snprintf(out, out_size, "%s_saved.scene", src);
	}
}

static void scene_editor_draw_ui(SceneEditor* editor, GuiContext* gui, GameObjectManager* manager,
	Scene* scene, GpuDevice* gpu_device, GpuBindGroupLayout* per_object_layout,
	Vec3 cam_pos, Vec3 cam_forward, sbuffer(GameObjectHandle)* out_deleted)
{
	gui_window_begin(gui, &editor->editor_window);

	if (gui_window_button(gui, &editor->editor_window, "Save Scene") == GUI_CLICKED)
	{
		const char* save_path = scene->source_path[0] ? scene->source_path : "data/scenes/saved.scene";
		char err[128] = {0};
		if (scene_save_file(save_path, manager, scene, true, err, sizeof(err)))
		{
			snprintf(editor->status_text, sizeof(editor->status_text), "Saved!");
			printf("Saved scene to '%s'\n", save_path);
		}
		else
		{
			snprintf(editor->status_text, sizeof(editor->status_text), "Save failed");
			printf("Failed to save scene '%s': %s\n", save_path, err);
		}
	}
	if (gui_window_button(gui, &editor->editor_window, "Save Copy") == GUI_CLICKED)
	{
		char copy_path[544] = {0};
		scene_editor_make_copy_path(scene->source_path[0] ? scene->source_path : "data/scenes/scene.scene", copy_path, sizeof(copy_path));
		char err[128] = {0};
		if (scene_save_file(copy_path, manager, scene, true, err, sizeof(err)))
		{
			snprintf(editor->status_text, sizeof(editor->status_text), "Saved copy!");
			printf("Saved scene copy to '%s'\n", copy_path);
		}
		else
		{
			snprintf(editor->status_text, sizeof(editor->status_text), "Copy failed");
			printf("Failed to save scene copy '%s': %s\n", copy_path, err);
		}
	}
	if (editor->status_text[0] != '\0')
	{
		gui_window_label(gui, &editor->editor_window, "Status", editor->status_text);
	}

	if (gui_window_button_highlighted(gui, &editor->editor_window, "Move (1)", editor->gizmo_mode == GIZMO_MODE_TRANSLATE) == GUI_CLICKED)
	{
		editor->gizmo_mode = GIZMO_MODE_TRANSLATE;
	}
	if (gui_window_button_highlighted(gui, &editor->editor_window, "Rotate (2)", editor->gizmo_mode == GIZMO_MODE_ROTATE) == GUI_CLICKED)
	{
		editor->gizmo_mode = GIZMO_MODE_ROTATE;
	}
	if (gui_window_button_highlighted(gui, &editor->editor_window, "Scale (3)", editor->gizmo_mode == GIZMO_MODE_SCALE) == GUI_CLICKED)
	{
		editor->gizmo_mode = GIZMO_MODE_SCALE;
	}
	gui_window_toggle(gui, &editor->editor_window, "Local axes (L)", &editor->local_space);

	const Vec3 spawn_pos = scene_editor_spawn_position(cam_pos, cam_forward);
	if (gui_window_button(gui, &editor->editor_window, "+ Dynamic Box") == GUI_CLICKED)
	{
		scene_editor_spawn_physics_box(editor, manager, spawn_pos, vec3_new(REAL_INT(5), REAL_INT(5), REAL_INT(5)),
			REAL_ONE, (GpuVec3){0.95f, 0.55f, 0.15f}, (PhysicsLinearMover){0});
	}
	if (gui_window_button(gui, &editor->editor_window, "+ Dynamic Sphere") == GUI_CLICKED)
	{
		scene_editor_spawn_physics_sphere(editor, manager, spawn_pos, REAL_INT(5), REAL_ONE, (GpuVec3){1.0f, 0.85f, 0.2f});
	}
	if (gui_window_button(gui, &editor->editor_window, "+ Static Box") == GUI_CLICKED)
	{
		scene_editor_spawn_physics_box(editor, manager, spawn_pos, vec3_new(REAL_INT(12), REAL_INT(2), REAL_INT(12)),
			REAL_ZERO, (GpuVec3){0.45f, 0.52f, 0.6f}, (PhysicsLinearMover){0});
	}
	if (gui_window_button(gui, &editor->editor_window, "+ Moving Platform") == GUI_CLICKED)
	{
		scene_editor_spawn_physics_box(editor, manager, spawn_pos, vec3_new(REAL_INT(14), REAL_INT(2), REAL_INT(10)),
			REAL_ZERO, (GpuVec3){0.15f, 0.42f, 0.85f},
			(PhysicsLinearMover){ .travel = vec3_new(REAL_INT(32), REAL_ZERO, REAL_ZERO), .period = REAL_INT(10) });
	}

	char mesh_btn[64];
	snprintf(mesh_btn, sizeof(mesh_btn), "+ Mesh: %s", scene_editor_static_mesh_labels[editor->static_mesh_preset]);
	if (gui_window_button(gui, &editor->editor_window, mesh_btn) == GUI_CLICKED)
	{
		scene_editor_spawn_static_mesh(editor, manager, scene, gpu_device, per_object_layout,
			scene_editor_static_mesh_paths[editor->static_mesh_preset], spawn_pos, vec3_new(REAL_INT(5), REAL_INT(5), REAL_INT(5)));
	}
	if (gui_window_button(gui, &editor->editor_window, "Next Static Mesh") == GUI_CLICKED)
	{
		editor->static_mesh_preset = (editor->static_mesh_preset + 1) % (i32)ARRAY_COUNT(scene_editor_static_mesh_paths);
	}

	char anim_btn[64];
	snprintf(anim_btn, sizeof(anim_btn), "+ Anim: %s", scene_editor_animated_mesh_labels[editor->animated_mesh_preset]);
	if (gui_window_button(gui, &editor->editor_window, anim_btn) == GUI_CLICKED)
	{
		scene_editor_spawn_animated_mesh(editor, manager, scene, gpu_device, per_object_layout,
			scene_editor_animated_mesh_paths[editor->animated_mesh_preset], spawn_pos, vec3_new(REAL_INT(10), REAL_INT(10), REAL_INT(10)));
	}
	if (gui_window_button(gui, &editor->editor_window, "Next Anim Mesh") == GUI_CLICKED)
	{
		editor->animated_mesh_preset = (editor->animated_mesh_preset + 1) % (i32)ARRAY_COUNT(scene_editor_animated_mesh_paths);
	}

	gui_window_end(gui, &editor->editor_window);

	// Inspector window when an entity is selected
	if (editor->has_selection && OBJECT_IS_VALID(manager, editor->selected))
	{
		gui_window_begin(gui, &editor->inspector_window);

		const char* name = scene_find_entity_name(scene, editor->selected);
		char id_buf[64];
		if (name) { snprintf(id_buf, sizeof(id_buf), "%s (#%lld)", name, (long long)editor->selected.idx); }
		else      { snprintf(id_buf, sizeof(id_buf), "#%lld", (long long)editor->selected.idx); }
		gui_window_label(gui, &editor->inspector_window, "Selected", id_buf);

		Vec3 pos;
		Quat rot;
		if (scene_editor_get_entity_pose(manager, editor->selected, &pos, &rot))
		{
			char pos_buf[64];
			snprintf(pos_buf, sizeof(pos_buf), "%.1f, %.1f, %.1f",
				real_to_f64(pos.x), real_to_f64(pos.y), real_to_f64(pos.z));
			gui_window_label(gui, &editor->inspector_window, "Pos", pos_buf);
		}

		if (gui_window_button(gui, &editor->inspector_window, "Duplicate") == GUI_CLICKED)
		{
			scene_editor_duplicate_selected(editor, manager, scene, gpu_device, per_object_layout);
		}
		if (gui_window_button(gui, &editor->inspector_window, "Delete Subtree (X)") == GUI_CLICKED)
		{
			scene_editor_delete_subtree(editor, manager, scene, gpu_device, editor->selected, out_deleted);
		}

		// Re-check selection in case Delete ran
		if (editor->has_selection && OBJECT_IS_VALID(manager, editor->selected))
		{
			PhysicsBodyComponent* pb = OBJECT_GET_COMPONENT(PhysicsBodyComponent, manager, editor->selected);
			if (pb && pb->body)
			{
				PhysicsBody* body = pb->body;
				const bool is_dragged = (editor->dragged_body == body);
				real* inv_mass_target = is_dragged ? &editor->dragged_body_saved_inv_mass : &body->inverse_mass;
				bool is_static = real_is_zero(*inv_mass_target);
				const bool prev_static = is_static;
				gui_window_toggle(gui, &editor->inspector_window, "Static body", &is_static);
				if (is_static != prev_static)
				{
					*inv_mass_target = is_static ? REAL_ZERO : REAL_ONE;
					if (!is_static)
					{
						body->mover.period = REAL_ZERO;
						editor->dragged_body_saved_mover.period = REAL_ZERO;
					}
					body->linear_velocity = vec3_zero;
					body->angular_velocity = vec3_zero;
				}

				editor->inspector_elasticity = real_to_f32(body->elasticity);
				gui_window_slider_f32(gui, &editor->inspector_window, &editor->inspector_elasticity, gpu_vec2_new(0.0f, 1.0f), "Elasticity");
				body->elasticity = real_from_f32(editor->inspector_elasticity);

				editor->inspector_friction = real_to_f32(body->friction);
				gui_window_slider_f32(gui, &editor->inspector_window, &editor->inspector_friction, gpu_vec2_new(0.0f, 1.0f), "Friction");
				body->friction = real_from_f32(editor->inspector_friction);
			}

			StaticModelComponent* sm = OBJECT_GET_COMPONENT(StaticModelComponent, manager, editor->selected);
			if (sm)
			{
				bool cast_shadows = !sm->disable_shadow_casting;
				gui_window_toggle(gui, &editor->inspector_window, "Cast shadows", &cast_shadows);
				sm->disable_shadow_casting = !cast_shadows;
			}

			AnimatedModelComponent* am = OBJECT_GET_COMPONENT(AnimatedModelComponent, manager, editor->selected);
			if (am)
			{
				bool cast_shadows = !am->disable_shadow_casting;
				gui_window_toggle(gui, &editor->inspector_window, "Cast shadows", &cast_shadows);
				am->disable_shadow_casting = !cast_shadows;

				editor->inspector_anim_rate = real_to_f32(am->animation_rate);
				gui_window_slider_f32(gui, &editor->inspector_window, &editor->inspector_anim_rate, gpu_vec2_new(-5.0f, 5.0f), "Anim rate");
				am->animation_rate = real_from_f32(editor->inspector_anim_rate);
			}

			ArrayComponent* arr = OBJECT_GET_COMPONENT(ArrayComponent, manager, editor->selected);
			ScatterComponent* sc = OBJECT_GET_COMPONENT(ScatterComponent, manager, editor->selected);
			if (arr)
			{
				editor->inspector_array_cx = (f32)arr->count_x;
				editor->inspector_array_cy = (f32)arr->count_y;
				editor->inspector_array_cz = (f32)arr->count_z;
				gui_window_slider_f32(gui, &editor->inspector_window, &editor->inspector_array_cx, gpu_vec2_new(1.0f, 10.0f), "Array X");
				gui_window_slider_f32(gui, &editor->inspector_window, &editor->inspector_array_cy, gpu_vec2_new(1.0f, 10.0f), "Array Y");
				gui_window_slider_f32(gui, &editor->inspector_window, &editor->inspector_array_cz, gpu_vec2_new(1.0f, 10.0f), "Array Z");
				const i32 nx = MAX(1, (i32)(editor->inspector_array_cx + 0.5f));
				const i32 ny = MAX(1, (i32)(editor->inspector_array_cy + 0.5f));
				const i32 nz = MAX(1, (i32)(editor->inspector_array_cz + 0.5f));
				if (nx != arr->count_x || ny != arr->count_y || nz != arr->count_z)
				{
					arr->count_x = nx;
					arr->count_y = ny;
					arr->count_z = nz;
					scene_rebuild_generated_for(manager, scene, gpu_device, per_object_layout, editor->selected);
				}
				if (gui_window_button(gui, &editor->inspector_window, "Apply Array") == GUI_CLICKED)
				{
					scene_apply_generator(manager, editor->selected);
				}
			}
			else if (sc)
			{
				editor->inspector_scatter_count = (f32)sc->count;
				const GuiClickState st = gui_window_slider_f32(gui, &editor->inspector_window,
					&editor->inspector_scatter_count, gpu_vec2_new(1.0f, 1000.0f), "Scatter N");
				if (st == GUI_CLICKED)
				{
					const i32 nc = MAX(1, (i32)(editor->inspector_scatter_count + 0.5f));
					if (nc != sc->count)
					{
						sc->count = nc;
						scene_rebuild_generated_for(manager, scene, gpu_device, per_object_layout, editor->selected);
					}
				}
				if (gui_window_button(gui, &editor->inspector_window, "Apply Scatter") == GUI_CLICKED)
				{
					scene_apply_generator(manager, editor->selected);
				}
			}
			else
			{
				if (gui_window_button(gui, &editor->inspector_window, "+ Add Array") == GUI_CLICKED)
				{
					ArrayComponent new_arr = {
						.count_x = 2, .count_y = 1, .count_z = 1,
						.offset = vec3_new(REAL_INT(15), REAL_INT(15), REAL_INT(15)),
					};
					OBJECT_CREATE_COMPONENT(ArrayComponent, manager, editor->selected, new_arr);
					scene_rebuild_generated_for(manager, scene, gpu_device, per_object_layout, editor->selected);
				}
			}
		}

		gui_window_end(gui, &editor->inspector_window);
	}
}

static void scene_editor_draw_overlays(const SceneEditor* editor, GameObjectManager* manager,
	DebugDrawContext* debug_ctx, Vec3 cam_pos, f32 cam_fov, bool active)
{
	if (!active || !editor->has_selection || !OBJECT_IS_VALID(manager, editor->selected))
	{
		return;
	}

	Vec3 pos;
	Quat rot;
	if (!scene_editor_get_entity_pose(manager, editor->selected, &pos, &rot))
	{
		return;
	}

	// Selection wireframe bounding box
	const GpuVec4 sel_color = { 0.25f, 0.95f, 1.0f, 1.0f };
	PhysicsBodyComponent* pb = OBJECT_GET_COMPONENT(PhysicsBodyComponent, manager, editor->selected);
	if (pb && pb->body && !pb->body->hide_debug_draw)
	{
		Vec3 half_extents = vec3_one;
		if (pb->body->shape.type == SHAPE_TYPE_SPHERE)
		{
			const real r = real_add(pb->body->shape.sphere.radius, REAL(0.25));
			half_extents = vec3_new(r, r, r);
		}
		else if (pb->body->shape.type == SHAPE_TYPE_BOX)
		{
			half_extents = vec3_add(bounds_get_half_extents(&pb->body->shape.box.bounds), vec3_new(REAL(0.25), REAL(0.25), REAL(0.25)));
		}
		else if (pb->body->shape.type == SHAPE_TYPE_CONVEX)
		{
			half_extents = vec3_add(bounds_get_half_extents(&pb->body->shape.convex.bounds), vec3_new(REAL(0.25), REAL(0.25), REAL(0.25)));
		}
		debug_draw_box(debug_ctx, &(DebugDrawBox){
			.center = pb->body->position,
			.orientation = pb->body->orientation,
			.half_extents = half_extents,
			.color = sel_color,
			.draw_type = DEBUG_DRAW_TYPE_WIREFRAME,
			.shade = false,
		});
	}
	else
	{
		TransformComponent* t = OBJECT_GET_COMPONENT(TransformComponent, manager, editor->selected);
		StaticModelComponent* sm = OBJECT_GET_COMPONENT(StaticModelComponent, manager, editor->selected);
		AnimatedModelComponent* am = OBJECT_GET_COMPONENT(AnimatedModelComponent, manager, editor->selected);
		if (t && (sm || am))
		{
			const Vec3 bmin = sm ? sm->static_model.bounds_min : am->animated_model.bounds_min;
			const Vec3 bmax = sm ? sm->static_model.bounds_max : am->animated_model.bounds_max;
			const TRS world = game_object_compute_global_transform(manager, editor->selected);
			const Vec3 local_center = vec3_scale(vec3_add(bmin, bmax), REAL_HALF);
			const Vec3 local_half = vec3_scale(vec3_sub(bmax, bmin), REAL_HALF);
			const Vec3 world_center = vec3_add(world.translation, quat_rotate_vec3(world.rotation, vec3_mul_componentwise(world.scale, local_center)));
			const Vec3 world_half = vec3_mul_componentwise(vec3_new(real_abs(world.scale.x), real_abs(world.scale.y), real_abs(world.scale.z)), local_half);
			debug_draw_box(debug_ctx, &(DebugDrawBox){
				.center = world_center,
				.orientation = world.rotation,
				.half_extents = vec3_add(world_half, vec3_new(REAL(0.25), REAL(0.25), REAL(0.25))),
				.color = sel_color,
				.draw_type = DEBUG_DRAW_TYPE_WIREFRAME,
				.shade = false,
			});
		}
	}

	// Always-on-top 3D transform gizmo
	const GizmoFrame frame = gizmo_build_frame(pos, rot, editor->gizmo_mode, editor->local_space, cam_pos, cam_fov);
	const GizmoHandle highlight = editor->drag.active ? editor->drag.handle : editor->hovered_handle;
	gizmo_draw(debug_ctx, editor->gizmo_mode, &frame, highlight);
}
