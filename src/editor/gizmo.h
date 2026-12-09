#pragma once

#include "debug_draw.h"
#include "editor/gizmo_math.h"

static inline GpuVec4 gizmo_axis_color(i32 axis_idx, bool active)
{
	if (active) { return (GpuVec4){ 1.0f, 0.92f, 0.2f, 1.0f }; }
	switch (axis_idx)
	{
		case 0:  return (GpuVec4){ 0.95f, 0.22f, 0.22f, 1.0f };
		case 1:  return (GpuVec4){ 0.24f, 0.88f, 0.32f, 1.0f };
		default: return (GpuVec4){ 0.22f, 0.50f, 0.98f, 1.0f };
	}
}

static void gizmo_draw_plane_quad(DebugDrawContext* ctx, Vec3 origin, Vec3 u_axis, Vec3 v_axis,
	real lo, real hi, GpuVec4 color)
{
	DebugDrawList* list = debug_draw_get_current_draw_list(ctx, DEBUG_DRAW_TYPE_OVERLAY);
	const u32 base = sb_count(list->vertices);
	const Vec3 p0 = vec3_add(origin, vec3_add(vec3_scale(u_axis, lo), vec3_scale(v_axis, lo)));
	const Vec3 p1 = vec3_add(origin, vec3_add(vec3_scale(u_axis, hi), vec3_scale(v_axis, lo)));
	const Vec3 p2 = vec3_add(origin, vec3_add(vec3_scale(u_axis, hi), vec3_scale(v_axis, hi)));
	const Vec3 p3 = vec3_add(origin, vec3_add(vec3_scale(u_axis, lo), vec3_scale(v_axis, hi)));
	const Vec3 pts[4] = { p0, p1, p2, p3 };

	for (i32 i = 0; i < 4; ++i)
	{
		sb_push(list->vertices, ((DebugDrawVertex){
			.position = gpu_vec4_from_vec3(gpu_vec3(pts[i]), 1.0f),
			.color = color,
		}));
	}
	// Double-sided quad so plane handles are visible from either side.
	sb_push(list->indices, base + 0); sb_push(list->indices, base + 1); sb_push(list->indices, base + 2);
	sb_push(list->indices, base + 0); sb_push(list->indices, base + 2); sb_push(list->indices, base + 3);
	sb_push(list->indices, base + 0); sb_push(list->indices, base + 2); sb_push(list->indices, base + 1);
	sb_push(list->indices, base + 0); sb_push(list->indices, base + 3); sb_push(list->indices, base + 2);
}

static void gizmo_draw(DebugDrawContext* ctx, GizmoMode mode, const GizmoFrame* frame, GizmoHandle highlight)
{
	const real s = frame->size;
	const real shaft_radius = real_mul(s, REAL(0.022));

	if (mode == GIZMO_MODE_TRANSLATE)
	{
		const real shaft_end = real_mul(s, REAL(0.80));
		const real tip_end = real_mul(s, REAL(1.05));
		const real cone_radius = real_mul(s, REAL(0.075));

		for (i32 i = 0; i < 3; ++i)
		{
			const bool active = (highlight == (GizmoHandle)(GIZMO_HANDLE_X + i));
			const GpuVec4 col = gizmo_axis_color(i, active);
			const Vec3 p_shaft = vec3_add(frame->origin, vec3_scale(frame->axes[i], shaft_end));
			const Vec3 p_tip = vec3_add(frame->origin, vec3_scale(frame->axes[i], tip_end));
			debug_draw_cylinder(ctx, frame->origin, p_shaft, shaft_radius, 10, col, DEBUG_DRAW_TYPE_OVERLAY);
			debug_draw_cone(ctx, p_shaft, p_tip, cone_radius, 12, col, DEBUG_DRAW_TYPE_OVERLAY);
		}

		// Plane squares (XY, XZ, YZ)
		const i32 plane_u[3] = { 0, 0, 1 };
		const i32 plane_v[3] = { 1, 2, 2 };
		const i32 plane_c[3] = { 2, 1, 0 };
		const GizmoHandle plane_h[3] = { GIZMO_HANDLE_XY, GIZMO_HANDLE_XZ, GIZMO_HANDLE_YZ };
		const real lo = real_mul(s, REAL(0.24));
		const real hi = real_mul(s, REAL(0.48));
		for (i32 i = 0; i < 3; ++i)
		{
			const bool active = (highlight == plane_h[i]);
			GpuVec4 col = gizmo_axis_color(plane_c[i], active);
			col.w = active ? 0.78f : 0.42f;
			gizmo_draw_plane_quad(ctx, frame->origin, frame->axes[plane_u[i]], frame->axes[plane_v[i]], lo, hi, col);
		}
	}
	else if (mode == GIZMO_MODE_ROTATE)
	{
		const real ring_radius = real_mul(s, REAL(0.85));
		const real ring_thickness = real_mul(s, REAL(0.028));
		for (i32 i = 0; i < 3; ++i)
		{
			const bool active = (highlight == (GizmoHandle)(GIZMO_HANDLE_X + i));
			const GpuVec4 col = gizmo_axis_color(i, active);
			debug_draw_ring(ctx, frame->origin, frame->axes[i], ring_radius, ring_thickness, 36, col, DEBUG_DRAW_TYPE_OVERLAY);
		}
	}
	else if (mode == GIZMO_MODE_SCALE)
	{
		const real shaft_end = real_mul(s, REAL(0.88));
		const real cube_half = real_mul(s, REAL(0.075));
		const Quat box_rot = frame->rotation;

		for (i32 i = 0; i < 3; ++i)
		{
			const bool active = (highlight == (GizmoHandle)(GIZMO_HANDLE_X + i));
			const GpuVec4 col = gizmo_axis_color(i, active);
			const Vec3 p_end = vec3_add(frame->origin, vec3_scale(frame->axes[i], shaft_end));
			debug_draw_cylinder(ctx, frame->origin, p_end, shaft_radius, 10, col, DEBUG_DRAW_TYPE_OVERLAY);
			debug_draw_box(ctx, &(DebugDrawBox){
				.center = p_end,
				.orientation = box_rot,
				.half_extents = vec3_new(cube_half, cube_half, cube_half),
				.color = col,
				.draw_type = DEBUG_DRAW_TYPE_OVERLAY,
				.shade = false,
			});
		}

		// Uniform scale center cube
		const bool uniform_active = (highlight == GIZMO_HANDLE_UNIFORM);
		const GpuVec4 center_col = uniform_active ? (GpuVec4){1.0f, 0.92f, 0.2f, 1.0f} : (GpuVec4){0.92f, 0.94f, 0.96f, 1.0f};
		const real center_half = real_mul(s, REAL(0.095));
		debug_draw_box(ctx, &(DebugDrawBox){
			.center = frame->origin,
			.orientation = box_rot,
			.half_extents = vec3_new(center_half, center_half, center_half),
			.color = center_col,
			.draw_type = DEBUG_DRAW_TYPE_OVERLAY,
			.shade = false,
		});
	}
}
