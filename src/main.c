
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>

#include "memory/allocator.h"
#include "app/app.h"
#include "threading/threading.h"
#include "timer.h"

// GPU_IMPLEMENTATION_<BACKEND> set up in build.sh	
#include "gpu/gpu.c"

#include "math/math_lib.h"

#include "stretchy_buffer.h"

#include "model/static_model.h"
#include "model/animated_model.h"
#include "game_object/game_object.h"
#include "uniforms.h"
#include "gui.h"
#include "debug_draw.h"
#include "task/task.h"
#include "string_type.h"

#include "truetype.h"

typedef struct AnimationUpdateTaskData
{
	AnimatedModel* animated_model;
	real delta_time;
	real global_animation_rate;
	sbuffer(AnimatedModelComponent*) components_to_update;
} AnimationUpdateTaskData;

void animation_update_task(void* in_arg)
{
	AnimationUpdateTaskData* task_data = (AnimationUpdateTaskData*) in_arg;
	AnimatedModel* animated_model = task_data->animated_model;
	const real delta_time = task_data->delta_time;
	const real global_animation_rate = task_data->global_animation_rate;

	for (i32 component_idx = 0; component_idx < sb_count(task_data->components_to_update); ++component_idx)
	{
		AnimatedModelComponent* animated_model_component = task_data->components_to_update[component_idx];	
		if (animated_model_component)
		{
			real anim_delta = real_mul(delta_time, real_mul(animated_model_component->animation_rate, global_animation_rate));
			animated_model_component->current_anim_time = real_add(animated_model_component->current_anim_time, anim_delta);
			if (real_gt(animated_model_component->current_anim_time, animated_model->baked_animation.end_time))
			{ 
				animated_model_component->current_anim_time = animated_model->baked_animation.start_time;
			}
			if (real_lt(animated_model_component->current_anim_time, animated_model->baked_animation.start_time))
			{ 
				animated_model_component->current_anim_time = animated_model->baked_animation.end_time;
			}
			animated_model_update_animation(
				animated_model, 
				animated_model_component->current_anim_time,
				animated_model_component->mapped_buffer_data
			);
		}
	}

	//FCS TODO: Tasks should have an arena that gets automatically freed so we don't have to manually manage this
	sb_free(task_data->components_to_update);
	FCS_MEM_FREE(task_data);
}

typedef struct Character
{
	GameObjectHandle root_object_handle;
	GameObjectHandle body_object_handle;
	GameObjectHandle head_object_handle;
	GameObjectHandle legs_object_handle;	
	GameObjectHandle left_arm_object_handle;
	GameObjectHandle right_arm_object_handle;
	GameObjectHandle camera_root_object_handle;
	GameObjectHandle camera_object_handle;

} Character;

// The mech's root is at its torso. Center the upright collider between its head and feet.
static Vec3 character_collider_center(TRS root)
{
	return vec3_add(root.translation, vec3_new(REAL_ZERO, real_mul(REAL(-4.5), root.scale.y), REAL_ZERO));
}

void character_create(GameObjectManager* game_object_manager_ptr, GpuDevice* in_gpu_device, Character* out_character)
{
	assert(out_character != NULL);

	const Vec3 character_root_position = vec3_new(REAL_INT(0), REAL_INT(75), REAL_INT(150));

	GameObjectHandle root_object_handle			= ADD_OBJECT(game_object_manager_ptr);
	GameObjectHandle body_object_handle			= ADD_OBJECT(game_object_manager_ptr);
	GameObjectHandle head_object_handle			= ADD_OBJECT(game_object_manager_ptr);
	GameObjectHandle legs_object_handle			= ADD_OBJECT(game_object_manager_ptr);	
	GameObjectHandle left_arm_object_handle		= ADD_OBJECT(game_object_manager_ptr);
	GameObjectHandle right_arm_object_handle	= ADD_OBJECT(game_object_manager_ptr);
	GameObjectHandle camera_root_object_handle	= ADD_OBJECT(game_object_manager_ptr);
	GameObjectHandle camera_object_handle		= ADD_OBJECT(game_object_manager_ptr);
	{	// Set up Main character hierarchy
		TransformComponent root_transform = {
			.trs = {
				.scale = vec3_new(REAL_INT(5), REAL_INT(5), REAL_INT(5)),
				.rotation = quat_identity,
				.translation = character_root_position,
			},
			.parent = {},
		};
		OBJECT_CREATE_COMPONENT(TransformComponent, game_object_manager_ptr, root_object_handle, root_transform);
		const Vec3 collider_half_extents = vec3_mul_componentwise(vec3_new(REAL(4.5), REAL_INT(8), REAL(4.5)), root_transform.trs.scale);
		const PhysicsBody collider = {
			.position = character_collider_center(root_transform.trs),
			.orientation = quat_identity,
			.shape = { .type = SHAPE_TYPE_BOX, .box = box_shape_create(collider_half_extents) },
			.inverse_mass = REAL_ZERO,
			.elasticity = REAL_ZERO,
			.friction = REAL(0.8),
		};
		OBJECT_CREATE_COMPONENT(PhysicsBodyComponent, game_object_manager_ptr, root_object_handle, &collider);

		PlayerControlComponent player_control = {
			.move_speed = REAL_INT(200),
		};
		OBJECT_CREATE_COMPONENT(PlayerControlComponent, game_object_manager_ptr, root_object_handle, player_control);

		StaticModel body_static_model;
		assert(static_model_load("data/meshes/StarterMech_Body.glb", in_gpu_device, &body_static_model));
		StaticModelComponent body_model_component_data = {.static_model = body_static_model, };
		OBJECT_CREATE_COMPONENT(StaticModelComponent, game_object_manager_ptr, body_object_handle, body_model_component_data);

		TransformComponent body_transform = {
			.trs = {
				.scale = vec3_one,
				.rotation = quat_identity,
				.translation = vec3_zero,
			},
			.parent = optional_init({
				.object_handle = root_object_handle,
				.name = optional_none(),	
			}),
		};
		OBJECT_CREATE_COMPONENT(TransformComponent, game_object_manager_ptr, body_object_handle, body_transform);

		StaticModel head_static_model;
		assert(static_model_load("data/meshes/StarterMech_Head.glb", in_gpu_device, &head_static_model));
		StaticModelComponent head_model_component_data = {.static_model = head_static_model, };
		OBJECT_CREATE_COMPONENT(StaticModelComponent, game_object_manager_ptr, head_object_handle, head_model_component_data);

		TransformComponent head_transform = {
			.trs = {
				.scale = vec3_one,
				.rotation = quat_identity,
				.translation = vec3_new(REAL_ZERO, REAL(2.5), REAL_ZERO),
			},
			.parent = optional_init({
				.object_handle = body_object_handle,
				.name = optional_none(),
			}),
		};
		OBJECT_CREATE_COMPONENT(TransformComponent, game_object_manager_ptr, head_object_handle, head_transform);

		StaticModel arm_static_model;
		assert(static_model_load("data/meshes/StarterMech_Arm.glb", in_gpu_device, &arm_static_model));
		StaticModelComponent arm_model_component_data = {.static_model = arm_static_model, };
		
		// Left Arm
		OBJECT_CREATE_COMPONENT(StaticModelComponent, game_object_manager_ptr, left_arm_object_handle, arm_model_component_data);

		TransformComponent left_arm_transform = {
			.trs = {
				.scale = vec3_one,
				.rotation = quat_identity,
				.translation = vec3_new(REAL(3.25), REAL_ZERO, REAL_ZERO),
			},
			.parent = optional_init({
				.object_handle = body_object_handle,
				.name = optional_none(),
			}),
		};
		OBJECT_CREATE_COMPONENT(TransformComponent, game_object_manager_ptr, left_arm_object_handle, left_arm_transform);

		// Right Arm
		OBJECT_CREATE_COMPONENT(StaticModelComponent, game_object_manager_ptr, right_arm_object_handle, arm_model_component_data);

		TransformComponent right_arm_transform = {
			.trs = {
				.scale = vec3_one,
				.rotation = quat_identity,
				.translation = vec3_new(REAL(-3.25), REAL_ZERO, REAL_ZERO),
			},
			.parent = optional_init({
				.object_handle = body_object_handle,
				.name = optional_none(),
			}),
		};
		OBJECT_CREATE_COMPONENT(TransformComponent, game_object_manager_ptr, right_arm_object_handle, right_arm_transform);

		StaticModel legs_static_model;
		assert(static_model_load("data/meshes/StarterMech_Legs.glb", in_gpu_device, &legs_static_model));
		StaticModelComponent legs_model_component_data = {.static_model = legs_static_model, };
		OBJECT_CREATE_COMPONENT(StaticModelComponent, game_object_manager_ptr, legs_object_handle, legs_model_component_data);

		TransformComponent legs_transform = {
			.trs = {
				.scale = vec3_one,
				.rotation = quat_identity,
				.translation = vec3_new(REAL_ZERO, REAL(-4.5), REAL_ZERO),
			},
			.parent = optional_init({
				.object_handle = body_object_handle,
				.ignore_rotation = true,
				.name = optional_none(),
			}),
		};
		OBJECT_CREATE_COMPONENT(TransformComponent, game_object_manager_ptr, legs_object_handle, legs_transform);

		TransformComponent cam_root_transform = {
			.trs = {
				.scale = vec3_one,
				.rotation = quat_new(vec3_new(REAL_ONE, REAL_ZERO, REAL_ZERO), degrees_to_radians(REAL_INT(-15))),
				.translation = character_root_position,
			},
		};
		OBJECT_CREATE_COMPONENT(TransformComponent, game_object_manager_ptr, camera_root_object_handle, cam_root_transform);

		// Camera Setup
		TransformComponent cam_transform = {
			.trs = {
				.scale = vec3_one,
				.rotation = quat_identity,
				.translation = vec3_new(REAL_ZERO, REAL_ZERO, REAL_INT(200)),
			},
			.parent = optional_init({
				.object_handle = camera_root_object_handle,
				.name = optional_none(),
			}),
		};
		OBJECT_CREATE_COMPONENT(TransformComponent, game_object_manager_ptr, camera_object_handle, cam_transform);
		CameraComponent cam_component_data = {
			.camera_up = vec3_new(REAL_ZERO, REAL_ONE, REAL_ZERO),
			.camera_forward = vec3_new(REAL_ZERO, REAL_ZERO, REAL_ONE),
			.fov = 60.0f,
		};
		OBJECT_CREATE_COMPONENT(CameraComponent, game_object_manager_ptr, camera_object_handle, cam_component_data);
	}

	//FCS TODO: Leaking the StaticModels by not adding them to this struct and cleaning them up later
	*out_character = (Character) {
		.root_object_handle	= root_object_handle,
		.body_object_handle	= body_object_handle,
		.head_object_handle = head_object_handle,
		.legs_object_handle = legs_object_handle,
		.left_arm_object_handle	= left_arm_object_handle,
		.right_arm_object_handle = right_arm_object_handle,
		.camera_root_object_handle = camera_root_object_handle,
		.camera_object_handle =	camera_object_handle,
	};
}

typedef struct CharacterUpdateData
{
	Character* character;

	Window* window;
	GameObjectManager* game_object_manager;

	real delta_time;
	Vec2 mouse_delta;

} CharacterUpdateData;

void camera_apply_rotation_clamped(Quat* q, real yaw_delta, real pitch_delta, real pitch_limit_degrees)
{
	real pitch_limit_rad = degrees_to_radians(pitch_limit_degrees);

    // Extract current pitch
    Vec3 forward = quat_rotate_vec3(*q, vec3_new(REAL_ZERO, REAL_ZERO, REAL_NEG_ONE)); // engine's forward
    real current_pitch = real_asin(real_clamp(forward.y, REAL_NEG_ONE, REAL_ONE)); // pitch relative to horizontal plane

    // Apply yaw freely around world up
    if (!real_nearly_zero(yaw_delta))
    {
        Quat q_yaw = quat_new(vec3_new(REAL_ZERO, REAL_ONE, REAL_ZERO), yaw_delta);
        *q = quat_mul(q_yaw, *q);
    }

	real allowed_delta = pitch_delta;

	// Clamp to upper limit
	if (real_gt(real_add(current_pitch, pitch_delta), pitch_limit_rad))
	{
		allowed_delta = real_sub(pitch_limit_rad, current_pitch);
	}

	// Clamp to lower limit
	if (real_lt(real_add(current_pitch, pitch_delta), real_neg(pitch_limit_rad)))
	{
		allowed_delta = real_sub(real_neg(pitch_limit_rad), current_pitch);
	}

	// Apply rotation if nonzero
	if (!real_nearly_zero(allowed_delta))
	{
		Vec3 right = quat_rotate_vec3(*q, vec3_new(REAL_ONE, REAL_ZERO, REAL_ZERO));
		Quat q_pitch = quat_new(right, allowed_delta);
		*q = quat_mul(q_pitch, *q);
	}
}

void character_update(CharacterUpdateData* in_update_data)
{
	Character* character = in_update_data->character;
	Window* window = in_update_data->window;
	GameObjectManager* game_object_manager = in_update_data->game_object_manager;
	real delta_time = in_update_data->delta_time;
	Vec2 mouse_delta = in_update_data->mouse_delta;

	{   // Player Movement
		CameraComponent* cam_component = OBJECT_GET_COMPONENT(CameraComponent, game_object_manager, character->camera_object_handle);
		assert(cam_component);
		TransformComponent* root_transform = OBJECT_GET_COMPONENT(TransformComponent, game_object_manager, character->root_object_handle);
		PlayerControlComponent* player_control = OBJECT_GET_COMPONENT(PlayerControlComponent, game_object_manager, character->root_object_handle);
		assert(root_transform && player_control);
		const Vec3 old_translation = root_transform->trs.translation; 
		Vec3 up_vec = vec3_new(REAL_ZERO, REAL_ONE, REAL_ZERO);
		Vec3 forward_vec = vec3_normalize(vec3_plane_projection(cam_component->camera_forward, vec3_new(REAL_ZERO, REAL_ONE, REAL_ZERO)));
		Vec3 right_vec = vec3_cross(up_vec, forward_vec);

		Vec3 move_vec = vec3_zero;
		if (window_input_pressed(window, 'W'))
		{
			move_vec = vec3_add(move_vec, vec3_scale(forward_vec, player_control->move_speed));
		}
		if (window_input_pressed(window, 'S'))
		{
			move_vec = vec3_add(move_vec, vec3_scale(forward_vec, real_neg(player_control->move_speed)));
		}
		if (window_input_pressed(window, 'A'))
		{
			move_vec = vec3_add(move_vec, vec3_scale(right_vec, player_control->move_speed));
		}
		if (window_input_pressed(window, 'D'))
		{
			move_vec = vec3_add(move_vec, vec3_scale(right_vec, real_neg(player_control->move_speed)));
		}
		if (window_input_pressed(window, 'E') || window_input_pressed(window, KEY_SPACE))
		{
			move_vec = vec3_add(move_vec, vec3_scale(up_vec, player_control->move_speed));
		}
		if (window_input_pressed(window, 'Q'))
		{
			move_vec = vec3_add(move_vec, vec3_scale(up_vec, real_neg(player_control->move_speed)));
		}

		if (window_input_pressed(window, KEY_SHIFT))
		{
			move_vec = vec3_scale(move_vec, REAL(2.5));
		}

		// Finally scale everything by delta time
		move_vec = vec3_scale(move_vec, delta_time);

		{
			const real body_rot_lerp_speed = real_mul_i32(delta_time, 10);

			root_transform->trs.translation = vec3_add(old_translation, move_vec);
			Quat old_body_rotation = root_transform->trs.rotation;
			Quat new_body_rotation = mat4_to_quat(mat4_from_axes(forward_vec, up_vec));
			root_transform->trs.rotation = quat_slerp(body_rot_lerp_speed, old_body_rotation, new_body_rotation);
		}

		TransformComponent* cam_root_transform = OBJECT_GET_COMPONENT(TransformComponent, game_object_manager, character->camera_root_object_handle);
		assert(cam_root_transform);

		//FCS TODO: Lerp for lazy cam
		cam_root_transform->trs.translation = root_transform->trs.translation;

		TransformComponent* legs_transform = OBJECT_GET_COMPONENT(TransformComponent, game_object_manager, character->legs_object_handle);
		assert(legs_transform);


		if (!vec3_nearly_equal(vec3_zero, move_vec)) 
		{
			const Vec3 legs_up = vec3_new(REAL_ZERO, REAL_ONE, REAL_ZERO);
			const real legs_up_dot_move_vec = real_abs(vec3_dot(legs_up, vec3_normalize(move_vec)));
			if (!real_nearly_equal(legs_up_dot_move_vec, REAL_ONE))
			{
				const real legs_rot_lerp_speed = real_mul_i32(delta_time, 10);
				const Quat old_rotation = legs_transform->trs.rotation;
				const Quat desired_rotation = mat4_to_quat(mat4_from_axes(vec3_normalize(move_vec), legs_up));
				legs_transform->trs.rotation = quat_slerp(legs_rot_lerp_speed, old_rotation, desired_rotation);
			}
		}
	}

	{	// Camera Control
		// currently assumes cam root has no parent (we manually move it into place)
		TransformComponent* cam_root_transform = OBJECT_GET_COMPONENT(TransformComponent, game_object_manager, character->camera_root_object_handle);
		assert(cam_root_transform);

		const real cam_rotation_speed = REAL_ONE;

		if (!real_nearly_zero(mouse_delta.x) || !real_nearly_zero(mouse_delta.y))
		{
			const Vec2 camera_move_speed = vec2_scale(mouse_delta, real_neg(real_mul(cam_rotation_speed, delta_time)));

			camera_apply_rotation_clamped(
				&cam_root_transform->trs.rotation, 
				camera_move_speed.x,
				camera_move_speed.y,
				REAL_INT(80)
			);
		}
	}
}

// FCS TODO:
// need to n-buffer resources for frames in flight... (joint matrices still left to do)

static void spawn_box_chain(GameObjectManager* manager, Vec3 origin, bool lock_orientation)
{
	const GpuVec3 colors[] = {
		{0, 0, 1},
		{1, 0, 1},
		{0, 1, 1},
		{1, 1, 0},
	};
	const Shape shape = {.type = SHAPE_TYPE_BOX, .box = box_shape_create(vec3_new(REAL_INT(5), REAL_INT(5), REAL_INT(5)))};
	PhysicsScene* scene = &manager->physics_scene;
	PhysicsBody* links[ARRAY_COUNT(colors)];
	for (i32 i = 0; i < ARRAY_COUNT(colors); ++i)
	{
		links[i] = game_object_spawn_physics_body(manager, &(PhysicsBody){
			.position = vec3_add(origin, vec3_new(REAL_INT(20 * i), REAL_ZERO, REAL_ZERO)),
			.orientation = quat_identity,
			.shape = shape,
			.inverse_mass = i == 0 ? REAL_ZERO : REAL_ONE,
			.elasticity = REAL_ONE,
			.friction = REAL_HALF,
			.debug_color = lock_orientation ? (GpuVec3){1, 0.5f, 0.1f} : colors[i],
		});
	}

	const i32 first_distance_link = lock_orientation ? 2 : 1;
	for (i32 i = first_distance_link; i < ARRAY_COUNT(links); ++i)
	{
		PhysicsBody* previous = links[i - 1];
		PhysicsBody* link = links[i];
		const Vec3 pivot = previous->position;
		PhysicsConstraint distance = physics_constraint_distance_init(scene);
		distance.body_a = previous;
		distance.body_b = link;
		distance.anchor_a = physics_body_world_to_local_space(previous, pivot);
		distance.anchor_b = physics_body_world_to_local_space(link, pivot);
		physics_scene_add_constraint(scene, &distance);
		if (lock_orientation)
		{
			PhysicsConstraint lock = physics_constraint_orientation_init(previous, link);
			physics_scene_add_constraint(scene, &lock);
		}
	}

	// Solve the root stop after the outer links have loaded it on each pass.
	if (lock_orientation)
	{
		PhysicsConstraint hinge = physics_constraint_limited_hinge_init(links[0], links[1],
			origin, vec3_new(REAL_ZERO, REAL_ZERO, REAL_ONE), degrees_to_radians(REAL_INT(-75)), degrees_to_radians(REAL_INT(45)));
		physics_scene_add_constraint(scene, &hinge);
	}
}

static void spawn_shoulder_demo(GameObjectManager* manager)
{
	const Vec3 pivot = vec3_new(REAL_INT(180), REAL_INT(120), REAL_ZERO);
	PhysicsBody* mount = game_object_spawn_physics_body(manager, &(PhysicsBody){
		.position = pivot, .orientation = quat_identity,
		.shape = {.type = SHAPE_TYPE_BOX, .box = box_shape_create(vec3_new(REAL_INT(3), REAL_INT(3), REAL_INT(3)))},
		.debug_color = (GpuVec3){0.15f, 0.65f, 0.55f},
	});
	const Vec3 arm_offset = vec3_new(REAL_INT(16), REAL_ZERO, REAL_ZERO);
	const Vec3 spin = vec3_new(REAL_ZERO, REAL(1.5), REAL_ZERO);
	PhysicsBody* arm = game_object_spawn_physics_body(manager, &(PhysicsBody){
		.position = vec3_add(pivot, arm_offset), .orientation = quat_identity,
		.linear_velocity = vec3_cross(spin, arm_offset), .angular_velocity = spin,
		.inverse_mass = REAL_ONE, .friction = REAL_HALF,
		.shape = {.type = SHAPE_TYPE_BOX, .box = box_shape_create(vec3_new(REAL_INT(9), REAL_INT(3), REAL_INT(3)))},
		.debug_color = (GpuVec3){0.25f, 1, 0.8f},
	});
	PhysicsConstraint shoulder = physics_constraint_limited_cv_init(mount, arm, pivot,
		vec3_new(REAL_ONE, REAL_ZERO, REAL_ZERO), vec3_new(REAL_ZERO, REAL_ONE, REAL_ZERO),
		vec2_new(degrees_to_radians(REAL_INT(35)), degrees_to_radians(REAL_INT(60))));
	physics_scene_add_constraint(&manager->physics_scene, &shoulder);
}

static PhysicsBody* spawn_ragdoll_box(GameObjectManager* manager, Vec3 center, Quat orientation,
	Vec3 half_extents, real inverse_mass, GpuVec3 color)
{
	return game_object_spawn_physics_body(manager, &(PhysicsBody){
		.position = center, .orientation = orientation,
		.shape = {.type = SHAPE_TYPE_BOX, .box = box_shape_create(half_extents)},
		.inverse_mass = inverse_mass, .friction = REAL(0.8), .debug_color = color,
	});
}

static void spawn_ragdoll_demo(GameObjectManager* manager, Vec3 origin)
{
	PhysicsScene* scene = &manager->physics_scene;
	// Tilt the whole starting pose so one foot hits first and the joints take a load.
	const Quat pose = quat_new(vec3_new(REAL_ONE, REAL_ZERO, REAL(0.4)), degrees_to_radians(REAL_INT(18)));
	const Vec3 across = quat_rotate_vec3(pose, vec3_new(REAL_ONE, REAL_ZERO, REAL_ZERO));
	const Vec3 up = quat_rotate_vec3(pose, vec3_new(REAL_ZERO, REAL_ONE, REAL_ZERO));
	PhysicsBody* torso = spawn_ragdoll_box(manager, origin, pose,
		vec3_new(REAL_INT(10), REAL_INT(16), REAL_INT(6)), REAL_HALF, (GpuVec3){0.55f, 0.28f, 0.85f});
	PhysicsBody* head = spawn_ragdoll_box(manager,
		physics_body_local_to_world_space(torso, vec3_new(REAL_ZERO, REAL_INT(27), REAL_ZERO)), pose,
		vec3_new(REAL(6.8), REAL(6.8), REAL(6.8)), REAL_TWO, (GpuVec3){1, 0.82f, 0.57f});
	const Vec3 neck_pivot = physics_body_local_to_world_space(torso, vec3_new(REAL_ZERO, REAL_INT(19), REAL_ZERO));
	PhysicsConstraint neck = physics_constraint_limited_hinge_init(torso, head, neck_pivot, across,
		degrees_to_radians(REAL_INT(-30)), degrees_to_radians(REAL_INT(30)));
	physics_scene_add_constraint(scene, &neck);

	for (i32 side = -1; side <= 1; side += 2)
	{
		PhysicsBody* upper_arm = spawn_ragdoll_box(manager,
			physics_body_local_to_world_space(torso, vec3_new(REAL_INT(side * 21), REAL_INT(10), REAL_ZERO)), pose,
			vec3_new(REAL_INT(6), REAL(3.6), REAL(3.6)), REAL(1.8), (GpuVec3){0.78f, 0.56f, 1});
		PhysicsBody* forearm = spawn_ragdoll_box(manager,
			physics_body_local_to_world_space(torso, vec3_new(REAL_INT(side * 35), REAL_INT(10), REAL_ZERO)), pose,
			vec3_new(REAL_INT(6), REAL(3.6), REAL(3.6)), REAL(2.25), (GpuVec3){0.88f, 0.72f, 1});
		const Vec3 shoulder_pivot = physics_body_local_to_world_space(torso, vec3_new(real_mul_i32(REAL(13.6), side), REAL_INT(10), REAL_ZERO));
		PhysicsConstraint shoulder = physics_constraint_limited_cv_init(torso, upper_arm, shoulder_pivot,
			vec3_scale(across, REAL_INT(side)), up, vec2_new(degrees_to_radians(REAL_INT(55)), degrees_to_radians(REAL_INT(70))));
		physics_scene_add_constraint(scene, &shoulder);

		// Put the elbow on the front edge so the forearm can fold forward past 90 degrees.
		const Vec3 elbow_pivot = physics_body_local_to_world_space(torso, vec3_new(REAL_INT(side * 28), REAL_INT(10), REAL(3.6)));
		PhysicsConstraint elbow = physics_constraint_limited_hinge_init(upper_arm, forearm,
			elbow_pivot, vec3_scale(up, REAL_INT(-side)), REAL_ZERO, degrees_to_radians(REAL_INT(135)));
		physics_scene_add_constraint(scene, &elbow);

		const real leg_x = real_mul_i32(REAL(6.6), side);
		PhysicsBody* thigh = spawn_ragdoll_box(manager,
			physics_body_local_to_world_space(torso, vec3_new(leg_x, REAL(-29.5), REAL_ZERO)), pose,
			vec3_new(REAL_INT(4), REAL(7.5), REAL_INT(4)), REAL(1.8), (GpuVec3){0.37f, 0.4f, 0.83f});
		PhysicsBody* shin = spawn_ragdoll_box(manager,
			physics_body_local_to_world_space(torso, vec3_new(leg_x, REAL(-46.5), REAL_ZERO)), pose,
			vec3_new(REAL_INT(4), REAL(7.5), REAL_INT(4)), REAL(2.25), (GpuVec3){0.52f, 0.57f, 0.94f});
		const Vec3 hip_pivot = physics_body_local_to_world_space(torso, vec3_new(leg_x, REAL_INT(-19), REAL_ZERO));
		PhysicsConstraint hip = physics_constraint_limited_hinge_init(torso, thigh, hip_pivot, across,
			degrees_to_radians(REAL_INT(-55)), degrees_to_radians(REAL_INT(40)));
		physics_scene_add_constraint(scene, &hip);
		const Vec3 knee_pivot = physics_body_local_to_world_space(torso, vec3_new(leg_x, REAL_INT(-38), REAL_INT(-4)));
		PhysicsConstraint knee = physics_constraint_limited_hinge_init(thigh, shin,
			knee_pivot, across, REAL_ZERO, degrees_to_radians(REAL_INT(125)));
		physics_scene_add_constraint(scene, &knee);
	}
}

static void spawn_motor_demo(GameObjectManager* manager, Vec3 base)
{
	const Vec3 axle = vec3_add(base, vec3_new(REAL_ZERO, REAL_INT(27), REAL_INT(5)));
	PhysicsBody* stand = game_object_spawn_physics_body(manager, &(PhysicsBody){
		.position = vec3_add(base, vec3_new(REAL_ZERO, REAL_INT(14), REAL_ZERO)), .orientation = quat_identity,
		.shape = {.type = SHAPE_TYPE_BOX, .box = box_shape_create(vec3_new(REAL_INT(3), REAL_INT(14), REAL_INT(2)))},
		.debug_color = (GpuVec3){0.3f, 0.35f, 0.4f},
	});
	// The offset center of mass loads the motor even after the ball leaves the paddle.
	PhysicsBody* paddle = game_object_spawn_physics_body(manager, &(PhysicsBody){
		.position = vec3_add(axle, vec3_new(REAL_INT(4), REAL_ZERO, REAL_ZERO)), .orientation = quat_identity,
		.shape = {.type = SHAPE_TYPE_BOX, .box = box_shape_create(vec3_new(REAL_INT(16), REAL_INT(2), REAL_INT(2)))},
		.inverse_mass = REAL(0.2), .elasticity = REAL(0.2), .friction = REAL(0.6),
		.debug_color = (GpuVec3){0.95f, 0.25f, 0.1f},
	});
	PhysicsConstraint motor = physics_constraint_motor_init(stand, paddle, axle, vec3_new(REAL_ZERO, REAL_ZERO, REAL_ONE), REAL_TWO);
	physics_scene_add_constraint(&manager->physics_scene, &motor);
	game_object_spawn_physics_body(manager, &(PhysicsBody){
		.position = vec3_add(axle, vec3_new(REAL_INT(12), REAL_INT(14), REAL_ZERO)), .orientation = quat_identity,
		.shape = {.type = SHAPE_TYPE_SPHERE, .sphere = {.radius = REAL_INT(3)}},
		.inverse_mass = REAL_ONE, .elasticity = REAL_HALF, .friction = REAL(0.6),
		.debug_color = (GpuVec3){1, 0.85f, 0.2f},
	});
}

static void spawn_platform_demo(GameObjectManager* manager, Vec3 start)
{
	game_object_spawn_physics_body(manager, &(PhysicsBody){
		.position = start, .orientation = quat_identity,
		.shape = {.type = SHAPE_TYPE_BOX, .box = box_shape_create(vec3_new(REAL_INT(14), REAL_INT(2), REAL_INT(10)))},
		.inverse_mass = REAL_ZERO, .friction = REAL_ONE,
		.mover = {.travel = vec3_new(REAL_INT(32), REAL_ZERO, REAL_ZERO), .period = REAL_INT(10)},
		.debug_color = (GpuVec3){0.15f, 0.42f, 0.85f},
	});
	game_object_spawn_physics_body(manager, &(PhysicsBody){
		.position = vec3_add(start, vec3_new(REAL_ZERO, REAL_INT(5), REAL_ZERO)), .orientation = quat_identity,
		.shape = {.type = SHAPE_TYPE_BOX, .box = box_shape_create(vec3_new(REAL_INT(4), REAL_INT(3), REAL_INT(4)))},
		.inverse_mass = REAL_ONE, .friction = REAL(0.95),
		.debug_color = (GpuVec3){0.95f, 0.65f, 0.2f},
	});
}

int main()
{
	// Init multithreaded task system
	TaskSystem task_system;
	task_system_init(&task_system);

	// Create our window	
	String window_title = string_new("C Game (");
	string_append(&window_title, gpu_get_api_name());
	string_append(&window_title, ")");

	i32 window_width = 1280;
	i32 window_height = 720;
    Window window = window_create(window_title.data, window_width, window_height);

	string_free(&window_title);

	GpuDevice gpu_device;
	gpu_create_device(&window, &gpu_device);
	const u32 swapchain_count = gpu_get_swapchain_count(&gpu_device);

	// Game objects and physics
	GameObjectManager game_object_manager = {};
	GameObjectManager* game_object_manager_ptr = &game_object_manager;
	game_object_manager_init(game_object_manager_ptr);

	PhysicsScene* physics_scene = &game_object_manager.physics_scene;

	{	// Add lots of bodies
		const i32 sqrt_iter_count = 3;
		for (i32 x = 0; x < sqrt_iter_count; ++x)
		{
			for (i32 z = 0; z < sqrt_iter_count; ++z)
			{
				const real spacing = REAL_INT(50);
				const real pos_x = real_mul_i32(spacing, x - sqrt_iter_count/4); 
				const real pos_z = real_mul_i32(spacing, z - sqrt_iter_count/4);

				{	// Spheres

					const real radius = REAL_INT(5);
					game_object_spawn_physics_body(game_object_manager_ptr, &(PhysicsBody) {
						.position = vec3_new(pos_x, REAL_INT(50), pos_z),
						.orientation = quat_identity,
						.linear_velocity = vec3_zero,
						.shape = {
							.type = SHAPE_TYPE_SPHERE,
							.sphere = {
								.radius = radius,
							},
						},
						.inverse_mass = REAL_ONE,
						.elasticity = REAL_HALF,
						.friction = REAL_HALF,
						.debug_color = (GpuVec3){1, 1, 0},
					});
				}

				{	// Boxes	
					const real w = REAL_INT(5);
					const real h = REAL_INT(5);
					const real d = REAL_INT(5);

					game_object_spawn_physics_body(game_object_manager_ptr, &(PhysicsBody) {
						.position = vec3_new(pos_x, REAL_INT(60), pos_z),
						.orientation = quat_identity,
						.linear_velocity = vec3_zero,
						.shape = {
							.type = SHAPE_TYPE_BOX,
							.box = box_shape_create(vec3_new(w,h,d)),
						},
						.inverse_mass = REAL_ONE,
						.elasticity = REAL(0.25),
						.friction = REAL_HALF,
						.debug_color = (GpuVec3){1, 1, 0},
					});
				}
			}
		}
	}

	{
		game_object_spawn_physics_body(game_object_manager_ptr, &(PhysicsBody) {
			.position = vec3_new(REAL_ZERO, REAL_INT(20), REAL_ZERO),
			.orientation = quat_identity,
			.linear_velocity = vec3_zero,
			.shape = {
				.type = SHAPE_TYPE_BOX,
				.box = box_shape_create(vec3_new(REAL_INT(5), REAL_INT(5), REAL_INT(5))),
			},
			.inverse_mass = REAL_ONE,
			.elasticity = REAL_ONE,
			.friction = REAL_HALF,
			.debug_color = (GpuVec3){1, 0, 0},
		});

		// Floor
		game_object_spawn_physics_body(game_object_manager_ptr, &(PhysicsBody) {
			.position = vec3_new(REAL_ZERO, REAL_INT(-50), REAL_ZERO),
			.orientation = quat_identity,
			.linear_velocity = vec3_zero,
			.shape = {
				.type = SHAPE_TYPE_BOX,
				.box = box_shape_create(vec3_new(REAL_INT(1000), REAL_INT(50), REAL_INT(1000))),
			},
			.inverse_mass = REAL_ZERO,
			.elasticity = REAL_ONE,
			.friction = REAL_HALF,
			.debug_color = (GpuVec3){0, 1, 0},
		});

		// Freestanding box stack beside the drop grid.
		const i32 boxes_per_side = 4;
		const real box_half_size = REAL_INT(5);
		const real box_clearance = REAL(0.005);
		const real box_spacing = real_add(real_double(box_half_size), box_clearance);
		const real center_offset = real_half(real_mul_i32(box_spacing, boxes_per_side - 1));
		const Shape stack_box = {
			.type = SHAPE_TYPE_BOX,
			.box = box_shape_create(vec3_new(box_half_size, box_half_size, box_half_size)),
		};
		for (i32 level = 0; level < boxes_per_side; ++level)
		{
			const real height = real_add(box_half_size, real_mul_i32(box_spacing, level));
			for (i32 x = 0; x < boxes_per_side; ++x)
			{
				const real pos_x = real_add(real_sub(REAL_INT(-40), center_offset), real_mul_i32(box_spacing, x));
				for (i32 z = 0; z < boxes_per_side; ++z)
				{
					const real pos_z = real_add(real_sub(REAL_INT(35), center_offset), real_mul_i32(box_spacing, z));
					const bool blue = (x + level + z) % 2 == 0;
					game_object_spawn_physics_body(game_object_manager_ptr, &(PhysicsBody) {
						.position = vec3_new(pos_x, height, pos_z),
						.orientation = quat_identity,
						.shape = stack_box,
						.inverse_mass = REAL_ONE,
						.elasticity = REAL_ZERO,
						.friction = REAL(0.8),
						.debug_color = blue ? (GpuVec3){0.2f, 0.55f, 1} : (GpuVec3){1, 0.55f, 0.15f},
					});
				}
			}
		}

		spawn_box_chain(game_object_manager_ptr, vec3_new(REAL_ZERO, REAL_INT(120), REAL_ZERO), false);
		spawn_box_chain(game_object_manager_ptr, vec3_new(REAL_INT(90), REAL_INT(120), REAL_ZERO), true);
		spawn_shoulder_demo(game_object_manager_ptr);
		spawn_ragdoll_demo(game_object_manager_ptr, vec3_new(REAL_INT(250), REAL_INT(62), REAL_ZERO));
		spawn_motor_demo(game_object_manager_ptr, vec3_new(REAL_INT(345), REAL_ZERO, REAL_ZERO));
		spawn_platform_demo(game_object_manager_ptr, vec3_new(REAL_INT(420), REAL_INT(9), REAL_ZERO));

		{
			// side length s
			const real s = REAL_INT(15);
			const real a = real_div(s, real_double(real_sqrt(REAL_TWO)));
			const real half_s = real_half(s);
			const Vec3 tetrahedron_points[] = 
			{
				vec3_new( half_s,          REAL_ZERO, real_neg(a)),
				vec3_new( real_neg(half_s), REAL_ZERO, real_neg(a)),
				vec3_new( REAL_ZERO,      half_s,     a),
				vec3_new( REAL_ZERO,      real_neg(half_s), a)
			};

			game_object_spawn_physics_body(game_object_manager_ptr, &(PhysicsBody) {
				.position = vec3_new(REAL_ZERO, REAL_INT(5), REAL_ZERO),
				.orientation = quat_identity,
				.linear_velocity = vec3_zero,
				.shape = {
					.type = SHAPE_TYPE_CONVEX,
					.convex = convex_shape_create(
						tetrahedron_points, 
						ARRAY_COUNT(tetrahedron_points)
					),
				},
				.inverse_mass = REAL_ONE,
				.elasticity = REAL(0.75),
				.friction = REAL_HALF,
				.debug_color = (GpuVec3){0, 1, 1},
			});

			const real w = REAL_INT(5);
			const real h = REAL_INT(5);
			const real d = REAL_INT(5);
			const Vec3 box_points[] =
			{
				vec3_new(real_neg(w), real_neg(h), d),
				vec3_new(w,            real_neg(h), d),
				vec3_new(real_neg(w), h,            d),
				vec3_new(w,            h,            d),

				vec3_new(real_neg(w), real_neg(h), real_neg(d)),
				vec3_new(w,            real_neg(h), real_neg(d)),
				vec3_new(real_neg(w), h,            real_neg(d)),
				vec3_new(w,            h,            real_neg(d)),
			};

			game_object_spawn_physics_body(game_object_manager_ptr, &(PhysicsBody) {
				.position = vec3_new(REAL_INT(-50), REAL_INT(50), REAL_ZERO),
				.orientation = quat_identity,
				.linear_velocity = vec3_zero,
				.shape = {
					.type = SHAPE_TYPE_CONVEX,
					.convex = convex_shape_create(
						box_points, 
						ARRAY_COUNT(box_points)
					),
				},
				.inverse_mass = REAL_ONE,
				.elasticity = REAL_ONE,
				.friction = REAL_HALF,
				.debug_color = (GpuVec3){0, 1, 1},
			});
		}
	}

	Character character;
	character_create(game_object_manager_ptr, &gpu_device, &character);

	// Set up Static Model
	StaticModel static_model;
	if (!static_model_load("data/meshes/Monkey.glb", &gpu_device, &static_model))
	{
		printf("Failed to Load Static Model\n");
		return 1;
	}

	// Set up Animated Model 
	AnimatedModel animated_model;
	if (!animated_model_load("data/meshes/cesium_man.glb", &gpu_device, &animated_model))
	//if (!animated_model_load("data/meshes/blender_simple.glb", &gpu_device, &animated_model))
	//if (!animated_model_load("data/meshes/running.glb", &gpu_device, &animated_model))
	{
		printf("Failed to Load Animated Model\n");
		return 1;
	}
	
	// Generate some random animated + static meshes
	const i32 objects_to_create = 1000;
	for (i32 i = 0; i < objects_to_create; ++i)
	{
		GameObjectHandle new_object_handle = ADD_OBJECT(game_object_manager_ptr);

		const bool create_animated_model = true; //(i % 2) != 0;
		if (create_animated_model)
		{
			GpuBufferCreateInfo joints_buffer_create_info = {
				.usage = GPU_BUFFER_USAGE_STORAGE_BUFFER,
				.is_cpu_visible = true,
				.size = animated_model.joints_buffer_size,
				.data = NULL,
			};
			GpuBuffer joint_matrices_buffer;
			gpu_create_buffer(&gpu_device, &joints_buffer_create_info, &joint_matrices_buffer);

			AnimatedModelComponent animated_model_component_data = {
				.animated_model = animated_model,
				.joint_matrices_buffer = joint_matrices_buffer,
				.mapped_buffer_data = gpu_map_buffer(&gpu_device, &joint_matrices_buffer),
				.animation_rate = rand_real(REAL(0.0001), REAL_INT(5)),
			};
			OBJECT_CREATE_COMPONENT(AnimatedModelComponent, game_object_manager_ptr, new_object_handle, animated_model_component_data);
		}
		else
		{
			StaticModelComponent static_model_component_data = {
				.static_model = static_model,
			};
			OBJECT_CREATE_COMPONENT(StaticModelComponent, game_object_manager_ptr, new_object_handle, static_model_component_data);
		}

		const real spawn_scale = create_animated_model ? real_from_ratio(objects_to_create, 25) : real_from_ratio(objects_to_create, 100);
		const Vec3 scale = vec3_new(spawn_scale, spawn_scale, spawn_scale);
		
		const real spawn_span = real_from_ratio(objects_to_create, 2);
		Vec3 translation = vec3_new(
			rand_real(real_neg(spawn_span), spawn_span),
			real_add(rand_real(real_neg(spawn_span), spawn_span), REAL_INT(500)),
			rand_real(real_neg(spawn_span), spawn_span)
		);

		translation = vec3_add(translation, vec3_new(REAL_ZERO, REAL_ZERO, real_neg(real_double(spawn_span))));

		const Quat rotation	=	create_animated_model 
							?	quat_identity
							:	quat_new(
									vec3_normalize(vec3_new(
										rand_real(REAL_NEG_ONE, REAL_ONE),
										rand_real(REAL_NEG_ONE, REAL_ONE),
										rand_real(REAL_NEG_ONE, REAL_ONE)
									)), 
									degrees_to_radians(rand_real(REAL_INT(-180), REAL_INT(180)))
								);

		TransformComponent t = {
			.trs = {
				.scale = scale,
				.rotation = rotation,
				.translation = translation, 
			},
			.parent = {},
		};


		OBJECT_CREATE_COMPONENT(TransformComponent, game_object_manager_ptr, new_object_handle, t);
	}

	// Create Per Object Bind Group Layout at set index 1
	GpuBindGroupLayoutCreateInfo per_object_bind_group_layout_create_info = {
		.index = 1,
		.num_bindings = 6,
		.bindings = (GpuResourceBinding[6]){
			{
				.type = GPU_BINDING_TYPE_BUFFER,
				.shader_stages = GPU_SHADER_STAGE_VERTEX,	
			},
			{
				.type = GPU_BINDING_TYPE_BUFFER,
				.shader_stages = GPU_SHADER_STAGE_VERTEX,	
			},
			{
				.type = GPU_BINDING_TYPE_BUFFER,
				.shader_stages = GPU_SHADER_STAGE_VERTEX,	
			},
			{
				.type = GPU_BINDING_TYPE_BUFFER,
				.shader_stages = GPU_SHADER_STAGE_VERTEX,	
			},
			{
				.type = GPU_BINDING_TYPE_BUFFER,
				.shader_stages = GPU_SHADER_STAGE_VERTEX,	
			},
			{
				.type = GPU_BINDING_TYPE_BUFFER,
				.shader_stages = GPU_SHADER_STAGE_VERTEX,	
			},
		},
	};
	GpuBindGroupLayout per_object_bind_group_layout;
	gpu_create_bind_group_layout(&gpu_device, &per_object_bind_group_layout_create_info, &per_object_bind_group_layout);

	// Finally set up our render data for all game objects...
	for (i64 obj_idx = 0; obj_idx < sb_count(game_object_manager.game_object_array); ++obj_idx)
	{
		GameObjectHandle object_handle = {.idx = obj_idx, };
		if (!OBJECT_IS_VALID(&game_object_manager, object_handle)) 
		{
			continue;
		}

		game_object_render_data_setup(
			&game_object_manager, 
			&gpu_device, 
			object_handle, 
			&per_object_bind_group_layout
		);
	}

	GpuShaderCreateInfo vertex_shader_create_info = {
		.filename = "bin/shaders/mesh_render.vert",
	};
	GpuShader geometry_vertex_shader;
	gpu_create_shader(&gpu_device, &vertex_shader_create_info, &geometry_vertex_shader);

	GpuShaderCreateInfo fragment_shader_create_info = {
		.filename = "bin/shaders/mesh_render.frag",
	};
	GpuShader geometry_fragment_shader;
	gpu_create_shader(&gpu_device, &fragment_shader_create_info, &geometry_fragment_shader);

	GlobalUniformStruct global_uniform_data = {
		.view = gpu_mat4(mat4_identity),
		.projection = gpu_mat4(mat4_identity),
		.eye = {0},
	};
	
	GpuBufferCreateInfo global_uniform_buffer_create_info = {
		.usage = GPU_BUFFER_USAGE_STORAGE_BUFFER,
		.is_cpu_visible = true,
		.size = sizeof(GlobalUniformStruct),
		.data = NULL,
	};

	// Create Bind Group Layout
	GpuBindGroupLayoutCreateInfo global_bind_group_layout_create_info = {
		.index = 0,
		.num_bindings = 1,
		.bindings = (GpuResourceBinding[1]){
			{
				.type = GPU_BINDING_TYPE_BUFFER,
				.shader_stages = GPU_SHADER_STAGE_VERTEX | GPU_SHADER_STAGE_FRAGMENT,	
			},
		},
	};
	GpuBindGroupLayout global_bind_group_layout;
	gpu_create_bind_group_layout(&gpu_device, &global_bind_group_layout_create_info, &global_bind_group_layout);

	// Create Global Bind Group
	GpuBindGroupCreateInfo global_bind_group_create_info = {
		.layout = &global_bind_group_layout,
	};

	GpuBuffer global_uniform_buffers[swapchain_count];
	GpuBindGroup global_bind_groups[swapchain_count];
	for (i32 global_uniform_idx = 0; global_uniform_idx < swapchain_count; ++global_uniform_idx)
	{
		gpu_create_buffer(&gpu_device, &global_uniform_buffer_create_info, &global_uniform_buffers[global_uniform_idx]);
		gpu_create_bind_group(&gpu_device, &global_bind_group_create_info, &global_bind_groups[global_uniform_idx]);

		//  Write updates to our global bind group
		const GpuBindGroupUpdateInfo global_bind_group_update_info = {
			.bind_group = &global_bind_groups[global_uniform_idx],
			.num_writes = 1,
			.writes = (GpuResourceWrite[1]){
				{
					.binding_index = 0,
					.type = GPU_BINDING_TYPE_BUFFER,
					.buffer_binding = {
						.buffer = &global_uniform_buffers[global_uniform_idx],
					},
				},
			},
		};
		gpu_update_bind_group(&gpu_device, &global_bind_group_update_info);
	}

	GpuBindGroupLayout* geometry_pipeline_bind_group_layouts[] = { &global_bind_group_layout, &per_object_bind_group_layout };

	GpuRenderPipelineCreateInfo geometry_render_pipeline_create_info = {
		.vertex_shader = &geometry_vertex_shader,
		.fragment_shader = &geometry_fragment_shader,
		.num_bind_group_layouts = ARRAY_COUNT(geometry_pipeline_bind_group_layouts),
		.bind_group_layouts = geometry_pipeline_bind_group_layouts,
		.depth_test_enabled = true,
	};
	GpuRenderPipeline geometry_render_pipeline;
	gpu_create_render_pipeline(&gpu_device, &geometry_render_pipeline_create_info, &geometry_render_pipeline);

	// Depth must match the backbuffer, which is in pixels rather than window points
	i32 framebuffer_width = 0;
	i32 framebuffer_height = 0;
	window_get_framebuffer_dimensions(&window, &framebuffer_width, &framebuffer_height);

	GpuTextureCreateInfo depth_texture_create_info = {
		.format = GPU_FORMAT_D32_SFLOAT,	
		.extent = {
			.width = framebuffer_width,
			.height = framebuffer_height,
			.depth = 1,
		},
		.usage = GPU_TEXTURE_USAGE_DEPTH_STENCIL_ATTACHMENT,
	};
	GpuTexture depth_texture;
	gpu_create_texture(&gpu_device, &depth_texture_create_info, &depth_texture);

	// FCS TODO: move gui.h into gui/ add gui_render.h to that directory for all gui-rendering code
    // BEGIN GUI SETUP
    GuiContext gui_context;
    gui_init(&gui_context);

	// Gui Vertex Buffer
    size_t max_gui_vertices_size = sizeof(GuiVert) * 10000;
	GpuBufferCreateInfo gui_vertex_buffer_create_info = {
		.usage = GPU_BUFFER_USAGE_STORAGE_BUFFER,
		.is_cpu_visible = true,
		.size = max_gui_vertices_size,
		.data = NULL,
	};
	GpuBuffer gui_vertex_buffer;
	gpu_create_buffer(&gpu_device, &gui_vertex_buffer_create_info, &gui_vertex_buffer);

	// Gui Index Buffer
    size_t max_gui_indices_size = sizeof(u32) * 30000;
	GpuBufferCreateInfo gui_index_buffer_create_info = {
		.usage = GPU_BUFFER_USAGE_STORAGE_BUFFER,
		.is_cpu_visible = true,
		.size = max_gui_indices_size,
		.data = NULL,
	};
	GpuBuffer gui_index_buffer;
	gpu_create_buffer(&gpu_device, &gui_index_buffer_create_info, &gui_index_buffer);

	// Slug glyph data, read by gui.frag: curves, band lists, and a glyph table indexed by codepoint
	const TTFFont* gui_ttf_font = &gui_context.default_font.ttf_font;
	GuiGlyph gui_glyphs[ARRAY_COUNT(gui_ttf_font->glyph_outlines)];
	for (u32 i = 0; i < ARRAY_COUNT(gui_glyphs); ++i)
	{
		const TTFGlyphOutline* outline = &gui_ttf_font->glyph_outlines[i];
		gui_glyphs[i] = (GuiGlyph){
			.bounds = { (f32)outline->x_min, (f32)outline->y_min, (f32)outline->x_max, (f32)outline->y_max },
			.band_offset = outline->band_offset,
			.band_count = outline->band_count,
		};
	}

	// CPU visible because the Vulkan backend can only write to host-visible buffers
	GpuBufferCreateInfo gui_curve_buffer_create_info = {
		.usage = GPU_BUFFER_USAGE_STORAGE_BUFFER,
		.is_cpu_visible = true,
		.size = sizeof(TTFCurve) * sb_count(gui_ttf_font->curves),
		.data = gui_ttf_font->curves,
	};
	GpuBuffer gui_curve_buffer;
	gpu_create_buffer(&gpu_device, &gui_curve_buffer_create_info, &gui_curve_buffer);

	GpuBufferCreateInfo gui_band_buffer_create_info = {
		.usage = GPU_BUFFER_USAGE_STORAGE_BUFFER,
		.is_cpu_visible = true,
		.size = sizeof(u32) * sb_count(gui_ttf_font->band_data),
		.data = gui_ttf_font->band_data,
	};
	GpuBuffer gui_band_buffer;
	gpu_create_buffer(&gpu_device, &gui_band_buffer_create_info, &gui_band_buffer);

	GpuBufferCreateInfo gui_glyph_buffer_create_info = {
		.usage = GPU_BUFFER_USAGE_STORAGE_BUFFER,
		.is_cpu_visible = true,
		.size = sizeof(gui_glyphs),
		.data = gui_glyphs,
	};
	GpuBuffer gui_glyph_buffer;
	gpu_create_buffer(&gpu_device, &gui_glyph_buffer_create_info, &gui_glyph_buffer);

	// Create GUI Bind Group Layout, Bind Group, and Update it
	GpuBindGroupLayoutCreateInfo gui_bind_group_layout_create_info = {
		.index = 0,
		.num_bindings = 5,
		.bindings = (GpuResourceBinding[5]){
			{
				.type = GPU_BINDING_TYPE_BUFFER,
				.shader_stages = GPU_SHADER_STAGE_VERTEX ,	
			},
			{
				.type = GPU_BINDING_TYPE_BUFFER,
				.shader_stages = GPU_SHADER_STAGE_VERTEX ,	
			},		
			{
				.type = GPU_BINDING_TYPE_BUFFER,
				.shader_stages = GPU_SHADER_STAGE_FRAGMENT,
			},
			{
				.type = GPU_BINDING_TYPE_BUFFER,
				.shader_stages = GPU_SHADER_STAGE_FRAGMENT,
			},
			{
				.type = GPU_BINDING_TYPE_BUFFER,
				.shader_stages = GPU_SHADER_STAGE_FRAGMENT,
			},
		},
	};
	GpuBindGroupLayout gui_bind_group_layout;
	gpu_create_bind_group_layout(&gpu_device, &gui_bind_group_layout_create_info, &gui_bind_group_layout);

	GpuBindGroupCreateInfo gui_bind_group_create_info = {
		.layout = &gui_bind_group_layout,
	};
	GpuBindGroup gui_bind_group;
	gpu_create_bind_group(&gpu_device, &gui_bind_group_create_info, &gui_bind_group);

	const GpuBindGroupUpdateInfo gui_bind_group_update_info = {
		.bind_group = &gui_bind_group,
		.num_writes = 5,
		.writes = (GpuResourceWrite[5]){
			{
				.binding_index = 0,
				.type = GPU_BINDING_TYPE_BUFFER,
				.buffer_binding = {
					.buffer = &gui_index_buffer,
				},
			},
			{
				.binding_index = 1,
				.type = GPU_BINDING_TYPE_BUFFER,
				.buffer_binding = {
					.buffer = &gui_vertex_buffer,
				},
			},
			{
				.binding_index = 2,
				.type = GPU_BINDING_TYPE_BUFFER,
				.buffer_binding = {
					.buffer = &gui_curve_buffer,
				},
			},
			{
				.binding_index = 3,
				.type = GPU_BINDING_TYPE_BUFFER,
				.buffer_binding = {
					.buffer = &gui_band_buffer,
				},
			},
			{
				.binding_index = 4,
				.type = GPU_BINDING_TYPE_BUFFER,
				.buffer_binding = {
					.buffer = &gui_glyph_buffer,
				},
			},
		},
	};
	gpu_update_bind_group(&gpu_device, &gui_bind_group_update_info);

	GpuShaderCreateInfo gui_vertex_shader_create_info = {
			.filename = "bin/shaders/gui.vert",
		};
	GpuShader gui_vertex_shader;
	gpu_create_shader(&gpu_device, &gui_vertex_shader_create_info, &gui_vertex_shader);

	GpuShaderCreateInfo gui_fragment_shader_create_info = {
			.filename = "bin/shaders/gui.frag",
		};
	GpuShader gui_fragment_shader;
	gpu_create_shader(&gpu_device, &gui_fragment_shader_create_info, &gui_fragment_shader);

	GpuBindGroupLayout* gui_pipeline_bind_group_layouts[] = { &gui_bind_group_layout };
	GpuRenderPipelineCreateInfo gui_render_pipeline_create_info = {
		.vertex_shader = &gui_vertex_shader,
		.fragment_shader = &gui_fragment_shader,
		.num_bind_group_layouts = ARRAY_COUNT(gui_pipeline_bind_group_layouts),
		.bind_group_layouts = gui_pipeline_bind_group_layouts,
		.depth_test_enabled = false,
	};
	GpuRenderPipeline gui_render_pipeline;
	gpu_create_render_pipeline(&gpu_device, &gui_render_pipeline_create_info, &gui_render_pipeline);

	gpu_destroy_shader(&gpu_device, &gui_vertex_shader);
	gpu_destroy_shader(&gpu_device, &gui_fragment_shader);

	// END GUI SETUP

	// BEGIN DEBUG DRAW SETUP
	DebugDrawContext debug_draw_context;
	debug_draw_init(&gpu_device, &debug_draw_context);
	// END DEBUG DRAW SETUP

	u64 time = time_now();
    u32 current_frame = 0;

    u64 accumulated_ticks = 0;
    size_t frames_rendered = 0;

	bool show_mouse = true;
	window_show_mouse_cursor(&window, show_mouse);
	bool reset_key_was_down = false;
	const real max_physics_step = REAL_RATIO(1, 60);
	const i32 max_physics_steps_per_frame = 3;

	GpuCommandBuffer command_buffers[swapchain_count];
	for (i32 command_buffer_idx = 0; command_buffer_idx < swapchain_count; ++command_buffer_idx)
	{
		gpu_create_command_buffer(&gpu_device, &command_buffers[command_buffer_idx]);
	}

	while (window_handle_messages(&window))
	{
		if (window_input_pressed(&window, KEY_ESCAPE))
		{
			break;
		}
	
        const u64 new_time = time_now();
        const u64 elapsed_ticks = new_time - time;
        const real delta_time = time_simulation_seconds(elapsed_ticks);
        time = new_time;

		// Drop excess game time after a stall so catch-up work cannot stall the next frame.
		const real simulation_dt = real_min(delta_time, real_mul_i32(max_physics_step, max_physics_steps_per_frame));

        accumulated_ticks += elapsed_ticks;
        frames_rendered++;	

		// Mouse is in current window points, so the GUI's screen size must track resizes
		window_get_dimensions(&window, &window_width, &window_height);

		i32 mouse_x, mouse_y;
		window_get_mouse_pos(&window, &mouse_x, &mouse_y);

		i32 mouse_delta_x, mouse_delta_y;
		window_get_mouse_delta(&window, &mouse_delta_x, &mouse_delta_y);
		Vec2 mouse_delta = {
			.x = real_from_i32(mouse_delta_x),
			.y = real_from_i32(mouse_delta_y),
		};

		// Mouse Lock
		static bool show_mouse_pressed_last_frame = false;
		const bool show_debug_ui_pressed = window_input_pressed(&window, 'I')
										&& window_input_pressed(&window, KEY_LEFT_CONTROL);

		if (show_debug_ui_pressed && !show_mouse_pressed_last_frame)
		{
			show_mouse = !show_mouse;
			window_show_mouse_cursor(&window, show_mouse);
			show_mouse_pressed_last_frame = true;
		}
		else if (!show_debug_ui_pressed)
		{
			show_mouse_pressed_last_frame = false;
		}

        // BEGIN Gui
		static f32 global_animation_rate = 1.0f;

		GuiFrameState gui_frame_state = {
			.screen_size = gpu_vec2_new(window_width, window_height),
			.mouse_pos = gpu_vec2_new(mouse_x, mouse_y),
			.mouse_buttons = {
				window_input_pressed(&window, KEY_LEFT_MOUSE),
				window_input_pressed(&window, KEY_RIGHT_MOUSE),
				window_input_pressed(&window, KEY_MIDDLE_MOUSE)
			},
		};
		gui_begin_frame(&gui_context, gui_frame_state);
		debug_draw_begin_frame(&debug_draw_context, current_frame);

		const bool reset_key_down = window_input_pressed(&window, 'R');
		bool reset_simulation = reset_key_down && !reset_key_was_down;
		reset_key_was_down = reset_key_down;
		if (show_mouse && gui_button(&gui_context, "Reset simulation (R)", gpu_vec2_new(15, 50), gpu_vec2_new(270, 50)) == GUI_CLICKED)
		{
			reset_simulation = true;
		}

		const char* impact_label = physics_scene->recheck_impacts ? "Impact rechecks: on" : "Impact rechecks: off";
		if (show_mouse && gui_button(&gui_context, impact_label, gpu_vec2_new(15, 100), gpu_vec2_new(270, 50)) == GUI_CLICKED)
		{
			physics_scene->recheck_impacts = !physics_scene->recheck_impacts;
		}

		if (!show_mouse) 
		{
			int x,y;
			window_get_position(&window, &x, &y);

			int width, height;
			window_get_dimensions(&window, &width, &height);

			window_set_mouse_pos(&window, x + width/2, y + height/2);
		}

		if (!show_mouse)
		{
			character_update(&(CharacterUpdateData) {
				.character = &character,
				.window = &window,
				.game_object_manager = &game_object_manager,
				.delta_time = simulation_dt,
				.mouse_delta = mouse_delta,
			});
		}

		// Animation Update
		sbuffer(Task*) animation_tasks = NULL;

		//FCS TODO: Way of counting components by type in game_object.h, so then num_updates_per_task could equal total_components / num_task_threads
		//const i32 num_task_threads = task_system_num_threads(&task_system);
		const i32 num_updates_per_task = 50;
		AnimationUpdateTaskData* current_task_data = NULL;

		u64 anim_update_start_time = time_now();

		//ENABLE_MEMORY_LOGGING();
		MEMORY_LOG(NULL, printf("\n\n BEGIN FRAME \n \n"));

		for (i64 obj_idx = 0; obj_idx < sb_count(game_object_manager.game_object_array); ++obj_idx)
		{
			GameObjectHandle object_handle = {.idx = obj_idx, };
			if (!OBJECT_IS_VALID(&game_object_manager, object_handle)) 
			{
				continue;
			}

			AnimatedModelComponent* animated_model_component = OBJECT_GET_COMPONENT(AnimatedModelComponent, &game_object_manager, object_handle);
			if (!animated_model_component)
			{
				continue;
			}

			if (!current_task_data)
			{
				current_task_data = FCS_MEM_ALLOC_ZEROED(sizeof(AnimationUpdateTaskData));
				*current_task_data = (AnimationUpdateTaskData) {
					.animated_model = &animated_model,
					.delta_time = delta_time,
					.global_animation_rate = real_from_f32(global_animation_rate),
					.components_to_update = NULL,
				};
			}

			sb_push(current_task_data->components_to_update, animated_model_component);

			const bool is_last_object = obj_idx == (sb_count(game_object_manager.game_object_array) - 1);
			const bool component_update_limit_reached = sb_count(current_task_data->components_to_update) > num_updates_per_task;
			const bool should_start_task = is_last_object || component_update_limit_reached;

			if (should_start_task)
			{
				const bool multithread = true;
				if (multithread)
				{
					TaskDesc animation_task_desc = {
						.task_function = animation_update_task,
						.argument = current_task_data,
					};
					Task* new_animation_task = task_system_add_task(&task_system, &animation_task_desc);
					sb_push(animation_tasks, new_animation_task);
				}
				else
				{
					animation_update_task(current_task_data);
				}

				current_task_data = NULL;
			}	
		}

		// Need to wait on animation update
		task_system_wait_tasks(&task_system, animation_tasks);

		MEMORY_LOG(NULL, printf("\n\nEND FRAME"));
		//DISABLE_MEMORY_LOGGING();
		//MEMORY_LOG_STATS();

		u64 anim_update_end_time = time_now();
		const f64 anim_update_time_ms = time_seconds(anim_update_end_time - anim_update_start_time) * 1000.0;

		// Update Physics scene
		PhysicsBody* character_collider = OBJECT_GET_COMPONENT(PhysicsBodyComponent, game_object_manager_ptr, character.root_object_handle)->body;
		const TRS character_root = game_object_compute_global_transform(&game_object_manager, character.root_object_handle);
		const Vec3 collider_target = character_collider_center(character_root);
		if (reset_simulation)
		{
			physics_scene_reset(physics_scene);
		}
		else
		{
			// Sweep from the previous pose so contacts see the player's velocity, including sprinting.
			character_collider->linear_velocity = real_gt(simulation_dt, REAL_ZERO)
				? vec3_scale(vec3_sub(collider_target, character_collider->position), real_inv(simulation_dt))
				: vec3_zero;
			const i32 steps = real_to_i32(real_ceil(real_div(simulation_dt, max_physics_step)));
			if (steps > 0)
			{
				const real step_dt = real_div_i32(simulation_dt, steps);
				for (i32 i = 0; i < steps; ++i) { physics_scene_update(physics_scene, step_dt); }
			}
		}
		// Anchor the collider to the current player pose even on the reset frame.
		character_collider->position = collider_target;

		// GUI
		if (show_mouse)
		{
			static f32 f = 0.25f;
			gui_slider_f32(&gui_context, &f, gpu_vec2_new(0, 2), "My Slider", gpu_vec2_new(15, 0), gpu_vec2_new(270, 50));

			f32 top_right_ui_position_y = 5;

			{ // Rolling FPS, resets on click
				const f64 elapsed_seconds = time_seconds(accumulated_ticks);
				const f64 average_fps = elapsed_seconds > 0.0 ? frames_rendered / elapsed_seconds : 0.0;

				char buffer[128];
				snprintf(buffer, sizeof(buffer), "FPS: %.1f", round(average_fps));
				const f32 horizontal_padding = 5;
				const f32 fps_button_size = 155;
				if (
					gui_button(
						&gui_context,
						buffer, 
						gpu_vec2_new(window_width - fps_button_size - horizontal_padding, top_right_ui_position_y),
						gpu_vec2_new(fps_button_size, 30)) == GUI_CLICKED
					)
				{
					accumulated_ticks = 0;
					frames_rendered = 0;
				}
			}

			top_right_ui_position_y += 35;

			{ // Print Anim Update Time on Screen
				char buffer[256];
				snprintf(buffer, sizeof(buffer), "Anim Update Time: %.6f ms", anim_update_time_ms);
				const f32 horizontal_padding = 5;
				const f32 button_size = 400;
				gui_button(
					&gui_context, 
					buffer, 
					gpu_vec2_new(window_width - button_size - horizontal_padding, top_right_ui_position_y),
					gpu_vec2_new(button_size, 30)
				);
			}

			top_right_ui_position_y += 35;

			{ // Allocator Memory Usage (memory allocated with the functions/macros in the memory/ directory)
				const i64 allocated_memory = get_allocated_memory();
				char buffer[512];
				snprintf(buffer, sizeof(buffer), "Alloc Mem Usage: %" PRId64 " (%.2f MiB)", allocated_memory, (f64)allocated_memory / 1048576.0);

				const f32 horizontal_padding = 5;
				const f32 button_size = 400;
				gui_button(
					&gui_context, 
					buffer, 
					gpu_vec2_new(window_width - button_size - horizontal_padding, top_right_ui_position_y),
					gpu_vec2_new(button_size, 30)
				);
			}

			top_right_ui_position_y += 35;

			{ // Total Memory Usage (memory usage as reported by the os for this process)
				const i64 total_memory = app_get_memory_usage();
				char buffer[512];
				snprintf(buffer, sizeof(buffer), "Total Mem Usage: %" PRId64 " (%.2f MiB)", total_memory, (f64)total_memory / 1048576.0);

				const f32 horizontal_padding = 5;
				const f32 button_size = 400;
				gui_button(
					&gui_context, 
					buffer, 
					gpu_vec2_new(window_width - button_size - horizontal_padding, top_right_ui_position_y),
					gpu_vec2_new(button_size, 30)
				);
			}

			top_right_ui_position_y += 35;

			{
				const char* mode_label = USE_FIXED_PRECISION ? "fixed-precision mode" : "floating-point mode";
				const f32 horizontal_padding = 5;
				const f32 button_size = 400;
				gui_button(
					&gui_context,
					mode_label,
					gpu_vec2_new(window_width - button_size - horizontal_padding, top_right_ui_position_y),
					gpu_vec2_new(button_size, 30)
				);
			}

			static GuiWindow gui_window_1 = {
				.name = "Window 1",
				.window_rect =
				{
					.position =
					{
						.x = 15,
						.y = 250,
					},
					.size =
					{
						.x = 400,
						.y = 400,
					},
					.z_order = 1,
				},
				.is_expanded = true,
				.is_open = true,
				.is_resizable = true,
				.is_movable = true,
			};

			static GuiWindow gui_window_2 = {
				.name = "Window 2",
				.window_rect =
				{
					.position =
					{
						.x = 430,
						.y = 250,
					},
					.size =
					{
						.x = 400,
						.y = 400,
					},
					.z_order = 2,
				},
				.is_expanded = true,
				.is_open = false,
				.is_resizable = true,
				.is_movable = true,
			};

			gui_window_begin(&gui_context, &gui_window_1);
			if (gui_window_button(&gui_context, &gui_window_1, gui_window_2.is_open ? "Hide Window 2" : "Show Window 2") ==
				GUI_CLICKED)
			{
				gui_window_2.is_open = !gui_window_2.is_open;
			}

			static bool show_bezier = false;
			if (gui_window_button(&gui_context, &gui_window_1, show_bezier ? "Hide Bezier" : "Show Bezier") == GUI_CLICKED)
			{
				show_bezier = !show_bezier;
			}

			gui_window_slider_f32(&gui_context, &gui_window_1, &global_animation_rate, gpu_vec2_new(-5, 5), "Anim Rate");

			for (u32 i = 0; i < 12; ++i)
			{
				char buffer[256];
				snprintf(buffer, sizeof(buffer), "Btn %u", i);
				if (gui_window_button(&gui_context, &gui_window_1, buffer) == GUI_CLICKED)
				{
					printf("Clicked %s\n", buffer);
				}
			}
			gui_window_end(&gui_context, &gui_window_1);

			gui_window_begin(&gui_context, &gui_window_2);
			if (gui_window_button(&gui_context, &gui_window_2, "Toggle Movable") == GUI_CLICKED)
			{
				gui_window_2.is_movable = !gui_window_2.is_movable;
			}
			if (gui_window_button(&gui_context, &gui_window_2, "Toggle Resizable") == GUI_CLICKED)
			{
				gui_window_2.is_resizable = !gui_window_2.is_resizable;
			}
			gui_window_end(&gui_context, &gui_window_2);

			if (show_bezier)
			{
				static GpuVec2 bezier_points[] = {
					{.x = 400, .y = 200},
					{.x = 600, .y = 200},
					{.x = 800, .y = 600},
					{.x = 1000, .y = 600},
				};
				gui_bezier(&gui_context, 4, bezier_points, 25, (GpuVec4){0.6f, 0, 0, 1}, 5);

				// Bezier Controls
				for (u32 i = 0; i < 4; ++i)
				{
					const GpuVec2 bezier_button_size = gpu_vec2_new(25, 25);
					if (gui_button(&gui_context, "", gpu_vec2_sub(bezier_points[i], gpu_vec2_scale(bezier_button_size, 0.5f)),
					bezier_button_size) == GUI_HELD)
					{
						bezier_points[i] = gpu_vec2_add(bezier_points[i], gpu_vec2_new(mouse_delta_x, mouse_delta_y));
					}
				}
			}

			GpuBufferWriteInfo gui_index_buffer_write_info = {
				.buffer = &gui_index_buffer,
				.size = sizeof(u32) * sb_count(gui_context.draw_data.indices),
				.data = gui_context.draw_data.indices,
			};
			gpu_write_buffer(&gpu_device, &gui_index_buffer_write_info);

			GpuBufferWriteInfo gui_vertex_buffer_write_info = {
				.buffer = &gui_vertex_buffer,
				.size = sizeof(GuiVert) * sb_count(gui_context.draw_data.vertices),
				.data = gui_context.draw_data.vertices,
			};
			gpu_write_buffer(&gpu_device, &gui_vertex_buffer_write_info);
		}

		{	// Update Global Uniforms...
			Mat4 root_transform = trs_to_mat4(game_object_compute_global_transform(&game_object_manager, character.root_object_handle));
			Vec3 root_position = mat4_get_translation(root_transform);
			Mat4 cam_transform = trs_to_mat4(game_object_compute_global_transform(&game_object_manager, character.camera_object_handle));
			Vec3 cam_position = mat4_get_translation(cam_transform);

			CameraComponent* cam_component = OBJECT_GET_COMPONENT(CameraComponent, &game_object_manager, character.camera_object_handle);
			assert(cam_component);
			cam_component->camera_forward = vec3_normalize(vec3_sub(root_position, cam_position));
			const Vec3 cam_target = vec3_add(cam_position, cam_component->camera_forward);
			global_uniform_data.view = gpu_mat4(mat4_look_at(cam_position, cam_target, cam_component->camera_up));
			global_uniform_data.projection = gpu_mat4_perspective(cam_component->fov, (f32)window_width / window_height, 0.01f, 4000.0f);

			global_uniform_data.eye = gpu_vec4(vec4_from_vec3(cam_position, REAL_ZERO));

			GpuBufferWriteInfo global_uniform_buffer_write_info = {
				.buffer = &global_uniform_buffers[current_frame],
				.size = sizeof(GlobalUniformStruct),
				.data = &global_uniform_data,
			};
			gpu_write_buffer(&gpu_device, &global_uniform_buffer_write_info);
		}

		// gpu_reset_command_buffer will wait on the command buffer if its still in-flight
		GpuCommandBuffer* command_buffer = &command_buffers[current_frame];
		gpu_reset_command_buffer(&gpu_device, command_buffer);

		GpuBackBuffer backbuffer;
		gpu_get_next_backbuffer(&gpu_device, command_buffer, &backbuffer);
		GpuTexture backbuffer_texture;
		gpu_backbuffer_get_texture(&backbuffer, &backbuffer_texture);

		// Geometry Pass
		{
			GpuColorAttachmentDescriptor geometry_pass_color_attachments[] = {
				{
					.texture = &backbuffer_texture, 
					.clear_color = {0.392f, 0.584f, 0.929f, 0.f},
					.load_action = GPU_LOAD_ACTION_CLEAR,
					.store_action = GPU_STORE_ACTION_STORE,
				},
			};

			GpuDepthAttachmentDescriptor geometry_pass_depth_attachment = {
				.texture = &depth_texture,
				.clear_depth = 1.0f,
				.load_action = GPU_LOAD_ACTION_CLEAR,
				.store_action = GPU_STORE_ACTION_STORE,
			};

			GpuRenderPassCreateInfo geometry_render_pass_create_info = {
				.num_color_attachments = ARRAY_COUNT(geometry_pass_color_attachments), 
				.color_attachments = geometry_pass_color_attachments,
				.depth_attachment = &geometry_pass_depth_attachment,
				.command_buffer = command_buffer,
			};
			GpuRenderPass geometry_render_pass;
			gpu_begin_render_pass(&gpu_device, &geometry_render_pass_create_info, &geometry_render_pass);
			gpu_render_pass_set_render_pipeline(&geometry_render_pass, &geometry_render_pipeline);
			gpu_render_pass_set_bind_group(&geometry_render_pass, &geometry_render_pipeline, &global_bind_groups[current_frame]);

			for (i64 obj_idx = 0; obj_idx < sb_count(game_object_manager.game_object_array); ++obj_idx)
			{
				GameObjectHandle object_handle = {.idx = obj_idx, };
				if (!OBJECT_IS_VALID(&game_object_manager, object_handle)) 
				{
					continue;
				}

				TransformComponent* transform_component = OBJECT_GET_COMPONENT(TransformComponent, &game_object_manager, object_handle);
				ObjectRenderDataComponent* render_data_component = OBJECT_GET_COMPONENT(ObjectRenderDataComponent, &game_object_manager, object_handle);
				if (transform_component && render_data_component)
				{
					StaticModelComponent* static_model_component = OBJECT_GET_COMPONENT(StaticModelComponent, &game_object_manager, object_handle);
					AnimatedModelComponent* animated_model_component = OBJECT_GET_COMPONENT(AnimatedModelComponent, &game_object_manager, object_handle);

					// Need one of these to draw a mesh
					if (!static_model_component && !animated_model_component)
					{
						continue;
					}

					//Assign to our persistently mapped storage
					render_data_component->uniform_data[current_frame]->model = gpu_mat4(trs_to_mat4(game_object_compute_global_transform(&game_object_manager, object_handle))); 
					gpu_render_pass_set_bind_group(&geometry_render_pass, &geometry_render_pipeline, &render_data_component->bind_groups[current_frame]);	

					if (static_model_component)
					{
						gpu_render_pass_draw(&geometry_render_pass, 0, static_model_component->static_model.num_indices);
					}
					else if (animated_model_component)
					{
						gpu_render_pass_draw(&geometry_render_pass, 0, animated_model_component->animated_model.num_indices);
					}
				}
			}
			gpu_end_render_pass(&geometry_render_pass);
		}

		// Render Physics Bodies
		{
			//FCS TODO: Need some directionality so we can see orientation/rotational changes on spheres...

			for (i32 body_idx = 0; body_idx < sb_count(physics_scene->bodies); ++body_idx)
			{
				const PhysicsBody* body = physics_scene->bodies[body_idx];
				if (body == character_collider) { continue; } // The mech mesh represents this body.
				switch (body->shape.type)
				{
					case SHAPE_TYPE_SPHERE: 
					{
						// Draw higher res sphere when radius is large enough
						const i32 latitudes_and_longitudes	
							= real_gt(body->shape.sphere.radius, REAL_INT(500))
							? 48
							: 12;

						debug_draw_sphere(&debug_draw_context, &(DebugDrawSphere){
							.center = body->position,
							.orientation = body->orientation,
							.radius = body->shape.sphere.radius,
							.latitudes = latitudes_and_longitudes,
							.longitudes = latitudes_and_longitudes,
							.color = gpu_vec4_from_vec3(body->debug_color, 1.0f),
							.draw_type = DEBUG_DRAW_TYPE_SOLID,
							.shade = true,
						});
						break;
					}
					case SHAPE_TYPE_BOX:
					{
						const BoxShape box = body->shape.box;
						const Bounds box_bounds = box.bounds;
						const Vec3 half_extents = bounds_get_half_extents(&box_bounds);

						debug_draw_box(&debug_draw_context, &(DebugDrawBox){
							.center = body->position,
							.orientation = body->orientation,
							.half_extents = half_extents,
							.color = gpu_vec4_from_vec3(body->debug_color, 1.0f),
							.draw_type = DEBUG_DRAW_TYPE_SOLID,
							.shade = true,
						});
						break;
					}
					case SHAPE_TYPE_CONVEX:
					{
						const ConvexShape* convex = &body->shape.convex;
						const ConvexHull* hull = &convex->hull;

						debug_draw_mesh(&debug_draw_context, &(DebugDrawMesh){
							.center = body->position,
							.orientation = body->orientation,
							.vertex_positions = hull->points,
							.num_vertex_positions = sb_count(hull->points),
							.indices = (i32*) hull->tris,
							.num_indices = sb_count(hull->tris) * 3,
							.color = gpu_vec4_from_vec3(body->debug_color, 1.0f),
							.draw_type = DEBUG_DRAW_TYPE_SOLID,
							.shade = true,
						});
						
						break;
					}
				}
			}	
		}

		// Debug Draw Pass
		{
			debug_draw_sphere(&debug_draw_context, &(DebugDrawSphere){
				.center = vec3_new(REAL_ZERO, REAL_INT(200), REAL_INT(-1000)),
				.orientation = quat_identity,
				.radius = REAL_INT(25),
				.latitudes = 12,
				.longitudes = 12,
				.color = (GpuVec4){1, 0, 0, 1},
				.draw_type = DEBUG_DRAW_TYPE_WIREFRAME,
			});

			debug_draw_box(&debug_draw_context, &(DebugDrawBox){
				.center = vec3_new(REAL_INT(50), REAL_INT(200), REAL_INT(-1000)),
				.orientation = quat_new(vec3_new(REAL_ZERO, REAL_ONE, REAL_ZERO), degrees_to_radians(REAL_INT(45))),
				.half_extents = vec3_new(REAL_INT(10), REAL_INT(50), REAL_INT(5)),
				.color = (GpuVec4){0, 1, 0, 1},
				.draw_type = DEBUG_DRAW_TYPE_WIREFRAME,
				.shade = false,
			});

			debug_draw_end_frame(&debug_draw_context, &gpu_device, &global_uniform_data.view, &global_uniform_data.projection);

			DebugDrawRecordInfo debug_draw_record_info = {
				.gpu_device = &gpu_device,
				.command_buffer = command_buffer,
				.color_texture = &backbuffer_texture,
				.depth_texture = &depth_texture,
			};
			debug_draw_record_commands(&debug_draw_context, &debug_draw_record_info);
		}

		// GUI Pass
		{
			GpuColorAttachmentDescriptor gui_color_attachments[] = {
				{
					.texture = &backbuffer_texture, 
					.load_action = GPU_LOAD_ACTION_LOAD,
					.store_action = GPU_STORE_ACTION_STORE,
				},
			};

			GpuRenderPassCreateInfo gui_render_pass_create_info = {
				.num_color_attachments = ARRAY_COUNT(gui_color_attachments), 
				.color_attachments = gui_color_attachments,
				.depth_attachment = NULL, 
				.command_buffer = command_buffer,
			};
			GpuRenderPass gui_render_pass;
			gpu_begin_render_pass(&gpu_device, &gui_render_pass_create_info, &gui_render_pass);
			gpu_render_pass_set_render_pipeline(&gui_render_pass, &gui_render_pipeline);
			gpu_render_pass_set_bind_group(&gui_render_pass, &gui_render_pipeline, &gui_bind_group);

			gpu_render_pass_draw(&gui_render_pass, 0, sb_count(gui_context.draw_data.indices));		
			gpu_end_render_pass(&gui_render_pass);
		}

		gpu_present_backbuffer(&gpu_device, command_buffer, &backbuffer);
		gpu_commit_command_buffer(&gpu_device, command_buffer);

		current_frame = (current_frame + 1) % swapchain_count;
	}

	gpu_device_wait_idle(&gpu_device);

	// Cleanup
	static_model_free(&gpu_device, &static_model);

	gpu_destroy_texture(&gpu_device, &depth_texture);


	for (i32 swapchain_idx = 0; swapchain_idx < swapchain_count; ++swapchain_idx)
	{
		gpu_destroy_buffer(&gpu_device, &global_uniform_buffers[swapchain_idx]);
		gpu_destroy_bind_group(&gpu_device, &global_bind_groups[swapchain_idx]);
	}
	gpu_destroy_bind_group_layout(&gpu_device, &global_bind_group_layout);

    gui_shutdown(&gui_context);

	gpu_destroy_device(&gpu_device);

	game_object_manager_destroy(game_object_manager_ptr);

	task_system_shutdown(&task_system);

	return 0;
}

