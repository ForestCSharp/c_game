#pragma once

#include "basic_types.h"
#include "math/math_lib.h"
#include "stretchy_buffer.h"
#include "physics/convex_helpers.h"

// Linear Complementary Problems
#include "math/lcp.h"

typedef enum ShapeType
{
	SHAPE_TYPE_SPHERE,
	SHAPE_TYPE_BOX,
	SHAPE_TYPE_CONVEX,
} ShapeType;

typedef struct SphereShape
{
	real radius;
} SphereShape;

enum { NUM_BOX_POINTS = 8 };

typedef struct BoxShape
{
	Vec3 points[NUM_BOX_POINTS];
	Bounds bounds;
	Vec3 center_of_mass;
} BoxShape;

// creates a box from some arbitrary number of points by expanding a bounding box
BoxShape box_shape_create(const Vec3 in_extents)
{
	const real w = in_extents.x;
	const real h = in_extents.y;
	const real d = in_extents.z;

	Vec3 box_points[NUM_BOX_POINTS] = {
		vec3_new(real_neg(w), real_neg(h), d),
		vec3_new(          w,  real_neg(h), d),
		vec3_new(real_neg(w),           h,  d),
		vec3_new(          w,            h,  d),

		vec3_new(real_neg(w), real_neg(h), real_neg(d)),
		vec3_new(          w,  real_neg(h), real_neg(d)),
		vec3_new(real_neg(w),           h,  real_neg(d)),
		vec3_new(          w,            h,  real_neg(d)),
	};

	Bounds bounds = bounds_init();
	bounds_expand_points(&bounds, box_points, ARRAY_COUNT(box_points));

	const Vec3 center_of_mass = vec3_scale(vec3_add(bounds.min, bounds.max), REAL_HALF);
	
	return (BoxShape) {
		.points = {
			vec3_new(bounds.min.x, bounds.min.y, bounds.min.z),
			vec3_new(bounds.max.x, bounds.min.y, bounds.min.z),
			vec3_new(bounds.min.x, bounds.max.y, bounds.min.z),
			vec3_new(bounds.min.x, bounds.min.y, bounds.max.z),

			vec3_new(bounds.max.x, bounds.max.y, bounds.max.z),
			vec3_new(bounds.min.x, bounds.max.y, bounds.max.z),
			vec3_new(bounds.max.x, bounds.min.y, bounds.max.z),
			vec3_new(bounds.max.x, bounds.max.y, bounds.min.z)
		},
		.bounds = bounds,
		.center_of_mass = center_of_mass,
	};
}

typedef struct ConvexShape
{
	ConvexHull hull;
	Bounds bounds;
	Mat3 inertia_tensor;
	Vec3 center_of_mass;
} ConvexShape;

#define USE_MONTE_CARLO_CALCULATION 1

ConvexShape convex_shape_create(const Vec3* in_points, const i32 in_num_points)
{
	ConvexHull hull = convex_hull_create(in_points, in_num_points);

	Bounds bounds = bounds_init();
	bounds_expand_points(&bounds, in_points, in_num_points);

	#if USE_MONTE_CARLO_CALCULATION
	const Mat3 inertia_tensor = convex_hull_calculate_inertia_tensor_monte_carlo(&hull);
	const Vec3 center_of_mass = convex_hull_calculate_center_of_mass_monte_carlo(&hull);
	#else 
	const Mat3 inertia_tensor = convex_hull_calculate_inertia_tensor(&hull);
	const Vec3 center_of_mass = convex_hull_calculate_center_of_mass(&hull);
	#endif // USE_MONTE_CARLO_CALCULATION

	return (ConvexShape) {
		.hull = hull,
		.bounds = bounds,
		.inertia_tensor = inertia_tensor,
		.center_of_mass = center_of_mass,
	};
}

typedef struct Shape
{
	ShapeType type;	
	union
	{
		SphereShape sphere;
		BoxShape box;
		ConvexShape convex;
	};
} Shape;

Mat3 shape_get_inertia_tensor_matrix(Shape* in_shape)
{
	switch (in_shape->type)
	{
		case SHAPE_TYPE_SPHERE:			
		{
			const SphereShape sphere = in_shape->sphere;
			const real sphere_radius = sphere.radius;
			const real sphere_radius_squared = real_mul(sphere_radius, sphere_radius);
			const real sphere_tensor_value = real_mul(REAL_RATIO(2, 5), sphere_radius_squared);
			Mat3 sphere_tensor = mat3_zero;
			sphere_tensor.d[0][0] = sphere_tensor_value;
			sphere_tensor.d[1][1] = sphere_tensor_value;
			sphere_tensor.d[2][2] = sphere_tensor_value;
			return sphere_tensor;
		}
		case SHAPE_TYPE_BOX:
		{	
			const BoxShape box = in_shape->box;
			const real dx = real_sub(box.bounds.max.x, box.bounds.min.x);
			const real dy = real_sub(box.bounds.max.y, box.bounds.min.y);
			const real dz = real_sub(box.bounds.max.z, box.bounds.min.z);

			const real dx2 = real_mul(dx, dx);
			const real dy2 = real_mul(dy, dy);
			const real dz2 = real_mul(dz, dz);

			// Inertia tensor for box centered at (0,0,0)
			Mat3 box_tensor = mat3_zero;
			box_tensor.d[0][0] = real_div_i32(real_add(dy2, dz2), 12);
			box_tensor.d[1][1] = real_div_i32(real_add(dx2, dz2), 12);
			box_tensor.d[2][2] = real_div_i32(real_add(dx2, dy2), 12);

			// Use parallel axis theorem to handle box not centered at origin
			const Vec3 cm = vec3_new(
				real_half(real_add(box.bounds.max.x, box.bounds.min.x)),
				real_half(real_add(box.bounds.max.y, box.bounds.min.y)),
				real_half(real_add(box.bounds.max.z, box.bounds.min.z))
			);

			const Vec3 r = vec3_sub(vec3_zero, cm);
			const real r_l2 = vec3_length_squared(r);

			Mat3 pat_tensor = {
				.columns[0] = vec3_new(real_sub(r_l2, real_mul(r.x, r.x)), real_mul(r.x, r.y), real_mul(r.x, r.z)),
				.columns[1] = vec3_new(real_mul(r.y, r.x), real_sub(r_l2, real_mul(r.y, r.y)), real_mul(r.y, r.z)),
				.columns[2] = vec3_new(real_mul(r.z, r.x), real_mul(r.z, r.y), real_sub(r_l2, real_mul(r.z, r.z)))
			};

			return mat3_add_mat3(box_tensor, pat_tensor);
		}
		case SHAPE_TYPE_CONVEX:
		{
			return in_shape->convex.inertia_tensor;
		}
	}
	assert(false);
}

// Round trip from the spawn position to spawn + travel and back, with smooth reversals.
typedef struct PhysicsLinearMover
{
	Vec3 travel;
	real period; // Seconds per round trip. Zero leaves velocity under the caller's control.
	real elapsed;
} PhysicsLinearMover;

typedef struct PhysicsBody
{
	Vec3 position;
	Quat orientation;
	Vec3 linear_velocity;
	Vec3 angular_velocity;
	Shape shape;
	real inverse_mass;
	real elasticity;
	real friction;

	GpuVec3 debug_color;
	bool hide_debug_draw;
	PhysicsLinearMover mover;

} PhysicsBody;

typedef struct PhysicsContact
{
	Vec3 point_on_a_world;	
	Vec3 point_on_b_world;
	Vec3 point_on_a_local;
	Vec3 point_on_b_local;

	Vec3 normal; // Points from B toward A.
	real separation_distance;
	real time_of_impact;

	PhysicsBody* body_a;
	PhysicsBody* body_b;
} PhysicsContact;


// GJK and EPA repeatedly query the same pose in different directions.
typedef struct PhysicsSupportShape
{
	const PhysicsBody* body;
	Vec3 box_points[NUM_BOX_POINTS];
} PhysicsSupportShape;

static void physics_support_shape_init(PhysicsSupportShape* shape, const PhysicsBody* body)
{
	shape->body = body;
	if (body->shape.type == SHAPE_TYPE_BOX)
	{
		for (i32 i = 0; i < NUM_BOX_POINTS; ++i)
		{
			shape->box_points[i] = vec3_add(quat_rotate_vec3(body->orientation, body->shape.box.points[i]), body->position);
		}
	}
}

// Returns point on a convex shape that's furthest in a particular direction
static Vec3 physics_body_support(const PhysicsSupportShape* shape, const Vec3 in_dir, const real in_bias)
{	
	const PhysicsBody* in_body = shape->body;
	switch(in_body->shape.type)
	{
		case SHAPE_TYPE_SPHERE:
		{
			const SphereShape* sphere = &in_body->shape.sphere;
			return vec3_add(in_body->position, vec3_scale(in_dir, real_add(sphere->radius, in_bias)));
		}
		case SHAPE_TYPE_BOX:
		{
			Vec3 max_point = shape->box_points[0];
			real max_distance = vec3_dot(in_dir, max_point);

			for (i32 point_idx = 1; point_idx < NUM_BOX_POINTS; ++point_idx)
			{
				const Vec3 current_point = shape->box_points[point_idx];
				const real current_distance = vec3_dot(in_dir, current_point);
				if (real_gt(current_distance, max_distance))
				{
					max_point = current_point;
					max_distance = current_distance;
				}
			}

			if (in_bias.raw == 0) { return max_point; }
			return vec3_add(max_point, vec3_scale(in_dir, in_bias));
		}
		case SHAPE_TYPE_CONVEX:
		{
			const ConvexShape* convex = &in_body->shape.convex;
			const ConvexHull* hull = &convex->hull;	
			i32 num_convex_points = sb_count(hull->points);
			assert(num_convex_points > 0);

			Vec3 max_point = vec3_add(quat_rotate_vec3(in_body->orientation, hull->points[0]), in_body->position);
			real max_distance = vec3_dot(in_dir, max_point);

			for (i32 point_idx = 1; point_idx < num_convex_points; ++point_idx)
			{
				const Vec3 current_point = vec3_add(quat_rotate_vec3(in_body->orientation, hull->points[point_idx]), in_body->position);
				const real current_distance = vec3_dot(in_dir, current_point);
				if (real_gt(current_distance, max_distance))
				{
					max_point = current_point;
					max_distance = current_distance;
				}
			}

			if (in_bias.raw == 0) { return max_point; }
			return vec3_add(max_point, vec3_scale(in_dir, in_bias));
		}
	}

	assert(false);
	return vec3_zero;
}

/** Calls physics_body_support on both bodies when in_dir is already a unit vector */
static inline MinkowskiPoint physics_bodies_support_unit(const PhysicsSupportShape* in_body_a, const PhysicsSupportShape* in_body_b, const Vec3 unit_dir, const real in_bias)
{
	MinkowskiPoint out_point;
	out_point.pt_a = physics_body_support(in_body_a, unit_dir, in_bias);
	out_point.pt_b = physics_body_support(in_body_b, vec3_negate(unit_dir), in_bias);
	out_point.xyz = vec3_sub(out_point.pt_a, out_point.pt_b);
	return out_point;
}

/** Calls physics_body_support on both bodies, storing the results as well as their difference */
static MinkowskiPoint physics_bodies_support(const PhysicsSupportShape* in_body_a, const PhysicsSupportShape* in_body_b, const Vec3 in_dir, const real in_bias)
{
	// For non-sphere shapes with zero bias, support only depends on direction sign/ratios,
	// so we can skip expensive normalization unless coordinates are very large.
	if (in_bias.raw == 0 &&
		in_body_a->body->shape.type != SHAPE_TYPE_SPHERE &&
		in_body_b->body->shape.type != SHAPE_TYPE_SPHERE)
	{
#if USE_FIXED_PRECISION
		const i64 max_dir = MAX(real_abs_raw_i64(in_dir.x), MAX(real_abs_raw_i64(in_dir.y), real_abs_raw_i64(in_dir.z)));
		if (max_dir < ((i64)1 << 44)) // |dir| < 4096: dot with world coords cannot overflow Q32.32
		{
			return physics_bodies_support_unit(in_body_a, in_body_b, in_dir, REAL_ZERO);
		}
#else
		return physics_bodies_support_unit(in_body_a, in_body_b, in_dir, REAL_ZERO);
#endif
	}

	const Vec3 normalized_dir = vec3_normalize(in_dir);
	return physics_bodies_support_unit(in_body_a, in_body_b, normalized_dir, in_bias);
}

typedef struct EpaTri
{
	i32 a;
	i32 b;
	i32 c;
	Vec3 normal;
	real dist_to_origin;
} EpaTri;

static inline EpaTri epa_tri_make(i32 a, i32 b, i32 c, const MinkowskiPoint* points)
{
	const Vec3 pa = points[a].xyz;
	const Vec3 ab = vec3_sub(points[b].xyz, pa);
	const Vec3 ac = vec3_sub(points[c].xyz, pa);
	const Vec3 normal = vec3_normalize(vec3_cross(ab, ac));
	const real dist_to_origin = real_abs(vec3_dot(normal, vec3_negate(pa)));
	return (EpaTri){
		.a = a, .b = b, .c = c,
		.normal = normal,
		.dist_to_origin = dist_to_origin,
	};
}

static inline real epa_tri_signed_distance(const EpaTri* tri, const Vec3 pt, const MinkowskiPoint* points)
{
	return vec3_dot(tri->normal, vec3_sub(pt, points[tri->a].xyz));
}

static inline i32 epa_find_dangling_edges(const EpaTri* tris, i32 num_tris, ConvexEdge* out_dangling_edges, i32 max_edges)
{
	i32 num_edges = 0;
	for (i32 i = 0; i < num_tris; ++i)
	{
		const EpaTri t1 = tris[i];
		const ConvexEdge edges[3] = {
			{ .a = t1.a, .b = t1.b },
			{ .a = t1.b, .b = t1.c },
			{ .a = t1.c, .b = t1.a },
		};
		i32 counts[3] = { 0, 0, 0 };
		for (i32 j = 0; j < num_tris; ++j)
		{
			if (j == i) { continue; }
			const EpaTri t2 = tris[j];
			const ConvexEdge e2[3] = {
				{ .a = t2.a, .b = t2.b },
				{ .a = t2.b, .b = t2.c },
				{ .a = t2.c, .b = t2.a },
			};
			for (i32 e = 0; e < 3; ++e)
			{
				if (convex_edge_equals(edges[e], e2[0]) ||
					convex_edge_equals(edges[e], e2[1]) ||
					convex_edge_equals(edges[e], e2[2]))
				{
					counts[e] += 1;
				}
			}
		}
		for (i32 e = 0; e < 3; ++e)
		{
			if (counts[e] == 0 && num_edges < max_edges) { out_dangling_edges[num_edges++] = edges[e]; }
		}
	}
	return num_edges;
}

static void physics_bodies_epa_expand(
	const PhysicsSupportShape* in_body_a,
	const PhysicsSupportShape* in_body_b,
	const real in_bias, 
	const MinkowskiPoint in_simplex_points[4],
	Vec3* out_point_on_a,
	Vec3* out_point_on_b
)
{
	enum { EPA_MAX_ITERS = 64, EPA_MAX_POINTS = 4 + EPA_MAX_ITERS, EPA_MAX_TRIS = 256, EPA_MAX_EDGES = 128 };
	MinkowskiPoint points[EPA_MAX_POINTS];
	EpaTri tris[EPA_MAX_TRIS];
	ConvexEdge dangling_edges[EPA_MAX_EDGES];
	i32 num_points = 0;
	i32 num_tris = 0;

	// Add points from in_simplex_points and determine center
	Vec3 center = vec3_zero;
	for (i32 i = 0; i < 4; ++i)
	{
		points[num_points++] = in_simplex_points[i];
		center = vec3_add(center, in_simplex_points[i].xyz);
	}
	center = vec3_scale(center, REAL(0.25));

	// Build up triangles with cached normals and distances
	for (i32 i = 0; i < 4; ++i)
	{
		const i32 j = (i + 1) % 4;	
		const i32 k = (i + 2) % 4;
		const i32 unused_idx = (i + 3) % 4;

		EpaTri tri = epa_tri_make(i, j, k, points);
		if (real_gt(epa_tri_signed_distance(&tri, points[unused_idx].xyz, points), REAL_ZERO))
		{
			SWAP(i32, tri.a, tri.b);
			tri.normal = vec3_negate(tri.normal);
		}
		tris[num_tris++] = tri;
	}

	const real point_eps = REAL(0.001);

	// Expand the simplex to find the closest face of the CSO to the origin
	for (i32 iter = 0; iter < EPA_MAX_ITERS; ++iter)
	{
		i32 idx = 0;
		real min_dist = tris[0].dist_to_origin;
		for (i32 i = 1; i < num_tris; ++i)
		{
			if (real_lt(tris[i].dist_to_origin, min_dist))
			{
				min_dist = tris[i].dist_to_origin;
				idx = i;
			}
		}

		const Vec3 normal = tris[idx].normal;
		const MinkowskiPoint new_point = physics_bodies_support_unit(in_body_a, in_body_b, normal, in_bias);

		// if w already exists, we can't expand further
		bool duplicate = false;
		for (i32 i = 0; i < num_points; ++i)
		{
			if (vec3_length_lt(vec3_sub(new_point.xyz, points[i].xyz), point_eps))
			{
				duplicate = true;
				break;
			}
		}
		if (duplicate) { break; }

		// if distance isn't beyond origin, can't expand
		if (real_le(epa_tri_signed_distance(&tris[idx], new_point.xyz, points), REAL(1e-5)))
		{
			break;
		}

		// Add new point
		const i32 new_idx = num_points;
		points[num_points++] = new_point;

		// Remove triangles that face this point (swap-remove)
		i32 num_removed = 0;
		for (i32 i = 0; i < num_tris; )
		{
			if (real_gt(epa_tri_signed_distance(&tris[i], new_point.xyz, points), REAL_ZERO))
			{
				tris[i] = tris[--num_tris];
				num_removed += 1;
			}
			else
			{
				++i;
			}
		}
		if (num_removed == 0)
		{
			break;
		}

		// Find dangling edges
		const i32 num_edges = epa_find_dangling_edges(tris, num_tris, dangling_edges, EPA_MAX_EDGES);
		if (num_edges == 0 || num_tris + num_edges > EPA_MAX_TRIS)
		{
			break;
		}

		for (i32 i = 0; i < num_edges; ++i)
		{
			const ConvexEdge edge = dangling_edges[i];
			EpaTri tri = epa_tri_make(new_idx, edge.b, edge.a, points);
			if (real_gt(epa_tri_signed_distance(&tri, center, points), REAL_ZERO))
			{
				SWAP(i32, tri.b, tri.c);
				tri.normal = vec3_negate(tri.normal);
			}
			tris[num_tris++] = tri;
		}
	}

	i32 tri_idx = 0;
	real min_dist = tris[0].dist_to_origin;
	for (i32 i = 1; i < num_tris; ++i)
	{
		if (real_lt(tris[i].dist_to_origin, min_dist))
		{
			min_dist = tris[i].dist_to_origin;
			tri_idx = i;
		}
	}
	const EpaTri tri = tris[tri_idx];

	const Vec3 lambdas = barycentric_coordinates(
		points[tri.a].xyz, 
		points[tri.b].xyz, 
		points[tri.c].xyz, 
		vec3_zero
	);

	*out_point_on_a = vec3_add(
		vec3_scale(points[tri.a].pt_a, lambdas.v[0]), 
		vec3_add(
			vec3_scale(points[tri.b].pt_a, lambdas.v[1]), 
			vec3_scale(points[tri.c].pt_a, lambdas.v[2])
		)
	);

	*out_point_on_b = vec3_add(
		vec3_scale(points[tri.a].pt_b, lambdas.v[0]), 
		vec3_add(
			vec3_scale(points[tri.b].pt_b, lambdas.v[1]), 
			vec3_scale(points[tri.c].pt_b, lambdas.v[2])
		)
	);
}

const i32 MAX_GJK_ITERATIONS = 64;

static bool physics_bodies_gjk_query(const PhysicsSupportShape* a, const PhysicsSupportShape* b, real bias,
	Vec3* point_a, Vec3* point_b)
{
	i32 num_points = 1;
	MinkowskiPoint simplex_points[4] = { physics_bodies_support(a, b, vec3_one, REAL_ZERO) };
	Vec4 weights = vec4_new(REAL_ONE, REAL_ZERO, REAL_ZERO, REAL_ZERO);
	Vec3 direction = vec3_negate(simplex_points[0].xyz);
#if USE_FIXED_PRECISION
	unsigned __int128 closest_dist_sq = ~((unsigned __int128)0);
#else
	f32 closest_dist_sq = FLT_MAX;
#endif
	bool separated = false;
	bool contains_origin = false;

	for (i32 i = 0; i < MAX_GJK_ITERATIONS; ++i)
	{
		const MinkowskiPoint next = physics_bodies_support(a, b, direction, REAL_ZERO);
		if (simplex_has_point(simplex_points, num_points, &next)) { break; }
		if (real_lt(vec3_dot(direction, next.xyz), REAL_ZERO))
		{
			// A separating plane proves a miss. Keep this simplex to find the witnesses for CCD.
			separated = true;
		}
		simplex_points[num_points++] = next;
		contains_origin = simplex_signed_volumes(simplex_points, num_points, &direction, &weights) && !separated;
		if (contains_origin) { break; }

		sort_valids(simplex_points, &weights);
		num_points = num_valids(weights);
#if USE_FIXED_PRECISION
		const unsigned __int128 dist_sq = vec3_length_sq_u128(direction);
#else
		const f32 dist_sq = vec3_length_squared(direction).raw;
#endif
		if (dist_sq >= closest_dist_sq) { break; }
		closest_dist_sq = dist_sq;
		if (num_points == 4)
		{
			contains_origin = !separated;
			break;
		}
	}

	if (!contains_origin)
	{
		*point_a = vec3_zero;
		*point_b = vec3_zero;
		for (i32 i = 0; i < num_points; ++i)
		{
			*point_a = vec3_add(*point_a, vec3_scale(simplex_points[i].pt_a, weights.v[i]));
			*point_b = vec3_add(*point_b, vec3_scale(simplex_points[i].pt_b, weights.v[i]));
		}
		return false;
	}

	// EPA Needs 4 points
	if (num_points == 1)
	{
		const Vec3 search_dir = vec3_negate(simplex_points[0].xyz);
		const MinkowskiPoint new_point = physics_bodies_support(a, b, search_dir, REAL_ZERO);
		simplex_points[num_points] = new_point;
		num_points += 1;
	}

	if (num_points == 2)
	{
		const Vec3 ab = vec3_sub(simplex_points[1].xyz, simplex_points[0].xyz);
		Vec3 u,v;
		vec3_get_ortho(ab, &u, &v);

		const Vec3 search_dir = u;
		const MinkowskiPoint new_point = physics_bodies_support(a, b, search_dir, REAL_ZERO);
		simplex_points[num_points] = new_point;
		num_points += 1;
	}

	if (num_points == 3)
	{	
		const Vec3 ab = vec3_sub(simplex_points[1].xyz, simplex_points[0].xyz);
		const Vec3 ac = vec3_sub(simplex_points[2].xyz, simplex_points[0].xyz);
		const Vec3 norm = vec3_cross(ab,ac);

		const Vec3 search_dir = norm;
		const MinkowskiPoint new_point = physics_bodies_support(a, b, search_dir, REAL_ZERO);
		simplex_points[num_points] = new_point;
		num_points += 1;
	}

	assert(num_points == 4);

	Vec3 avg = vec3_zero;
	for (i32 i = 0; i < num_points; ++i)
	{
		avg = vec3_add(avg, simplex_points[i].xyz);
	}
	avg = vec3_scale(avg, REAL(0.25));

	// Now expand simplex by bias amount
	for (i32 i = 0; i < num_points; ++i)
	{
		MinkowskiPoint* pt = &simplex_points[i];
		const Vec3 dir = vec3_normalize(vec3_sub(pt->xyz, avg));
		pt->pt_a = vec3_add(pt->pt_a, vec3_scale(dir, bias));
		pt->pt_b = vec3_sub(pt->pt_b, vec3_scale(dir, bias));
		pt->xyz = vec3_sub(pt->pt_a, pt->pt_b);
	}

	physics_bodies_epa_expand(a, b, bias, simplex_points, point_a, point_b);

	return true;
}

real physics_body_get_max_linear_speed(const PhysicsBody* in_body, const Vec3 in_angular_velocity, const Vec3 in_dir)
{
	switch(in_body->shape.type)
	{
		case SHAPE_TYPE_SPHERE:
		{
			return REAL_ZERO;
		}
		case SHAPE_TYPE_BOX:
		{
			const BoxShape box = in_body->shape.box;
			real max_speed = REAL_ZERO;
			for (i32 i = 0; i < NUM_BOX_POINTS; ++i)
			{
				const Vec3 r = vec3_sub(box.points[i], box.center_of_mass);
				const Vec3 linear_velocity = vec3_cross(in_angular_velocity, r);
				const real point_speed = vec3_dot(in_dir, linear_velocity);
				if (real_gt(point_speed, max_speed)) { max_speed = point_speed; }
			}
			return max_speed;
		}
		case SHAPE_TYPE_CONVEX:
		{
			const ConvexShape convex = in_body->shape.convex;
			real max_speed = REAL_ZERO;
			for (i32 i = 0; i < sb_count(convex.hull.points); ++i)
			{
				const Vec3 r = vec3_sub(convex.hull.points[i], convex.center_of_mass);
				const Vec3 linear_velocity = vec3_cross(in_angular_velocity, r);
				const real point_speed = vec3_dot(in_dir, linear_velocity);
				if (real_gt(point_speed, max_speed)) { max_speed = point_speed; }
			}
			return max_speed;
		}
		default:
		{
			assert(false);
			return REAL_ZERO;
		}
	}
}

Bounds physics_body_get_bounds(const PhysicsBody* in_body)
{
	Bounds out_bounds = bounds_init();

	switch(in_body->shape.type)
	{
		case SHAPE_TYPE_SPHERE:
		{
			const SphereShape sphere = in_body->shape.sphere;
			const real radius = sphere.radius;
			out_bounds = (Bounds) {
				.min = vec3_sub(in_body->position, vec3_new(radius, radius, radius)),
				.max = vec3_add(in_body->position, vec3_new(radius, radius, radius)),
			};
			break;
		}
		case SHAPE_TYPE_BOX:
		{
			//FCS TODO: bounds_to_world helper
			const BoxShape box = in_body->shape.box;
			Vec3 corners[NUM_BOX_POINTS] =
			{
				vec3_new(box.bounds.min.x, box.bounds.min.y, box.bounds.min.z),
				vec3_new(box.bounds.min.x, box.bounds.min.y, box.bounds.max.z),
				vec3_new(box.bounds.min.x, box.bounds.max.y, box.bounds.min.z),
				vec3_new(box.bounds.max.x, box.bounds.min.y, box.bounds.min.z),

				vec3_new(box.bounds.max.x, box.bounds.max.y, box.bounds.max.z),
				vec3_new(box.bounds.max.x, box.bounds.max.y, box.bounds.min.z),
				vec3_new(box.bounds.max.x, box.bounds.min.y, box.bounds.max.z),
				vec3_new(box.bounds.min.x, box.bounds.max.y, box.bounds.max.z),
			};

			for (i32 i = 0; i < NUM_BOX_POINTS; ++i)
			{
				corners[i] = vec3_add(quat_rotate_vec3(in_body->orientation, corners[i]), in_body->position);
				bounds_expand_point(&out_bounds, corners[i]);
			}
			break;
		}
		case SHAPE_TYPE_CONVEX:
		{
			//FCS TODO: bounds_to_world helper
			const ConvexShape convex = in_body->shape.convex;
			Vec3 corners[NUM_BOX_POINTS] =
			{
				vec3_new(convex.bounds.min.x, convex.bounds.min.y, convex.bounds.min.z),
				vec3_new(convex.bounds.min.x, convex.bounds.min.y, convex.bounds.max.z),
				vec3_new(convex.bounds.min.x, convex.bounds.max.y, convex.bounds.min.z),
				vec3_new(convex.bounds.max.x, convex.bounds.min.y, convex.bounds.min.z),

				vec3_new(convex.bounds.max.x, convex.bounds.max.y, convex.bounds.max.z),
				vec3_new(convex.bounds.max.x, convex.bounds.max.y, convex.bounds.min.z),
				vec3_new(convex.bounds.max.x, convex.bounds.min.y, convex.bounds.max.z),
				vec3_new(convex.bounds.min.x, convex.bounds.max.y, convex.bounds.max.z),
			};

			for (i32 i = 0; i < NUM_BOX_POINTS; ++i)
			{
				corners[i] = vec3_add(quat_rotate_vec3(in_body->orientation, corners[i]), in_body->position);
				bounds_expand_point(&out_bounds, corners[i]);
			}
			break;
		}
		default:
		{
			assert(false);
		}
	}

	return out_bounds;
}

Vec3 physics_body_local_to_world_space(const PhysicsBody* in_body, Vec3 in_body_space_point)
{
	Vec3 rotated = quat_rotate_vec3(in_body->orientation, in_body_space_point);
	Vec3 translated = vec3_add(rotated, in_body->position);
	return translated;
}

Vec3 physics_body_world_to_local_space(const PhysicsBody* in_body, Vec3 in_world_point)
{
	Vec3 untranslated = vec3_sub(in_world_point, in_body->position);
	Vec3 unrotated = quat_rotate_vec3(quat_inverse(in_body->orientation), untranslated);
	return unrotated;
}

Vec3 physics_body_get_center_of_mass_world(const PhysicsBody* in_body)
{
	Vec3 local_space_center_of_mass = vec3_zero;;
	switch (in_body->shape.type)
	{
		case SHAPE_TYPE_SPHERE:			
		{
			local_space_center_of_mass = vec3_zero;
			break;
		}
		case SHAPE_TYPE_BOX:
		{	
			local_space_center_of_mass = in_body->shape.box.center_of_mass;
			break;
		}
		case SHAPE_TYPE_CONVEX:
		{
			local_space_center_of_mass = in_body->shape.convex.center_of_mass;
			break;
		}
	}

	return physics_body_local_to_world_space(in_body, local_space_center_of_mass);
}

Mat3 physics_body_get_inverse_inertia_tensor_local(PhysicsBody* in_body)
{
	Mat3 result = optional_get(mat3_inverse(shape_get_inertia_tensor_matrix(&in_body->shape)));
	result = mat3_mul_real(result, in_body->inverse_mass);
	return result;
}

Mat3 physics_body_get_inverse_inertia_tensor_world(PhysicsBody* in_body)
{
	Mat3 orientation_matrix = quat_to_mat3(in_body->orientation);
	Mat3 orientation_matrix_transpose = mat3_transpose(orientation_matrix);
	Mat3 inverse_inertia_tensor_local = physics_body_get_inverse_inertia_tensor_local(in_body);
	return mat3_mul_mat3(
		mat3_mul_mat3(
			orientation_matrix, 
			inverse_inertia_tensor_local
		), 
		orientation_matrix_transpose
	);
}

void physics_body_apply_impulse_linear(PhysicsBody* in_body, Vec3 in_impulse)
{
	if (real_le(in_body->inverse_mass, REAL_ZERO)) { return; }

	// Multiply impulse by inverse_mass
	const Vec3 delta_linear_velocity = vec3_scale(in_impulse, in_body->inverse_mass);
	// Accumulate linear velocity
	in_body->linear_velocity = vec3_add(in_body->linear_velocity, delta_linear_velocity);
}

void physics_body_apply_impulse_angular(PhysicsBody* in_body, Vec3 in_impulse)
{	
	if (real_le(in_body->inverse_mass, REAL_ZERO)) { return; }

	// Multiply impulse by inertia tensor to get angular velocity
	const Vec3 delta_angular_velocity = mat3_mul_vec3(physics_body_get_inverse_inertia_tensor_world(in_body), in_impulse);
	// Accumulate angular velocity
	in_body->angular_velocity = vec3_add(in_body->angular_velocity, delta_angular_velocity);

	// Clamp Angular Velocity to some max angular speed
	const real max_angular_speed = REAL_INT(30);
	const real max_angular_speed_squared = REAL_INT(900);
	if (real_gt(vec3_length_squared(in_body->angular_velocity), max_angular_speed_squared))
	{
		in_body->angular_velocity = vec3_scale(vec3_normalize(in_body->angular_velocity), max_angular_speed);
	}
}

// World-space offset measured from the body's center of mass.
Vec3 physics_body_velocity_at_offset(const PhysicsBody* body, Vec3 offset)
{
	return vec3_add(body->linear_velocity, vec3_cross(body->angular_velocity, offset));
}

void physics_body_apply_impulse_at_offset(PhysicsBody* body, Vec3 impulse, Vec3 offset)
{
	physics_body_apply_impulse_linear(body, impulse);
	physics_body_apply_impulse_angular(body, vec3_cross(offset, impulse));
}

void physics_body_apply_impulse(PhysicsBody* in_body, Vec3 in_impulse, Vec3 in_location)
{
	const Vec3 offset = vec3_sub(in_location, physics_body_get_center_of_mass_world(in_body));
	physics_body_apply_impulse_at_offset(in_body, in_impulse, offset);
}

void physics_body_update(PhysicsBody* in_body, real in_delta_time)
{	
	// An infinite-mass body can still translate at a game-controlled velocity.
	in_body->position = vec3_add(in_body->position, vec3_scale(in_body->linear_velocity, in_delta_time));
	if (real_le(in_body->inverse_mass, REAL_ZERO)) { return; }

	// Update orientation and position based on angular velocity
	Vec3 center_of_mass = physics_body_get_center_of_mass_world(in_body);
	Vec3 center_of_mass_to_position = vec3_sub(in_body->position, center_of_mass);
	
	// Compute inertia tensor and inverse inertia tensor in world space
	Mat3 orientation_matrix = quat_to_mat3(in_body->orientation);
	Mat3 inertia_tensor = 
		mat3_mul_mat3(
			mat3_mul_mat3(
				orientation_matrix, 
				shape_get_inertia_tensor_matrix(&in_body->shape)
			),
			mat3_transpose(orientation_matrix)	
		);
	optional(Mat3) inverse_inertia_tensor = mat3_inverse(inertia_tensor);
	assert(optional_is_set(inverse_inertia_tensor));

	// Compute torque alpha value
	Vec3 alpha = mat3_mul_vec3(
					optional_get(inverse_inertia_tensor),
					vec3_cross(
						in_body->angular_velocity, 
						mat3_mul_vec3(inertia_tensor, in_body->angular_velocity)
					)
				);

	// Accumulate angular velocity
	in_body->angular_velocity = vec3_add(in_body->angular_velocity, vec3_scale(alpha, in_delta_time));

	// scale angular velocity by timestep
	Vec3 scaled_angular_velocity = vec3_scale(in_body->angular_velocity, in_delta_time);
	// form quaternion using axis and magnitude of scaled_angular_velocity
	Quat angular_velocity_quat = quat_new(scaled_angular_velocity, vec3_length(scaled_angular_velocity));

	// Update orientation and position based on angular velocity
	in_body->orientation = quat_normalize(quat_mul(angular_velocity_quat, in_body->orientation));
	in_body->position = vec3_add(center_of_mass, quat_rotate_vec3(angular_velocity_quat, center_of_mass_to_position));
}

bool ray_sphere_intersect(
	const Vec3 in_ray_start, 
	const Vec3 in_ray_dir, 
	const Vec3 in_sphere_center, 
	const real in_sphere_radius, 
	real* out_t1, 
	real* out_t2
)
{
	const Vec3 m = vec3_sub(in_sphere_center, in_ray_start);
	const real a = vec3_dot(in_ray_dir, in_ray_dir);
	if (a.raw == 0) { return false; }
	const real b = vec3_dot(m, in_ray_dir);
	const real c = real_sub(vec3_dot(m, m), real_mul(in_sphere_radius, in_sphere_radius));
	const real delta = real_sub(real_mul(b, b), real_mul(a, c));
	if (delta.raw < 0)
	{
		// no real solutions exist
		return false;
	}
	
	const real delta_root = real_sqrt(delta);
	*out_t1 = real_div(real_sub(b, delta_root), a);
	*out_t2 = real_div(real_add(b, delta_root), a);
	return true;
}

bool physics_body_intersect_sphere_sphere(
	const SphereShape* in_sphere_a,
	const SphereShape* in_sphere_b,
	const Vec3 in_pos_a,
	const Vec3 in_pos_b,
	const Vec3 in_vel_a,
	const Vec3 in_vel_b,
	const real in_delta_time,
	Vec3* out_point_on_a,
	Vec3* out_point_on_b,
	Vec3* out_normal,
	real* out_time_of_impact
)
{
	const Vec3 relative_velocity = vec3_sub(in_vel_a, in_vel_b);
	const Vec3 ray_start = in_pos_a;
	const Vec3 ray_end = vec3_add(ray_start, vec3_scale(relative_velocity, in_delta_time));
	const Vec3 ray_dir = vec3_sub(ray_end, ray_start);

	const Vec3 combined_sphere_pos = in_pos_b;
	const real combined_sphere_radius = real_add(in_sphere_a->radius, in_sphere_b->radius);

	real t0 = REAL_ZERO;
	real t1 = REAL_ZERO;

	if (real_lt(vec3_length_squared(ray_dir), REAL(0.001 * 0.001)))
	{
		// ray_dir is too short, just check if already intersecting
		const Vec3 a_to_b = vec3_sub(in_pos_b, in_pos_a);
		const real radius = real_add(combined_sphere_radius, REAL(0.001));
		const real radius_squared = real_mul(radius, radius);
		if (real_gt(vec3_length_squared(a_to_b), radius_squared))
		{
			return false;
		}

	}
	else if (!ray_sphere_intersect(ray_start, ray_dir, combined_sphere_pos, combined_sphere_radius, &t0, &t1))
	{
		return false;
	}

	t0 = real_mul(t0, in_delta_time);
	t1 = real_mul(t1, in_delta_time);

	if (real_lt(t1, REAL_ZERO))
	{
		return false;
	}

	const real time_of_impact = real_lt(t0, REAL_ZERO) ? REAL_ZERO : t0;

	if (real_gt(time_of_impact, in_delta_time))
	{
		return false;
	}

	const Vec3 new_pos_a = vec3_add(in_pos_a, vec3_scale(in_vel_a, time_of_impact));
	const Vec3 new_pos_b = vec3_add(in_pos_b, vec3_scale(in_vel_b, time_of_impact));
	Vec3 a_to_b_norm = vec3_normalize(vec3_sub(new_pos_b, new_pos_a));
	if (vec3_length_squared(a_to_b_norm).raw == 0)
	{
		// Coincident centers have no geometric normal. Use the direction of separation.
		a_to_b_norm = vec3_length_squared(relative_velocity).raw > 0
			? vec3_normalize(vec3_negate(relative_velocity)) : vec3_new(REAL_ONE, REAL_ZERO, REAL_ZERO);
	}
	*out_normal = vec3_negate(a_to_b_norm);

	*out_point_on_a = vec3_add(new_pos_a, vec3_scale(a_to_b_norm, in_sphere_a->radius));
	*out_point_on_b = vec3_sub(new_pos_b, vec3_scale(a_to_b_norm, in_sphere_b->radius));
	*out_time_of_impact = time_of_impact;
	return true;
}

// Checks collision at current point in time for two bodies
bool physics_bodies_intersect(const PhysicsBody* in_body_a, const PhysicsBody* in_body_b,
	PhysicsContact* in_contact)
{
	const real bias = REAL(0.001);
	Vec3 pt_on_a;
	Vec3 pt_on_b;
	PhysicsSupportShape a, b;
	physics_support_shape_init(&a, in_body_a);
	physics_support_shape_init(&b, in_body_b);
	if (physics_bodies_gjk_query(&a, &b, bias, &pt_on_a, &pt_on_b))
	{
		const Vec3 normal = vec3_normalize(vec3_sub(pt_on_b, pt_on_a));

		const Vec3 biased_normal = vec3_scale(normal, bias);
		// EPA witnesses lie on the expanded shapes. Move them back to the surfaces.
		pt_on_a = vec3_add(pt_on_a, biased_normal);
		pt_on_b = vec3_sub(pt_on_b, biased_normal);

		in_contact->normal = normal;
		in_contact->point_on_a_world = pt_on_a;
		in_contact->point_on_b_world = pt_on_b;
		in_contact->point_on_a_local = physics_body_world_to_local_space(in_body_a, in_contact->point_on_a_world);
		in_contact->point_on_b_local = physics_body_world_to_local_space(in_body_b, in_contact->point_on_b_world);
		in_contact->separation_distance = vec3_dot(vec3_sub(pt_on_a, pt_on_b), normal);
		return true;
	}

	in_contact->point_on_a_world = pt_on_a;
	in_contact->point_on_b_world = pt_on_b;
	in_contact->point_on_a_local = physics_body_world_to_local_space(in_body_a, in_contact->point_on_a_world);
	in_contact->point_on_b_local = physics_body_world_to_local_space(in_body_b, in_contact->point_on_b_world);
	in_contact->separation_distance = vec3_length(vec3_sub(pt_on_a, pt_on_b));
	return false;
}

static bool physics_advance_from_gap(PhysicsBody* a, PhysicsBody* b, real dt, Vec3 gap, PhysicsContact* in_contact)
{
	PhysicsBody predicted_a = *a;
	PhysicsBody predicted_b = *b;
	real toi = REAL_ZERO;
	for (i32 iteration = 0; iteration < 10 && real_gt(dt, REAL_ZERO); ++iteration)
	{
		const Vec3 ab = vec3_normalize(gap);
		const real angular_speed_a = physics_body_get_max_linear_speed(&predicted_a, predicted_a.angular_velocity, ab);
		const real angular_speed_b = physics_body_get_max_linear_speed(&predicted_b, predicted_b.angular_velocity, vec3_negate(ab));
			
		const Vec3 relative_velocity = vec3_sub(predicted_a.linear_velocity, predicted_b.linear_velocity);
		const real ortho_speed = real_add(real_add(vec3_dot(relative_velocity, ab), angular_speed_a), angular_speed_b);
		if (real_le(ortho_speed, REAL_ZERO))
		{
			break;
		}

		real time_to_go = real_div(vec3_length(gap), ortho_speed);
		if (real_gt(time_to_go, dt))
		{
			break;
		}

		dt = real_sub(dt, time_to_go);
		toi = real_add(toi, time_to_go);
		if (real_le(dt, REAL_ZERO)) { break; }
		physics_body_update(&predicted_a, time_to_go);
		physics_body_update(&predicted_b, time_to_go);
		if (physics_bodies_intersect(&predicted_a, &predicted_b, in_contact))
		{
			in_contact->time_of_impact = toi;
			return true;
		}
		gap = vec3_sub(in_contact->point_on_b_world, in_contact->point_on_a_world);
	}
	return false;
}

bool physics_bodies_conservative_advance(PhysicsBody* a, PhysicsBody* b, real dt, PhysicsContact* contact)
{
	contact->body_a = a;
	contact->body_b = b;
	if (real_lt(dt, REAL_ZERO)) { return false; }
	if (dt.raw == 0) { contact->time_of_impact = REAL_ZERO; }
	if (physics_bodies_intersect(a, b, contact))
	{
		contact->time_of_impact = REAL_ZERO;
		return true;
	}
	const Vec3 gap = vec3_sub(contact->point_on_b_world, contact->point_on_a_world);
	return physics_advance_from_gap(a, b, dt, gap, contact);
}

// Checks for collisions over specified in_delta_time
bool physics_bodies_intersect_dt(PhysicsBody* in_body_a, PhysicsBody* in_body_b, const real in_delta_time, PhysicsContact* in_contact)
{
	in_contact->body_a = in_body_a;
	in_contact->body_b = in_body_b;

	const Vec3 pos_a = in_body_a->position;
	const Vec3 pos_b = in_body_b->position;

	const Vec3 vel_a = in_body_a->linear_velocity;	
	const Vec3 vel_b = in_body_b->linear_velocity;

	if (	in_body_a->shape.type == SHAPE_TYPE_SPHERE
		&&	in_body_b->shape.type == SHAPE_TYPE_SPHERE)
	{
		const SphereShape* sphere_a = &in_body_a->shape.sphere;
		const SphereShape* sphere_b = &in_body_b->shape.sphere;

		if (physics_body_intersect_sphere_sphere(
			sphere_a,
			sphere_b,
			pos_a,
			pos_b,
			vel_a,
			vel_b,
			in_delta_time, 
			&in_contact->point_on_a_world, 
			&in_contact->point_on_b_world,
			&in_contact->normal,
			&in_contact->time_of_impact)
		)
		{
			PhysicsBody predicted_a = *in_body_a;
			PhysicsBody predicted_b = *in_body_b;
			if (real_gt(in_contact->time_of_impact, REAL_ZERO))
			{
				physics_body_update(&predicted_a, in_contact->time_of_impact);
				physics_body_update(&predicted_b, in_contact->time_of_impact);
			}
			in_contact->point_on_a_local = physics_body_world_to_local_space(&predicted_a, in_contact->point_on_a_world);
			in_contact->point_on_b_local = physics_body_world_to_local_space(&predicted_b, in_contact->point_on_b_world);

			// Compute separation distance
			const Vec3 a_to_b = vec3_sub(in_body_b->position, in_body_a->position);
			in_contact->separation_distance = real_sub(vec3_length(a_to_b), real_add(sphere_a->radius, sphere_b->radius));

			// Intersection: return true 
			return true;
		}
	}
	else
	{
		return physics_bodies_conservative_advance(in_body_a, in_body_b, in_delta_time, in_contact);
	}

	// No intersect: return false
	return false;
}

bool physics_contact_resolve(PhysicsContact* in_contact)
{
	PhysicsBody* body_a = in_contact->body_a;
	PhysicsBody* body_b = in_contact->body_b;
	assert(body_a && body_b);

	const Vec3 point_on_a = in_contact->point_on_a_world;
	const Vec3 point_on_b = in_contact->point_on_b_world;
	const real elasticity = real_mul(body_a->elasticity, body_b->elasticity);

	const real inverse_mass_a = body_a->inverse_mass;
	const real inverse_mass_b = body_b->inverse_mass;
	const real inverse_mass_sum = real_add(inverse_mass_a, inverse_mass_b);
	
	const Mat3 inverse_inertia_tensor_a = physics_body_get_inverse_inertia_tensor_world(body_a);
	const Mat3 inverse_inertia_tensor_b = physics_body_get_inverse_inertia_tensor_world(body_b);

	const Vec3 contact_normal = in_contact->normal;

	// Compute direction vectors from centers of mass to points on bodies
	const Vec3 ra = vec3_sub(point_on_a, physics_body_get_center_of_mass_world(body_a));
	const Vec3 rb = vec3_sub(point_on_b, physics_body_get_center_of_mass_world(body_b));

	// Get world space velocity of motion at point and rotation by combining linear and angular velocity
	const Vec3 velocity_a = physics_body_velocity_at_offset(body_a, ra);
	const Vec3 velocity_b = physics_body_velocity_at_offset(body_b, rb);
	const Vec3 velocity_a_to_b = vec3_sub(velocity_a, velocity_b);

	const real normal_speed = vec3_dot(velocity_a_to_b, contact_normal);
	if (real_ge(normal_speed, REAL(-1e-5))) { return false; }

	{	// Collision Impulse

		// Use inverse inertia tensors, direction vectors, and contact normal to compute angular factors
		const Vec3 angular_ja = vec3_cross(mat3_mul_vec3(inverse_inertia_tensor_a, vec3_cross(ra, contact_normal)), ra);
		const Vec3 angular_jb = vec3_cross(mat3_mul_vec3(inverse_inertia_tensor_b, vec3_cross(rb, contact_normal)), rb);
		const real angular_factor = vec3_dot(vec3_add(angular_ja, angular_jb), contact_normal);

		// Calculate collision impulse magnitude
		const real denom = real_add(inverse_mass_sum, angular_factor);
		if (denom.raw != 0)
		{
			const real collision_impulse_magnitude = real_div(real_mul(real_add(REAL_ONE, elasticity), normal_speed), denom);
			// Collision impulse is in direction of contact normal
			const Vec3 collision_impulse = vec3_scale(contact_normal, collision_impulse_magnitude);

			// Apply our collision impulses to both bodies
			physics_body_apply_impulse(body_a, vec3_negate(collision_impulse), point_on_a);
			physics_body_apply_impulse(body_b, collision_impulse, point_on_b);
		}
	}

	{	// Friction Impulse

		// Calculate friction values
		const real friction_a = body_a->friction;
		const real friction_b = body_b->friction;
		// Total friction is product of both bodies' friction
		const real friction = real_mul(friction_a, friction_b);

		// Scale contact normal based on similarity of contact normal to velocity_a_to_b
		const Vec3 velocity_normal = vec3_scale(contact_normal, vec3_dot(contact_normal, velocity_a_to_b));
		const Vec3 velocity_tangent = vec3_sub(velocity_a_to_b, velocity_normal);
		const Vec3 relative_velocity_tangent = vec3_normalize(velocity_tangent);

		// Compute inertia values based on inverse inertia tensors, direction to points, and relative velocity tangent
		const Vec3 inertia_a = vec3_cross(mat3_mul_vec3(inverse_inertia_tensor_a, vec3_cross(ra, relative_velocity_tangent)), ra);
		const Vec3 inertia_b = vec3_cross(mat3_mul_vec3(inverse_inertia_tensor_b, vec3_cross(rb, relative_velocity_tangent)), rb);
		// Compute final inverse inertia
		const real inverse_inertia = vec3_dot(vec3_add(inertia_a, inertia_b), relative_velocity_tangent);

		const real denom = real_add(inverse_mass_sum, inverse_inertia);
		if (denom.raw != 0)
		{
			const real reduced_mass = real_div(REAL_ONE, denom);
			// Use reduced mass to compute friction impulse
			const Vec3 friction_impulse = vec3_scale(velocity_tangent, real_mul(reduced_mass, friction));
			physics_body_apply_impulse(body_a, vec3_negate(friction_impulse), point_on_a);
			physics_body_apply_impulse(body_b, friction_impulse, point_on_b);
		}
	}
	return true;
}

typedef enum PhysicsConstraintType
{
	PHYSICS_CONSTRAINT_TYPE_DISTANCE,
	PHYSICS_CONSTRAINT_TYPE_ORIENTATION,
	PHYSICS_CONSTRAINT_TYPE_HINGE,
	PHYSICS_CONSTRAINT_TYPE_CONSTANT_VELOCITY,
} PhysicsConstraintType;

typedef struct PhysicsConstraintDistance
{
	MatMN jacobian;
	VecN cached_lambda;
	real baumgarte_bias;
} PhysicsConstraintDistance;

typedef struct PhysicsConstraintOrientation
{
	Quat initial_relative;
	Mat3 angular_effective_mass;
	Vec3 target_relative_velocity;
} PhysicsConstraintOrientation;

// Shared response of two bodies whose anchor points must stay together.
typedef struct PhysicsPivotSolver
{
	Vec3 offset_a, offset_b, pivot_target;
	Mat3 pivot_mass, angular_response_to_point, point_impulse_per_torque;
} PhysicsPivotSolver;

typedef struct PhysicsConstraintHinge
{
	Quat initial_relative;
	bool limited;
	real min_angle, max_angle;
	real angle; // Continuous signed twist across the +/-pi boundary.
	optional(real) motor_speed; // Target omega_B - omega_A along the hinge axis, in radians/second.
	optional(real) initial_motor_speed;

	// Prepared once per step, in world space.
	PhysicsPivotSolver pivot;
	Vec3 axis, swing_target;
	real min_speed, max_speed, stop_impulse;
	Mat3 angular_mass;
} PhysicsConstraintHinge;

typedef struct PhysicsCVAngularRow
{
	Vec3 direction, velocity_per_impulse;
	real effective_mass, min_speed, max_speed, impulse;
} PhysicsCVAngularRow;

typedef struct PhysicsConstraintConstantVelocity
{
	Quat initial_relative;
	Vec3 swing_u;         // First swing axis in A's frame. The second is twist axis cross swing_u.
	Vec2 swing_limits;    // Positive half angles in radians.
	bool limited;
	PhysicsPivotSolver pivot;
	PhysicsCVAngularRow rows[3]; // Twist first, then the two optional swing stops.
} PhysicsConstraintConstantVelocity;

typedef struct PhysicsScene PhysicsScene;

typedef struct PhysicsConstraint
{
	PhysicsBody* body_a;
	PhysicsBody* body_b;

	Vec3 anchor_a;
	Vec3 axis_a;

	Vec3 anchor_b;
	Vec3 axis_b;

	PhysicsConstraintType type;
	
	union 
	{
		PhysicsConstraintDistance distance;
		PhysicsConstraintOrientation orientation;
		PhysicsConstraintHinge hinge;
		PhysicsConstraintConstantVelocity cv;
	};	
} PhysicsConstraint;

MatMN physics_constraint_get_inverse_mass_matrix(Arena* arena, const PhysicsConstraint* in_constraint)
{
	MatMN inv_mass_matrix = matmn_new(arena, 12, 12);
	matmn_zero_in_place(&inv_mass_matrix);

	PhysicsBody* body_a = in_constraint->body_a;
	PhysicsBody* body_b = in_constraint->body_b;

	inv_mass_matrix.rows[0].data[0] = body_a->inverse_mass;
	inv_mass_matrix.rows[1].data[1] = body_a->inverse_mass;
	inv_mass_matrix.rows[2].data[2] = body_a->inverse_mass;

	Mat3 inv_inertia_a = physics_body_get_inverse_inertia_tensor_world(body_a);
	for (i32 i = 0; i < 3; ++i)
	{
		inv_mass_matrix.rows[3+i].data[3+0] = inv_inertia_a.columns[0].v[i];
		inv_mass_matrix.rows[3+i].data[3+1] = inv_inertia_a.columns[1].v[i];
		inv_mass_matrix.rows[3+i].data[3+2] = inv_inertia_a.columns[2].v[i];	
	}

	inv_mass_matrix.rows[6].data[6] = body_b->inverse_mass;
	inv_mass_matrix.rows[7].data[7] = body_b->inverse_mass;
	inv_mass_matrix.rows[8].data[8] = body_b->inverse_mass;

	Mat3 inv_inertia_b = physics_body_get_inverse_inertia_tensor_world(body_b);
	for (i32 i = 0; i < 3; ++i)
	{
		inv_mass_matrix.rows[9+i].data[9+0] = inv_inertia_b.columns[0].v[i];
		inv_mass_matrix.rows[9+i].data[9+1] = inv_inertia_b.columns[1].v[i];
		inv_mass_matrix.rows[9+i].data[9+2] = inv_inertia_b.columns[2].v[i];	
	}

	return inv_mass_matrix;
}

VecN physics_constraint_get_velocities(Arena* arena, const PhysicsConstraint* in_constraint)
{
	VecN velocities = vecn_new(arena, 12);

	PhysicsBody* body_a = in_constraint->body_a;
	PhysicsBody* body_b = in_constraint->body_b;

	velocities.data[0]	= body_a->linear_velocity.x;
	velocities.data[1]	= body_a->linear_velocity.y;
	velocities.data[2]	= body_a->linear_velocity.z;

	velocities.data[3]	= body_a->angular_velocity.x;
	velocities.data[4]	= body_a->angular_velocity.y;
	velocities.data[5]	= body_a->angular_velocity.z;

	velocities.data[6]	= body_b->linear_velocity.x;
	velocities.data[7]	= body_b->linear_velocity.y;
	velocities.data[8]	= body_b->linear_velocity.z;

	velocities.data[9]	= body_b->angular_velocity.x;
	velocities.data[10]	= body_b->angular_velocity.y;
	velocities.data[11]	= body_b->angular_velocity.z;

	return velocities;
}

void physics_constraint_apply_impulses(PhysicsConstraint* in_constraint, const VecN* in_impulses)
{
	Vec3 force_internal_a	= vec3_zero;
	Vec3 torque_internal_a	= vec3_zero;
	Vec3 force_internal_b	= vec3_zero;
	Vec3 torque_internal_b	= vec3_zero;

	force_internal_a.v[0] = in_impulses->data[0];
	force_internal_a.v[1] = in_impulses->data[1];	
	force_internal_a.v[2] = in_impulses->data[2];

	torque_internal_a.v[0] = in_impulses->data[3];
	torque_internal_a.v[1] = in_impulses->data[4];	
	torque_internal_a.v[2] = in_impulses->data[5];

	force_internal_b.v[0] = in_impulses->data[6];
	force_internal_b.v[1] = in_impulses->data[7];	
	force_internal_b.v[2] = in_impulses->data[8];

	torque_internal_b.v[0] = in_impulses->data[9];
	torque_internal_b.v[1] = in_impulses->data[10];	
	torque_internal_b.v[2] = in_impulses->data[11];

	PhysicsBody* body_a = in_constraint->body_a;
	physics_body_apply_impulse_linear(body_a, force_internal_a);	
	physics_body_apply_impulse_angular(body_a, torque_internal_a);

	PhysicsBody* body_b = in_constraint->body_b;
	physics_body_apply_impulse_linear(body_b, force_internal_b);	
	physics_body_apply_impulse_angular(body_b, torque_internal_b);
}

static Mat3 physics_pivot_prepare(PhysicsConstraint* joint, PhysicsPivotSolver* p, real dt)
{
	PhysicsBody* a = joint->body_a;
	PhysicsBody* b = joint->body_b;
	const Vec3 anchor_a = physics_body_local_to_world_space(a, joint->anchor_a);
	const Vec3 anchor_b = physics_body_local_to_world_space(b, joint->anchor_b);
	p->offset_a = vec3_sub(anchor_a, physics_body_get_center_of_mass_world(a));
	p->offset_b = vec3_sub(anchor_b, physics_body_get_center_of_mass_world(b));
	p->pivot_target = vec3_scale(vec3_sub(anchor_a, anchor_b), real_div(REAL(0.2), dt));

	const Mat3 inertia_a = physics_body_get_inverse_inertia_tensor_world(a);
	const Mat3 inertia_b = physics_body_get_inverse_inertia_tensor_world(b);
	Mat3 point_response;
	for (i32 i = 0; i < 3; ++i)
	{
		const Vec3 unit = mat3_identity.columns[i];
		const Vec3 spin_a = mat3_mul_vec3(inertia_a, vec3_cross(p->offset_a, unit));
		const Vec3 spin_b = mat3_mul_vec3(inertia_b, vec3_cross(p->offset_b, unit));
		p->angular_response_to_point.columns[i] = vec3_add(spin_a, spin_b);
		point_response.columns[i] = vec3_add(vec3_scale(unit, real_add(a->inverse_mass, b->inverse_mass)),
			vec3_add(vec3_cross(spin_a, p->offset_a), vec3_cross(spin_b, p->offset_b)));
	}
	const optional(Mat3) pivot_mass = mat3_inverse(point_response);
	p->pivot_mass = optional_is_set(pivot_mass) ? optional_get(pivot_mass) : mat3_zero;

	// A torque at an offset pivot also changes its velocity. Cancel that change with a
	// point impulse, then measure the angular response with the pivot held in place.
	const Mat3 point_response_to_torque = mat3_transpose(p->angular_response_to_point);
	Mat3 angular_response = mat3_add_mat3(inertia_a, inertia_b);
	for (i32 i = 0; i < 3; ++i)
	{
		const Vec3 compensation = vec3_negate(mat3_mul_vec3(p->pivot_mass, point_response_to_torque.columns[i]));
		p->point_impulse_per_torque.columns[i] = compensation;
		angular_response.columns[i] = vec3_add(angular_response.columns[i], mat3_mul_vec3(p->angular_response_to_point, compensation));
	}
	return angular_response;
}

static Vec3 physics_pivot_impulse(const PhysicsConstraint* joint, const PhysicsPivotSolver* p)
{
	const PhysicsBody* a = joint->body_a;
	const PhysicsBody* b = joint->body_b;
	const Vec3 pivot_velocity = vec3_sub(physics_body_velocity_at_offset(b, p->offset_b),
		physics_body_velocity_at_offset(a, p->offset_a));
	return mat3_mul_vec3(p->pivot_mass, vec3_sub(p->pivot_target, pivot_velocity));
}

static void physics_pivot_apply(PhysicsConstraint* joint, const PhysicsPivotSolver* p, Vec3 point, Vec3 torque)
{
	PhysicsBody* a = joint->body_a;
	PhysicsBody* b = joint->body_b;
	point = vec3_add(point, mat3_mul_vec3(p->point_impulse_per_torque, torque));
	physics_body_apply_impulse_linear(a, vec3_negate(point));
	physics_body_apply_impulse_linear(b, point);
	physics_body_apply_impulse_angular(a, vec3_negate(vec3_add(torque, vec3_cross(p->offset_a, point))));
	physics_body_apply_impulse_angular(b, vec3_add(torque, vec3_cross(p->offset_b, point)));
}

static void physics_hinge_pre_solve(PhysicsConstraint* joint, real dt)
{
	PhysicsBody* a = joint->body_a;
	PhysicsBody* b = joint->body_b;
	PhysicsConstraintHinge* h = &joint->hinge;
	h->axis = quat_rotate_vec3(a->orientation, joint->axis_a);
	const real beta = REAL(0.2);

	// Split the change from the creation pose into swing and twist about A's local axis.
	Quat delta = quat_mul(quat_mul(quat_inverse(a->orientation), b->orientation), quat_conjugate(h->initial_relative));
	if (delta.w.raw < 0) { delta = quat_scale(delta, REAL_NEG_ONE); }
	const real axial = vec3_dot(joint->axis_a, vec3_new(delta.x, delta.y, delta.z));
	const Vec3 twist_vector = vec3_scale(joint->axis_a, axial);
	const Quat twist = {twist_vector.x, twist_vector.y, twist_vector.z, delta.w};
	const bool has_twist = real_gt(quat_size(twist), REAL(1e-6));
	const Quat swing = has_twist ? quat_mul(delta, quat_conjugate(quat_normalize(twist))) : delta;
	h->swing_target = quat_rotate_vec3(a->orientation, vec3_scale(vec3_new(swing.x, swing.y, swing.z), real_div(real_neg(real_double(beta)), dt)));
	if (h->limited)
	{
		if (has_twist)
		{
			const real principal = real_double(real_atan2(axial, delta.w));
			h->angle = real_add(h->angle, real_remainder(real_sub(principal, h->angle), REAL_TWO_PI));
		}
		h->stop_impulse = REAL_ZERO;
		// Allow approach up to a stop this step, or correct an existing violation gradually.
		const real lower = real_sub(h->min_angle, h->angle);
		const real upper = real_sub(h->max_angle, h->angle);
		h->min_speed = real_div(real_mul(lower, lower.raw > 0 ? beta : REAL_ONE), dt);
		h->max_speed = real_div(real_mul(upper, upper.raw < 0 ? beta : REAL_ONE), dt);
	}

	const Mat3 angular_response = physics_pivot_prepare(joint, &h->pivot, dt);
	const optional(Mat3) angular_mass = mat3_inverse(angular_response);
	h->angular_mass = optional_is_set(angular_mass) ? optional_get(angular_mass) : mat3_zero;
}

static void physics_hinge_solve(PhysicsConstraint* joint)
{
	PhysicsBody* a = joint->body_a;
	PhysicsBody* b = joint->body_b;
	PhysicsConstraintHinge* h = &joint->hinge;
	const Vec3 point = physics_pivot_impulse(joint, &h->pivot);
	const Vec3 angular_velocity = vec3_add(vec3_sub(b->angular_velocity, a->angular_velocity),
		mat3_mul_vec3(h->pivot.angular_response_to_point, point));
	Vec3 torque = mat3_mul_vec3(h->angular_mass, vec3_sub(h->swing_target, angular_velocity));

	// The free axial speed needs zero drive torque. An ideal motor instead asks
	// for a prescribed speed, subject to any stops on the hinge.
	const Vec3 torque_per_speed = mat3_mul_vec3(h->angular_mass, h->axis);
	const real axial_mass = vec3_dot(h->axis, torque_per_speed);
	if (axial_mass.raw > 0)
	{
		real speed = real_div(real_neg(vec3_dot(h->axis, torque)), axial_mass);
		if (optional_is_set(h->motor_speed))
		{
			speed = optional_get(h->motor_speed);
			if (h->limited) { speed = real_clamp(speed, h->min_speed, h->max_speed); }
		}
		else if (h->limited)
		{
			// Remove this step's previous stop impulse before deciding whether the stop still bears load.
			const real unloaded_speed = real_sub(speed, real_div(h->stop_impulse, axial_mass));
			speed = real_clamp(unloaded_speed, h->min_speed, h->max_speed);
			h->stop_impulse = real_mul(real_sub(speed, unloaded_speed), axial_mass);
		}
		torque = vec3_add(torque, vec3_scale(torque_per_speed, speed));
	}
	physics_pivot_apply(joint, &h->pivot, point, torque);
}

static void physics_cv_pre_solve(PhysicsConstraint* joint, real dt)
{
	PhysicsConstraintConstantVelocity* cv = &joint->cv;
	const Quat a = joint->body_a->orientation;
	const Quat relative = quat_mul(quat_inverse(a), joint->body_b->orientation);
	Quat delta = quat_normalize(quat_mul(relative, quat_conjugate(cv->initial_relative)));
	if (delta.w.raw < 0) { delta = quat_scale(delta, REAL_NEG_ONE); }
	const Vec3 vector = vec3_new(delta.x, delta.y, delta.z);
	const Vec3 axes[] = {joint->axis_a, cv->swing_u, vec3_cross(joint->axis_a, cv->swing_u)};
	const real limits[] = {REAL_ZERO, cv->swing_limits.x, cv->swing_limits.y};
	const Mat3 response = physics_pivot_prepare(joint, &cv->pivot, dt);
	for (i32 i = 0; i < (cv->limited ? 3 : 1); ++i)
	{
		PhysicsCVAngularRow* row = &cv->rows[i];
		// Angle = 2 asin(dot(delta.xyz, axis)). Its velocity is the relative
		// angular velocity projected on this quaternion-dependent unit gradient.
		const Vec3 axis = axes[i];
		const real component = real_clamp(vec3_dot(vector, axis), REAL_NEG_ONE, REAL_ONE);
		const real angle = real_double(real_asin(component));
		const Vec3 gradient = vec3_add(vec3_scale(axis, delta.w), vec3_cross(vector, axis));
		const Vec3 local = real_gt(vec3_length(gradient), REAL(1e-6)) ? vec3_normalize(gradient) : axis;
		row->direction = quat_rotate_vec3(a, local);
		row->velocity_per_impulse = mat3_mul_vec3(response, row->direction);
		const real inverse_mass = vec3_dot(row->direction, row->velocity_per_impulse);
		row->effective_mass = inverse_mass.raw > 0 ? real_div(REAL_ONE, inverse_mass) : REAL_ZERO;
		row->impulse = REAL_ZERO;
		const real beta = REAL(0.2);
		const real lower = real_sub(real_neg(limits[i]), angle);
		const real upper = real_sub(limits[i], angle);
		if (limits[i].raw == 0)
		{
			row->min_speed = row->max_speed = real_div(real_mul(real_neg(beta), angle), dt);
		}
		else
		{
			row->min_speed = real_div(real_mul(lower, lower.raw > 0 ? beta : REAL_ONE), dt);
			row->max_speed = real_div(real_mul(upper, upper.raw < 0 ? beta : REAL_ONE), dt);
		}
	}
}

static void physics_cv_solve(PhysicsConstraint* joint)
{
	PhysicsConstraintConstantVelocity* cv = &joint->cv;
	const Vec3 point = physics_pivot_impulse(joint, &cv->pivot);
	Vec3 velocity = vec3_add(vec3_sub(joint->body_b->angular_velocity, joint->body_a->angular_velocity),
		mat3_mul_vec3(cv->pivot.angular_response_to_point, point));
	Vec3 torque = vec3_zero;
	for (i32 i = 0; i < (cv->limited ? 3 : 1); ++i)
	{
		PhysicsCVAngularRow* row = &cv->rows[i];
		if (row->effective_mass.raw == 0) { continue; }
		const real speed = vec3_dot(row->direction, velocity);
		const real unloaded = real_sub(speed, real_div(row->impulse, row->effective_mass));
		const real target = real_clamp(unloaded, row->min_speed, row->max_speed);
		const real impulse = real_mul(real_sub(target, speed), row->effective_mass);
		row->impulse = real_add(row->impulse, impulse);
		torque = vec3_add(torque, vec3_scale(row->direction, impulse));
		velocity = vec3_add(velocity, vec3_scale(row->velocity_per_impulse, impulse));
	}
	physics_pivot_apply(joint, &cv->pivot, point, torque);
}

void physics_constraint_pre_solve(PhysicsScene* scene, PhysicsConstraint* in_constraint, const real in_delta_time)
{
	PhysicsBody* body_a = in_constraint->body_a;
	PhysicsBody* body_b = in_constraint->body_b;

	switch (in_constraint->type)
	{
		case PHYSICS_CONSTRAINT_TYPE_DISTANCE:
		{
			MatMN* jacobian = &in_constraint->distance.jacobian;

			const Vec3 world_anchor_a = physics_body_local_to_world_space(body_a, in_constraint->anchor_a);
			const Vec3 world_anchor_b = physics_body_local_to_world_space(body_b, in_constraint->anchor_b);
			const Vec3 r = vec3_sub(world_anchor_b, world_anchor_a);
			// The Jacobian differentiates squared anchor distance, so slop is squared too.
			const real slop_squared = REAL(0.01);
			const real beta = REAL(0.05);
			const real error = real_max(REAL_ZERO, real_sub(vec3_length_squared(r), slop_squared));
			in_constraint->distance.baumgarte_bias = in_delta_time.raw > 0 ? real_div(real_mul(beta, error), in_delta_time) : REAL_ZERO;

			const Vec3 ra = vec3_sub(world_anchor_a, physics_body_get_center_of_mass_world(body_a));
			const Vec3 rb = vec3_sub(world_anchor_b, physics_body_get_center_of_mass_world(body_b));
			const Vec3 a = world_anchor_a;
			const Vec3 b = world_anchor_b;

			const Vec3 j1 = vec3_scale(vec3_sub(a, b), REAL_TWO);
			jacobian->rows[0].data[0]	= j1.x;
			jacobian->rows[0].data[1]	= j1.y;
			jacobian->rows[0].data[2]	= j1.z;

			const Vec3 j2 = vec3_cross(ra, j1);
			jacobian->rows[0].data[3]	= j2.x;
			jacobian->rows[0].data[4]	= j2.y;
			jacobian->rows[0].data[5]	= j2.z;

			const Vec3 j3 = vec3_scale(vec3_sub(b, a), REAL_TWO);
			jacobian->rows[0].data[6]	= j3.x;
			jacobian->rows[0].data[7]	= j3.y;
			jacobian->rows[0].data[8]	= j3.z;

			const Vec3 j4 = vec3_cross(rb, j3);
			jacobian->rows[0].data[9]	= j4.x;
			jacobian->rows[0].data[10]	= j4.y;
			jacobian->rows[0].data[11]	= j4.z;

			// Reapply last frame's accumulated constraint impulse.
			Arena* arena = arena_create(&(ArenaDesc) {
				.size = 4 KiB,
				.allow_growth = true,
			});
			MatMN jacobian_transpose = matmn_transpose(arena, jacobian);
			VecN impulses = matmn_mul_vecn(
				arena,
				&jacobian_transpose,
				&in_constraint->distance.cached_lambda);
			physics_constraint_apply_impulses(in_constraint, &impulses);
			arena_destroy(&arena);

			break;
		}	
		case PHYSICS_CONSTRAINT_TYPE_ORIENTATION:
		{
			PhysicsConstraintOrientation* lock = &in_constraint->orientation;
			// World rotation taking B back to its target: (A * initial_relative) * inverse(B).
			const Quat rest = lock->initial_relative;
			const Vec4 target = mat4_mul_vec4(quat_left_matrix(body_a->orientation), vec4_new(rest.x, rest.y, rest.z, rest.w));
			const Vec4 error = mat4_mul_vec4(quat_right_matrix(quat_inverse(body_b->orientation)), target);
			// Twice the quaternion vector approximates a small angle. Pick the short arc for drift correction.
			const real beta = REAL(0.2);
			const real correction = in_delta_time.raw > 0 ? real_div(real_copysign(real_double(beta), error.w), in_delta_time) : REAL_ZERO;
			lock->target_relative_velocity = vec3_scale(vec3_new(error.x, error.y, error.z), correction);

			// Equal and opposite world-space angular impulses change omega_B - omega_A by this sum.
			const Mat3 response = mat3_add_mat3(physics_body_get_inverse_inertia_tensor_world(body_a),
				physics_body_get_inverse_inertia_tensor_world(body_b));
			const optional(Mat3) mass = mat3_inverse(response);
			lock->angular_effective_mass = optional_is_set(mass) ? optional_get(mass) : mat3_zero;
			break;
		}
		case PHYSICS_CONSTRAINT_TYPE_CONSTANT_VELOCITY:
			physics_cv_pre_solve(in_constraint, in_delta_time);
			break;
		case PHYSICS_CONSTRAINT_TYPE_HINGE:
			physics_hinge_pre_solve(in_constraint, in_delta_time);
			break;
		default:
			break;
	}
}

void physics_constraint_solve(PhysicsScene* scene, PhysicsConstraint* in_constraint)
{
	PhysicsBody* body_a = in_constraint->body_a;
	PhysicsBody* body_b = in_constraint->body_b;

	switch (in_constraint->type)
	{
		case PHYSICS_CONSTRAINT_TYPE_DISTANCE:
		{
			MatMN* jacobian = &in_constraint->distance.jacobian;
			
			Arena* arena = arena_create(&(ArenaDesc) {
				.size = 4 KiB,
				.allow_growth = true,
			});

			MatMN jacobian_transpose = matmn_transpose(arena, jacobian);

			VecN q_dt = physics_constraint_get_velocities(arena, in_constraint);
			MatMN inv_mass_matrix = physics_constraint_get_inverse_mass_matrix(arena, in_constraint);

			MatMN j_inv_mass_matrix = matmn_mul_matmn(arena, jacobian, &inv_mass_matrix);
			MatMN j_w_jt = matmn_mul_matmn(arena, &j_inv_mass_matrix, &jacobian_transpose);
			VecN j_q_dt = matmn_mul_vecn(arena, jacobian, &q_dt);
			VecN rhs = vecn_scale(arena, &j_q_dt, REAL_NEG_ONE);
			rhs.data[0] = real_sub(rhs.data[0], in_constraint->distance.baumgarte_bias);

			MatN j_w_jt_matn = matn_from_matmn(arena, &j_w_jt);
			VecN lambda_n = lcp_gauss_seidel(arena, &j_w_jt_matn, &rhs);
			VecN impulses = matmn_mul_vecn(arena, &jacobian_transpose, &lambda_n);
			physics_constraint_apply_impulses(in_constraint, &impulses);
            vecn_add_in_place(&in_constraint->distance.cached_lambda, &lambda_n);

			arena_destroy(&arena);

			break;
		}	
		case PHYSICS_CONSTRAINT_TYPE_ORIENTATION:
		{
			const PhysicsConstraintOrientation* lock = &in_constraint->orientation;
			const Vec3 relative_velocity = vec3_sub(body_b->angular_velocity, body_a->angular_velocity);
			const Vec3 impulse = mat3_mul_vec3(lock->angular_effective_mass,
				vec3_sub(lock->target_relative_velocity, relative_velocity));
			physics_body_apply_impulse_angular(body_a, vec3_negate(impulse));
			physics_body_apply_impulse_angular(body_b, impulse);
			break;
		}
		case PHYSICS_CONSTRAINT_TYPE_CONSTANT_VELOCITY:
			physics_cv_solve(in_constraint);
			break;
		case PHYSICS_CONSTRAINT_TYPE_HINGE:
			physics_hinge_solve(in_constraint);
			break;
		default:
			break;
	}
}

void physics_constraint_post_solve(PhysicsScene* scene, PhysicsConstraint* in_constraint)
{
	switch (in_constraint->type)
	{
		case PHYSICS_CONSTRAINT_TYPE_DISTANCE:
		{
			real* cached_lambda = &in_constraint->distance.cached_lambda.data[0];
			const real warm_start_limit = REAL_INT(100000);
			*cached_lambda = real_clamp(*cached_lambda, real_neg(warm_start_limit), warm_start_limit);

			break;
		}	
		default:
			break;
	}
}

// Prepared once from a zero-time contact. Offsets and axes stay fixed during the velocity solve.
typedef struct PhysicsConstraintPenetration
{
	PhysicsBody* body_a;
	PhysicsBody* body_b;
	Vec3 offset_a;
	Vec3 offset_b;
	Mat3 basis;                // normal (A to B), then two tangents
	Mat3 inverse_effective_mass; // contact-space velocity change per unit impulse
	Vec3 accumulated_impulse;
	real separation_speed;
	real friction;
} PhysicsConstraintPenetration;

PhysicsConstraintPenetration physics_penetration_pre_solve(const PhysicsContact* contact, real dt)
{
	PhysicsBody* a = contact->body_a;
	PhysicsBody* b = contact->body_b;
	const Vec3 anchor_a = physics_body_local_to_world_space(a, contact->point_on_a_local);
	const Vec3 anchor_b = physics_body_local_to_world_space(b, contact->point_on_b_local);
	PhysicsConstraintPenetration joint = {
		.body_a = a,
		.body_b = b,
		.offset_a = vec3_sub(anchor_a, physics_body_get_center_of_mass_world(a)),
		.offset_b = vec3_sub(anchor_b, physics_body_get_center_of_mass_world(b)),
		.friction = real_mul(a->friction, b->friction),
	};
	const Vec3 normal = vec3_negate(contact->normal); // Collision queries report B to A.
	joint.basis.columns[0] = normal;
	vec3_get_ortho(normal, &joint.basis.columns[1], &joint.basis.columns[2]);

	const real separation = vec3_dot(vec3_sub(anchor_b, anchor_a), normal);
	const real slop = REAL(0.02);
	const real beta = REAL(0.25);
	joint.separation_speed = dt.raw > 0 ? real_div(real_mul(beta, real_max(REAL_ZERO, real_sub(real_neg(separation), slop))), dt) : REAL_ZERO;

	const Mat3 inertia_a = physics_body_get_inverse_inertia_tensor_world(a);
	const Mat3 inertia_b = physics_body_get_inverse_inertia_tensor_world(b);
	const Mat3 world_to_contact = mat3_transpose(joint.basis);
	for (i32 i = 0; i < 3; ++i)
	{
		const Vec3 axis = joint.basis.columns[i];
		const Vec3 spin_a = mat3_mul_vec3(inertia_a, vec3_cross(joint.offset_a, axis));
		const Vec3 spin_b = mat3_mul_vec3(inertia_b, vec3_cross(joint.offset_b, axis));
		const Vec3 angular = vec3_add(vec3_cross(spin_a, joint.offset_a), vec3_cross(spin_b, joint.offset_b));
		const Vec3 response = vec3_add(vec3_scale(axis, real_add(a->inverse_mass, b->inverse_mass)), angular);
		joint.inverse_effective_mass.columns[i] = mat3_mul_vec3(world_to_contact, response);
	}
	return joint;
}

static Vec3 physics_penetration_limit_impulse(Vec3 impulse, real friction)
{
	impulse.x = real_max(REAL_ZERO, impulse.x);
	const real limit = real_mul(real_max(REAL_ZERO, friction), impulse.x);
	const real magnitude = real_hypot(impulse.y, impulse.z);
	if (real_gt(magnitude, limit))
	{
		impulse.y = real_mul_div(impulse.y, limit, magnitude);
		impulse.z = real_mul_div(impulse.z, limit, magnitude);
	}
	return impulse;
}

static void physics_penetration_apply_impulse(PhysicsConstraintPenetration* joint, Vec3 contact_impulse)
{
	const Vec3 impulse = mat3_mul_vec3(joint->basis, contact_impulse);
	physics_body_apply_impulse_at_offset(joint->body_a, vec3_negate(impulse), joint->offset_a);
	physics_body_apply_impulse_at_offset(joint->body_b, impulse, joint->offset_b);
}

void physics_penetration_solve(PhysicsConstraintPenetration* joint)
{
	const Vec3 velocity_a = physics_body_velocity_at_offset(joint->body_a, joint->offset_a);
	const Vec3 velocity_b = physics_body_velocity_at_offset(joint->body_b, joint->offset_b);
	Vec3 velocity = mat3_mul_vec3(mat3_transpose(joint->basis), vec3_sub(velocity_b, velocity_a));
	const Mat3 k = joint->inverse_effective_mass;
	if (k.d[0][0].raw <= 0) { return; }

	const Vec3 old = joint->accumulated_impulse;
	Vec3 next = old;
	next.x = real_max(REAL_ZERO, real_add(old.x, real_div(real_sub(joint->separation_speed, velocity.x), k.d[0][0])));
	velocity = vec3_add(velocity, vec3_scale(k.columns[0], real_sub(next.x, old.x)));

	// Solve the two coupled tangent rows and project onto the Coulomb friction disk.
	if (joint->friction.raw > 0)
	{
		const real det = real_sub(real_mul(k.d[1][1], k.d[2][2]), real_mul(k.d[1][2], k.d[2][1]));
		if (det.raw > 0)
		{
			next.y = real_sub(next.y, real_div(real_sub(real_mul(k.d[2][2], velocity.y), real_mul(k.d[2][1], velocity.z)), det));
			next.z = real_sub(next.z, real_div(real_sub(real_mul(k.d[1][1], velocity.z), real_mul(k.d[1][2], velocity.y)), det));
		}
	}
	next = physics_penetration_limit_impulse(next, joint->friction);
	joint->accumulated_impulse = next;
	physics_penetration_apply_impulse(joint, vec3_sub(next, old));
}

enum { PHYSICS_MANIFOLD_CAPACITY = 4 };
static const real physics_contact_match_distance = REAL_CONST(0.02);

typedef struct PhysicsManifoldPoint
{
	Vec3 local_a;
	Vec3 local_b;
	Vec3 local_normal_a; // Solver convention: A towards B.
	PhysicsConstraintPenetration constraint;
} PhysicsManifoldPoint;

typedef struct PhysicsContactManifold
{
	PhysicsBody* body_a;
	PhysicsBody* body_b;
	PhysicsManifoldPoint points[PHYSICS_MANIFOLD_CAPACITY];
	i32 count;
	bool touching;
} PhysicsContactManifold;

// Called once per pair confirmed touching at the beginning of this step.
static void physics_manifold_merge(PhysicsContactManifold* manifold, const PhysicsContact* contact)
{
	const bool reversed = contact->body_a != manifold->body_a;
	const Vec3 local_a = reversed ? contact->point_on_b_local : contact->point_on_a_local;
	const Vec3 local_b = reversed ? contact->point_on_a_local : contact->point_on_b_local;
	const Vec3 normal = reversed ? contact->normal : vec3_negate(contact->normal);
	const Vec3 local_normal = quat_rotate_vec3(quat_inverse(manifold->body_a->orientation), normal);
	const real tolerance_sq = real_mul(physics_contact_match_distance, physics_contact_match_distance);

	bool matched = false;
	i32 retained = 0;
	for (i32 i = 0; i < manifold->count; ++i)
	{
		const PhysicsManifoldPoint* point = &manifold->points[i];
		const Vec3 a = physics_body_local_to_world_space(manifold->body_a, point->local_a);
		const Vec3 b = physics_body_local_to_world_space(manifold->body_b, point->local_b);
		const Vec3 old_normal = quat_rotate_vec3(manifold->body_a->orientation, point->local_normal_a);
		const Vec3 delta = vec3_sub(b, a);
		const real separation = vec3_dot(delta, old_normal);
		const Vec3 slide = vec3_sub(delta, vec3_scale(old_normal, separation));
		if (separation.raw > 0 || real_gt(vec3_length_squared(slide), tolerance_sq) ||
			vec3_dot(local_normal, point->local_normal_a).raw <= 0)
		{
			continue;
		}
		if (real_lt(vec3_length_squared(vec3_sub(local_a, point->local_a)), tolerance_sq) ||
			real_lt(vec3_length_squared(vec3_sub(local_b, point->local_b)), tolerance_sq))
		{
			matched = true;
		}
		if (retained != i) { manifold->points[retained] = *point; }
		++retained;
	}
	manifold->count = retained;
	if (matched) { return; }

	i32 slot = manifold->count;
	if (slot == PHYSICS_MANIFOLD_CAPACITY)
	{
		Vec3 center = local_a;
		for (i32 i = 0; i < manifold->count; ++i) { center = vec3_add(center, manifold->points[i].local_a); }
		center = vec3_scale(center, real_from_ratio(1, manifold->count + 1));
		real nearest_sq = vec3_length_squared(vec3_sub(local_a, center));
		for (i32 i = 0; i < manifold->count; ++i)
		{
			const real distance_sq = vec3_length_squared(vec3_sub(manifold->points[i].local_a, center));
			if (real_lt(distance_sq, nearest_sq))
			{
				slot = i;
				nearest_sq = distance_sq;
			}
		}
		if (slot == PHYSICS_MANIFOLD_CAPACITY) { return; }
	}
	else
	{
		++manifold->count;
	}
	manifold->points[slot] = (PhysicsManifoldPoint){
		.local_a = local_a, .local_b = local_b, .local_normal_a = local_normal,
	};
}

static void physics_manifold_pre_solve(PhysicsContactManifold* manifold, real dt, real impulse_scale)
{
	for (i32 i = 0; i < manifold->count; ++i)
	{
		PhysicsManifoldPoint* point = &manifold->points[i];
		PhysicsConstraintPenetration* joint = &point->constraint;
		const Vec3 previous_impulse = mat3_mul_vec3(joint->basis, joint->accumulated_impulse);
		const PhysicsContact contact = {
			.body_a = manifold->body_a, .body_b = manifold->body_b,
			.point_on_a_local = point->local_a, .point_on_b_local = point->local_b,
			.normal = vec3_negate(quat_rotate_vec3(manifold->body_a->orientation, point->local_normal_a)),
		};
		*joint = physics_penetration_pre_solve(&contact, dt);
		const Vec3 projected = mat3_mul_vec3(mat3_transpose(joint->basis), previous_impulse);
		joint->accumulated_impulse = physics_penetration_limit_impulse(vec3_scale(projected, impulse_scale), joint->friction);
		physics_penetration_apply_impulse(joint, joint->accumulated_impulse);
	}
}

typedef struct PhysicsBodyMotion
{
	Vec3 position;
	Quat orientation;
	Vec3 linear_velocity;
	Vec3 angular_velocity;
} PhysicsBodyMotion;

typedef struct PhysicsScene
{
	sbuffer(PhysicsBody*) bodies;
	sbuffer(PhysicsBodyMotion) initial_motion;
	sbuffer(PhysicsConstraint) constraints;
	sbuffer(PhysicsContactManifold) manifolds;
	bool recheck_impacts;
	real previous_dt;
	Arena* arena;
} PhysicsScene;

static void physics_scene_cache_contact(PhysicsScene* scene, const PhysicsContact* contact)
{
	i32 i = 0;
	for (; i < sb_count(scene->manifolds); ++i)
	{
		const PhysicsContactManifold* manifold = &scene->manifolds[i];
		if ((manifold->body_a == contact->body_a && manifold->body_b == contact->body_b) ||
			(manifold->body_a == contact->body_b && manifold->body_b == contact->body_a)) { break; }
	}
	if (i == sb_count(scene->manifolds))
	{
		const PhysicsContactManifold manifold = { .body_a = contact->body_a, .body_b = contact->body_b };
		sb_push(scene->manifolds, manifold);
	}
	scene->manifolds[i].touching = true;
	physics_manifold_merge(&scene->manifolds[i], contact);
}

void physics_scene_init(PhysicsScene* out_physics_scene)
{
	*out_physics_scene = (PhysicsScene) {
		.bodies = NULL,
		.arena = arena_create(&(ArenaDesc) {
			.size = 64 KiB,
			.allow_growth = true,
		}),
	};
}

static void physics_body_destroy(PhysicsBody* body)
{
	if (body->shape.type == SHAPE_TYPE_CONVEX)
	{
		convex_hull_destroy(&body->shape.convex.hull);
	}
	FCS_MEM_FREE(body);
}

void physics_scene_destroy(PhysicsScene* in_physics_scene)
{
	for (i32 body_idx = 0; body_idx < sb_count(in_physics_scene->bodies); ++body_idx)
	{
		physics_body_destroy(in_physics_scene->bodies[body_idx]);
	}
	sb_free(in_physics_scene->bodies);
	sb_free(in_physics_scene->initial_motion);
	sb_free(in_physics_scene->constraints);
	sb_free(in_physics_scene->manifolds);
	arena_destroy(&(in_physics_scene->arena));
}

PhysicsBody* physics_scene_add_body(PhysicsScene* in_physics_scene, const PhysicsBody* in_body)
{
	/*
		Allocate our own body from passed-in data that we'll return. 
		This is so the physics scene owns the body's allocation so we 
		can reference them even as additional bodies are added.
		This new body effectively takes ownership of the passed-in data
	*/
	assert(in_body->mover.period.raw == 0 || (in_body->mover.period.raw > 0 && in_body->inverse_mass.raw == 0));
	PhysicsBody* new_body = FCS_MEM_ALLOC_ZEROED(sizeof(PhysicsBody));

	*new_body = *in_body;
	new_body->mover.elapsed = REAL_ZERO;
	sb_push(in_physics_scene->bodies, new_body);
	const PhysicsBodyMotion initial = {
		.position = new_body->position,
		.orientation = new_body->orientation,
		.linear_velocity = new_body->linear_velocity,
		.angular_velocity = new_body->angular_velocity,
	};
	sb_push(in_physics_scene->initial_motion, initial);

	return new_body;
}

void physics_scene_remove_body(PhysicsScene* scene, PhysicsBody* body)
{
	for (i32 i = 0; i < sb_count(scene->bodies); ++i)
	{
		if (scene->bodies[i] != body) { continue; }
		for (i32 j = sb_count(scene->constraints) - 1; j >= 0; --j)
		{
			const PhysicsConstraint* constraint = &scene->constraints[j];
			if (constraint->body_a == body || constraint->body_b == body)
			{
				sb_del(scene->constraints, j);
			}
		}
		for (i32 j = sb_count(scene->manifolds) - 1; j >= 0; --j)
		{
			if (scene->manifolds[j].body_a == body || scene->manifolds[j].body_b == body)
			{
				sb_del(scene->manifolds, j);
			}
		}
		sb_del(scene->initial_motion, i);
		sb_del(scene->bodies, i);
		physics_body_destroy(body);
		return;
	}
}

void physics_scene_reset(PhysicsScene* scene)
{
	sb_free(scene->manifolds);
	scene->previous_dt = REAL_ZERO;
	for (i32 i = 0; i < sb_count(scene->bodies); ++i)
	{
		PhysicsBody* body = scene->bodies[i];
		const PhysicsBodyMotion initial = scene->initial_motion[i];
		body->position = initial.position;
		body->orientation = initial.orientation;
		body->linear_velocity = initial.linear_velocity;
		body->angular_velocity = initial.angular_velocity;
		body->mover.elapsed = REAL_ZERO;
	}

	for (i32 i = 0; i < sb_count(scene->constraints); ++i)
	{
		PhysicsConstraint* constraint = &scene->constraints[i];
		switch (constraint->type)
		{
			case PHYSICS_CONSTRAINT_TYPE_DISTANCE:
				vecn_zero_in_place(&constraint->distance.cached_lambda);
				constraint->distance.baumgarte_bias = REAL_ZERO;
				break;
			case PHYSICS_CONSTRAINT_TYPE_HINGE:
				constraint->hinge.angle = REAL_ZERO;
				constraint->hinge.motor_speed = constraint->hinge.initial_motor_speed;
				break;
			case PHYSICS_CONSTRAINT_TYPE_CONSTANT_VELOCITY:
			case PHYSICS_CONSTRAINT_TYPE_ORIENTATION:
				// Rebuild solver data next step and retain the creation-time reference.
				break;
		}
	}
}

static void physics_scene_update_initial_motion(PhysicsScene* scene, const PhysicsBody* body)
{
	if (!scene || !body) { return; }
	for (i32 i = 0; i < sb_count(scene->bodies); ++i)
	{
		if (scene->bodies[i] == body)
		{
			scene->initial_motion[i] = (PhysicsBodyMotion){
				.position = body->position,
				.orientation = body->orientation,
				.linear_velocity = body->linear_velocity,
				.angular_velocity = body->angular_velocity,
			};
			return;
		}
	}
}

void physics_scene_add_constraint(PhysicsScene* in_physics_scene, PhysicsConstraint* in_constraint)
{
	PhysicsConstraint joint = *in_constraint;
	if (joint.type == PHYSICS_CONSTRAINT_TYPE_HINGE)
	{
		joint.hinge.initial_motor_speed = joint.hinge.motor_speed;
	}
	sb_push(in_physics_scene->constraints, joint);
}

PhysicsConstraint physics_constraint_distance_init(PhysicsScene* scene)
{
	return (PhysicsConstraint) {
		.body_a = NULL,
		.body_b = NULL,
		.anchor_a = vec3_zero,
		.axis_a = vec3_zero,
		.anchor_b = vec3_zero,
		.axis_b = vec3_zero,
		.type = PHYSICS_CONSTRAINT_TYPE_DISTANCE,
		.distance = {
			.jacobian = matmn_new(scene->arena, 1, 12),
            .cached_lambda = vecn_new(scene->arena, 1),
		},
	};
}

// Locks relative rotation. Add a distance constraint when the bodies also share an anchor.
PhysicsConstraint physics_constraint_orientation_init(PhysicsBody* body_a, PhysicsBody* body_b)
{
	return (PhysicsConstraint){
		.type = PHYSICS_CONSTRAINT_TYPE_ORIENTATION,
		.body_a = body_a,
		.body_b = body_b,
		.orientation.initial_relative = quat_normalize(quat_mul(quat_inverse(body_a->orientation), body_b->orientation)),
	};
}

// The pivot and axis are specified in world space at creation.
PhysicsConstraint physics_constraint_hinge_init(PhysicsBody* a, PhysicsBody* b, Vec3 pivot, Vec3 axis)
{
	assert(vec3_length_squared(axis).raw > 0);
	const Quat inverse_a = quat_inverse(a->orientation);
	return (PhysicsConstraint){
		.type = PHYSICS_CONSTRAINT_TYPE_HINGE, .body_a = a, .body_b = b,
		.anchor_a = physics_body_world_to_local_space(a, pivot),
		.anchor_b = physics_body_world_to_local_space(b, pivot),
		.axis_a = quat_rotate_vec3(inverse_a, vec3_normalize(axis)),
		.hinge.initial_relative = quat_normalize(quat_mul(inverse_a, b->orientation)),
	};
}

// Ideal rotary motor: signed target speed in radians/second, pivot and axis in world space.
PhysicsConstraint physics_constraint_motor_init(PhysicsBody* a, PhysicsBody* b, Vec3 pivot, Vec3 axis, real speed)
{
	PhysicsConstraint joint = physics_constraint_hinge_init(a, b, pivot, axis);
	optional_set(joint.hinge.motor_speed, speed);
	return joint;
}

// Signed radians about the hinge axis, measured from the creation pose.
PhysicsConstraint physics_constraint_limited_hinge_init(PhysicsBody* a, PhysicsBody* b, Vec3 pivot, Vec3 axis,
	real min_angle, real max_angle)
{
	assert(real_ge(min_angle, real_neg(PI)) && real_le(min_angle, max_angle) && real_le(max_angle, PI));
	PhysicsConstraint joint = physics_constraint_hinge_init(a, b, pivot, axis);
	joint.hinge.limited = true;
	joint.hinge.min_angle = min_angle;
	joint.hinge.max_angle = max_angle;
	return joint;
}

// The pivot and twist axis are in world space. The creation pose defines zero twist and swing.
PhysicsConstraint physics_constraint_cv_init(PhysicsBody* a, PhysicsBody* b, Vec3 pivot, Vec3 twist_axis)
{
	assert(vec3_length_squared(twist_axis).raw > 0);
	const Quat inverse_a = quat_inverse(a->orientation);
	return (PhysicsConstraint){
		.type = PHYSICS_CONSTRAINT_TYPE_CONSTANT_VELOCITY, .body_a = a, .body_b = b,
		.anchor_a = physics_body_world_to_local_space(a, pivot),
		.anchor_b = physics_body_world_to_local_space(b, pivot),
		.axis_a = quat_rotate_vec3(inverse_a, vec3_normalize(twist_axis)),
		.cv.initial_relative = quat_normalize(quat_mul(inverse_a, b->orientation)),
	};
}

// swing_u sets the first swing direction in world space. Each half angle sets a symmetric stop pair.
PhysicsConstraint physics_constraint_limited_cv_init(PhysicsBody* a, PhysicsBody* b, Vec3 pivot, Vec3 twist_axis,
	Vec3 swing_u, Vec2 half_angles)
{
	assert(half_angles.x.raw >= 0 && real_le(half_angles.x, PI) && half_angles.y.raw >= 0 && real_le(half_angles.y, PI));
	PhysicsConstraint joint = physics_constraint_cv_init(a, b, pivot, twist_axis);
	const Vec3 local = quat_rotate_vec3(quat_inverse(a->orientation), swing_u);
	const Vec3 perpendicular = vec3_plane_projection(local, joint.axis_a);
	assert(real_gt(vec3_length(perpendicular), REAL(1e-6)));
	joint.cv.swing_u = vec3_normalize(perpendicular);
	joint.cv.swing_limits = half_angles;
	joint.cv.limited = true;
	return joint;
}

static Bounds physics_body_swept_bounds(const PhysicsBody* body, real dt)
{
	Bounds bounds;
	if (dt.raw > 0 && body->inverse_mass.raw > 0 && body->shape.type != SHAPE_TYPE_SPHERE &&
		vec3_length_squared(body->angular_velocity).raw > 0)
	{
		// A sphere about the center of mass encloses every intermediate orientation.
		const bool is_box = body->shape.type == SHAPE_TYPE_BOX;
		const Bounds local = is_box ? body->shape.box.bounds : body->shape.convex.bounds;
		const Vec3 center = is_box ? body->shape.box.center_of_mass : body->shape.convex.center_of_mass;
		const Vec3 reach = vec3_componentwise_max(vec3_sub(center, local.min), vec3_sub(local.max, center));
		const real radius = vec3_length(reach);
		const Vec3 extent = vec3_new(radius, radius, radius);
		const Vec3 world_center = physics_body_get_center_of_mass_world(body);
		bounds = (Bounds){ .min = vec3_sub(world_center, extent), .max = vec3_add(world_center, extent) };
	}
	else
	{
		bounds = physics_body_get_bounds(body);
	}

	const Vec3 travel = vec3_scale(body->linear_velocity, dt);
	const Vec3 padding = vec3_new(REAL(0.01), REAL(0.01), REAL(0.01));
	bounds.min = vec3_sub(vec3_add(bounds.min, vec3_componentwise_min(travel, vec3_zero)), padding);
	bounds.max = vec3_add(vec3_add(bounds.max, vec3_componentwise_max(travel, vec3_zero)), padding);
	return bounds;
}

typedef struct SweepEntry
{
	Bounds bounds;
	i32 body_idx;
	bool is_dynamic;
} SweepEntry;

static i32 sweep_entry_compare(const void* lhs, const void* rhs)
{
	const SweepEntry* a = lhs;
	const SweepEntry* b = rhs;
	if (real_lt(a->bounds.min.x, b->bounds.min.x)) { return -1; }
	if (real_gt(a->bounds.min.x, b->bounds.min.x)) { return 1; }
	return a->body_idx - b->body_idx;
}

typedef struct CollisionPair
{
	i32 idx_a;
	i32 idx_b;
} CollisionPair;

bool collision_pair_equals(CollisionPair* in_lhs, CollisionPair* in_rhs)
{
	return	(		(in_lhs->idx_a == in_rhs->idx_a)
				&&	(in_lhs->idx_b == in_rhs->idx_b))
		||	(		(in_lhs->idx_a == in_rhs->idx_b)
				&&	(in_lhs->idx_b == in_rhs->idx_a));
}

static i32 collision_pair_compare(const void* lhs, const void* rhs)
{
	const CollisionPair* a = lhs;
	const CollisionPair* b = rhs;
	if (a->idx_a != b->idx_a) { return a->idx_a - b->idx_a; }
	return a->idx_b - b->idx_b;
}

sbuffer(CollisionPair) physics_scene_broad_phase(PhysicsScene* in_physics_scene, real in_delta_time)
{
	const i32 count = sb_count(in_physics_scene->bodies);
	if (count < 2) { return NULL; }

	sbuffer(SweepEntry) entries = NULL;
	sb_add(entries, count);
	for (i32 i = 0; i < count; ++i)
	{
		const PhysicsBody* body = in_physics_scene->bodies[i];
		entries[i] = (SweepEntry){
			.bounds = physics_body_swept_bounds(body, in_delta_time),
			.body_idx = i,
			.is_dynamic = body->inverse_mass.raw > 0,
		};
	}
	qsort(entries, count, sizeof(*entries), sweep_entry_compare);

	sbuffer(CollisionPair) pairs = NULL;
	for (i32 i = 0; i < count; ++i)
	{
		const SweepEntry* a = &entries[i];
		for (i32 j = i + 1; j < count; ++j)
		{
			const SweepEntry* b = &entries[j];
			if (real_gt(b->bounds.min.x, a->bounds.max.x)) { break; }
			if (!a->is_dynamic && !b->is_dynamic) { continue; }
			if (!bounds_intersect(a->bounds, b->bounds)) { continue; }

			const CollisionPair pair = { MIN(a->body_idx, b->body_idx), MAX(a->body_idx, b->body_idx) };
			sb_push(pairs, pair);
		}
	}
	sb_free(entries);

	// Keep contact solver order independent of bodies crossing along X.
	if (sb_count(pairs) > 1) { qsort(pairs, sb_count(pairs), sizeof(*pairs), collision_pair_compare); }
	return pairs;
}

typedef struct PhysicsImpact
{
	CollisionPair pair;
	PhysicsContact contact;
} PhysicsImpact;

static i32 physics_impact_compare(const void* lhs, const void* rhs)
{
	const PhysicsImpact* a = lhs;
	const PhysicsImpact* b = rhs;
	if (real_lt(a->contact.time_of_impact, b->contact.time_of_impact)) { return -1; }
	if (real_gt(a->contact.time_of_impact, b->contact.time_of_impact)) { return 1; }
	return collision_pair_compare(&a->pair, &b->pair);
}

typedef struct PhysicsImpactState
{
	Bounds swept_bounds;
	real advanced_to;
	bool had_impact;
	i32 first_cached_pair; // One-based index, zero ends the list.
} PhysicsImpactState;

// Contacts at one instant share geometry even as impulses change the velocities.
typedef struct PhysicsImpactPose
{
	PhysicsContact contact;
	i32 other_idx;
	i32 next;
	bool touching;
} PhysicsImpactPose;

static void physics_recheck_impact(PhysicsScene* scene, CollisionPair pair, PhysicsBody* a, PhysicsBody* b,
	real elapsed, real remaining, PhysicsImpactState* states,
	sbuffer(PhysicsImpactPose)* cache, sbuffer(PhysicsImpact)* impacts)
{
	PhysicsImpact impact = { .pair = pair };
	if (a->shape.type == SHAPE_TYPE_SPHERE && b->shape.type == SHAPE_TYPE_SPHERE)
	{
		if (!physics_bodies_intersect_dt(a, b, remaining, &impact.contact)) { return; }
	}
	else
	{
		PhysicsImpactState* owner = &states[pair.idx_a];
		i32 link = owner->first_cached_pair;
		while (link && (*cache)[link - 1].other_idx != pair.idx_b) { link = (*cache)[link - 1].next; }
		if (!link)
		{
			PhysicsImpactPose pose = { .other_idx = pair.idx_b, .next = owner->first_cached_pair };
			pose.touching = physics_bodies_intersect(a, b, &pose.contact);
			sb_push(*cache, pose);
			link = owner->first_cached_pair = sb_count(*cache);
		}

		const PhysicsImpactPose* pose = &(*cache)[link - 1];
		if (pose->touching)
		{
			impact.contact = pose->contact;
		}
		else
		{
			const Vec3 gap = vec3_sub(pose->contact.point_on_b_world, pose->contact.point_on_a_world);
			if (!physics_advance_from_gap(a, b, remaining, gap, &impact.contact)) { return; }
		}
	}
	impact.contact.time_of_impact = real_add(impact.contact.time_of_impact, elapsed);
	impact.contact.body_a = scene->bodies[pair.idx_a];
	impact.contact.body_b = scene->bodies[pair.idx_b];
	sb_push(*impacts, impact);
}

typedef struct PhysicsPairPose
{
	CollisionPair pair;
	bool touching;
	Vec3 gap;
} PhysicsPairPose;

// Finish a congested interval with simultaneous contact constraints. Swept tests
// still catch incoming bodies, and neighboring contacts can transmit the impulse.
static void physics_scene_advance_contact_batch(PhysicsScene* scene, real dt)
{
	sbuffer(CollisionPair) pairs = physics_scene_broad_phase(scene, dt);
	sbuffer(PhysicsConstraintPenetration) contacts = NULL;
	for (i32 i = 0; i < sb_count(pairs); ++i)
	{
		PhysicsBody* a = scene->bodies[pairs[i].idx_a];
		PhysicsBody* b = scene->bodies[pairs[i].idx_b];
		PhysicsContact contact = { .body_a = a, .body_b = b };
		if (a->shape.type == SHAPE_TYPE_SPHERE && b->shape.type == SHAPE_TYPE_SPHERE)
		{
			if (!physics_bodies_intersect_dt(a, b, dt, &contact)) { continue; }
		}
		else if (!physics_bodies_intersect(a, b, &contact))
		{
			const Vec3 gap = vec3_sub(contact.point_on_b_world, contact.point_on_a_world);
			if (real_le(contact.separation_distance, REAL(0.02)) && contact.separation_distance.raw > 0)
			{
				contact.normal = vec3_negate(vec3_normalize(gap));
			}
			else if (!physics_advance_from_gap(a, b, dt, gap, &contact)) { continue; }
		}
		PhysicsConstraintPenetration row = physics_penetration_pre_solve(&contact, dt);
		const Vec3 anchor_a = physics_body_local_to_world_space(a, contact.point_on_a_local);
		const Vec3 anchor_b = physics_body_local_to_world_space(b, contact.point_on_b_local);
		const real gap = vec3_dot(vec3_sub(anchor_b, anchor_a), row.basis.columns[0]);
		if (gap.raw > 0) { row.separation_speed = real_div(real_neg(gap), dt); }
		sb_push(contacts, row);
	}
	sb_free(pairs);
	for (i32 iteration = 0; iteration < 8; ++iteration)
	{
		for (i32 i = 0; i < sb_count(contacts); ++i) { physics_penetration_solve(&contacts[i]); }
	}
	sb_free(contacts);
	for (i32 i = 0; i < sb_count(scene->bodies); ++i) { physics_body_update(scene->bodies[i], dt); }
}

static void physics_scene_resolve_impacts(PhysicsScene* scene, real dt, sbuffer(PhysicsPairPose) poses)
{
	sbuffer(PhysicsImpact) impacts = NULL;
	sbuffer(CollisionPair) pairs = physics_scene_broad_phase(scene, dt);
	i32 pose_idx = 0;
	for (i32 i = 0; i < sb_count(pairs); ++i)
	{
		const CollisionPair pair = pairs[i];
		PhysicsBody* a = scene->bodies[pair.idx_a];
		PhysicsBody* b = scene->bodies[pair.idx_b];
		while (pose_idx < sb_count(poses) && collision_pair_compare(&poses[pose_idx].pair, &pair) < 0) { ++pose_idx; }
		if (pose_idx < sb_count(poses) && collision_pair_compare(&poses[pose_idx].pair, &pair) == 0)
		{
			// The constraint solver changed velocities, but the starting witnesses are still valid.
			const PhysicsPairPose* pose = &poses[pose_idx];
			if (pose->touching) { continue; }
			PhysicsImpact impact = { .pair = pair, .contact = { .body_a = a, .body_b = b } };
			if (physics_advance_from_gap(a, b, dt, pose->gap, &impact.contact)) { sb_push(impacts, impact); }
		}
		else
		{
			PhysicsImpact impact = { .pair = pair };
			if (physics_bodies_intersect_dt(a, b, dt, &impact.contact) && impact.contact.time_of_impact.raw > 0)
			{
				sb_push(impacts, impact);
			}
		}
	}
	sb_free(pairs);

	const i32 count = sb_count(scene->bodies);
	sbuffer(PhysicsImpactState) states = NULL;
	if (impacts)
	{
		sb_add(states, count);
		for (i32 i = 0; i < count; ++i)
		{
			states[i] = (PhysicsImpactState){ .swept_bounds = physics_body_swept_bounds(scene->bodies[i], dt) };
		}
	}
	// First hits on independent bodies do not spend the repeat-impact budget.
	const i32 max_repeat_impacts = 32;
	i32 repeat_impacts = 0;
	real batch_start = dt;
	sbuffer(PhysicsImpactPose) cache = NULL;
	real cache_time = REAL_ZERO;
	while (sb_count(impacts) > 0)
	{
		i32 next = 0;
		for (i32 i = 1; i < sb_count(impacts); ++i)
		{
			if (physics_impact_compare(&impacts[i], &impacts[next]) < 0) { next = i; }
		}

		PhysicsImpact hit = impacts[next];
		sb_del(impacts, next);
		const real elapsed = real_min(hit.contact.time_of_impact, dt);
		if (real_ne(elapsed, cache_time))
		{
			cache_time = elapsed;
			if (sb_count(cache))
			{
				sb_deln(cache, 0, sb_count(cache));
				for (i32 i = 0; i < count; ++i) { states[i].first_cached_pair = 0; }
			}
		}
		const i32 participants[] = { hit.pair.idx_a, hit.pair.idx_b };
		// Unrelated bodies stay on the trajectories used to predict their pending hits.
		for (i32 k = 0; k < 2; ++k)
		{
			const i32 id = participants[k];
			if (real_gt(elapsed, states[id].advanced_to))
			{
				physics_body_update(scene->bodies[id], real_sub(elapsed, states[id].advanced_to));
				states[id].advanced_to = elapsed;
			}
		}
		if (!physics_contact_resolve(&hit.contact)) { continue; }

		if ((states[hit.pair.idx_a].had_impact || states[hit.pair.idx_b].had_impact) &&
			++repeat_impacts >= max_repeat_impacts)
		{
			batch_start = elapsed;
			break;
		}

		for (i32 k = 0; k < 2; ++k)
		{
			const i32 id = participants[k];
			PhysicsBody* body = scene->bodies[id];
			if (body->inverse_mass.raw <= 0) { continue; }

			// Only predictions involving this body's old trajectory are stale.
			for (i32 i = sb_count(impacts) - 1; i >= 0; --i)
			{
				if (impacts[i].pair.idx_a == id || impacts[i].pair.idx_b == id) { sb_del(impacts, i); }
			}
			states[id].had_impact = true;
			const real remaining = real_sub(dt, elapsed);
			states[id].swept_bounds = physics_body_swept_bounds(body, remaining);
			for (i32 j = 0; j < count; ++j)
			{
				if (j == participants[0] || j == participants[1]) { continue; }
				PhysicsBody* other = scene->bodies[j];
				if (!bounds_intersect(states[id].swept_bounds, states[j].swept_bounds)) { continue; }

				PhysicsBody predicted_other;
				if (real_gt(elapsed, states[j].advanced_to))
				{
					predicted_other = *other;
					physics_body_update(&predicted_other, real_sub(elapsed, states[j].advanced_to));
					other = &predicted_other;
				}
				const CollisionPair pair = { MIN(id, j), MAX(id, j) };
				physics_recheck_impact(scene, pair, id < j ? body : other, id < j ? other : body,
					elapsed, remaining, states, &cache, &impacts);
			}
		}
	}
	sb_free(cache);
	sb_free(impacts);
	for (i32 i = 0; i < count; ++i)
	{
		const real remaining = states ? real_sub(batch_start, states[i].advanced_to) : dt;
		if (remaining.raw > 0) { physics_body_update(scene->bodies[i], remaining); }
	}
	sb_free(states);
	if (real_lt(batch_start, dt))
	{
		// Rebuild the swept contacts halfway through the remaining interval so
		// velocities transferred through the stack can produce new contacts.
		const real half = real_half(real_sub(dt, batch_start));
		physics_scene_advance_contact_batch(scene, half);
		physics_scene_advance_contact_batch(scene, half);
	}
}

static sbuffer(PhysicsPairPose) physics_scene_collect_pair_poses(PhysicsScene* scene, real dt)
{
	sbuffer(CollisionPair) pairs = physics_scene_broad_phase(scene, REAL_ZERO);
	sbuffer(PhysicsPairPose) poses = NULL;
	sb_reserve(poses, sb_count(pairs));
	for (i32 i = 0; i < sb_count(pairs); ++i)
	{
		PhysicsBody* a = scene->bodies[pairs[i].idx_a];
		PhysicsBody* b = scene->bodies[pairs[i].idx_b];
		PhysicsContact contact = { .body_a = a, .body_b = b };
		const bool spheres = a->shape.type == SHAPE_TYPE_SPHERE && b->shape.type == SHAPE_TYPE_SPHERE;
		const bool touching = spheres
			? physics_bodies_intersect_dt(a, b, dt, &contact) && contact.time_of_impact.raw == 0
			: physics_bodies_intersect(a, b, &contact);
		if (touching)
		{
			physics_scene_cache_contact(scene, &contact);
		}
		if (touching || !spheres)
		{
			const PhysicsPairPose pose = {
				.pair = pairs[i], .touching = touching, .gap = vec3_sub(contact.point_on_b_world, contact.point_on_a_world),
			};
			sb_push(poses, pose);
		}
	}
	sb_free(pairs);
	return poses;
}

// Single pass: predict each candidate once, before solving contacts and joints.
static sbuffer(PhysicsImpact) physics_scene_predict_impacts(PhysicsScene* scene, real dt)
{
	sbuffer(PhysicsImpact) impacts = NULL;
	sbuffer(CollisionPair) pairs = physics_scene_broad_phase(scene, dt);
	for (i32 i = 0; i < sb_count(pairs); ++i)
	{
		const CollisionPair pair = pairs[i];
		PhysicsImpact impact = { .pair = pair };
		if (!physics_bodies_intersect_dt(scene->bodies[pair.idx_a], scene->bodies[pair.idx_b], dt, &impact.contact)) { continue; }
		if (impact.contact.time_of_impact.raw == 0) { physics_scene_cache_contact(scene, &impact.contact); }
		else { sb_push(impacts, impact); }
	}
	sb_free(pairs);
	return impacts;
}

static void physics_scene_apply_predicted_impacts(PhysicsScene* scene, real dt, sbuffer(PhysicsImpact) impacts)
{
	const i32 count = sb_count(impacts);
	if (count > 1) { qsort(impacts, count, sizeof(*impacts), physics_impact_compare); }
	real elapsed = REAL_ZERO;
	for (i32 i = 0; i <= count; ++i)
	{
		const real target = i < count ? impacts[i].contact.time_of_impact : dt;
		if (real_gt(target, elapsed))
		{
			for (i32 j = 0; j < sb_count(scene->bodies); ++j) { physics_body_update(scene->bodies[j], real_sub(target, elapsed)); }
			elapsed = target;
		}
		if (i < count) { physics_contact_resolve(&impacts[i].contact); }
	}
}

void physics_scene_update(PhysicsScene* in_physics_scene, real in_delta_time)
{
	if (in_delta_time.raw <= 0) { return; }
	const i32 num_bodies = sb_count(in_physics_scene->bodies);

	// Set velocities before broad phase so sweeps and resting contacts see platform motion.
	for (i32 body_idx = 0; body_idx < num_bodies; ++body_idx)
	{
		PhysicsBody* body = in_physics_scene->bodies[body_idx];

		if (body->inverse_mass.raw > 0)
		{
			body->linear_velocity.y = real_sub(body->linear_velocity.y, real_mul(REAL_INT(10), in_delta_time));
		}
		else if (body->mover.period.raw > 0)
		{
			PhysicsLinearMover* mover = &body->mover;
			mover->elapsed = real_fmod(real_add(mover->elapsed, in_delta_time), mover->period);
			const real phase = real_div(mover->elapsed, mover->period);
			const real fraction = real_sub(REAL_HALF, real_half(real_cos(real_mul(REAL_TWO_PI, phase))));
			const Vec3 start = in_physics_scene->initial_motion[body_idx].position;
			const Vec3 target = vec3_add(start, vec3_scale(mover->travel, fraction));
			body->linear_velocity = vec3_scale(vec3_sub(target, body->position), real_div(REAL_ONE, in_delta_time));
		}
	}

	// Both impact modes feed resting contacts into the same constraint solver.
	for (i32 i = 0; i < sb_count(in_physics_scene->manifolds); ++i)
	{
		in_physics_scene->manifolds[i].touching = false;
	}
	sbuffer(PhysicsPairPose) poses = NULL;
	sbuffer(PhysicsImpact) impacts = NULL;
	if (in_physics_scene->recheck_impacts)
	{
		poses = physics_scene_collect_pair_poses(in_physics_scene, in_delta_time);
	}
	else
	{
		impacts = physics_scene_predict_impacts(in_physics_scene, in_delta_time);
	}

	// Solve Constraints
	{
		const i32 num_constraints = sb_count(in_physics_scene->constraints);
		for (i32 constraint_idx = 0; constraint_idx < num_constraints; ++constraint_idx)
		{
			PhysicsConstraint* constraint = &in_physics_scene->constraints[constraint_idx];
			physics_constraint_pre_solve(in_physics_scene, constraint, in_delta_time);					
		}

		const real impulse_scale = in_physics_scene->previous_dt.raw > 0 ? real_div(in_delta_time, in_physics_scene->previous_dt) : REAL_ZERO;
		in_physics_scene->previous_dt = in_delta_time;
		for (i32 i = sb_count(in_physics_scene->manifolds) - 1; i >= 0; --i)
		{
			if (!in_physics_scene->manifolds[i].touching) { sb_del(in_physics_scene->manifolds, i); }
		}
		for (i32 i = 0; i < sb_count(in_physics_scene->manifolds); ++i)
		{
			physics_manifold_pre_solve(&in_physics_scene->manifolds[i], in_delta_time, impulse_scale);
		}
		const i32 max_iterations = 5;
		for (i32 iteration = 0; iteration < max_iterations; ++iteration)
		{
			for (i32 i = 0; i < num_constraints; ++i)
			{
				physics_constraint_solve(in_physics_scene, &in_physics_scene->constraints[i]);
			}
			for (i32 i = 0; i < sb_count(in_physics_scene->manifolds); ++i)
			{
				PhysicsContactManifold* manifold = &in_physics_scene->manifolds[i];
				for (i32 j = 0; j < manifold->count; ++j)
				{
					physics_penetration_solve(&manifold->points[j].constraint);
				}
			}
		}

		for (i32 constraint_idx = 0; constraint_idx < num_constraints; ++constraint_idx)
		{		
			PhysicsConstraint* constraint = &in_physics_scene->constraints[constraint_idx];
			physics_constraint_post_solve(in_physics_scene, constraint);					
		}
	}

	if (in_physics_scene->recheck_impacts)
	{
		physics_scene_resolve_impacts(in_physics_scene, in_delta_time, poses);
		sb_free(poses);
	}
	else
	{
		physics_scene_apply_predicted_impacts(in_physics_scene, in_delta_time, impacts);
		sb_free(impacts);
	}
}

