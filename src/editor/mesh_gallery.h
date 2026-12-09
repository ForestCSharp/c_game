#pragma once

#include <stdio.h>
#include <string.h>

#include "app/app.h"
#include "basic_types.h"
#include "debug_draw.h"
#include "editor/mesh_gallery_catalog.h"
#include "editor/picking.h"
#include "game_object/game_object.h"
#include "gpu/gpu.h"
#include "gui.h"
#include "math/math_lib.h"
#include "scene/scene.h"
#include "stretchy_buffer.h"

typedef enum MeshGalleryMode
{
	MESH_GALLERY_CLOSED = 0,
	MESH_GALLERY_STATIC,
	MESH_GALLERY_SKINNED,
} MeshGalleryMode;

typedef struct MeshGalleryItem
{
	MeshGalleryCatalogEntry catalog;
	bool gpu_ready;
	bool load_failed;
	i32 scene_model_idx; // index into scene->static_models or scene->animated_models

	// Per-item preview GPU resources (owned by MeshGallery)
	sbuffer(GpuBuffer) uniform_buffers;
	sbuffer(ObjectUniformStruct*) uniform_data;
	sbuffer(GpuBindGroup) bind_groups;
	GpuBuffer joint_buffer; // skinned items only
	GpuMat4* mapped_joints; // skinned items only
	real anim_time;
	real yaw;
	real hover_t;

	Vec3 bounds_min;
	Vec3 bounds_max;
} MeshGalleryItem;

typedef struct MeshGallerySelection
{
	char path[256];
	bool is_skinned;
	Vec3 default_scale;
	Vec3 spawn_pos;
} MeshGallerySelection;

typedef struct MeshGallery
{
	MeshGalleryMode mode;
	bool scanned;
	bool suppress_click;
	bool lmb_was_down;

	Vec3 pending_spawn_pos;
	i32 hovered_visible_idx; // index in [0, visible_count) or -1

	sbuffer(MeshGalleryItem) items;
	sbuffer(i32) visible_indices; // indices into `items` for the currently active mode
	MeshGalleryLayout layout;
} MeshGallery;

static inline bool mesh_gallery_is_open(const MeshGallery* gallery)
{
	return gallery && gallery->mode != MESH_GALLERY_CLOSED;
}

static void mesh_gallery_init(MeshGallery* gallery)
{
	*gallery = (MeshGallery){
		.mode = MESH_GALLERY_CLOSED,
		.hovered_visible_idx = -1,
	};
}

static void mesh_gallery_shutdown(MeshGallery* gallery, GpuDevice* gpu_device)
{
	if (!gallery) { return; }
	for (i32 i = 0; i < sb_count(gallery->items); ++i)
	{
		MeshGalleryItem* item = &gallery->items[i];
		if (gpu_device && item->gpu_ready)
		{
			for (i32 j = 0; j < sb_count(item->bind_groups); ++j)
			{
				gpu_destroy_bind_group(gpu_device, &item->bind_groups[j]);
			}
			for (i32 j = 0; j < sb_count(item->uniform_buffers); ++j)
			{
				gpu_destroy_buffer(gpu_device, &item->uniform_buffers[j]);
			}
			if (item->catalog.kind == MESH_GALLERY_ASSET_SKINNED)
			{
				gpu_destroy_buffer(gpu_device, &item->joint_buffer);
			}
		}
		sb_free(item->bind_groups);
		sb_free(item->uniform_buffers);
		sb_free(item->uniform_data);
	}
	sb_free(gallery->items);
	sb_free(gallery->visible_indices);
	*gallery = (MeshGallery){ .hovered_visible_idx = -1 };
}

static bool mesh_gallery_prepare_item_gpu(MeshGalleryItem* item, Scene* scene,
	GpuDevice* gpu_device, GpuBindGroupLayout* per_object_layout)
{
	if (item->gpu_ready) { return true; }
	if (item->load_failed || !scene || !gpu_device || !per_object_layout) { return false; }

	const u32 swapchain_count = gpu_get_swapchain_count(gpu_device);

	if (item->catalog.kind == MESH_GALLERY_ASSET_STATIC)
	{
		SceneStaticModelEntry* entry = scene_get_or_load_static_model_entry(scene, gpu_device, item->catalog.path);
		if (!entry)
		{
			item->load_failed = true;
			printf("Mesh gallery: skipping unreadable static mesh '%s'\n", item->catalog.path);
			return false;
		}
		item->scene_model_idx = (i32)(entry - scene->static_models);
		item->bounds_min = entry->model.bounds_min;
		item->bounds_max = entry->model.bounds_max;

		for (u32 f = 0; f < swapchain_count; ++f)
		{
			ObjectUniformStruct init_ubo = { .model = gpu_mat4(mat4_identity), .is_skinned = false, .joint_offset = 0 };
			GpuBuffer ubo_buf;
			gpu_create_buffer(gpu_device, &(GpuBufferCreateInfo){
				.usage = GPU_BUFFER_USAGE_STORAGE_BUFFER,
				.is_cpu_visible = true,
				.size = sizeof(ObjectUniformStruct),
				.data = &init_ubo,
			}, &ubo_buf);
			sb_push(item->uniform_buffers, ubo_buf);
			sb_push(item->uniform_data, (ObjectUniformStruct*)gpu_map_buffer(gpu_device, &ubo_buf));

			GpuBindGroup bg;
			gpu_create_bind_group(gpu_device, &(GpuBindGroupCreateInfo){ .layout = per_object_layout }, &bg);
			GpuResourceWrite writes[3] = {
				{ .binding_index = 0, .type = GPU_BINDING_TYPE_BUFFER, .buffer_binding = { .buffer = &ubo_buf } },
				{ .binding_index = 1, .type = GPU_BINDING_TYPE_BUFFER, .buffer_binding = { .buffer = &entry->model.vertex_buffer } },
				{ .binding_index = 2, .type = GPU_BINDING_TYPE_BUFFER, .buffer_binding = { .buffer = &entry->model.index_buffer } },
			};
			gpu_update_bind_group(gpu_device, &(GpuBindGroupUpdateInfo){
				.bind_group = &bg, .num_writes = 3, .writes = writes,
			});
			sb_push(item->bind_groups, bg);
		}
		item->gpu_ready = true;
		return true;
	}
	else if (item->catalog.kind == MESH_GALLERY_ASSET_SKINNED)
	{
		SceneAnimatedModelEntry* entry = scene_get_or_load_animated_model_entry(scene, gpu_device, item->catalog.path);
		if (!entry)
		{
			item->load_failed = true;
			printf("Mesh gallery: skipping unreadable skinned mesh '%s'\n", item->catalog.path);
			return false;
		}
		item->scene_model_idx = (i32)(entry - scene->animated_models);
		item->bounds_min = entry->model.bounds_min;
		item->bounds_max = entry->model.bounds_max;

		gpu_create_buffer(gpu_device, &(GpuBufferCreateInfo){
			.usage = GPU_BUFFER_USAGE_STORAGE_BUFFER,
			.is_cpu_visible = true,
			.size = entry->model.joints_buffer_size * swapchain_count,
			.data = NULL,
		}, &item->joint_buffer);
		item->mapped_joints = (GpuMat4*)gpu_map_buffer(gpu_device, &item->joint_buffer);
		item->anim_time = entry->model.baked_animation.start_time;

		// Seed all swapchain joint slices with keyframe 0 so frame 0 renders cleanly immediately.
		for (u32 f = 0; f < swapchain_count; ++f)
		{
			GpuMat4* dst = item->mapped_joints + (size_t)f * (size_t)entry->model.num_joints;
			animated_model_update_animation(&entry->model, entry->model.baked_animation.start_time, dst);
		}

		for (u32 f = 0; f < swapchain_count; ++f)
		{
			ObjectUniformStruct init_ubo = {
				.model = gpu_mat4(mat4_identity),
				.is_skinned = true,
				.joint_offset = f * (u32)entry->model.num_joints,
			};
			GpuBuffer ubo_buf;
			gpu_create_buffer(gpu_device, &(GpuBufferCreateInfo){
				.usage = GPU_BUFFER_USAGE_STORAGE_BUFFER,
				.is_cpu_visible = true,
				.size = sizeof(ObjectUniformStruct),
				.data = &init_ubo,
			}, &ubo_buf);
			sb_push(item->uniform_buffers, ubo_buf);
			sb_push(item->uniform_data, (ObjectUniformStruct*)gpu_map_buffer(gpu_device, &ubo_buf));

			GpuBindGroup bg;
			gpu_create_bind_group(gpu_device, &(GpuBindGroupCreateInfo){ .layout = per_object_layout }, &bg);
			GpuResourceWrite writes[6] = {
				{ .binding_index = 0, .type = GPU_BINDING_TYPE_BUFFER, .buffer_binding = { .buffer = &ubo_buf } },
				{ .binding_index = 1, .type = GPU_BINDING_TYPE_BUFFER, .buffer_binding = { .buffer = &entry->model.static_vertex_buffer } },
				{ .binding_index = 2, .type = GPU_BINDING_TYPE_BUFFER, .buffer_binding = { .buffer = &entry->model.index_buffer } },
				{ .binding_index = 3, .type = GPU_BINDING_TYPE_BUFFER, .buffer_binding = { .buffer = &entry->model.skinned_vertex_buffer } },
				{ .binding_index = 4, .type = GPU_BINDING_TYPE_BUFFER, .buffer_binding = { .buffer = &entry->model.inverse_bind_matrices_buffer } },
				{ .binding_index = 5, .type = GPU_BINDING_TYPE_BUFFER, .buffer_binding = { .buffer = &item->joint_buffer } },
			};
			gpu_update_bind_group(gpu_device, &(GpuBindGroupUpdateInfo){
				.bind_group = &bg, .num_writes = 6, .writes = writes,
			});
			sb_push(item->bind_groups, bg);
		}
		item->gpu_ready = true;
		return true;
	}
	return false;
}

static void mesh_gallery_open(MeshGallery* gallery, MeshGalleryMode mode, Vec3 spawn_pos,
	Scene* scene, GpuDevice* gpu_device, GpuBindGroupLayout* per_object_layout)
{
	if (!gallery || mode == MESH_GALLERY_CLOSED) { return; }

	if (!gallery->scanned)
	{
		sbuffer(MeshGalleryCatalogEntry) discovered = NULL;
		mesh_gallery_scan_directory("data/meshes", &discovered);
		for (i32 i = 0; i < sb_count(discovered); ++i)
		{
			MeshGalleryItem item = {
				.catalog = discovered[i],
				.scene_model_idx = -1,
			};
			sb_push(gallery->items, item);
		}
		sb_free(discovered);
		gallery->scanned = true;
	}

	sb_free(gallery->visible_indices);
	const MeshGalleryAssetKind wanted = (mode == MESH_GALLERY_SKINNED)
		? MESH_GALLERY_ASSET_SKINNED
		: MESH_GALLERY_ASSET_STATIC;

	for (i32 i = 0; i < sb_count(gallery->items); ++i)
	{
		if (gallery->items[i].catalog.kind != wanted) { continue; }
		if (mesh_gallery_prepare_item_gpu(&gallery->items[i], scene, gpu_device, per_object_layout))
		{
			gallery->items[i].yaw = REAL(0.45);
			gallery->items[i].hover_t = REAL_ZERO;
			sb_push(gallery->visible_indices, i);
		}
	}

	gallery->mode = mode;
	gallery->pending_spawn_pos = spawn_pos;
	gallery->hovered_visible_idx = -1;
	gallery->suppress_click = true;
	gallery->lmb_was_down = true;
}

static void mesh_gallery_close(MeshGallery* gallery)
{
	if (!gallery) { return; }
	gallery->mode = MESH_GALLERY_CLOSED;
	gallery->hovered_visible_idx = -1;
}

static void mesh_gallery_update_layout(MeshGallery* gallery, i32 screen_w, i32 screen_h)
{
	const f32 aspect = (screen_h > 0) ? ((f32)screen_w / (f32)screen_h) : 1.0f;
	gallery->layout = mesh_gallery_compute_layout(sb_count(gallery->visible_indices), aspect, 45.0f);
}

static void mesh_gallery_get_camera(const MeshGallery* gallery, Vec3* out_pos, Vec3* out_fwd, Vec3* out_up, f32* out_fov)
{
	if (out_pos) { *out_pos = gallery->layout.cam_pos; }
	if (out_fwd) { *out_fwd = gallery->layout.cam_forward; }
	if (out_up)  { *out_up  = gallery->layout.cam_up; }
	if (out_fov) { *out_fov = gallery->layout.cam_fov; }
}

// Updates turntable rotation, raycast hover, draws gallery HUD + projected mesh labels,
// and handles click-to-spawn / Cancel. Returns true and populates `out_selection` when a mesh is clicked.
static bool mesh_gallery_update_and_draw_ui(MeshGallery* gallery, GuiContext* gui, Window* window,
	real dt, i32 mouse_x, i32 mouse_y, i32 screen_w, i32 screen_h, MeshGallerySelection* out_selection)
{
	if (!mesh_gallery_is_open(gallery)) { return false; }

	mesh_gallery_update_layout(gallery, screen_w, screen_h);
	const MeshGalleryLayout* layout = &gallery->layout;
	const i32 vis_count = sb_count(gallery->visible_indices);

	const f32 bar_h = 44.0f;
	const bool over_top_bar = (mouse_y < (i32)bar_h);
	if (over_top_bar)
	{
		gallery->hovered_visible_idx = -1;
	}
	else
	{
		const Ray ray = ray_from_screen(layout->cam_pos, layout->cam_forward, layout->cam_up, layout->cam_fov,
			real_from_i32(mouse_x), real_from_i32(mouse_y), real_from_i32(screen_w), real_from_i32(screen_h));
		gallery->hovered_visible_idx = mesh_gallery_pick_cell(layout, ray);
	}

	// Check click-to-spawn BEFORE drawing gallery HUD so closing transitions cleanly to the scene on the same frame.
	const bool lmb_down = window_input_pressed(window, KEY_LEFT_MOUSE);
	const bool lmb_pressed = lmb_down && !gallery->lmb_was_down;
	gallery->lmb_was_down = lmb_down;

	if (gallery->suppress_click)
	{
		if (!lmb_down) { gallery->suppress_click = false; }
	}
	else if (lmb_pressed && !over_top_bar
		&& gallery->hovered_visible_idx >= 0
		&& gallery->hovered_visible_idx < vis_count)
	{
		const MeshGalleryItem* chosen = &gallery->items[gallery->visible_indices[gallery->hovered_visible_idx]];
		if (out_selection)
		{
			memset(out_selection, 0, sizeof(*out_selection));
			snprintf(out_selection->path, sizeof(out_selection->path), "%s", chosen->catalog.path);
			out_selection->is_skinned = (chosen->catalog.kind == MESH_GALLERY_ASSET_SKINNED);
			out_selection->default_scale = mesh_gallery_default_spawn_scale(
				chosen->bounds_min, chosen->bounds_max, out_selection->is_skinned);
			out_selection->spawn_pos = gallery->pending_spawn_pos;
		}
		mesh_gallery_close(gallery);
		return true;
	}

	// Draw top gallery HUD bar
	const GuiStyle* style = &gui->style;
	const GuiRect top_bar = gui_rect(0.0f, 0.0f, (f32)screen_w, bar_h);
	gui_fill_rect(gui, top_bar, (GpuVec4){ 0.09f, 0.11f, 0.14f, 0.92f });

	const char* title = (gallery->mode == MESH_GALLERY_SKINNED)
		? "Skinned Mesh Gallery"
		: "Static Mesh Gallery";
	const GuiRect title_rect = gui_rect(16.0f, 0.0f, 260.0f, bar_h);
	gui_draw_text(gui, title, &title_rect, GUI_ALIGN_LEFT, style->text_size + 2.0f, style->text);

	char hint_buf[160];
	if (gallery->hovered_visible_idx >= 0 && gallery->hovered_visible_idx < vis_count)
	{
		const MeshGalleryItem* hov = &gallery->items[gallery->visible_indices[gallery->hovered_visible_idx]];
		snprintf(hint_buf, sizeof(hint_buf), "Click to spawn: %s", hov->catalog.path);
	}
	else if (vis_count == 0)
	{
		snprintf(hint_buf, sizeof(hint_buf), "No matching .glb meshes found in data/meshes/");
	}
	else
	{
		snprintf(hint_buf, sizeof(hint_buf), "Click a mesh to spawn  (%d available)  |  Esc to cancel", vis_count);
	}
	const GuiRect hint_rect = gui_rect(280.0f, 0.0f, fmaxf(100.0f, (f32)screen_w - 430.0f), bar_h);
	gui_draw_text(gui, hint_buf, &hint_rect, GUI_ALIGN_CENTER, style->detail_size,
		gallery->hovered_visible_idx >= 0 ? style->accent : style->muted_text);

	const f32 cancel_w = 124.0f;
	const f32 cancel_h = 28.0f;
	if (gui_button(gui, "Cancel (Esc)",
		gpu_vec2_new((f32)screen_w - cancel_w - 14.0f, (bar_h - cancel_h) * 0.5f),
		gpu_vec2_new(cancel_w, cancel_h)) == GUI_CLICKED)
	{
		mesh_gallery_close(gallery);
		return false;
	}

	// Smoothly advance per-item turntable rotation and hover zoom
	const real hover_step = real_clamp(real_mul(dt, REAL_INT(12)), REAL_ZERO, REAL_ONE);
	for (i32 v = 0; v < vis_count; ++v)
	{
		MeshGalleryItem* item = &gallery->items[gallery->visible_indices[v]];
		const bool is_hovered = (v == gallery->hovered_visible_idx);
		const real spin_speed = is_hovered ? REAL(1.2) : REAL(0.45);
		item->yaw = real_add(item->yaw, real_mul(dt, spin_speed));
		if (real_gt(item->yaw, REAL_TWO_PI))
		{
			item->yaw = real_sub(item->yaw, REAL_TWO_PI);
		}
		const real target_h = is_hovered ? REAL_ONE : REAL_ZERO;
		item->hover_t = real_add(item->hover_t, real_mul(real_sub(target_h, item->hover_t), hover_step));
	}

	// Draw projected name pill under each visible tile
	for (i32 v = 0; v < vis_count; ++v)
	{
		const MeshGalleryItem* item = &gallery->items[gallery->visible_indices[v]];
		const Vec3 c = mesh_gallery_cell_center(layout, v);
		const Vec3 label_world = vec3_new(c.x, real_sub(c.y, real_mul(layout->cell_h, REAL(0.40))), c.z);
		GpuVec2 label_screen = {0};
		if (!world_to_screen(label_world, layout->cam_pos, layout->cam_forward, layout->cam_up, layout->cam_fov,
			real_from_i32(screen_w), real_from_i32(screen_h), &label_screen))
		{
			continue;
		}
		const bool is_hovered = (v == gallery->hovered_visible_idx);
		const f32 pill_w = 168.0f;
		const f32 pill_h = 22.0f;
		const GuiRect pill = gui_rect(label_screen.x - pill_w * 0.5f, label_screen.y - pill_h * 0.5f, pill_w, pill_h);
		gui_fill_rect(gui, pill, is_hovered
			? (GpuVec4){ 0.20f, 0.26f, 0.36f, 0.94f }
			: (GpuVec4){ 0.09f, 0.11f, 0.14f, 0.80f });
		gui_draw_text(gui, item->catalog.label, &pill, GUI_ALIGN_CENTER, style->detail_size,
			is_hovered ? style->accent : style->text);
	}

	return false;
}

static void mesh_gallery_update_animations(MeshGallery* gallery, Scene* scene, real dt, u32 frame_idx)
{
	if (!mesh_gallery_is_open(gallery) || gallery->mode != MESH_GALLERY_SKINNED || !scene) { return; }

	const i32 vis_count = sb_count(gallery->visible_indices);
	for (i32 v = 0; v < vis_count; ++v)
	{
		MeshGalleryItem* item = &gallery->items[gallery->visible_indices[v]];
		if (!item->gpu_ready || item->scene_model_idx < 0 || item->scene_model_idx >= sb_count(scene->animated_models))
		{
			continue;
		}
		AnimatedModel* model = &scene->animated_models[item->scene_model_idx].model;
		const real start_t = model->baked_animation.start_time;
		const real end_t = model->baked_animation.end_time;
		const real dur = real_sub(end_t, start_t);
		item->anim_time = real_add(item->anim_time, dt);
		if (real_gt(dur, REAL(0.001)))
		{
			while (real_gt(item->anim_time, end_t)) { item->anim_time = real_sub(item->anim_time, dur); }
			while (real_lt(item->anim_time, start_t)) { item->anim_time = real_add(item->anim_time, dur); }
		}
		else
		{
			item->anim_time = start_t;
		}
		GpuMat4* dst = item->mapped_joints + (size_t)frame_idx * (size_t)model->num_joints;
		animated_model_update_animation(model, item->anim_time, dst);
	}
}

static i32 mesh_gallery_visible_count(const MeshGallery* gallery)
{
	return mesh_gallery_is_open(gallery) ? sb_count(gallery->visible_indices) : 0;
}

static bool mesh_gallery_prepare_draw(MeshGallery* gallery, i32 visible_idx, Scene* scene, u32 frame_idx,
	GpuBindGroup** out_bind_group, u32* out_index_count)
{
	if (!mesh_gallery_is_open(gallery) || !scene || visible_idx < 0 || visible_idx >= sb_count(gallery->visible_indices))
	{
		return false;
	}
	MeshGalleryItem* item = &gallery->items[gallery->visible_indices[visible_idx]];
	if (!item->gpu_ready || frame_idx >= (u32)sb_count(item->bind_groups)) { return false; }

	const Vec3 center = mesh_gallery_cell_center(&gallery->layout, visible_idx);
	const real scale_mult = real_add(REAL_ONE, real_mul(item->hover_t, REAL(0.12)));
	const TRS trs = mesh_gallery_cell_trs(center, item->bounds_min, item->bounds_max,
		gallery->layout.target_mesh_size, item->yaw, scale_mult);
	item->uniform_data[frame_idx]->model = gpu_mat4(trs_to_mat4(trs));

	if (item->catalog.kind == MESH_GALLERY_ASSET_STATIC)
	{
		if (item->scene_model_idx < 0 || item->scene_model_idx >= sb_count(scene->static_models)) { return false; }
		*out_index_count = (u32)scene->static_models[item->scene_model_idx].model.num_indices;
	}
	else
	{
		if (item->scene_model_idx < 0 || item->scene_model_idx >= sb_count(scene->animated_models)) { return false; }
		*out_index_count = (u32)scene->animated_models[item->scene_model_idx].model.num_indices;
	}
	*out_bind_group = &item->bind_groups[frame_idx];
	return true;
}

static void mesh_gallery_draw_overlays(const MeshGallery* gallery, DebugDrawContext* debug_ctx)
{
	if (!mesh_gallery_is_open(gallery) || !debug_ctx) { return; }

	const MeshGalleryLayout* layout = &gallery->layout;
	const Vec3 card_half = vec3_new(
		real_mul(layout->cell_w, REAL(0.43)),
		real_mul(layout->cell_h, REAL(0.43)),
		REAL(0.25));
	const Vec3 frame_half = vec3_new(
		real_mul(layout->cell_w, REAL(0.435)),
		real_mul(layout->cell_h, REAL(0.435)),
		REAL(0.3));

	const i32 vis_count = sb_count(gallery->visible_indices);
	for (i32 v = 0; v < vis_count; ++v)
	{
		const bool is_hovered = (v == gallery->hovered_visible_idx);
		const Vec3 c = mesh_gallery_cell_center(layout, v);
		const Vec3 back_center = vec3_new(c.x, c.y, REAL_INT(-13));

		// Studio card backdrop behind each mesh
		debug_draw_box(debug_ctx, &(DebugDrawBox){
			.center = back_center,
			.orientation = quat_identity,
			.half_extents = card_half,
			.color = is_hovered
				? (GpuVec4){ 0.20f, 0.26f, 0.36f, 1.0f }
				: (GpuVec4){ 0.13f, 0.15f, 0.19f, 1.0f },
			.draw_type = DEBUG_DRAW_TYPE_SOLID,
			.shade = false,
		});

		// Crisp tile border (highlighted on hover)
		debug_draw_box(debug_ctx, &(DebugDrawBox){
			.center = vec3_new(c.x, c.y, REAL(-12.5)),
			.orientation = quat_identity,
			.half_extents = frame_half,
			.color = is_hovered
				? (GpuVec4){ 1.0f, 0.85f, 0.25f, 1.0f }
				: (GpuVec4){ 0.34f, 0.40f, 0.50f, 1.0f },
			.draw_type = DEBUG_DRAW_TYPE_WIREFRAME,
			.shade = false,
		});
	}
}
