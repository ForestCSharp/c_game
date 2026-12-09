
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
#include "scene/scene.h"
#include "uniforms.h"
#include "gui.h"
#include "deferred.h"
#include "editor/scene_editor.h"
#include "task/task.h"
#include "string_type.h"

#include "truetype.h"

typedef struct AnimationUpdateTaskData
{
	real delta_time;
	real global_animation_rate;
	u32 frame_index;
	sbuffer(AnimatedModelComponent*) components_to_update;
} AnimationUpdateTaskData;

void animation_update_task(void* in_arg)
{
	AnimationUpdateTaskData* task_data = (AnimationUpdateTaskData*) in_arg;
	const real delta_time = task_data->delta_time;
	const real global_animation_rate = task_data->global_animation_rate;

	for (i32 component_idx = 0; component_idx < sb_count(task_data->components_to_update); ++component_idx)
	{
		AnimatedModelComponent* animated_model_component = task_data->components_to_update[component_idx];	
		if (animated_model_component)
		{
			AnimatedModel* animated_model = &animated_model_component->animated_model;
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
				animated_model_component->mapped_buffer_data + task_data->frame_index * animated_model->num_joints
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

static bool character_bind(const Scene* scene, Character* out_character)
{
	assert(scene != NULL && out_character != NULL);
	*out_character = (Character){0};

	const optional(GameObjectHandle) root = scene_find_entity(scene, "player_root");
	const optional(GameObjectHandle) legs = scene_find_entity(scene, "player_legs");
	const optional(GameObjectHandle) cam_root = scene_find_entity(scene, "camera_root");
	const optional(GameObjectHandle) camera = scene_find_entity(scene, "main_camera");
	if (!optional_is_set(root) || !optional_is_set(legs) || !optional_is_set(cam_root) || !optional_is_set(camera))
	{
		printf("No character follow camera in scene; using debug free-cam.\n");
		return false;
	}

	out_character->root_object_handle = optional_get(root);
	out_character->legs_object_handle = optional_get(legs);
	out_character->camera_root_object_handle = optional_get(cam_root);
	out_character->camera_object_handle = optional_get(camera);

	const optional(GameObjectHandle) body = scene_find_entity(scene, "player_body");
	const optional(GameObjectHandle) head = scene_find_entity(scene, "player_head");
	const optional(GameObjectHandle) left_arm = scene_find_entity(scene, "player_left_arm");
	const optional(GameObjectHandle) right_arm = scene_find_entity(scene, "player_right_arm");
	if (optional_is_set(body))      { out_character->body_object_handle = optional_get(body); }
	if (optional_is_set(head))      { out_character->head_object_handle = optional_get(head); }
	if (optional_is_set(left_arm))  { out_character->left_arm_object_handle = optional_get(left_arm); }
	if (optional_is_set(right_arm)) { out_character->right_arm_object_handle = optional_get(right_arm); }

	return true;
}

static bool character_is_valid(GameObjectManager* manager, const Character* c)
{
	return OBJECT_IS_VALID(manager, c->root_object_handle)
		&& OBJECT_IS_VALID(manager, c->legs_object_handle)
		&& OBJECT_IS_VALID(manager, c->camera_root_object_handle)
		&& OBJECT_IS_VALID(manager, c->camera_object_handle)
		&& OBJECT_GET_COMPONENT(TransformComponent, manager, c->root_object_handle) != NULL
		&& OBJECT_GET_COMPONENT(TransformComponent, manager, c->legs_object_handle) != NULL
		&& OBJECT_GET_COMPONENT(TransformComponent, manager, c->camera_root_object_handle) != NULL
		&& OBJECT_GET_COMPONENT(TransformComponent, manager, c->camera_object_handle) != NULL
		&& OBJECT_GET_COMPONENT(CameraComponent, manager, c->camera_object_handle) != NULL
		&& OBJECT_GET_COMPONENT(PlayerControlComponent, manager, c->root_object_handle) != NULL;
}

static bool character_get_camera_pose(GameObjectManager* manager, const Character* c,
	Vec3* out_pos, Vec3* out_forward, Vec3* out_up, f32* out_fov)
{
	if (!character_is_valid(manager, c)) { return false; }
	const Mat4 root_transform = trs_to_mat4(game_object_compute_global_transform(manager, c->root_object_handle));
	const Vec3 root_position = mat4_get_translation(root_transform);
	const Mat4 cam_transform = trs_to_mat4(game_object_compute_global_transform(manager, c->camera_object_handle));
	const Vec3 cam_position = mat4_get_translation(cam_transform);
	CameraComponent* cam_component = OBJECT_GET_COMPONENT(CameraComponent, manager, c->camera_object_handle);
	cam_component->camera_forward = vec3_normalize(vec3_sub(root_position, cam_position));
	*out_pos = cam_position;
	*out_forward = cam_component->camera_forward;
	*out_up = cam_component->camera_up;
	*out_fov = cam_component->fov;
	return true;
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

static bool draw_performance_panel(GuiContext* gui, f64 average_fps, f64 animation_ms, GpuVec2 position, f32 width)
{
	const GuiStyle* style = &gui->style;
	const f32 row_height = style->detail_size + 8;
	char fps[24], animation[32], allocated[64], process[64];
	const i64 allocated_bytes = get_allocated_memory();
	const i64 process_bytes = app_get_memory_usage();
	snprintf(fps, sizeof(fps), "%.1f", average_fps);
	snprintf(animation, sizeof(animation), "%.6f ms", animation_ms);
	snprintf(allocated, sizeof(allocated), "%" PRId64 " B (%.2f MiB)", allocated_bytes, (f64)allocated_bytes / 1048576.0);
	snprintf(process, sizeof(process), "%" PRId64 " B (%.2f MiB)", process_bytes, (f64)process_bytes / 1048576.0);

	const struct { const char* label; const char* value; } metrics[] = {
		{"FPS", fps}, {"Anim update", animation}, {"Allocator", allocated}, {"Process", process},
		{"Precision", USE_FIXED_PRECISION ? "Fixed point" : "Floating point"},
	};
	GuiRect panel = gui_rect(position.x, position.y, width, 2 * style->inset + ARRAY_COUNT(metrics) * row_height);
	gui_fill_rect(gui, panel, style->panel);
	GuiRect row = gui_inset_x(panel, style->inset);
	row.position.y += style->inset;
	row.size.y = row_height;

	// Keep the FPS row clickable while giving the reset action an explicit label.
	GuiRect reset_button = gui_rect(row.position.x + 32, row.position.y, 64, row_height - 2);
	const bool reset = gui_make_button(gui, "Reset", &reset_button, &row, &style->button, true) == GUI_CLICKED;
	for (u32 i = 0; i < ARRAY_COUNT(metrics); ++i)
	{
		gui_label_value(gui, row, row.size.x * 0.68f, metrics[i].label, metrics[i].value,
			style->muted_text, style->text, style->detail_size);
		row.position.y += row_height;
	}
	return reset;
}

int main(int argc, char** argv)
{
	const char* scene_path = (argc > 1 && argv[1] && argv[1][0] != '\0') ? argv[1] : "data/scenes/demo.scene";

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

	Scene scene = {0};
	char scene_error[512] = {0};
	if (!scene_load_file(scene_path, game_object_manager_ptr, &gpu_device, &scene, scene_error, sizeof(scene_error)))
	{
		printf("Failed to load scene '%s': %s\n", scene_path, scene_error);
		gpu_destroy_device(&gpu_device);
		game_object_manager_destroy(game_object_manager_ptr);
		task_system_shutdown(&task_system);
		return 1;
	}

	Character character = {0};
	bool has_character = character_bind(&scene, &character);

	DebugFreeCam free_cam;
	debug_free_cam_init(&free_cam);
	if (has_character)
	{
		Vec3 init_cam_pos, init_cam_fwd, init_cam_up;
		f32 init_cam_fov;
		if (character_get_camera_pose(game_object_manager_ptr, &character, &init_cam_pos, &init_cam_fwd, &init_cam_up, &init_cam_fov))
		{
			debug_free_cam_sync_from_pose(&free_cam, init_cam_pos, init_cam_fwd, init_cam_fov);
		}
	}

	SceneEditor scene_editor;
	scene_editor_init(&scene_editor);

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

	ViewBuffer camera_views[swapchain_count];
	ViewBuffer shadow_views[swapchain_count][SHADOW_CASCADE_COUNT];
	for (u32 frame = 0; frame < swapchain_count; ++frame)
	{
		camera_views[frame] = create_view_buffer(&gpu_device, &global_bind_group_layout, sizeof(GlobalUniformStruct));
		for (u32 i = 0; i < SHADOW_CASCADE_COUNT; ++i)
			shadow_views[frame][i] = create_view_buffer(&gpu_device, &global_bind_group_layout, sizeof(GpuMat4));
	}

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
		.num_color_attachments = 1,
		.blend_enabled = true,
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
	const Vec3 sun_direction = scene.sun_direction;
	DeferredRenderer renderer = {.cascades_enabled = true};
	deferred_init(&renderer, &gpu_device, &global_bind_group_layout, &per_object_bind_group_layout, &debug_draw_context.bind_group_layout);
	sbuffer(MeshDraw) meshes = NULL;

	u64 time = time_now();
    u32 current_frame = 0;

    u64 accumulated_ticks = 0;
    size_t frames_rendered = 0;

	bool show_mouse = true;
	window_show_mouse_cursor(&window, show_mouse);
	bool reset_key_was_down = false;
	bool esc_key_was_down = false;
	f64 last_anim_update_time_ms = 0.0;
	const real max_physics_step = REAL_RATIO(1, 60);
	const i32 max_physics_steps_per_frame = 3;

	GpuCommandBuffer command_buffers[swapchain_count];
	for (i32 command_buffer_idx = 0; command_buffer_idx < swapchain_count; ++command_buffer_idx)
	{
		gpu_create_command_buffer(&gpu_device, &command_buffers[command_buffer_idx]);
	}

	while (window_handle_messages(&window))
	{
		const bool esc_key_down = window_input_pressed(&window, KEY_ESCAPE);
		const bool esc_key_pressed = esc_key_down && !esc_key_was_down;
		esc_key_was_down = esc_key_down;
		if (esc_key_pressed)
		{
			if (mesh_gallery_is_open(&scene_editor.gallery))
			{
				mesh_gallery_close(&scene_editor.gallery);
			}
			else if (!gui_wants_keyboard(&gui_context))
			{
				break;
			}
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

		if (window_width <= 0 || window_height <= 0) continue;
		// gpu_reset_command_buffer will wait on the command buffer if its still in-flight
		GpuCommandBuffer* command_buffer = &command_buffers[current_frame];
		gpu_reset_command_buffer(&gpu_device, command_buffer);

		GpuBackBuffer backbuffer;
		gpu_get_next_backbuffer(&gpu_device, command_buffer, &backbuffer);
		GpuTexture backbuffer_texture;
		gpu_backbuffer_get_texture(&backbuffer, &backbuffer_texture);

		GpuTextureExtent extent = gpu_texture_extent(&backbuffer_texture);
		if (!extent.width || !extent.height) continue;
		deferred_resize(&renderer, &gpu_device, extent);

		i32 mouse_x, mouse_y;
		window_get_mouse_pos(&window, &mouse_x, &mouse_y);

		i32 mouse_delta_x, mouse_delta_y;
		window_get_mouse_delta(&window, &mouse_delta_x, &mouse_delta_y);
		Vec2 mouse_delta = {
			.x = real_from_i32(mouse_delta_x),
			.y = real_from_i32(mouse_delta_y),
		};

		// Mouse Lock / Editor Mode toggle (Ctrl + I)
		static bool show_mouse_pressed_last_frame = false;
		const bool show_debug_ui_pressed = window_input_pressed(&window, 'I')
										&& window_input_pressed(&window, KEY_LEFT_CONTROL);

		if (show_debug_ui_pressed && !show_mouse_pressed_last_frame)
		{
			show_mouse = !show_mouse;
			if (!show_mouse && mesh_gallery_is_open(&scene_editor.gallery))
			{
				mesh_gallery_close(&scene_editor.gallery);
			}
			window_show_mouse_cursor(&window, show_mouse);
			// Sync debug free-cam from character follow camera when entering Ctrl+I mode
			if (show_mouse && has_character)
			{
				Vec3 c_pos, c_fwd, c_up;
				f32 c_fov;
				if (character_get_camera_pose(game_object_manager_ptr, &character, &c_pos, &c_fwd, &c_up, &c_fov))
				{
					debug_free_cam_sync_from_pose(&free_cam, c_pos, c_fwd, c_fov);
				}
			}
			show_mouse_pressed_last_frame = true;
		}
		else if (!show_debug_ui_pressed)
		{
			show_mouse_pressed_last_frame = false;
		}

		// BEGIN Gui
		static f32 global_animation_rate = 1.0f;

		bool lmb_pressed_with_ctrl = false;
		const bool lmb_pressed = window_mouse_left_pressed(&window, &lmb_pressed_with_ctrl);
		GuiFrameState gui_frame_state = {
			.screen_size = gpu_vec2_new(window_width, window_height),
			.mouse_pos = gpu_vec2_new(mouse_x, mouse_y),
			.mouse_buttons = {
				window_input_pressed(&window, KEY_LEFT_MOUSE),
				window_input_pressed(&window, KEY_RIGHT_MOUSE),
				window_input_pressed(&window, KEY_MIDDLE_MOUSE)
			},
			.lmb_pressed = lmb_pressed,
			.lmb_pressed_with_ctrl = lmb_pressed_with_ctrl,
			.ctrl_down = window_input_pressed(&window, KEY_LEFT_CONTROL),
			.escape_pressed = esc_key_pressed,
		};
		gui_frame_state.typed_chars_len = window_get_typed_chars(&window, gui_frame_state.typed_chars, (u32)sizeof(gui_frame_state.typed_chars));
		gui_begin_frame(&gui_context, gui_frame_state);
		debug_draw_begin_frame(&debug_draw_context, current_frame);

		bool gallery_active = mesh_gallery_is_open(&scene_editor.gallery);
		bool gallery_just_closed = false;

		const bool gui_typing = gui_wants_keyboard(&gui_context);
		const bool reset_key_down = window_input_pressed(&window, 'R');
		bool reset_simulation = !gallery_active && !gui_typing && reset_key_down && !reset_key_was_down;
		reset_key_was_down = reset_key_down;

		if (!show_mouse)
		{
			int x, y;
			window_get_position(&window, &x, &y);

			int width, height;
			window_get_dimensions(&window, &width, &height);

			window_set_mouse_pos(&window, x + width / 2, y + height / 2);
		}

		if (has_character && !character_is_valid(game_object_manager_ptr, &character))
		{
			has_character = false;
		}

		// Use debug free-cam in Ctrl+I mode OR whenever the scene has no character follow camera.
		const bool use_free_cam = show_mouse || !has_character;
		if (!gallery_active)
		{
			if (use_free_cam)
			{
				const bool allow_look = !show_mouse || window_input_pressed(&window, KEY_RIGHT_MOUSE);
				debug_free_cam_update(&free_cam, &window, simulation_dt, mouse_delta, allow_look, !gui_typing);
			}
			else
			{
				character_update(&(CharacterUpdateData) {
					.character = &character,
					.window = &window,
					.game_object_manager = &game_object_manager,
					.delta_time = simulation_dt,
					.mouse_delta = mouse_delta,
				});
			}
		}

		// Compute active camera pose for viewport picking, gizmos, and rendering.
		Vec3 active_cam_pos = free_cam.position;
		Vec3 active_cam_forward = debug_free_cam_forward(&free_cam);
		Vec3 active_cam_up = vec3_new(REAL_ZERO, REAL_ONE, REAL_ZERO);
		f32 active_cam_fov = free_cam.fov;
		if (!use_free_cam && has_character)
		{
			if (!character_get_camera_pose(game_object_manager_ptr, &character,
				&active_cam_pos, &active_cam_forward, &active_cam_up, &active_cam_fov))
			{
				has_character = false;
			}
		}

		// Build all GUI before viewport picking/gizmos so gui_wants_mouse() is exact for this frame.
		sbuffer(GameObjectHandle) deleted_handles = NULL;
		const GuiStyle* style = &gui_context.style;
		const f32 controls_width = 248;
		const f32 controls_height = 2 * style->inset + 4 * style->row_height + 3 * style->gap;
		if (gallery_active)
		{
			MeshGallerySelection gallery_sel = {0};
			if (mesh_gallery_update_and_draw_ui(&scene_editor.gallery, &gui_context, &window,
				simulation_dt, mouse_x, mouse_y, window_width, window_height, &gallery_sel))
			{
				scene_editor_spawn_gallery_selection(&scene_editor, game_object_manager_ptr, &scene,
					&gpu_device, &per_object_bind_group_layout, &gallery_sel);
				gallery_active = false;
				gallery_just_closed = true;
			}
			else if (!mesh_gallery_is_open(&scene_editor.gallery))
			{
				// User clicked Cancel inside the gallery HUD bar; clear partial gallery HUD before drawing scene UI.
				sb_free(gui_context.draw_data.vertices);
				sb_free(gui_context.draw_data.indices);
				gallery_active = false;
				gallery_just_closed = true;
			}
		}

		if (!gallery_active && show_mouse)
		{
			GuiRect panel = gui_rect(style->inset, style->inset, controls_width, controls_height);
			gui_fill_rect(&gui_context, panel, style->panel);
			GuiRect row = gui_inset_x(panel, style->inset);
			row.position.y += style->inset;
			row.size.y = style->row_height;
			const f32 stride = row.size.y + style->gap;

			static f32 demo_value = 0.25f;
			gui_slider_f32(&gui_context, &demo_value, gpu_vec2_new(0, 2), "Test slider", row.position, row.size);
			row.position.y += stride;
			if (gui_button(&gui_context, "Reset simulation (R)", row.position, row.size) == GUI_CLICKED)
			{
				reset_simulation = true;
			}
			row.position.y += stride;
			gui_toggle(&gui_context, "Impact rechecks", &physics_scene->recheck_impacts, row, true);
			row.position.y += stride;
			gui_toggle(&gui_context, "Shadow cascades", &renderer.cascades_enabled, row, true);

			const f64 elapsed_seconds = time_seconds(accumulated_ticks);
			const f64 average_fps = elapsed_seconds > 0 ? frames_rendered / elapsed_seconds : 0;
			const f32 panel_width = fminf(348, window_width - 2 * style->inset);
			GpuVec2 panel_pos = gpu_vec2_new(window_width - panel_width - style->inset, style->inset);
			if (panel_pos.x < controls_width + 2 * style->inset)
			{
				panel_pos.y += controls_height + style->gap;
			}
			if (draw_performance_panel(&gui_context, average_fps, last_anim_update_time_ms, panel_pos, panel_width))
			{
				accumulated_ticks = 0;
				frames_rendered = 0;
			}

			// Scene Editor & Inspector windows
			scene_editor_draw_ui(&scene_editor, &gui_context, game_object_manager_ptr, &scene, &gpu_device,
				&per_object_bind_group_layout, active_cam_pos, active_cam_forward, &deleted_handles);

			static GuiWindow gui_window_1 = {
				.name = "UI controls",
				.window_rect = {.position = {272, 204}, .size = {248, 292}, .z_order = 1},
				.is_expanded = false, .is_open = true, .is_resizable = true, .is_movable = true,
			};
			static GuiWindow gui_window_2 = {
				.name = "Window options",
				.window_rect = {.position = {532, 204}, .size = {248, 132}, .z_order = 2},
				.is_expanded = true, .is_open = false, .is_resizable = true, .is_movable = true,
			};

			gui_window_begin(&gui_context, &gui_window_1);
			gui_window_toggle(&gui_context, &gui_window_1, "Window options", &gui_window_2.is_open);
			static bool show_bezier = false;
			gui_window_toggle(&gui_context, &gui_window_1, "Bezier curve", &show_bezier);
			gui_window_slider_f32(&gui_context, &gui_window_1, &global_animation_rate, gpu_vec2_new(-5, 5), "Animation rate");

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
			gui_window_toggle(&gui_context, &gui_window_2, "Movable", &gui_window_2.is_movable);
			gui_window_toggle(&gui_context, &gui_window_2, "Resizable", &gui_window_2.is_resizable);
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
		else if (gallery_active)
		{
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

		// Viewport entity picking & 3D transform gizmo interaction
		if (!gallery_active && !gallery_just_closed && !mesh_gallery_is_open(&scene_editor.gallery))
		{
			scene_editor_update_viewport(&scene_editor, game_object_manager_ptr, &scene, &gpu_device,
				&per_object_bind_group_layout, &window, &gui_context, active_cam_pos, active_cam_forward,
				active_cam_up, active_cam_fov, mouse_x, mouse_y, window_width, window_height, show_mouse, &deleted_handles);
		}

		if (sb_count(deleted_handles) > 0)
		{
			if (has_character && !character_is_valid(game_object_manager_ptr, &character))
			{
				has_character = false;
			}
			sb_free(deleted_handles);
		}

		// Animation & Physics Update (paused while browsing the mesh gallery)
		if (gallery_active)
		{
			mesh_gallery_update_animations(&scene_editor.gallery, &scene, simulation_dt, current_frame);
		}
		else
		{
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
					.delta_time = delta_time,
					.global_animation_rate = real_from_f32(global_animation_rate),
					.frame_index = current_frame,
					.components_to_update = NULL,
				};
			}

			sb_push(current_task_data->components_to_update, animated_model_component);

			const bool component_update_limit_reached = sb_count(current_task_data->components_to_update) > num_updates_per_task;

			if (component_update_limit_reached)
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

		if (current_task_data)
		{
			TaskDesc animation_task_desc = {
				.task_function = animation_update_task,
				.argument = current_task_data,
			};
			Task* new_animation_task = task_system_add_task(&task_system, &animation_task_desc);
			sb_push(animation_tasks, new_animation_task);
			current_task_data = NULL;
		}

		// Need to wait on animation update
		task_system_wait_tasks(&task_system, animation_tasks);

		MEMORY_LOG(NULL, printf("\n\nEND FRAME"));
		//DISABLE_MEMORY_LOGGING();
		//MEMORY_LOG_STATS();

		u64 anim_update_end_time = time_now();
		last_anim_update_time_ms = time_seconds(anim_update_end_time - anim_update_start_time) * 1000.0;

		// Update Physics scene
		PhysicsBody* character_collider = NULL;
		Vec3 collider_target = vec3_zero;
		if (has_character && character_is_valid(game_object_manager_ptr, &character))
		{
			PhysicsBodyComponent* pb_comp = OBJECT_GET_COMPONENT(PhysicsBodyComponent, game_object_manager_ptr, character.root_object_handle);
			if (pb_comp && pb_comp->body)
			{
				character_collider = pb_comp->body;
				const TRS character_root = game_object_compute_global_transform(&game_object_manager, character.root_object_handle);
				collider_target = character_collider_center(character_root);
			}
		}

		if (reset_simulation)
		{
			if (scene_editor.drag.active)
			{
				scene_editor_end_drag(&scene_editor, game_object_manager_ptr, &scene, &gpu_device, &per_object_bind_group_layout);
			}
			physics_scene_reset(physics_scene);
		}
		else
		{
			if (character_collider && scene_editor.dragged_body != character_collider)
			{
				// Sweep from the previous pose so contacts see the player's velocity, including sprinting.
				character_collider->linear_velocity = real_gt(simulation_dt, REAL_ZERO)
					? vec3_scale(vec3_sub(collider_target, character_collider->position), real_inv(simulation_dt))
					: vec3_zero;
			}
			const i32 steps = real_to_i32(real_ceil(real_div(simulation_dt, max_physics_step)));
			if (steps > 0)
			{
				const real step_dt = real_div_i32(simulation_dt, steps);
				for (i32 i = 0; i < steps; ++i) { physics_scene_update(physics_scene, step_dt); }
			}
		}
		// Anchor the collider to the current player pose even on the reset frame.
		if (character_collider && scene_editor.dragged_body != character_collider)
		{
			character_collider->position = collider_target;
		}
		} // end !gallery_active Animation & Physics Update

		{	// Update camera and light views for this frame.
			Vec3 render_cam_pos = active_cam_pos;
			Vec3 render_cam_forward = active_cam_forward;
			Vec3 render_cam_up = active_cam_up;
			f32 render_cam_fov = active_cam_fov;
			Vec3 render_sun_dir = sun_direction;
			if (gallery_active)
			{
				mesh_gallery_get_camera(&scene_editor.gallery, &render_cam_pos, &render_cam_forward, &render_cam_up, &render_cam_fov);
				render_sun_dir = vec3_normalize(vec3_new(REAL(0.4), REAL(0.75), REAL(0.85)));
			}

			GlobalUniformStruct global_uniform_data = {};
			const Vec3 cam_target = vec3_add(render_cam_pos, render_cam_forward);
			global_uniform_data.view = gpu_mat4(mat4_look_at(render_cam_pos, cam_target, render_cam_up));
			const float near_plane = 0.01f, far_plane = 4000.0f;
			global_uniform_data.projection = gpu_mat4_perspective(render_cam_fov, (f32)extent.width / extent.height, near_plane, far_plane);
			global_uniform_data.light_dir = gpu_vec4_from_vec3(gpu_vec3(render_sun_dir), 0);
			if (renderer.cascades_enabled)
			{
				update_cascades(&global_uniform_data, render_sun_dir, render_cam_pos, render_cam_forward, near_plane, far_plane);
				for (u32 i = 0; i < SHADOW_CASCADE_COUNT; ++i)
                {
					gpu_write_buffer(&gpu_device, &(GpuBufferWriteInfo){
						&shadow_views[current_frame][i].buffer, sizeof(GpuMat4), &global_uniform_data.light_clip[i],
					});
                }
			}

			global_uniform_data.eye = gpu_vec4(vec4_from_vec3(render_cam_pos, REAL_ZERO));

			GpuBufferWriteInfo global_uniform_buffer_write_info = {
				.buffer = &camera_views[current_frame].buffer,
				.size = sizeof(GlobalUniformStruct),
				.data = &global_uniform_data,
			};
			gpu_write_buffer(&gpu_device, &global_uniform_buffer_write_info);
		}

		u32 mesh_count = 0;
		if (gallery_active)
		{
			const i32 vis_count = mesh_gallery_visible_count(&scene_editor.gallery);
			for (i32 v = 0; v < vis_count; ++v)
			{
				GpuBindGroup* bg = NULL;
				u32 idx_count = 0;
				if (!mesh_gallery_prepare_draw(&scene_editor.gallery, v, &scene, current_frame, &bg, &idx_count))
				{
					continue;
				}
				MeshDraw draw = {
					.object = bg,
					.index_count = idx_count,
					.disable_shadow_casting = true,
				};
				if (mesh_count == sb_count(meshes)) sb_push(meshes, draw);
				else meshes[mesh_count] = draw;
				++mesh_count;
			}
			mesh_gallery_draw_overlays(&scene_editor.gallery, &debug_draw_context);
			debug_draw_end_frame(&debug_draw_context, &gpu_device);
		}
		else
		{
		for (i64 idx = 0; idx < sb_count(game_object_manager.game_object_array); ++idx)
		{
			GameObjectHandle handle = {.idx = idx};
			if (!OBJECT_IS_VALID(game_object_manager_ptr, handle)) continue;
			ObjectRenderDataComponent* render = OBJECT_GET_COMPONENT(ObjectRenderDataComponent, game_object_manager_ptr, handle);
			if (!render || !OBJECT_GET_COMPONENT(TransformComponent, game_object_manager_ptr, handle)) continue;
			StaticModelComponent* model = OBJECT_GET_COMPONENT(StaticModelComponent, game_object_manager_ptr, handle);
			AnimatedModelComponent* animated = OBJECT_GET_COMPONENT(AnimatedModelComponent, game_object_manager_ptr, handle);
			if (!model && !animated) continue;

			render->uniform_data[current_frame]->model = gpu_mat4(trs_to_mat4(game_object_compute_global_transform(game_object_manager_ptr, handle)));
			MeshDraw draw = {
				.object = &render->bind_groups[current_frame],
				.index_count = model ? model->static_model.num_indices : animated->animated_model.num_indices,
				.disable_shadow_casting = model ? model->disable_shadow_casting : animated->disable_shadow_casting,
			};
			if (mesh_count == sb_count(meshes)) sb_push(meshes, draw);
			else meshes[mesh_count] = draw;
			++mesh_count;
		}

		// Render Physics Bodies
		{
			//FCS TODO: Need some directionality so we can see orientation/rotational changes on spheres...

			for (i32 body_idx = 0; body_idx < sb_count(physics_scene->bodies); ++body_idx)
			{
				const PhysicsBody* body = physics_scene->bodies[body_idx];
				if (body->hide_debug_draw) { continue; }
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

			scene_editor_draw_overlays(&scene_editor, game_object_manager_ptr, &debug_draw_context,
				active_cam_pos, active_cam_fov, show_mouse);

			debug_draw_end_frame(&debug_draw_context, &gpu_device);
		}
		} // end !gallery_active scene render collect

		deferred_render(&renderer, &gpu_device, command_buffer, &backbuffer_texture, &camera_views[current_frame],
			shadow_views[current_frame], meshes, mesh_count, &debug_draw_context);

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
	scene_editor_shutdown(&scene_editor, &gpu_device);
	scene_destroy(&scene, &gpu_device);

	sb_free(meshes);
	deferred_shutdown(&renderer, &gpu_device);
	debug_draw_shutdown(&gpu_device, &debug_draw_context);

	for (u32 frame = 0; frame < swapchain_count; ++frame)
	{
		destroy_view_buffer(&gpu_device, &camera_views[frame]);
		for (u32 i = 0; i < SHADOW_CASCADE_COUNT; ++i)
        {
			destroy_view_buffer(&gpu_device, &shadow_views[frame][i]);
        }
		gpu_destroy_command_buffer(&gpu_device, &command_buffers[frame]);
	}
	gpu_destroy_bind_group_layout(&gpu_device, &global_bind_group_layout);

    gui_shutdown(&gui_context);

	gpu_destroy_device(&gpu_device);

	game_object_manager_destroy(game_object_manager_ptr);

	task_system_shutdown(&task_system);

	return 0;
}

