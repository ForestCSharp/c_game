#pragma once

#include "basic_types.h"
#include "math/math_lib.h"
#include "editor/picking.h"

typedef enum GizmoMode
{
	GIZMO_MODE_TRANSLATE = 0,
	GIZMO_MODE_ROTATE = 1,
	GIZMO_MODE_SCALE = 2,
} GizmoMode;

typedef enum GizmoHandle
{
	GIZMO_HANDLE_NONE = 0,
	GIZMO_HANDLE_X,
	GIZMO_HANDLE_Y,
	GIZMO_HANDLE_Z,
	GIZMO_HANDLE_XY,
	GIZMO_HANDLE_XZ,
	GIZMO_HANDLE_YZ,
	GIZMO_HANDLE_UNIFORM,
} GizmoHandle;

typedef struct GizmoFrame
{
	Vec3 origin;
	Quat rotation;
	Vec3 axes[3]; // orthonormal world-space X, Y, Z handle directions
	real size;    // world-space handle length
} GizmoFrame;

typedef struct GizmoDragState
{
	bool active;
	GizmoMode mode;
	GizmoHandle handle;
	GizmoFrame start_frame;
	Vec3 start_hit_point;
	Vec3 start_hit_dir;
	real start_axis_t;
	Vec3 cam_right;
	Vec3 cam_forward;
} GizmoDragState;

static inline real gizmo_compute_world_size(Vec3 cam_pos, Vec3 origin, f32 fov_degrees)
{
	const real dist = vec3_length(vec3_sub(origin, cam_pos));
	const real tan_half = real_tan(degrees_to_radians(real_half(real_from_f32(fov_degrees))));
	return real_max(REAL(0.5), real_mul(real_mul(dist, tan_half), REAL(0.28)));
}

static inline GizmoFrame gizmo_build_frame(Vec3 origin, Quat entity_rot, GizmoMode mode, bool local_space,
	Vec3 cam_pos, f32 fov_degrees)
{
	const bool use_local = local_space || (mode == GIZMO_MODE_SCALE);
	const Quat basis_rot = use_local ? entity_rot : quat_identity;
	return (GizmoFrame){
		.origin = origin,
		.rotation = basis_rot,
		.axes = {
			quat_rotate_vec3(basis_rot, vec3_new(REAL_ONE, REAL_ZERO, REAL_ZERO)),
			quat_rotate_vec3(basis_rot, vec3_new(REAL_ZERO, REAL_ONE, REAL_ZERO)),
			quat_rotate_vec3(basis_rot, vec3_new(REAL_ZERO, REAL_ZERO, REAL_ONE)),
		},
		.size = gizmo_compute_world_size(cam_pos, origin, fov_degrees),
	};
}

static inline GizmoHandle gizmo_hit_test(Ray ray, GizmoMode mode, const GizmoFrame* frame)
{
	const real s = frame->size;
	GizmoHandle best = GIZMO_HANDLE_NONE;
	real best_t = REAL_INT(1000000);

	if (mode == GIZMO_MODE_TRANSLATE)
	{
		// Test 3 axis shafts first
		const real axis_threshold = real_mul(s, REAL(0.095));
		for (i32 i = 0; i < 3; ++i)
		{
			const Vec3 a = vec3_add(frame->origin, vec3_scale(frame->axes[i], real_mul(s, REAL(0.12))));
			const Vec3 b = vec3_add(frame->origin, vec3_scale(frame->axes[i], real_mul(s, REAL(1.08))));
			real ray_t = REAL_ZERO;
			real dist = REAL_ZERO;
			ray_closest_to_segment(ray, a, b, NULL, &ray_t, &dist);
			if (real_le(dist, axis_threshold) && real_lt(ray_t, best_t))
			{
				best_t = ray_t;
				best = (GizmoHandle)(GIZMO_HANDLE_X + i);
			}
		}

		// Test 3 plane squares (XY=normal Z, XZ=normal Y, YZ=normal X)
		const i32 plane_u[3] = { 0, 0, 1 };
		const i32 plane_v[3] = { 1, 2, 2 };
		const i32 plane_n[3] = { 2, 1, 0 };
		const GizmoHandle plane_handles[3] = { GIZMO_HANDLE_XY, GIZMO_HANDLE_XZ, GIZMO_HANDLE_YZ };
		const real lo = real_mul(s, REAL(0.22));
		const real hi = real_mul(s, REAL(0.52));

		for (i32 i = 0; i < 3; ++i)
		{
			real t = REAL_ZERO;
			if (!ray_intersect_plane(ray, frame->origin, frame->axes[plane_n[i]], &t)) { continue; }
			const Vec3 rel = vec3_sub(ray_at(ray, t), frame->origin);
			const real u = vec3_dot(rel, frame->axes[plane_u[i]]);
			const real v = vec3_dot(rel, frame->axes[plane_v[i]]);
			if (real_ge(u, lo) && real_le(u, hi) && real_ge(v, lo) && real_le(v, hi) && real_lt(t, best_t))
			{
				best_t = t;
				best = plane_handles[i];
			}
		}
	}
	else if (mode == GIZMO_MODE_ROTATE)
	{
		const real ring_radius = real_mul(s, REAL(0.85));
		const real ring_band = real_mul(s, REAL(0.11));
		for (i32 i = 0; i < 3; ++i)
		{
			real t = REAL_ZERO;
			if (!ray_intersect_plane(ray, frame->origin, frame->axes[i], &t)) { continue; }
			const Vec3 hit = ray_at(ray, t);
			const real r = vec3_length(vec3_sub(hit, frame->origin));
			if (real_le(real_abs(real_sub(r, ring_radius)), ring_band) && real_lt(t, best_t))
			{
				best_t = t;
				best = (GizmoHandle)(GIZMO_HANDLE_X + i);
			}
		}
	}
	else if (mode == GIZMO_MODE_SCALE)
	{
		real center_t = REAL_ZERO;
		if (ray_intersect_sphere(ray, frame->origin, real_mul(s, REAL(0.15)), &center_t))
		{
			return GIZMO_HANDLE_UNIFORM;
		}
		const real axis_threshold = real_mul(s, REAL(0.095));
		for (i32 i = 0; i < 3; ++i)
		{
			const Vec3 a = vec3_add(frame->origin, vec3_scale(frame->axes[i], real_mul(s, REAL(0.16))));
			const Vec3 b = vec3_add(frame->origin, vec3_scale(frame->axes[i], real_mul(s, REAL(1.04))));
			real ray_t = REAL_ZERO;
			real dist = REAL_ZERO;
			ray_closest_to_segment(ray, a, b, NULL, &ray_t, &dist);
			if (real_le(dist, axis_threshold) && real_lt(ray_t, best_t))
			{
				best_t = ray_t;
				best = (GizmoHandle)(GIZMO_HANDLE_X + i);
			}
		}
	}

	return best;
}

static inline Vec3 gizmo_plane_normal_for_handle(const GizmoFrame* frame, GizmoHandle handle)
{
	switch (handle)
	{
		case GIZMO_HANDLE_XY: return frame->axes[2];
		case GIZMO_HANDLE_XZ: return frame->axes[1];
		case GIZMO_HANDLE_YZ: return frame->axes[0];
		default:              return vec3_new(REAL_ZERO, REAL_ONE, REAL_ZERO);
	}
}

static inline bool gizmo_drag_begin(GizmoDragState* drag, Ray ray, GizmoMode mode, GizmoHandle handle,
	const GizmoFrame* frame, Vec3 cam_forward, Vec3 cam_up)
{
	*drag = (GizmoDragState){
		.active = false,
		.mode = mode,
		.handle = handle,
		.start_frame = *frame,
		.cam_forward = vec3_normalize(cam_forward),
		.cam_right = vec3_normalize(vec3_cross(vec3_normalize(cam_forward), cam_up)),
	};

	if (handle == GIZMO_HANDLE_NONE) { return false; }

	if (mode == GIZMO_MODE_TRANSLATE)
	{
		if (handle >= GIZMO_HANDLE_X && handle <= GIZMO_HANDLE_Z)
		{
			const Vec3 axis = frame->axes[handle - GIZMO_HANDLE_X];
			if (!ray_closest_to_line(ray, frame->origin, axis, &drag->start_axis_t, NULL, NULL))
			{
				return false;
			}
			drag->active = true;
			return true;
		}
		if (handle >= GIZMO_HANDLE_XY && handle <= GIZMO_HANDLE_YZ)
		{
			const Vec3 n = gizmo_plane_normal_for_handle(frame, handle);
			real t = REAL_ZERO;
			if (!ray_intersect_plane(ray, frame->origin, n, &t)) { return false; }
			drag->start_hit_point = ray_at(ray, t);
			drag->active = true;
			return true;
		}
	}
	else if (mode == GIZMO_MODE_ROTATE)
	{
		if (handle >= GIZMO_HANDLE_X && handle <= GIZMO_HANDLE_Z)
		{
			const Vec3 axis = frame->axes[handle - GIZMO_HANDLE_X];
			real t = REAL_ZERO;
			if (!ray_intersect_plane(ray, frame->origin, axis, &t)) { return false; }
			const Vec3 rel = vec3_sub(ray_at(ray, t), frame->origin);
			if (real_lt(vec3_length_squared(rel), REAL(1e-6))) { return false; }
			drag->start_hit_dir = vec3_normalize(rel);
			drag->active = true;
			return true;
		}
	}
	else if (mode == GIZMO_MODE_SCALE)
	{
		if (handle >= GIZMO_HANDLE_X && handle <= GIZMO_HANDLE_Z)
		{
			const Vec3 axis = frame->axes[handle - GIZMO_HANDLE_X];
			if (!ray_closest_to_line(ray, frame->origin, axis, &drag->start_axis_t, NULL, NULL))
			{
				return false;
			}
			drag->active = true;
			return true;
		}
		if (handle == GIZMO_HANDLE_UNIFORM)
		{
			real t = REAL_ZERO;
			if (!ray_intersect_plane(ray, frame->origin, drag->cam_forward, &t)) { return false; }
			drag->start_hit_point = ray_at(ray, t);
			drag->active = true;
			return true;
		}
	}

	return false;
}

static inline Vec3 gizmo_drag_compute_translation_delta(const GizmoDragState* drag, Ray ray)
{
	if (!drag->active || drag->mode != GIZMO_MODE_TRANSLATE) { return vec3_zero; }

	if (drag->handle >= GIZMO_HANDLE_X && drag->handle <= GIZMO_HANDLE_Z)
	{
		const Vec3 axis = drag->start_frame.axes[drag->handle - GIZMO_HANDLE_X];
		real cur_t = drag->start_axis_t;
		if (!ray_closest_to_line(ray, drag->start_frame.origin, axis, &cur_t, NULL, NULL))
		{
			return vec3_zero;
		}
		return vec3_scale(axis, real_sub(cur_t, drag->start_axis_t));
	}

	if (drag->handle >= GIZMO_HANDLE_XY && drag->handle <= GIZMO_HANDLE_YZ)
	{
		const Vec3 n = gizmo_plane_normal_for_handle(&drag->start_frame, drag->handle);
		real t = REAL_ZERO;
		if (!ray_intersect_plane(ray, drag->start_frame.origin, n, &t)) { return vec3_zero; }
		return vec3_sub(ray_at(ray, t), drag->start_hit_point);
	}

	return vec3_zero;
}

static inline Quat gizmo_drag_compute_rotation_delta(const GizmoDragState* drag, Ray ray)
{
	if (!drag->active || drag->mode != GIZMO_MODE_ROTATE) { return quat_identity; }
	if (drag->handle < GIZMO_HANDLE_X || drag->handle > GIZMO_HANDLE_Z) { return quat_identity; }

	const Vec3 axis = drag->start_frame.axes[drag->handle - GIZMO_HANDLE_X];
	real t = REAL_ZERO;
	if (!ray_intersect_plane(ray, drag->start_frame.origin, axis, &t)) { return quat_identity; }
	const Vec3 rel = vec3_sub(ray_at(ray, t), drag->start_frame.origin);
	if (real_lt(vec3_length_squared(rel), REAL(1e-6))) { return quat_identity; }

	const Vec3 cur_dir = vec3_normalize(rel);
	const real sin_a = vec3_dot(vec3_cross(drag->start_hit_dir, cur_dir), axis);
	const real cos_a = vec3_dot(drag->start_hit_dir, cur_dir);
	const real angle = real_atan2(sin_a, cos_a);
	return quat_new(axis, angle);
}

static inline Vec3 gizmo_drag_compute_scale_factors(const GizmoDragState* drag, Ray ray)
{
	if (!drag->active || drag->mode != GIZMO_MODE_SCALE) { return vec3_one; }
	const real min_scale = REAL(0.05);

	if (drag->handle >= GIZMO_HANDLE_X && drag->handle <= GIZMO_HANDLE_Z)
	{
		const i32 idx = drag->handle - GIZMO_HANDLE_X;
		const Vec3 axis = drag->start_frame.axes[idx];
		real cur_t = drag->start_axis_t;
		if (!ray_closest_to_line(ray, drag->start_frame.origin, axis, &cur_t, NULL, NULL))
		{
			return vec3_one;
		}
		const real delta = real_div(real_sub(cur_t, drag->start_axis_t), drag->start_frame.size);
		const real factor = real_max(min_scale, real_add(REAL_ONE, delta));
		Vec3 out = vec3_one;
		out.v[idx] = factor;
		return out;
	}

	if (drag->handle == GIZMO_HANDLE_UNIFORM)
	{
		real t = REAL_ZERO;
		if (!ray_intersect_plane(ray, drag->start_frame.origin, drag->cam_forward, &t))
		{
			return vec3_one;
		}
		const Vec3 diff = vec3_sub(ray_at(ray, t), drag->start_hit_point);
		const real delta = real_div(vec3_dot(diff, drag->cam_right), drag->start_frame.size);
		const real factor = real_max(min_scale, real_add(REAL_ONE, delta));
		return vec3_new(factor, factor, factor);
	}

	return vec3_one;
}
