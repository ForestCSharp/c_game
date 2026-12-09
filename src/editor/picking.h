#pragma once

#include "basic_types.h"
#include "math/math_lib.h"
#include "physics/physics.h"

typedef struct Ray
{
	Vec3 origin;
	Vec3 dir; // unit vector
} Ray;

static inline Ray ray_from_screen(Vec3 cam_pos, Vec3 cam_forward, Vec3 cam_up, f32 fov_degrees,
	real mouse_x, real mouse_y, real screen_w, real screen_h)
{
	const Vec3 f = vec3_normalize(cam_forward);
	const Vec3 s = vec3_normalize(vec3_cross(f, cam_up));
	const Vec3 u = vec3_cross(s, f);

	const real safe_w = real_gt(screen_w, REAL_ZERO) ? screen_w : REAL_ONE;
	const real safe_h = real_gt(screen_h, REAL_ZERO) ? screen_h : REAL_ONE;
	const real aspect = real_div(safe_w, safe_h);
	const real half_fov_rad = degrees_to_radians(real_half(real_from_f32(fov_degrees)));
	const real tan_half_fov = real_tan(half_fov_rad);

	// Screen (0,0) is top-left, NDC (-1,+1) is top-left and (+1,-1) is bottom-right.
	const real ndc_x = real_sub(real_div(real_double(mouse_x), safe_w), REAL_ONE);
	const real ndc_y = real_sub(REAL_ONE, real_div(real_double(mouse_y), safe_h));

	const Vec3 right_offset = vec3_scale(s, real_mul(ndc_x, real_mul(aspect, tan_half_fov)));
	const Vec3 up_offset = vec3_scale(u, real_mul(ndc_y, tan_half_fov));
	const Vec3 dir = vec3_normalize(vec3_add(f, vec3_add(right_offset, up_offset)));
	return (Ray){ .origin = cam_pos, .dir = dir };
}

static inline bool world_to_screen(Vec3 world_pos, Vec3 cam_pos, Vec3 cam_forward, Vec3 cam_up, f32 fov_degrees,
	real screen_w, real screen_h, GpuVec2* out_screen)
{
	const Vec3 f = vec3_normalize(cam_forward);
	const Vec3 s = vec3_normalize(vec3_cross(f, cam_up));
	const Vec3 u = vec3_cross(s, f);

	const Vec3 rel = vec3_sub(world_pos, cam_pos);
	const real z = vec3_dot(rel, f);
	if (real_le(z, REAL(0.01))) { return false; }

	const real safe_w = real_gt(screen_w, REAL_ZERO) ? screen_w : REAL_ONE;
	const real safe_h = real_gt(screen_h, REAL_ZERO) ? screen_h : REAL_ONE;
	const real aspect = real_div(safe_w, safe_h);
	const real half_fov_rad = degrees_to_radians(real_half(real_from_f32(fov_degrees)));
	const real tan_half_fov = real_tan(half_fov_rad);

	const real denom_y = real_mul(z, tan_half_fov);
	const real denom_x = real_mul(denom_y, aspect);
	if (real_le(real_abs(denom_x), REAL(1e-6)) || real_le(real_abs(denom_y), REAL(1e-6))) { return false; }

	const real ndc_x = real_div(vec3_dot(rel, s), denom_x);
	const real ndc_y = real_div(vec3_dot(rel, u), denom_y);
	if (out_screen)
	{
		out_screen->x = real_to_f32(real_mul(real_half(real_add(ndc_x, REAL_ONE)), safe_w));
		out_screen->y = real_to_f32(real_mul(real_half(real_sub(REAL_ONE, ndc_y)), safe_h));
	}
	return true;
}

static inline Vec3 ray_at(Ray ray, real t)
{
	return vec3_add(ray.origin, vec3_scale(ray.dir, t));
}

static inline bool ray_intersect_plane(Ray ray, Vec3 plane_origin, Vec3 plane_normal, real* out_t)
{
	const real denom = vec3_dot(ray.dir, plane_normal);
	if (real_lt(real_abs(denom), REAL(1e-5))) { return false; }
	const real t = real_div(vec3_dot(vec3_sub(plane_origin, ray.origin), plane_normal), denom);
	if (real_lt(t, REAL_ZERO)) { return false; }
	if (out_t) { *out_t = t; }
	return true;
}

static inline bool ray_intersect_sphere(Ray ray, Vec3 center, real radius, real* out_t)
{
	const Vec3 oc = vec3_sub(ray.origin, center);
	const real b = vec3_dot(oc, ray.dir);
	const real c = real_sub(vec3_dot(oc, oc), real_mul(radius, radius));
	const real disc = real_sub(real_mul(b, b), c);
	if (real_lt(disc, REAL_ZERO)) { return false; }
	const real root = real_sqrt(disc);
	real t = real_sub(real_neg(b), root);
	if (real_lt(t, REAL_ZERO))
	{
		t = real_add(real_neg(b), root);
		if (real_lt(t, REAL_ZERO)) { return false; }
	}
	if (out_t) { *out_t = t; }
	return true;
}

// Works with both unit and non-unit ray.dir (t stays in the same parametric units as ray.dir).
static inline bool ray_intersect_aabb(Ray ray, Vec3 bmin, Vec3 bmax, real* out_t)
{
	real t_min = REAL_ZERO;
	real t_max = REAL_INT(1000000);

	for (i32 axis = 0; axis < 3; ++axis)
	{
		const real o = ray.origin.v[axis];
		const real d = ray.dir.v[axis];
		const real lo = bmin.v[axis];
		const real hi = bmax.v[axis];

		if (real_lt(real_abs(d), REAL(1e-6)))
		{
			if (real_lt(o, lo) || real_gt(o, hi)) { return false; }
		}
		else
		{
			real t0 = real_div(real_sub(lo, o), d);
			real t1 = real_div(real_sub(hi, o), d);
			if (real_gt(t0, t1))
			{
				const real tmp = t0;
				t0 = t1;
				t1 = tmp;
			}
			if (real_gt(t0, t_min)) { t_min = t0; }
			if (real_lt(t1, t_max)) { t_max = t1; }
			if (real_gt(t_min, t_max)) { return false; }
		}
	}

	if (real_lt(t_max, REAL_ZERO)) { return false; }
	if (out_t) { *out_t = real_ge(t_min, REAL_ZERO) ? t_min : t_max; }
	return true;
}

static inline bool ray_intersect_obb(Ray ray, Vec3 center, Quat orientation, Vec3 bmin, Vec3 bmax, real* out_t)
{
	const Quat inv_rot = quat_inverse(orientation);
	const Ray local_ray = {
		.origin = quat_rotate_vec3(inv_rot, vec3_sub(ray.origin, center)),
		.dir = quat_rotate_vec3(inv_rot, ray.dir),
	};
	return ray_intersect_aabb(local_ray, bmin, bmax, out_t);
}

static inline bool ray_intersect_transformed_aabb(Ray ray, TRS world_trs, Vec3 local_min, Vec3 local_max, real* out_t)
{
	if (real_lt(real_abs(world_trs.scale.x), REAL(1e-5)) ||
		real_lt(real_abs(world_trs.scale.y), REAL(1e-5)) ||
		real_lt(real_abs(world_trs.scale.z), REAL(1e-5)))
	{
		return false;
	}

	const Quat inv_rot = quat_inverse(world_trs.rotation);
	const Vec3 rel_o = quat_rotate_vec3(inv_rot, vec3_sub(ray.origin, world_trs.translation));
	const Vec3 rel_d = quat_rotate_vec3(inv_rot, ray.dir);

	const Ray local_ray = {
		.origin = vec3_new(
			real_div(rel_o.x, world_trs.scale.x),
			real_div(rel_o.y, world_trs.scale.y),
			real_div(rel_o.z, world_trs.scale.z)
		),
		.dir = vec3_new(
			real_div(rel_d.x, world_trs.scale.x),
			real_div(rel_d.y, world_trs.scale.y),
			real_div(rel_d.z, world_trs.scale.z)
		),
	};
	return ray_intersect_aabb(local_ray, local_min, local_max, out_t);
}

static inline bool ray_intersect_physics_body(Ray ray, const PhysicsBody* body, real* out_t)
{
	if (!body) { return false; }
	switch (body->shape.type)
	{
		case SHAPE_TYPE_SPHERE:
			return ray_intersect_sphere(ray, body->position, body->shape.sphere.radius, out_t);
		case SHAPE_TYPE_BOX:
			return ray_intersect_obb(ray, body->position, body->orientation,
				body->shape.box.bounds.min, body->shape.box.bounds.max, out_t);
		case SHAPE_TYPE_CONVEX:
			return ray_intersect_obb(ray, body->position, body->orientation,
				body->shape.convex.bounds.min, body->shape.convex.bounds.max, out_t);
	}
	return false;
}

// Finds closest point between ray (t_ray >= 0) and infinite line (line_origin + t_line * line_dir).
// line_dir must be normalized.
static inline bool ray_closest_to_line(Ray ray, Vec3 line_origin, Vec3 line_dir,
	real* out_line_t, real* out_ray_t, real* out_dist)
{
	const Vec3 w0 = vec3_sub(ray.origin, line_origin);
	const real b = vec3_dot(ray.dir, line_dir);
	const real denom = real_sub(REAL_ONE, real_mul(b, b));
	if (real_lt(denom, REAL(1e-5))) { return false; }

	const real d = vec3_dot(ray.dir, w0);
	const real e = vec3_dot(line_dir, w0);

	real t_ray = real_div(real_sub(real_mul(b, e), d), denom);
	real t_line = real_div(real_sub(e, real_mul(b, d)), denom);
	if (real_lt(t_ray, REAL_ZERO))
	{
		t_ray = REAL_ZERO;
		t_line = e;
	}

	if (out_line_t) { *out_line_t = t_line; }
	if (out_ray_t) { *out_ray_t = t_ray; }
	if (out_dist)
	{
		const Vec3 p_ray = ray_at(ray, t_ray);
		const Vec3 p_line = vec3_add(line_origin, vec3_scale(line_dir, t_line));
		*out_dist = vec3_length(vec3_sub(p_ray, p_line));
	}
	return true;
}

// Closest distance from ray (t >= 0) to line segment [seg_a, seg_b].
static inline void ray_closest_to_segment(Ray ray, Vec3 seg_a, Vec3 seg_b,
	real* out_seg_u, real* out_ray_t, real* out_dist)
{
	const Vec3 ab = vec3_sub(seg_b, seg_a);
	const real seg_len = vec3_length(ab);
	if (real_lt(seg_len, REAL(1e-6)))
	{
		const real t_ray = real_max(REAL_ZERO, vec3_dot(vec3_sub(seg_a, ray.origin), ray.dir));
		if (out_seg_u) { *out_seg_u = REAL_ZERO; }
		if (out_ray_t) { *out_ray_t = t_ray; }
		if (out_dist) { *out_dist = vec3_length(vec3_sub(ray_at(ray, t_ray), seg_a)); }
		return;
	}

	const Vec3 dir = vec3_scale(ab, real_inv(seg_len));
	real line_t = REAL_ZERO;
	real ray_t = REAL_ZERO;
	if (!ray_closest_to_line(ray, seg_a, dir, &line_t, &ray_t, NULL))
	{
		line_t = REAL_ZERO;
	}
	const real clamped_t = real_clamp(line_t, REAL_ZERO, seg_len);
	const Vec3 pt_seg = vec3_add(seg_a, vec3_scale(dir, clamped_t));
	ray_t = real_max(REAL_ZERO, vec3_dot(vec3_sub(pt_seg, ray.origin), ray.dir));

	if (out_seg_u) { *out_seg_u = real_div(clamped_t, seg_len); }
	if (out_ray_t) { *out_ray_t = ray_t; }
	if (out_dist) { *out_dist = vec3_length(vec3_sub(ray_at(ray, ray_t), pt_seg)); }
}

// Scales a PhysicsBody's collision shape cleanly relative to baseline shape parameters.
static inline void physics_body_set_box_half_extents(PhysicsBody* body, Vec3 half_extents)
{
	assert(body && body->shape.type == SHAPE_TYPE_BOX);
	const real min_extent = REAL(0.25);
	const Vec3 clamped = vec3_new(
		real_max(min_extent, half_extents.x),
		real_max(min_extent, half_extents.y),
		real_max(min_extent, half_extents.z)
	);
	body->shape.box = box_shape_create(clamped);
}

static inline void physics_body_set_sphere_radius(PhysicsBody* body, real radius)
{
	assert(body && body->shape.type == SHAPE_TYPE_SPHERE);
	body->shape.sphere.radius = real_max(REAL(0.25), radius);
}

static inline void physics_body_scale_convex_from_points(PhysicsBody* body, const Vec3* base_points, i32 num_points, Vec3 scale_factors)
{
	assert(body && body->shape.type == SHAPE_TYPE_CONVEX && base_points && num_points >= 4);
	const real min_scale = REAL(0.05);
	const Vec3 s = vec3_new(
		real_max(min_scale, scale_factors.x),
		real_max(min_scale, scale_factors.y),
		real_max(min_scale, scale_factors.z)
	);
	sbuffer(Vec3) scaled = NULL;
	sb_reserve(scaled, num_points);
	for (i32 i = 0; i < num_points; ++i)
	{
		sb_push(scaled, vec3_mul_componentwise(base_points[i], s));
	}
	ConvexShape new_shape = convex_shape_create(scaled, num_points);
	sb_free(scaled);
	convex_hull_destroy(&body->shape.convex.hull);
	body->shape.convex = new_shape;
}
