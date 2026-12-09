
#include "math/basic_math.h"
#include "math/matrix.h"
#include "math/quat.h"
#include "math/conversions.h"
#include "math/trs.h"
#include "basic_types.h"
#include "stdio.h"
#include "stretchy_buffer.h"
#include "math/lcp.h"
#include "memory/arena.h"
#include "physics/physics.h"
#include <string.h>
#include "file_helpers.h"
#include "truetype.h"
#include "gui.h"
#include "scene/scene_eval.h"
#include "scene/scene_writer.h"
#include "editor/gizmo_math.h"
#include "editor/mesh_gallery_catalog.h"

bool test_real_math();
bool test_mat3_inverse();
bool test_mat4_inverse();
bool test_mat4_decompose();
bool test_quat_mat_conversions();
bool test_quat_product_matrices();
bool test_stretchy_buffer();
bool test_matn_mul_matn();
bool test_matmn_mul_matmn();
bool test_matn_from_matmn();
bool test_lcp_op_begin_end();
bool test_rotating_box_sweep();
bool test_collision_query_preserves_bodies();
bool test_broad_phase_sweep();
bool test_same_step_impacts();
bool test_distance_joint_drift();
bool test_orientation_lock();
bool test_hinges();
bool test_hinge_motor();
bool test_constant_velocity_joints();
bool test_resting_contacts();
bool test_manifold_points();
bool test_manifold_warm_start();
bool test_manifold_lifetime();
bool test_joint_supported_by_contact();
bool test_contact_friction();
bool test_contact_lift_off_and_bounce();
bool test_kinematic_collider();
bool test_moving_platform();
bool test_physics_scene_reset();
bool test_physics_scene_remove_body();
bool test_large_floor_collision();
bool test_arena_create_destroy();
bool test_arena_alloc();
bool test_arena_multiple_allocs();
bool test_arena_exact_fill();
bool test_arena_oom_detection();
bool test_arena_oom_null_return();
bool test_arena_growth();
bool test_ttf_slug_coverage();
bool test_ttf_slug_bands();
bool test_scene_dsl_expressions_and_control_flow();
bool test_scene_dsl_errors();
bool test_scene_load_demo_file();
bool test_picking_and_ray_math();
bool test_gizmo_math();
bool test_gui_slider_numeric_input();
bool test_mesh_gallery_catalog_and_layout();

int main()
{
	bool success = true;
	success &= test_real_math();
	success &= test_mat3_inverse();
	success &= test_mat4_inverse();
	success &= test_mat4_decompose();
	success &= test_quat_mat_conversions();
	success &= test_quat_product_matrices();
	success &= test_stretchy_buffer();
	success &= test_matn_mul_matn();
	success &= test_matmn_mul_matmn();
	success &= test_matn_from_matmn();
	success &= test_lcp_op_begin_end();
	success &= test_rotating_box_sweep();
	success &= test_collision_query_preserves_bodies();
	success &= test_broad_phase_sweep();
	success &= test_same_step_impacts();
	success &= test_distance_joint_drift();
	success &= test_orientation_lock();
	success &= test_hinges();
	success &= test_hinge_motor();
	success &= test_constant_velocity_joints();
	success &= test_resting_contacts();
	success &= test_manifold_points();
	success &= test_manifold_warm_start();
	success &= test_manifold_lifetime();
	success &= test_joint_supported_by_contact();
	success &= test_contact_friction();
	success &= test_contact_lift_off_and_bounce();
	success &= test_kinematic_collider();
	success &= test_moving_platform();
	success &= test_physics_scene_reset();
	success &= test_physics_scene_remove_body();
	success &= test_large_floor_collision();
	success &= test_arena_create_destroy();
	success &= test_arena_alloc();
	success &= test_arena_multiple_allocs();
	success &= test_arena_exact_fill();
	success &= test_arena_oom_detection();
	success &= test_arena_oom_null_return();
	success &= test_arena_growth();
	success &= test_ttf_slug_coverage();
	success &= test_ttf_slug_bands();
	success &= test_scene_dsl_expressions_and_control_flow();
	success &= test_scene_dsl_errors();
	success &= test_scene_load_demo_file();
	success &= test_picking_and_ray_math();
	success &= test_gizmo_math();
	success &= test_gui_slider_numeric_input();
	success &= test_mesh_gallery_catalog_and_layout();


	if (!success)
	{
		printf("TESTS FAILED\n");
		return 1;
	}

	printf("ALL TESTS PASSED!\n");
	return 0;
}

bool test_real_math()
{
	printf("  test_real_math... ");
	// Basic arithmetic & rounding
	assert(real_eq(real_add(REAL(1.5), REAL(2.25)), REAL(3.75)));
	assert(real_eq(real_sub(REAL(1.5), REAL(2.25)), REAL(-0.75)));
	assert(real_eq(real_mul(REAL(-3.5), REAL(2.0)), REAL(-7.0)));
	assert(real_eq(real_div(REAL(-7.0), REAL(2.0)), REAL(-3.5)));
	assert(real_eq(real_floor(REAL(1.5)), REAL_INT(1)));
	assert(real_eq(real_floor(REAL(-1.5)), REAL_INT(-2)));
	assert(real_eq(real_ceil(REAL(1.5)), REAL_INT(2)));
	assert(real_eq(real_ceil(REAL(-1.5)), REAL_INT(-1)));
	assert(real_eq(real_round(REAL(1.5)), REAL_INT(2)));
	assert(real_eq(real_round(REAL(-1.5)), REAL_INT(-2)));
	assert(real_eq(real_fmod(REAL(5.5), REAL(2.0)), REAL(1.5)));
	assert(real_eq(real_remainder(REAL(3.5), REAL(2.0)), REAL(-0.5)));

	// Sqrt & hypot
	assert(real_nearly_equal(real_sqrt(REAL_INT(2)), REAL(1.41421356237)));
	assert(real_nearly_equal(real_sqrt(REAL_INT(10000)), REAL_INT(100)));
	assert(real_nearly_equal(real_hypot(REAL_INT(3), REAL_INT(4)), REAL_INT(5)));

	// Trig identities: sin^2 + cos^2 == 1, atan2(sin, cos) == angle, asin(sin(a)) == a
	for (i32 deg = -360; deg <= 360; deg += 15)
	{
		real rad = degrees_to_radians(real_from_i32(deg));
		real s = real_sin(rad);
		real c = real_cos(rad);
		real sum_sq = real_add(real_mul(s, s), real_mul(c, c));
		assert(real_lt(real_abs(real_sub(sum_sq, REAL_ONE)), REAL(1e-7)));
		if (deg > -180 && deg < 180)
		{
			real recovered = real_atan2(s, c);
			assert(real_lt(real_abs(real_sub(recovered, rad)), REAL(1e-7)));
		}
		if (deg >= -90 && deg <= 90)
		{
			assert(real_lt(real_abs(real_sub(real_asin(s), rad)), REAL(1e-6)));
		}
		if (deg >= 0 && deg <= 180)
		{
			assert(real_lt(real_abs(real_sub(real_acos(c), rad)), REAL(1e-6)));
		}
	}

	printf("PASSED\n");
	return true;
}

bool test_quat_product_matrices()
{
	printf("  test_quat_product_matrices... ");
	const Quat q = {REAL_INT(1), REAL_INT(2), REAL_INT(-3), REAL_INT(4)};
	const Vec4 v = vec4_new(q.x, q.y, q.z, q.w);
	for (i32 i = 0; i < 4; ++i)
	{
		Vec4 axis = vec4_zero;
		axis.v[i] = REAL_ONE;
		const Quat p = {axis.x, axis.y, axis.z, axis.w};
		const Quat qp = quat_mul(q, p);
		const Quat pq = quat_mul(p, q);
		assert(vec4_nearly_equal(mat4_mul_vec4(quat_left_matrix(q), axis), vec4_new(qp.x, qp.y, qp.z, qp.w)));
		assert(vec4_nearly_equal(mat4_mul_vec4(quat_right_matrix(q), axis), vec4_new(pq.x, pq.y, pq.z, pq.w)));
		assert(vec4_nearly_equal(mat4_mul_vec4(quat_left_matrix(p), v), mat4_mul_vec4(quat_right_matrix(q), axis)));
	}
	printf("PASSED\n");
	return true;
}

bool test_mat3_inverse()
{
	printf("  test_mat3_inverse... ");

	Mat3 matrix = {
		.d = {
			{ REAL_INT(12), REAL_INT(2), REAL_INT(1) },
			{ REAL_INT(0),  REAL_INT(0), REAL_INT(1) },
			{ REAL_INT(0),  REAL_INT(1), REAL_INT(5) },
		},
	};

	optional(Mat3) inverse = mat3_inverse(matrix);
	assert(optional_is_set(inverse));

	Mat3 result = mat3_mul_mat3(matrix, optional_get(inverse));	
	for (i32 row = 0; row < 3; ++row)
	{
		for (i32 col = 0; col < 3; ++col)
		{
			assert(real_nearly_equal(result.d[row][col], mat3_identity.d[row][col]));
		}
	}

	printf("PASSED\n");
	return true;
}

bool test_mat4_inverse()
{
	printf("  test_mat4_inverse... ");

	Mat4 matrix = {
		.d = {
			{ REAL_INT(12), REAL_INT(2), REAL_INT(1), REAL_INT(1)  },
			{ REAL_INT(0),  REAL_INT(0), REAL_INT(1), REAL_INT(1)  },
			{ REAL_INT(0),  REAL_INT(1), REAL_INT(5), REAL_INT(1)  },
			{ REAL_INT(11), REAL_INT(1), REAL_INT(0), REAL_INT(10) },
		},
	};

	optional(Mat4) inverse = mat4_inverse(matrix);
	assert(optional_is_set(inverse));

	Mat4 result = mat4_mul_mat4(matrix, optional_get(inverse));	
	for (i32 row = 0; row < 4; ++row)
	{
		for (i32 col = 0; col < 4; ++col)
		{
			assert(real_nearly_equal(result.d[row][col], mat4_identity.d[row][col]));
		}
	}

	printf("PASSED\n");
	return true;
}

bool test_mat4_decompose()
{
	printf("  test_mat4_decompose... ");

	Vec3 scale = vec3_new(REAL_INT(1), REAL_INT(2), REAL_INT(3));
	Mat4 scale_matrix = mat4_scale(scale);

	Quat rotation = quat_new(vec3_new(REAL_ONE, REAL_ZERO, REAL_ZERO), REAL_HALF);
	Mat4 rotation_matrix = quat_to_mat4(rotation);

	Vec3 translation = vec3_new(REAL_INT(4), REAL_INT(5), REAL_INT(6));
	Mat4 translation_matrix = mat4_translation(translation);

	Mat4 original_matrix = mat4_mul_mat4(mat4_mul_mat4(scale_matrix, rotation_matrix), translation_matrix);
	TRS trs = mat4_to_trs(original_matrix);
	Mat4 recomposed_matrix = mat4_mul_mat4(mat4_mul_mat4(mat4_scale(trs.scale), quat_to_mat4(trs.rotation)), mat4_translation(trs.translation));

	bool result = 	vec3_nearly_equal(scale, trs.scale)
		&&	quat_nearly_equal(rotation, trs.rotation)
		&& 	vec3_nearly_equal(translation, trs.translation)
		&& 	mat4_nearly_equal(original_matrix, recomposed_matrix);

	printf("PASSED\n");
	return result;
}

bool test_quat_mat_conversions()
{
	printf("  test_quat_mat_conversions... ");

	Quat q1 = quat_normalize(quat_new(vec3_new(REAL_ONE, REAL_ONE, REAL_ZERO), REAL_HALF));
	Mat4 m1 = quat_to_mat4(q1);
	Quat q2 = mat4_to_quat(m1);
	Mat4 m2 = quat_to_mat4(q2);

	bool result = quat_nearly_equal(q1, q2) && mat4_nearly_equal(m1, m2);

	printf("PASSED\n");
	return result;
}

bool test_stretchy_buffer()
{
	printf("  test_stretchy_buffer... ");

	sbuffer(i32) my_stretchy_buffer = NULL;

	i32 my_array[4] = {
		1,
		2,
		3,
		4,
	};

	sb_append_array(my_stretchy_buffer, my_array, ARRAY_COUNT(my_array));

	if (sb_count(my_stretchy_buffer) != ARRAY_COUNT(my_array))
	{
		printf("sb_append_array not behaving as expected. Counts differ.\n");
		return false;
	}

	bool success = true;

	for (i32 i = 0; i < sb_count(my_stretchy_buffer); ++i)
	{
		if (my_stretchy_buffer[i] != my_array[i])
		{
			printf("sb_append_array not behaving as expected. Elements differ.\n");
			success = false;
			break;
		}
	}

	sbuffer(i32) new_stretchy_buffer = NULL;
	sb_copy(new_stretchy_buffer, my_stretchy_buffer);

	if (sb_count(new_stretchy_buffer) != sb_count(my_stretchy_buffer))
	{
		printf("sb_copy not behaving as expected. Counts differ.\n");
		return false;
	}


	for (i32 i = 0; i < sb_count(new_stretchy_buffer); ++i)
	{
		if (new_stretchy_buffer[i] != my_stretchy_buffer[i])
		{
			printf("sb_copy not behaving as expected. Elements differ.\n");
			success = false;
			break;
		}
	}

	sb_free(new_stretchy_buffer);
	sb_free(my_stretchy_buffer);

	if (success) printf("PASSED\n");
	return success;
}

bool test_matn_mul_matn()
{
	printf("  test_matn_mul_matn... ");

	Arena* arena = arena_create(&default_arena_desc);

    // A = [[1,2],[3,4]], B = [[5,6],[7,8]]
    // A*B = [[1*5+2*7, 1*6+2*8],[3*5+4*7, 3*6+4*8]]
    //      = [[19,22],[43,50]]
    MatN a = matn_new(arena, 2);
    a.rows[0].data[0] = REAL_INT(1); a.rows[0].data[1] = REAL_INT(2);
    a.rows[1].data[0] = REAL_INT(3); a.rows[1].data[1] = REAL_INT(4);

    MatN b = matn_new(arena, 2);
    b.rows[0].data[0] = REAL_INT(5); b.rows[0].data[1] = REAL_INT(6);
    b.rows[1].data[0] = REAL_INT(7); b.rows[1].data[1] = REAL_INT(8);

    MatN c = matn_mul_matn(arena, &a, &b);
    assert(real_nearly_equal(c.rows[0].data[0], REAL_INT(19)));
    assert(real_nearly_equal(c.rows[0].data[1], REAL_INT(22)));
    assert(real_nearly_equal(c.rows[1].data[0], REAL_INT(43)));
    assert(real_nearly_equal(c.rows[1].data[1], REAL_INT(50)));

	arena_destroy(&arena);

	printf("PASSED\n");
	return true;
}

bool test_arena_create_destroy()
{
	printf("  test_arena_create_destroy... ");

	ArenaDesc desc = { .size = 128 };
	Arena* arena = arena_create(&desc);
	assert(arena);
	assert(arena->total_size == 128);
	assert(arena->remaining_size == 128);
	assert(arena->start == arena->current);

	arena_destroy(&arena);

	printf("PASSED\n");
	return true;
}

bool test_arena_alloc()
{
	printf("  test_arena_alloc... ");

	ArenaDesc desc = { .size = 256 };
	Arena* arena = arena_create(&desc);

	void* a = arena_alloc(arena, 64);
	assert(a);
	assert(arena->remaining_size == 192);

	void* b = arena_alloc(arena, 32);
	assert(b);
	assert(arena->remaining_size == 160);

	u8* a_ptr = (u8*)a;
	u8* b_ptr = (u8*)b;
	assert(b_ptr == a_ptr + 64);

	for (u64 i = 0; i < 64; ++i) a_ptr[i] = (u8)(i & 0xFF);
	for (u64 i = 0; i < 32; ++i) b_ptr[i] = (u8)((i + 1) & 0xFF);
	assert(a_ptr[0] == 0);
	assert(a_ptr[63] == 63);
	assert(b_ptr[0] == 1);
	assert(b_ptr[31] == 32);

	arena_destroy(&arena);

	printf("PASSED\n");
	return true;
}

bool test_arena_multiple_allocs()
{
	printf("  test_arena_multiple_allocs... ");

	ArenaDesc desc = { .size = 1024 };
	Arena* arena = arena_create(&desc);

	u64 remaining = 1024;
	for (u64 i = 0; i < 10; ++i)
	{
		u64 sz = 16 + i * 8;
		void* p = arena_alloc(arena, sz);
		assert(p);
		remaining -= sz;
		assert(arena->remaining_size == remaining);
	}

	assert(arena->remaining_size == 1024 - (16*10 + 8 * 45));

	arena_destroy(&arena);

	printf("PASSED\n");
	return true;
}

bool test_arena_exact_fill()
{
	printf("  test_arena_exact_fill... ");

	ArenaDesc desc = { .size = 128 };
	Arena* arena = arena_create(&desc);

	void* a = arena_alloc(arena, 80);
	assert(a);
	assert(arena->remaining_size == 48);

	void* b = arena_alloc(arena, 48);
	assert(b);
	assert(arena->remaining_size == 0);

	arena_destroy(&arena);

	printf("PASSED\n");
	return true;
}

bool test_arena_oom_detection()
{
	printf("  test_arena_oom_detection... ");

	ArenaDesc desc = { .size = 64 };
	Arena* arena = arena_create(&desc);

	void* a = arena_alloc(arena, 40);
	assert(a);
	assert(arena->remaining_size == 24);

	bool would_oom = (50 > arena->remaining_size);
	assert(would_oom == true);

	void* b = arena_alloc(arena, 24);
	assert(b);
	assert(arena->remaining_size == 0);

	arena_destroy(&arena);

	printf("PASSED\n");
	return true;
}

bool test_arena_oom_null_return()
{
	printf("  test_arena_oom_null_return... ");

	ArenaDesc desc = { .size = 64 };
	Arena* arena = arena_create(&desc);

	void* a = arena_alloc(arena, 64);
	assert(a);
	assert(arena->remaining_size == 0);

	void* prev_current = arena->current;
	u64 prev_remaining = arena->remaining_size;

	void* b = arena_alloc(arena, 1);
	assert(b == NULL);
	assert(arena->current == prev_current);
	assert(arena->remaining_size == prev_remaining);

	void* c = arena_alloc(arena, 999);
	assert(c == NULL);
	assert(arena->current == prev_current);
	assert(arena->remaining_size == prev_remaining);

	arena_destroy(&arena);

	printf("PASSED\n");
	return true;
}

bool test_arena_growth()
{
	printf("  test_arena_growth... ");

	ArenaDesc desc = { .size = 64, .allow_growth = true };
	Arena* arena = arena_create(&desc);
	assert(arena->allow_growth == true);
	assert(arena->next == NULL);

	void* a = arena_alloc(arena, 64);
	assert(a);
	assert(arena->remaining_size == 0);

	void* b = arena_alloc(arena, 32);
	assert(b);
	assert(arena->next != NULL);
	assert(arena->next->remaining_size == 64 - 32);

	u8* a_ptr = (u8*)a;
	u8* b_ptr = (u8*)b;
	for (u64 i = 0; i < 64; ++i) a_ptr[i] = (u8)(i & 0xFF);
	for (u64 i = 0; i < 32; ++i) b_ptr[i] = (u8)((i + 100) & 0xFF);
	assert(a_ptr[0] == 0);
	assert(a_ptr[63] == 63);
	assert(b_ptr[0] == 100);
	assert(b_ptr[31] == 131);

	arena_destroy(&arena);

	printf("PASSED\n");
	return true;
}

bool test_matmn_mul_matmn()
{
	printf("  test_matmn_mul_matmn... ");

	Arena* arena = arena_create(&default_arena_desc);

	// A is 2x3, B is 3x2
	// A = [[1,2,3],[4,5,6]]
	// B = [[7,8],[9,10],[11,12]]
	// A*B = [[1*7+2*9+3*11, 1*8+2*10+3*12],[4*7+5*9+6*11, 4*8+5*10+6*12]]
	//      = [[58,64],[139,154]]
	MatMN a = matmn_new(arena, 2, 3);
	a.rows[0].data[0] = REAL_INT(1); a.rows[0].data[1] = REAL_INT(2); a.rows[0].data[2] = REAL_INT(3);
	a.rows[1].data[0] = REAL_INT(4); a.rows[1].data[1] = REAL_INT(5); a.rows[1].data[2] = REAL_INT(6);

	MatMN b = matmn_new(arena, 3, 2);
	b.rows[0].data[0] = REAL_INT(7);  b.rows[0].data[1] = REAL_INT(8);
	b.rows[1].data[0] = REAL_INT(9);  b.rows[1].data[1] = REAL_INT(10);
	b.rows[2].data[0] = REAL_INT(11); b.rows[2].data[1] = REAL_INT(12);

	MatMN c = matmn_mul_matmn(arena, &a, &b);
	assert(c.m == 2 && c.n == 2);
	assert(real_nearly_equal(c.rows[0].data[0], REAL_INT(58)));
	assert(real_nearly_equal(c.rows[0].data[1], REAL_INT(64)));
	assert(real_nearly_equal(c.rows[1].data[0], REAL_INT(139)));
	assert(real_nearly_equal(c.rows[1].data[1], REAL_INT(154)));

	arena_destroy(&arena);

	printf("PASSED\n");
	return true;
}

bool test_matn_from_matmn()
{
	printf("  test_matn_from_matmn... ");

	Arena* arena = arena_create(&default_arena_desc);

	// Build a 2x2 MatMN with known values and verify MatN copy is correct
	MatMN src = matmn_new(arena, 2, 2);
	src.rows[0].data[0] = REAL_INT(3); src.rows[0].data[1] = REAL_INT(7);
	src.rows[1].data[0] = REAL_INT(1); src.rows[1].data[1] = REAL_INT(5);

	MatN dst = matn_from_matmn(arena, &src);
	assert(matn_num_dims(&dst) == 2);
	assert(real_nearly_equal(dst.rows[0].data[0], REAL_INT(3)));
	assert(real_nearly_equal(dst.rows[0].data[1], REAL_INT(7)));
	assert(real_nearly_equal(dst.rows[1].data[0], REAL_INT(1)));
	assert(real_nearly_equal(dst.rows[1].data[1], REAL_INT(5)));

	arena_destroy(&arena);

	printf("PASSED\n");
	return true;
}

bool test_rotating_box_sweep()
{
	printf("  test_rotating_box_sweep... ");

	// The box starts below the sphere. Only its rotation can close the gap.
	PhysicsBody sphere = {
		.position = vec3_new(REAL(1.8), REAL(0.55), REAL_ZERO),
		.orientation = quat_identity,
		.shape = { .type = SHAPE_TYPE_SPHERE, .sphere = { .radius = REAL(0.2) } },
	};
	const PhysicsBody box = {
		.orientation = quat_identity,
		.angular_velocity = vec3_new(REAL_ZERO, REAL_ZERO, REAL_ONE),
		.inverse_mass = REAL_ONE,
		.shape = { .type = SHAPE_TYPE_BOX, .box = box_shape_create(vec3_new(REAL(2.0), REAL(0.2), REAL(0.2))) },
	};
	const real dt = REAL(0.2);
	PhysicsBody box_as_b = box;
	PhysicsBody box_as_a = box;
	PhysicsContact ab = {0}, ba = {0};
	bool hit_ab = physics_bodies_intersect_dt(&sphere, &box_as_b, dt, &ab);
	bool hit_ba = physics_bodies_intersect_dt(&box_as_a, &sphere, dt, &ba);
	assert(hit_ab && hit_ba);
	assert(ab.time_of_impact.raw > 0 && real_le(ab.time_of_impact, dt));
	assert(ba.time_of_impact.raw > 0 && real_le(ba.time_of_impact, dt));
	assert(real_lt(real_abs(real_sub(ab.time_of_impact, ba.time_of_impact)), REAL(0.001)));

	printf("PASSED\n");
	return true;
}

bool test_collision_query_preserves_bodies()
{
	printf("  test_collision_query_preserves_bodies... ");
	for (i32 use_box = 0; use_box <= 1; ++use_box)
	{
		PhysicsBody a = {
			.orientation = quat_identity, .inverse_mass = REAL_ONE, .linear_velocity = { { REAL_CONST(100), { 0 }, { 0 } } },
			.angular_velocity = { { REAL_CONST(1), REAL_CONST(2), REAL_CONST(3) } },
			.shape = { .type = SHAPE_TYPE_SPHERE, .sphere = { .radius = REAL_INT(2) } },
		};
		if (use_box)
		{
			a.shape = (Shape){ .type = SHAPE_TYPE_BOX, .box = box_shape_create(vec3_new(REAL_INT(2), REAL_ONE, REAL_HALF)) };
		}
		PhysicsBody b = {
			.position = { { REAL_CONST(3), { 0 }, { 0 } } }, .orientation = quat_identity, .inverse_mass = REAL_ONE,
			.linear_velocity = { { REAL_CONST(1), { 0 }, { 0 } } }, .angular_velocity = { { { 0 }, REAL_CONST(4), { 0 } } },
			.shape = { .type = SHAPE_TYPE_SPHERE, .sphere = { .radius = REAL_HALF } },
		};
		unsigned char original_a[sizeof(a)], original_b[sizeof(b)];
		memcpy(original_a, &a, sizeof(a));
		memcpy(original_b, &b, sizeof(b));
		real first_toi = REAL_ZERO;
		const real dt = REAL_RATIO(1, 60);
		for (i32 repeat = 0; repeat < 3; ++repeat)
		{
			PhysicsContact contact = {0};
			assert(physics_bodies_intersect_dt(&a, &b, dt, &contact));
			assert(contact.body_a == &a && contact.body_b == &b);
			assert(contact.time_of_impact.raw > 0 && real_le(contact.time_of_impact, dt));
			if (repeat == 0) { first_toi = contact.time_of_impact; }
			assert(real_eq(contact.time_of_impact, first_toi));
			assert(memcmp(original_a, &a, sizeof(a)) == 0 && memcmp(original_b, &b, sizeof(b)) == 0);

			PhysicsBody b_at_hit = b;
			physics_body_update(&b_at_hit, first_toi);
			const Vec3 b_world = physics_body_local_to_world_space(&b_at_hit, contact.point_on_b_local);
			assert(real_lt(vec3_length(vec3_sub(b_world, contact.point_on_b_world)), REAL(1e-5)));

			assert(!physics_bodies_intersect_dt(&a, &b, real_mul(first_toi, REAL(0.99)), &contact));
			assert(memcmp(original_a, &a, sizeof(a)) == 0 && memcmp(original_b, &b, sizeof(b)) == 0);
		}
	}
	printf("PASSED\n");
	return true;
}

bool test_same_step_impacts()
{
	printf("  test_same_step_impacts... ");
	const real dt = REAL_RATIO(1, 60);
	const PhysicsBody sphere = {
		.orientation = quat_identity, .inverse_mass = REAL_ONE, .elasticity = REAL_ONE,
		.shape = { .type = SHAPE_TYPE_SPHERE, .sphere = { .radius = REAL_ONE } },
	};
	// The first impact starts the middle sphere moving and cancels the predicted A-C hit.
	for (i32 touching = 0; touching <= 1; ++touching)
	{
		PhysicsScene scene;
		physics_scene_init(&scene);
		PhysicsBody* balls[3];
		for (i32 i = 0; i < 3; ++i)
		{
			PhysicsBody body = sphere;
			body.position.x = real_from_i32(3 * i - (i == 2 ? touching : 0));
			body.linear_velocity.x = i == 0 ? REAL_INT(300) : REAL_ZERO;
			balls[i] = physics_scene_add_body(&scene, &body);
		}
		assert(!scene.recheck_impacts);
		physics_scene_update(&scene, dt);
		assert(real_lt(real_abs(real_sub(balls[1]->linear_velocity.x, REAL_INT(300))), REAL(0.001)));
		assert(real_lt(real_abs(balls[2]->linear_velocity.x), REAL(0.001)));

		scene.recheck_impacts = true;
		physics_scene_reset(&scene);
		assert(scene.recheck_impacts);
		physics_scene_update(&scene, dt);
		assert(real_lt(real_abs(real_sub(balls[2]->linear_velocity.x, REAL_INT(300))), REAL(0.001)));
		assert(real_lt(real_abs(balls[0]->linear_velocity.x), REAL(0.001)) && real_lt(real_abs(balls[1]->linear_velocity.x), REAL(0.001)));
		assert(real_lt(real_abs(real_sub(balls[0]->position.x, REAL_ONE)), REAL(0.001)));
		assert(real_lt(real_abs(real_sub(balls[1]->position.x, real_from_i32(4 - touching))), REAL(0.001)));
		assert(real_lt(real_abs(real_sub(balls[2]->position.x, REAL_INT(9))), REAL(0.001)));
		physics_scene_destroy(&scene);
	}

	// Revisit the same two pairs 22 times in one tick, with positive time between rebounds.
	for (i32 box_stops = 0; box_stops <= 1; ++box_stops)
	{
		PhysicsScene scene;
		physics_scene_init(&scene);
		scene.recheck_impacts = true;
		PhysicsBody stop = sphere;
		stop.inverse_mass = REAL_ZERO;
		if (box_stops) { stop.shape = (Shape){ .type = SHAPE_TYPE_BOX, .box = box_shape_create(vec3_new(REAL_INT(8), REAL_ONE, REAL_INT(8))) }; }
		stop.position.y = REAL_INT(-3);
		physics_scene_add_body(&scene, &stop);
		stop.position.y = REAL_INT(3);
		physics_scene_add_body(&scene, &stop);
		PhysicsBody* ball = physics_scene_add_body(&scene, &sphere);
		ball->linear_velocity.y = real_add(REAL_INT(2610), real_mul(REAL_INT(10), dt));
		physics_scene_update(&scene, dt);
		assert(real_lt(real_abs(real_add(ball->position.y, REAL_HALF)), box_stops ? REAL(0.05) : REAL(0.001)));
		assert(real_lt(real_abs(real_sub(ball->linear_velocity.y, REAL_INT(2610))), box_stops ? REAL(1.0) : REAL(0.01)));
		physics_scene_destroy(&scene);
	}
	printf("PASSED\n");
	return true;
}

bool test_broad_phase_sweep()
{
	printf("  test_broad_phase_sweep... ");
	PhysicsScene scene;
	physics_scene_init(&scene);
	assert(physics_scene_broad_phase(&scene, REAL(0.4)) == NULL);

	PhysicsBody bar = {
		.orientation = quat_identity, .inverse_mass = REAL_ONE, .angular_velocity = { { { 0 }, { 0 }, REAL_CONST(2.5) } },
		.shape = { .type = SHAPE_TYPE_BOX, .box = box_shape_create(vec3_new(REAL_INT(5), REAL(0.1), REAL(0.1))) },
	};
	PhysicsBody target = {
		.orientation = quat_identity, .position = { { REAL_CONST(3.7), REAL_CONST(3), { 0 } } },
		.shape = { .type = SHAPE_TYPE_SPHERE, .sphere = { .radius = REAL(0.35) } },
	};
	physics_scene_add_body(&scene, &target);
	assert(physics_scene_broad_phase(&scene, REAL(0.4)) == NULL);
	physics_scene_add_body(&scene, &bar);
	physics_scene_add_body(&scene, &target); // Tied bounds, both targets have infinite mass.
	target.position.z = REAL_INT(20);
	physics_scene_add_body(&scene, &target); // Shares the X interval only.

	sbuffer(CollisionPair) pairs = physics_scene_broad_phase(&scene, REAL(0.4));
	assert(sb_count(pairs) == 2);
	assert(pairs[0].idx_a == 0 && pairs[0].idx_b == 1);
	assert(pairs[1].idx_a == 1 && pairs[1].idx_b == 2);
	sb_free(pairs);

	physics_scene_remove_body(&scene, scene.bodies[1]);
	pairs = physics_scene_broad_phase(&scene, REAL(0.4));
	assert(sb_count(pairs) == 0);
	sb_free(pairs);

	// The moving sphere reaches the two targets exactly at the end of the step.
	target.position = vec3_new(REAL(11.4), REAL_INT(3), REAL_ZERO);
	target.linear_velocity = vec3_new(REAL_INT(-7), REAL_ZERO, REAL_ZERO);
	target.inverse_mass = REAL_ONE;
	physics_scene_add_body(&scene, &target);
	pairs = physics_scene_broad_phase(&scene, REAL_ONE);
	assert(sb_count(pairs) == 2);
	assert(pairs[0].idx_a == 0 && pairs[0].idx_b == 3);
	assert(pairs[1].idx_a == 1 && pairs[1].idx_b == 3);
	sb_free(pairs);
	physics_scene_destroy(&scene);
	printf("PASSED\n");
	return true;
}

bool test_distance_joint_drift()
{
	printf("  test_distance_joint_drift... ");
	PhysicsScene scene;
	physics_scene_init(&scene);
	PhysicsBody sphere = {
		.orientation = quat_identity,
		.shape = { .type = SHAPE_TYPE_SPHERE, .sphere = { .radius = REAL_HALF } },
	};
	PhysicsConstraint joint = physics_constraint_distance_init(&scene);
	joint.body_a = physics_scene_add_body(&scene, &sphere);
	joint.anchor_a = vec3_new(REAL_ZERO, REAL_INT(-3), REAL_ZERO);
	sphere.position.y = REAL(-3.05);
	sphere.inverse_mass = REAL_ONE;
	joint.body_b = physics_scene_add_body(&scene, &sphere);
	physics_scene_add_constraint(&scene, &joint);

	const real dt = REAL_RATIO(1, 60);
	// Gravity loads the joint, but a gap inside the slop should stay at rest.
	physics_scene_update(&scene, dt);
	assert(real_nearly_equal(joint.body_b->position.y, sphere.position.y));

	joint.body_b->position.y = real_sub(joint.body_b->position.y, REAL_ONE);
	for (i32 step = 0; step < 240; ++step)
	{
		physics_scene_update(&scene, dt);
	}
	const real gap = real_sub(joint.anchor_a.y, joint.body_b->position.y);
	assert(real_lt(real_abs(real_sub(gap, REAL(0.1))), REAL(0.001)));
	assert(real_lt(real_abs(joint.body_b->linear_velocity.y), REAL(0.001)));

	physics_scene_destroy(&scene);
	printf("PASSED\n");
	return true;
}

bool test_orientation_lock()
{
	printf("  test_orientation_lock... ");
	PhysicsScene scene;
	physics_scene_init(&scene);
	const PhysicsBody sphere = {
		.shape = {.type = SHAPE_TYPE_SPHERE, .sphere = {.radius = REAL_ONE}},
		.orientation = quat_new(vec3_new(REAL_ONE, REAL_INT(2), REAL_ZERO), REAL(0.8)),
		.inverse_mass = REAL_ONE,
	};
	PhysicsBody* a = physics_scene_add_body(&scene, &sphere);
	PhysicsBody other = sphere;
	other.position.x = REAL_INT(10);
	other.linear_velocity.x = REAL_INT(2);
	other.orientation = quat_new(vec3_new(REAL_ZERO, REAL_ONE, REAL_INT(2)), REAL(-1.3));
	other.inverse_mass = REAL_HALF;
	PhysicsBody* b = physics_scene_add_body(&scene, &other);
	PhysicsConstraint joint = physics_constraint_orientation_init(a, b);
	physics_scene_add_constraint(&scene, &joint);
	const Quat rest = joint.orientation.initial_relative;
	const real dt = REAL_RATIO(1, 60);
	const Vec3 spin = vec3_new(REAL_INT(3), REAL_INT(-6), REAL(1.5));
	for (i32 run = 0; run < 2; ++run)
	{
		a->angular_velocity = spin;
		if (run == 1) { b->orientation = quat_scale(b->orientation, REAL_NEG_ONE); }
		for (i32 step = 0; step < 120; ++step)
		{
			physics_scene_update(&scene, dt);
			const Quat relative = quat_mul(quat_inverse(a->orientation), b->orientation);
			assert(real_gt(real_abs(quat_dot(relative, rest)), REAL(0.999999)));
			// B has twice A's inertia. Both should receive the momentum-weighted spin.
			assert(real_lt(vec3_length(vec3_sub(b->angular_velocity, vec3_scale(spin, REAL_RATIO(1, 3)))), REAL(0.0001)));
			assert(real_lt(vec3_length(vec3_sub(a->angular_velocity, b->angular_velocity)), REAL(0.0001)));
		}
		assert(real_lt(real_abs(real_sub(real_sub(b->position.x, a->position.x), REAL_INT(14))), REAL(0.001)));
		physics_scene_reset(&scene);
	}

	// Restore even a half-turn error against a fixed body at alternating timesteps.
	a->inverse_mass = REAL_ZERO;
	b->shape = (Shape){.type = SHAPE_TYPE_BOX, .box = box_shape_create(vec3_new(REAL_ONE, REAL_INT(2), REAL_INT(3)))};
	b->orientation = quat_mul(quat_new(vec3_new(REAL_ONE, REAL_INT(-2), REAL_INT(3)), PI), other.orientation);
	for (i32 step = 0; step < 180; ++step)
	{
		physics_scene_update(&scene, step % 2 ? real_mul(REAL(1.5), dt) : real_half(dt));
	}
	assert(quat_nearly_equal(a->orientation, sphere.orientation));
	assert(real_gt(real_abs(quat_dot(b->orientation, other.orientation)), REAL(0.999999)));
	assert(real_lt(vec3_length(b->angular_velocity), REAL(0.0001)));
	physics_scene_remove_body(&scene, a);
	assert(sb_count(scene.constraints) == 0);
	physics_scene_update(&scene, dt);
	physics_scene_destroy(&scene);
	printf("PASSED\n");
	return true;
}

bool test_hinges()
{
	printf("  test_hinges... ");
	const Vec3 axis = vec3_normalize(vec3_new(REAL_ONE, REAL_INT(2), REAL_NEG_ONE));
	Vec3 marker, tangent;
	vec3_get_ortho(axis, &marker, &tangent);
	// Put the centers on the hinge axis so gravity introduces no relative torque.
	for (i32 limited = 0; limited <= 1; ++limited)
	{
		PhysicsScene scene;
		physics_scene_init(&scene);
		const PhysicsBody sphere = {
			.shape = {.type = SHAPE_TYPE_SPHERE, .sphere = {.radius = REAL_HALF}},
			.orientation = quat_new(vec3_new(REAL_INT(2), REAL_ONE, REAL_ZERO), REAL(0.8)), .inverse_mass = REAL_ONE,
		};
		PhysicsBody* a = physics_scene_add_body(&scene, &sphere);
		PhysicsBody other = sphere;
		other.position = vec3_scale(axis, REAL_INT(2));
		other.orientation = quat_new(vec3_new(REAL_NEG_ONE, REAL_INT(2), REAL_ZERO), REAL(-1.3));
		other.angular_velocity = vec3_scale(axis, REAL_INT(6));
		PhysicsBody* b = physics_scene_add_body(&scene, &other);
		const Vec3 pivot = vec3_scale(axis, REAL_ONE);
		const real lower = REAL(-0.35), upper = REAL(0.85);
		PhysicsConstraint joint = limited ? physics_constraint_limited_hinge_init(a, b, pivot, axis, lower, upper)
			: physics_constraint_hinge_init(a, b, pivot, axis);
		physics_scene_add_constraint(&scene, &joint);
		const Vec3 marker_a = quat_rotate_vec3(quat_inverse(a->orientation), marker);
		const Vec3 marker_b = quat_rotate_vec3(quat_inverse(b->orientation), marker);
		const Vec3 axis_b = quat_rotate_vec3(quat_inverse(b->orientation), axis);

		for (i32 run = 0; run < 2; ++run)
		{
			if (run == 1) { b->orientation = quat_scale(b->orientation, REAL_NEG_ONE); }
			real last_angle = REAL_ZERO, travel = REAL_ZERO;
			for (i32 step = 0; step < 180; ++step)
			{
				if (limited && (step == 60 || step == 120))
				{
					// Drive back into the range from each stop, leaving both bodies free to react.
					b->angular_velocity = vec3_add(a->angular_velocity, vec3_scale(axis, step == 60 ? REAL_INT(-6) : REAL_INT(6)));
				}
				const real dt = step % 2 ? REAL_RATIO(1, 40) : REAL_RATIO(1, 120);
				physics_scene_update(&scene, dt);
				const Vec3 n = quat_rotate_vec3(a->orientation, joint.axis_a);
				const Vec3 u = quat_rotate_vec3(a->orientation, marker_a);
				const Vec3 v = quat_rotate_vec3(b->orientation, marker_b);
				const real angle = real_atan2(vec3_dot(n, vec3_cross(u, v)), vec3_dot(u, v));
				travel = real_add(travel, real_remainder(real_sub(angle, last_angle), REAL_TWO_PI));
				last_angle = angle;
				assert(real_gt(vec3_dot(n, quat_rotate_vec3(b->orientation, axis_b)), REAL(0.99999)));
				assert(real_lt(vec3_length(vec3_sub(physics_body_local_to_world_space(a, joint.anchor_a),
					physics_body_local_to_world_space(b, joint.anchor_b))), REAL(0.002)));
				if (limited)
				{
					assert(real_ge(angle, real_sub(lower, REAL(0.001))) && real_le(angle, real_add(upper, REAL(0.001))));
					if (step == 59 || step == 179) { assert(real_lt(real_abs(real_sub(angle, upper)), REAL(0.001))); }
					if (step == 119) { assert(real_lt(real_abs(real_sub(angle, lower)), REAL(0.001))); }
				}
			}
			if (!limited) { assert(real_lt(real_abs(real_sub(travel, REAL_INT(18))), REAL(0.005))); }
			physics_scene_reset(&scene);
		}
		// Disturb both the pivot and the alignment, including an almost inverted hinge axis.
		b->position = vec3_add(b->position, marker);
		b->orientation = quat_mul(quat_new(marker, real_sub(PI, REAL(0.001))), b->orientation);
		a->inverse_mass = REAL_ZERO;
		for (i32 step = 0; step < 180; ++step) { physics_scene_update(&scene, REAL_RATIO(1, 60)); }
		assert(real_gt(vec3_dot(axis, quat_rotate_vec3(b->orientation, axis_b)), REAL(0.9999)));
		assert(real_lt(vec3_length(vec3_sub(pivot, physics_body_local_to_world_space(b, joint.anchor_b))), REAL(0.01)));
		assert(quat_nearly_equal(a->orientation, sphere.orientation));
		physics_scene_remove_body(&scene, a);
		assert(sb_count(scene.constraints) == 0);
		physics_scene_destroy(&scene);
	}
	printf("PASSED\n");
	return true;
}

bool test_hinge_motor()
{
	printf("  test_hinge_motor... ");
	PhysicsScene scene;
	physics_scene_init(&scene);
	const Vec3 axis = vec3_normalize(vec3_new(REAL_ONE, REAL_INT(2), REAL_NEG_ONE));
	PhysicsBody sphere = {
		.shape = {.type = SHAPE_TYPE_SPHERE, .sphere = {.radius = REAL_HALF}},
		.orientation = quat_new(vec3_new(REAL_ONE, REAL_ZERO, REAL_ZERO), REAL(0.8)), .inverse_mass = REAL_ONE,
	};
	PhysicsBody* a = physics_scene_add_body(&scene, &sphere);
	sphere.position = vec3_scale(axis, REAL_INT(3));
	sphere.orientation = quat_new(vec3_new(REAL_ZERO, REAL_ONE, REAL_ZERO), REAL(-0.6));
	sphere.inverse_mass = REAL_HALF;
	PhysicsBody* b = physics_scene_add_body(&scene, &sphere);
	const Vec3 pivot = vec3_scale(axis, REAL(1.5));
	PhysicsConstraint motor = physics_constraint_motor_init(a, b, pivot, axis, REAL_INT(3));
	physics_scene_add_constraint(&scene, &motor);
	PhysicsConstraintHinge* drive = &scene.constraints[0].hinge;
	for (i32 run = 0; run < 2; ++run)
	{
		assert(optional_is_set(drive->motor_speed) && real_eq(optional_get(drive->motor_speed), REAL_INT(3)));
		for (i32 i = 0; i < 120; ++i)
		{
			if (i == 40) { optional_set(drive->motor_speed, REAL_INT(-2)); }
			if (i == 80) { optional_set(drive->motor_speed, REAL_ZERO); }
			const real dt = i % 2 ? REAL_RATIO(1, 40) : REAL_RATIO(1, 120);
			// Load both shafts with equal and opposite torque, including while braking.
			physics_body_apply_impulse_angular(a, vec3_scale(axis, dt));
			physics_body_apply_impulse_angular(b, vec3_scale(axis, real_neg(dt)));
			physics_scene_update(&scene, dt);
			const real speed = optional_get(drive->motor_speed);
			assert(real_lt(vec3_length(vec3_sub(vec3_sub(b->angular_velocity, a->angular_velocity), vec3_scale(axis, speed))), REAL(0.001)));
			// B has twice A's inertia. The drive must conserve their combined angular momentum.
			assert(real_lt(vec3_length(vec3_add(a->angular_velocity, vec3_scale(b->angular_velocity, REAL_INT(2)))), REAL(0.001)));
			assert(real_lt(vec3_length(vec3_sub(physics_body_local_to_world_space(a, motor.anchor_a),
				physics_body_local_to_world_space(b, motor.anchor_b))), REAL(0.001)));
		}
		physics_scene_reset(&scene);
	}
	// A driven hinge holds at its stop and releases as soon as the command reverses.
	drive->limited = true;
	drive->min_angle = REAL(-0.3);
	drive->max_angle = REAL(0.5);
	for (i32 i = 0; i < 100; ++i)
	{
		if (i == 50) { optional_set(drive->motor_speed, REAL_INT(-3)); }
		physics_scene_update(&scene, REAL_RATIO(1, 60));
		assert(real_ge(drive->angle, REAL(-0.301)) && real_le(drive->angle, REAL(0.501)));
		if (i == 49 || i == 99)
		{
			assert(real_lt(real_abs(real_sub(drive->angle, i == 49 ? REAL(0.5) : REAL(-0.3))), REAL(0.001)));
			assert(real_lt(vec3_length(vec3_sub(b->angular_velocity, a->angular_velocity)), REAL(0.001)));
		}
		if (i == 50) { assert(real_lt(vec3_dot(vec3_sub(b->angular_velocity, a->angular_velocity), axis), REAL(-2.99))); }
	}
	physics_scene_destroy(&scene);
	printf("PASSED\n");
	return true;
}

bool test_constant_velocity_joints()
{
	printf("  test_constant_velocity_joints... ");
	const Vec3 x = vec3_new(REAL_ONE, REAL_ZERO, REAL_ZERO), y = vec3_new(REAL_ZERO, REAL_ONE, REAL_ZERO), z = vec3_new(REAL_ZERO, REAL_ZERO, REAL_ONE);
	const Vec3 pivot = vec3_new(REAL_INT(4), REAL_ZERO, REAL_ZERO);
	const Vec2 limits = vec2_new(REAL(0.4), REAL(0.8));
	for (i32 limited = 0; limited <= 1; ++limited)
	{
		PhysicsScene scene;
		physics_scene_init(&scene);
		const PhysicsBody mount = {
			.shape = {.type = SHAPE_TYPE_SPHERE, .sphere = {.radius = REAL_HALF}},
			.orientation = quat_new(z, REAL(0.9)),
		};
		PhysicsBody* a = physics_scene_add_body(&scene, &mount);
		PhysicsBody arm = mount;
		arm.inverse_mass = REAL_ONE;
		arm.position = pivot;
		arm.orientation = quat_new(vec3_new(REAL_ONE, REAL_INT(2), REAL_INT(-3)), REAL(1.2));
		PhysicsBody* b = physics_scene_add_body(&scene, &arm);
		PhysicsConstraint joint = limited ? physics_constraint_limited_cv_init(a, b, pivot, x, y, limits)
			: physics_constraint_cv_init(a, b, pivot, x);
		physics_scene_add_constraint(&scene, &joint);
		for (i32 run = 0; run < 2; ++run)
		{
			// Drive around all four corners, releasing one stop while the other stays loaded.
			const Vec3 free_axis = run == 0 ? y : z;
			if (run == 1) { b->orientation = quat_scale(b->orientation, REAL_NEG_ONE); }
			real elapsed = REAL_ZERO;
			for (i32 i = 0; i < 180; ++i)
			{
				const real dt = (i % 2) ? REAL_RATIO(1, 40) : REAL_RATIO(1, 120);
				const real sign_u = (i < 45 || i >= 135) ? REAL_ONE : REAL_NEG_ONE;
				const real sign_v = i < 90 ? REAL_ONE : REAL_NEG_ONE;
				if (limited) { b->angular_velocity = vec3_new(REAL_ONE, real_mul(sign_u, REAL_INT(4)), real_mul(sign_v, REAL_INT(4))); }
				else if (i == 0) { b->angular_velocity = vec3_add(vec3_scale(free_axis, REAL_INT(3)), x); }
				physics_scene_update(&scene, dt);
				elapsed = real_add(elapsed, dt);
				Quat delta = quat_mul(b->orientation, quat_inverse(arm.orientation));
				if (delta.w.raw < 0) { delta = quat_scale(delta, REAL_NEG_ONE); }
				assert(real_lt(real_abs(delta.x), REAL(0.002)));
				assert(real_lt(vec3_length(vec3_sub(pivot, b->position)), REAL(0.001)));
				if (limited)
				{
					const real u = real_double(real_asin(delta.y)), v = real_double(real_asin(delta.z));
					assert(real_lt(real_abs(u), real_add(limits.x, REAL(0.003))) && real_lt(real_abs(v), real_add(limits.y, REAL(0.003))));
					if (i % 45 == 44)
					{
						assert(real_lt(real_abs(real_sub(u, real_mul(sign_u, limits.x))), REAL(0.003)) &&
						       real_lt(real_abs(real_sub(v, real_mul(sign_v, limits.y))), REAL(0.003)));
					}
				}
				else { assert(real_gt(real_abs(quat_dot(delta, quat_new(free_axis, real_mul(REAL_INT(3), elapsed)))), REAL(0.99999))); }
			}
			physics_scene_reset(&scene);
		}
		// An existing twist error must also recover with no external drive.
		b->orientation = quat_mul(quat_new(x, real_sub(PI, REAL(0.002))), arm.orientation);
		for (i32 step = 0; step < 120; ++step) { physics_scene_update(&scene, REAL_RATIO(1, 60)); }
		const Quat recovered = quat_mul(b->orientation, quat_inverse(arm.orientation));
		assert(real_lt(real_abs(recovered.x), REAL(0.001)) && real_lt(vec3_length(b->angular_velocity), REAL(0.002)));
		physics_scene_reset(&scene);

		// Two moving bodies share a twist impulse, with initially different local frames.
		a->inverse_mass = REAL_ONE;
		b->angular_velocity = vec3_scale(x, REAL_INT(4));
		physics_scene_update(&scene, REAL_RATIO(1, 60));
		assert(real_lt(vec3_length(vec3_sub(a->angular_velocity, vec3_scale(x, REAL_INT(2)))), REAL(0.001)));
		assert(real_lt(vec3_length(vec3_sub(b->angular_velocity, a->angular_velocity)), REAL(0.001)));
		physics_scene_remove_body(&scene, a);
		assert(sb_count(scene.constraints) == 0);
		physics_scene_destroy(&scene);
	}
	printf("PASSED\n");
	return true;
}

// Both fixtures have their support surface at y = 0 and touch at center height 0.5.
static PhysicsBody* test_contact_scene(PhysicsScene* scene, ShapeType shape, real height)
{
	physics_scene_init(scene);
	PhysicsBody support = {
		.orientation = quat_identity,
		.friction = REAL_ONE,
		.elasticity = REAL_ONE,
	};
	PhysicsBody body = support;
	if (shape == SHAPE_TYPE_SPHERE)
	{
		body.shape = support.shape = (Shape){ .type = shape, .sphere = { .radius = REAL_HALF } };
		support.position.y = REAL(-0.5);
	}
	else
	{
		body.shape = (Shape){ .type = shape, .box = box_shape_create(vec3_new(REAL_HALF, REAL_HALF, REAL_HALF)) };
		support.shape = (Shape){ .type = shape, .box = box_shape_create(vec3_new(REAL_INT(20), REAL_ONE, REAL_INT(20))) };
		support.position.y = REAL_NEG_ONE;
	}
	physics_scene_add_body(scene, &support);
	body.position.y = height;
	body.inverse_mass = REAL_ONE;
	return physics_scene_add_body(scene, &body);
}

bool test_resting_contacts()
{
	printf("  test_resting_contacts... ");
	const real dt = REAL_RATIO(1, 60);
	const ShapeType shapes[] = { SHAPE_TYPE_BOX, SHAPE_TYPE_SPHERE };
	for (i32 i = 0; i < ARRAY_COUNT(shapes); ++i)
	{
		PhysicsScene scene;
		PhysicsBody* body = test_contact_scene(&scene, shapes[i], REAL(0.46));
		PhysicsBody* support = scene.bodies[0];
		for (i32 reversed = 0; reversed < 2; ++reversed)
		{
			PhysicsContact contact = {0};
			assert(physics_bodies_intersect_dt(reversed ? body : support, reversed ? support : body, dt, &contact));
			assert(contact.time_of_impact.raw == 0);
			assert(real_lt(real_abs(real_add(contact.separation_distance, REAL(0.04))), REAL(0.0001)));
			assert(real_lt(real_abs(real_sub(contact.normal.y, reversed ? REAL_ONE : REAL_NEG_ONE)), REAL(0.0001)));
			PhysicsConstraintPenetration joint = physics_penetration_pre_solve(&contact, dt);
			physics_penetration_solve(&joint);
			assert(real_lt(real_abs(real_sub(body->linear_velocity.y, REAL(0.3))), REAL(0.0001)));
			body->linear_velocity = vec3_zero;
			body->angular_velocity = vec3_zero;
		}
		for (i32 step = 0; step < 360; ++step)
		{
			physics_scene_update(&scene, dt);
			if (step >= 120)
			{
				assert(real_lt(real_abs(real_add(physics_body_get_bounds(body).min.y, REAL(0.02))), REAL(0.001)));
				assert(real_lt(real_abs(body->linear_velocity.y), REAL(0.001)));
			}
		}
		physics_scene_destroy(&scene);
	}
	printf("PASSED\n");
	return true;
}

bool test_manifold_points()
{
	printf("  test_manifold_points... ");
	PhysicsScene scene;
	PhysicsBody* box = test_contact_scene(&scene, SHAPE_TYPE_BOX, REAL_HALF);
	PhysicsContact contact = {
		.body_a = scene.bodies[0], .body_b = box, .normal = vec3_new(REAL_ZERO, REAL_NEG_ONE, REAL_ZERO),
		.point_on_a_local = vec3_new(REAL_ZERO, REAL_ONE, REAL_ZERO), .point_on_b_local = vec3_new(REAL_ZERO, REAL(-0.5), REAL_ZERO),
	};
	physics_scene_cache_contact(&scene, &contact);
	PhysicsContactManifold* manifold = &scene.manifolds[0];
	manifold->points[0].constraint.accumulated_impulse.x = REAL_INT(7);
	PhysicsContact reversed = {
		.body_a = box, .body_b = scene.bodies[0], .normal = vec3_negate(contact.normal),
		.point_on_a_local = contact.point_on_b_local, .point_on_b_local = contact.point_on_a_local,
	};
	reversed.point_on_a_local.x = real_add(reversed.point_on_a_local.x, REAL(0.01));
	reversed.point_on_b_local.x = real_add(reversed.point_on_b_local.x, REAL(0.01));
	physics_scene_cache_contact(&scene, &reversed);
	assert(sb_count(scene.manifolds) == 1 && manifold->count == 1);
	assert(real_eq(manifold->points[0].constraint.accumulated_impulse.x, REAL_INT(7)));

	// Adding four corners should evict the center and discard its cached impulse.
	const Vec3 corners[] = {
		{ { REAL_CONST(-0.5), { 0 }, REAL_CONST(-0.5) } },
		{ { REAL_CONST(-0.5), { 0 }, REAL_CONST( 0.5) } },
		{ { REAL_CONST( 0.5), { 0 }, REAL_CONST(-0.5) } },
		{ { REAL_CONST( 0.5), { 0 }, REAL_CONST( 0.5) } },
	};
	for (i32 i = 0; i < ARRAY_COUNT(corners); ++i)
	{
		reversed.point_on_a_local = vec3_add(contact.point_on_b_local, corners[i]);
		reversed.point_on_b_local = vec3_add(contact.point_on_a_local, corners[i]);
		physics_scene_cache_contact(&scene, &reversed);
	}
	physics_scene_cache_contact(&scene, &contact); // A fifth point at the center loses too.
	assert(manifold->count == 4);
	for (i32 i = 0; i < manifold->count; ++i)
	{
		const PhysicsManifoldPoint* point = &manifold->points[i];
		assert(real_eq(real_abs(point->local_a.x), REAL_HALF) && real_eq(real_abs(point->local_a.z), REAL_HALF));
		assert(real_eq(point->local_a.y, REAL_ONE) && real_eq(point->local_b.y, REAL(-0.5)));
		assert(real_eq(point->local_normal_a.y, REAL_ONE) && point->constraint.accumulated_impulse.x.raw == 0);
	}

	// Slide beyond the retention distance while the two faces still touch.
	box->position.x = real_add(box->position.x, REAL(0.03));
	contact.point_on_a_local.x = real_add(contact.point_on_a_local.x, REAL(0.03));
	physics_scene_cache_contact(&scene, &contact);
	assert(manifold->count == 1 && vec3_nearly_equal(manifold->points[0].local_a, contact.point_on_a_local));
	physics_scene_destroy(&scene);
	printf("PASSED\n");
	return true;
}

bool test_manifold_warm_start()
{
	printf("  test_manifold_warm_start... ");
	PhysicsScene scene;
	PhysicsBody* box = test_contact_scene(&scene, SHAPE_TYPE_BOX, REAL_HALF);
	box->friction = REAL_HALF;
	PhysicsContact contact = {
		.body_a = scene.bodies[0], .body_b = box, .normal = vec3_new(REAL_ZERO, REAL_NEG_ONE, REAL_ZERO),
		.point_on_a_local = vec3_new(REAL_ZERO, REAL_ONE, REAL_ZERO), .point_on_b_local = vec3_new(REAL_ZERO, REAL(-0.5), REAL_ZERO),
	};
	physics_scene_cache_contact(&scene, &contact);
	PhysicsConstraintPenetration* joint = &scene.manifolds[0].points[0].constraint;
	// The previous basis maps its impulse to (3, 2, 4) in world space.
	joint->basis.columns[0] = vec3_new(REAL_ONE, REAL_ZERO, REAL_ZERO);
	joint->basis.columns[1] = vec3_new(REAL_ZERO, REAL_ONE, REAL_ZERO);
	joint->basis.columns[2] = vec3_new(REAL_ZERO, REAL_ZERO, REAL_ONE);
	joint->accumulated_impulse = vec3_new(REAL_INT(3), REAL_INT(2), REAL_INT(4));
	physics_manifold_pre_solve(&scene.manifolds[0], REAL_RATIO(1, 30), REAL_INT(2));
	// With twice the dt, normal support becomes 4 and combined friction is capped at 2.
	const Vec3 expected = vec3_new(REAL(1.2), REAL_INT(4), REAL(1.6));
	assert(vec3_nearly_equal(mat3_mul_vec3(joint->basis, joint->accumulated_impulse), expected));
	assert(vec3_nearly_equal(box->linear_velocity, expected));
	assert(vec3_nearly_equal(scene.bodies[0]->linear_velocity, vec3_zero));
	physics_scene_destroy(&scene);
	printf("PASSED\n");
	return true;
}

bool test_manifold_lifetime()
{
	printf("  test_manifold_lifetime... ");
	PhysicsScene scene;
	PhysicsBody* box = test_contact_scene(&scene, SHAPE_TYPE_BOX, REAL(0.49));
	PhysicsBody neighbor = *box;
	neighbor.position.x = REAL_INT(3);
	physics_scene_add_body(&scene, &neighbor);
	Vec3 first_position = vec3_zero;
	const real dt = REAL_RATIO(1, 60);
	for (i32 run = 0; run < 2; ++run)
	{
		for (i32 i = 0; i < 30; ++i) { physics_scene_update(&scene, i % 2 ? real_mul(REAL(1.5), dt) : real_half(dt)); }
		assert(sb_count(scene.manifolds) == 2);
		assert(scene.manifolds[0].points[0].constraint.accumulated_impulse.x.raw > 0);
		if (run == 0)
		{
			first_position = box->position;
			physics_scene_reset(&scene);
			assert(sb_count(scene.manifolds) == 0 && scene.previous_dt.raw == 0);
		}
		else { assert(vec3_nearly_equal(box->position, first_position)); }
	}
	physics_scene_remove_body(&scene, scene.bodies[2]);
	assert(sb_count(scene.manifolds) == 1);
	box->linear_velocity.y = REAL_INT(3);
	for (i32 i = 1; i <= 2; ++i)
	{
		physics_scene_update(&scene, dt);
		assert(real_lt(real_abs(real_sub(box->linear_velocity.y, real_sub(REAL_INT(3), real_mul_i32(real_mul(REAL_INT(10), dt), i)))), REAL(0.0001)));
	}
	assert(sb_count(scene.manifolds) == 0);
	physics_scene_destroy(&scene);
	printf("PASSED\n");
	return true;
}

bool test_joint_supported_by_contact()
{
	printf("  test_joint_supported_by_contact... ");
	PhysicsScene scene;
	PhysicsBody* base = test_contact_scene(&scene, SHAPE_TYPE_BOX, REAL(0.49));
	PhysicsBody load = *base;
	load.position.y = REAL(2.5);
	PhysicsConstraint joint = physics_constraint_distance_init(&scene);
	joint.body_a = base;
	joint.anchor_a = vec3_new(REAL_ZERO, REAL_INT(2), REAL_ZERO);
	joint.body_b = physics_scene_add_body(&scene, &load);
	physics_scene_add_constraint(&scene, &joint);

	// Contact support must reach the load through the joint within this same step.
	physics_scene_update(&scene, REAL_RATIO(1, 60));
	assert(real_lt(real_abs(base->linear_velocity.y), REAL(0.001)));
	assert(real_lt(real_abs(joint.body_b->linear_velocity.y), REAL(0.02)));
	physics_scene_destroy(&scene);
	printf("PASSED\n");
	return true;
}

bool test_contact_friction()
{
	printf("  test_contact_friction... ");
	const real dt = REAL_RATIO(1, 60);
	const real coefficients[] = { REAL_ZERO, REAL(0.8) };
	for (i32 i = 0; i < ARRAY_COUNT(coefficients); ++i)
	{
		PhysicsScene scene;
		PhysicsBody* box = test_contact_scene(&scene, SHAPE_TYPE_BOX, REAL_HALF);
		box->friction = coefficients[i];
		box->elasticity = REAL_ZERO;
		box->linear_velocity = vec3_new(REAL(1.2), REAL_ZERO, REAL(1.6));
		physics_scene_update(&scene, dt);
		// Sliding diagonally exercises the combined bound on both tangent impulses.
		real speed = real_hypot(box->linear_velocity.x, box->linear_velocity.z);
		real expected_speed = real_sub(REAL_INT(2), real_mul(box->friction, real_mul(REAL_INT(10), dt)));
		assert(real_lt(real_abs(real_sub(speed, expected_speed)), REAL(0.001)));
		for (i32 step = 1; step < 60; ++step)
		{
			physics_scene_update(&scene, dt);
		}
		speed = real_hypot(box->linear_velocity.x, box->linear_velocity.z);
		if (box->friction.raw > 0) { assert(real_lt(speed, REAL(0.3))); }
		else { assert(real_lt(real_abs(real_sub(speed, REAL_INT(2))), REAL(0.01))); }
		physics_scene_destroy(&scene);
	}
	printf("PASSED\n");
	return true;
}

bool test_contact_lift_off_and_bounce()
{
	printf("  test_contact_lift_off_and_bounce... ");
	const real dt = REAL_RATIO(1, 60);
	PhysicsScene scene;
	PhysicsBody* box = test_contact_scene(&scene, SHAPE_TYPE_BOX, REAL(0.49));
	box->linear_velocity = vec3_new(REAL_ONE, REAL_INT(2), REAL_ZERO);
	physics_scene_update(&scene, dt);
	assert(real_lt(real_abs(real_sub(box->linear_velocity.y, real_sub(REAL_INT(2), real_mul(REAL_INT(10), dt)))), REAL(0.0001)));
	assert(real_lt(real_abs(real_sub(box->linear_velocity.x, REAL_ONE)), REAL(0.0001)));
	assert(real_gt(box->position.y, REAL_HALF));

	box->position = vec3_new(REAL_ZERO, REAL(0.6), REAL_ZERO);
	box->linear_velocity = vec3_new(REAL_ZERO, REAL_INT(-12), REAL_ZERO);
	box->elasticity = REAL(0.8);
	physics_scene_update(&scene, dt);
	assert(real_lt(real_abs(real_sub(box->linear_velocity.y, real_mul(REAL(0.8), real_add(REAL_INT(12), real_mul(REAL_INT(10), dt))))), REAL(0.001)));
	assert(real_gt(box->position.y, REAL_HALF));
	physics_scene_destroy(&scene);
	printf("PASSED\n");
	return true;
}

bool test_kinematic_collider()
{
	printf("  test_kinematic_collider... ");
	PhysicsScene scene;
	physics_scene_init(&scene);
	const Shape box = {
		.type = SHAPE_TYPE_BOX,
		.box = box_shape_create(vec3_one),
	};
	PhysicsBody* player = physics_scene_add_body(&scene, &(PhysicsBody) {
		.shape = box, .orientation = quat_identity, .inverse_mass = REAL_ZERO,
		.position = vec3_new(REAL_INT(-4), REAL_ZERO, REAL_ZERO), .linear_velocity = vec3_new(REAL_INT(500), REAL_ZERO, REAL_ZERO),
	});
	PhysicsBody* crate = physics_scene_add_body(&scene, &(PhysicsBody) {
		.shape = box, .orientation = quat_identity, .inverse_mass = REAL_ONE,
	});
	// At sprint speed the player would cross the entire crate in one frame.
	const real dt = REAL_RATIO(1, 60);
	physics_scene_update(&scene, dt);
	assert(real_lt(real_abs(real_sub(player->position.x, real_add(REAL_INT(-4), real_mul(REAL_INT(500), dt)))), REAL(0.0001)));
	assert(player->position.y.raw == 0 && real_eq(player->linear_velocity.x, REAL_INT(500)));
	assert(vec3_nearly_equal(player->angular_velocity, vec3_zero));
	assert(real_gt(crate->position.x, player->position.x) && crate->linear_velocity.x.raw > 0);

	// Stop input and send the crate back into the stationary player.
	const Vec3 stopped = player->position;
	player->linear_velocity = vec3_zero;
	crate->position = vec3_add(stopped, vec3_new(REAL_INT(2), REAL_ZERO, REAL_ZERO));
	crate->orientation = quat_identity;
	crate->angular_velocity = vec3_zero;
	crate->linear_velocity = vec3_new(REAL_INT(-10), REAL_ZERO, REAL_ZERO);
	physics_scene_update(&scene, dt);
	assert(vec3_nearly_equal(player->position, stopped));
	assert(vec3_nearly_equal(player->linear_velocity, vec3_zero));
	assert(vec3_nearly_equal(player->angular_velocity, vec3_zero));
	assert(real_gt(crate->linear_velocity.x, REAL(-0.01)));
	physics_scene_destroy(&scene);
	printf("PASSED\n");
	return true;
}

bool test_moving_platform()
{
	printf("  test_moving_platform... ");
	PhysicsScene scene;
	physics_scene_init(&scene);
	const Vec3 start = vec3_new(REAL_INT(40), REAL_INT(9), REAL_INT(-7));
	PhysicsBody* platform = physics_scene_add_body(&scene, &(PhysicsBody){
		.position = start, .orientation = quat_identity,
		.shape = {.type = SHAPE_TYPE_BOX, .box = box_shape_create(vec3_new(REAL_INT(14), REAL_INT(2), REAL_INT(10)))},
		.friction = REAL_ONE, .mover = {.travel = vec3_new(REAL_INT(32), REAL_ZERO, REAL_ZERO), .period = REAL_INT(10)},
	});
	PhysicsBody* box = physics_scene_add_body(&scene, &(PhysicsBody){
		.position = vec3_add(start, vec3_new(REAL_ZERO, REAL_INT(5), REAL_ZERO)), .orientation = quat_identity,
		.shape = {.type = SHAPE_TYPE_BOX, .box = box_shape_create(vec3_new(REAL_INT(4), REAL_INT(3), REAL_INT(4)))},
		.inverse_mass = REAL_ONE, .friction = REAL(0.95),
	});
	Vec3 replay[2];
	for (i32 run = 0; run < 4; ++run)
	{
		real time = REAL_ZERO;
		// Reset a quarter of the way into the third trip, while the platform is moving.
		for (i32 i = 0; i < 1350; ++i)
		{
			const real dt = run % 2 ? (i % 2 ? REAL_RATIO(1, 40) : REAL_RATIO(1, 120)) : REAL_RATIO(1, 60);
			physics_scene_update(&scene, dt);
			time = real_fmod(real_add(time, dt), REAL_INT(10));
			const real expected = real_add(start.x, real_mul(REAL_INT(16), real_sub(REAL_ONE, real_cos(real_div_i32(real_mul(REAL_TWO_PI, time), 10)))));
			assert(real_lt(real_abs(real_sub(platform->position.x, expected)), REAL(0.001)));
			assert(real_eq(platform->position.y, start.y) && real_eq(platform->position.z, start.z));
			const Vec3 offset = vec3_sub(box->position, platform->position);
			assert(real_lt(real_hypot(offset.x, offset.z), REAL_HALF) && real_lt(real_abs(real_sub(offset.y, REAL_INT(5))), REAL(0.1)));
		}
		if (run < 2) { replay[run] = box->position; }
		else { assert(vec3_nearly_equal(box->position, replay[run % 2])); }
		physics_scene_reset(&scene);
		assert(platform->mover.elapsed.raw == 0 && vec3_nearly_equal(platform->position, start));
		assert(vec3_nearly_equal(platform->linear_velocity, vec3_zero));
	}
	// At zero friction the platform moves underneath the resting box.
	box->friction = REAL_ZERO;
	for (i32 i = 0; i < 60; ++i) { physics_scene_update(&scene, REAL_RATIO(1, 60)); }
	assert(real_gt(platform->position.x, real_add(start.x, REAL_INT(3))) && real_lt(real_abs(real_sub(box->position.x, start.x)), REAL(0.01)));
	physics_scene_remove_body(&scene, platform);
	physics_scene_update(&scene, REAL_RATIO(1, 60));
	physics_scene_destroy(&scene);
	printf("PASSED\n");
	return true;
}

bool test_physics_scene_reset()
{
	printf("  test_physics_scene_reset... ");
	PhysicsScene scene;
	physics_scene_init(&scene);
	const PhysicsBody initial = {
		.position = vec3_new(REAL_ZERO, REAL_INT(3), REAL_ZERO),
		.orientation = quat_new(vec3_new(REAL_ZERO, REAL_ONE, REAL_ZERO), REAL_HALF),
		.linear_velocity = vec3_new(REAL_ONE, REAL_ZERO, REAL_ZERO),
		.angular_velocity = vec3_new(REAL_ZERO, REAL_INT(2), REAL_ZERO),
		.inverse_mass = REAL_ONE,
		.shape = { .type = SHAPE_TYPE_SPHERE, .sphere = { .radius = REAL_HALF } },
	};
	PhysicsBody* body = physics_scene_add_body(&scene, &initial);
	PhysicsBody base = initial;
	base.position = vec3_zero;
	base.inverse_mass = REAL_ZERO;
	base.angular_velocity = vec3_zero;
	PhysicsBody* support = physics_scene_add_body(&scene, &base);
	PhysicsConstraint joint = physics_constraint_distance_init(&scene);
	joint.body_a = support;
	joint.body_b = body;
	joint.anchor_a = vec3_new(REAL_ZERO, REAL_INT(2), REAL_ZERO);
	physics_scene_add_constraint(&scene, &joint);

	Vec3 first_run_position = vec3_zero;
	for (i32 run = 0; run < 2; ++run)
	{
		for (i32 step = 0; step < 12; ++step) { physics_scene_update(&scene, REAL_RATIO(1, 60)); }
		if (run == 0) { first_run_position = body->position; }
		else { assert(vec3_nearly_equal(first_run_position, body->position)); }
		assert(!vec3_nearly_equal(body->position, initial.position));
		assert(scene.constraints[0].distance.cached_lambda.data[0].raw != 0);

		physics_scene_reset(&scene);
		assert(vec3_nearly_equal(body->position, initial.position));
		assert(quat_nearly_equal(body->orientation, initial.orientation));
		assert(vec3_nearly_equal(body->linear_velocity, initial.linear_velocity));
		assert(vec3_nearly_equal(body->angular_velocity, initial.angular_velocity));
		assert(vec3_nearly_equal(support->position, base.position));
		assert(scene.constraints[0].distance.cached_lambda.data[0].raw == 0);
		assert(scene.constraints[0].distance.baumgarte_bias.raw == 0);
	}
	physics_scene_destroy(&scene);
	printf("PASSED\n");
	return true;
}

bool test_physics_scene_remove_body()
{
	printf("  test_physics_scene_remove_body... ");
	PhysicsScene scene;
	physics_scene_init(&scene);
	PhysicsBody sphere = {
		.orientation = quat_identity,
		.inverse_mass = REAL_ONE,
		.shape = { .type = SHAPE_TYPE_SPHERE, .sphere = { .radius = REAL_HALF } },
	};
	PhysicsBody* links[3];
	for (i32 i = 0; i < ARRAY_COUNT(links); ++i)
	{
		sphere.position.y = real_from_i32(2 * i);
		links[i] = physics_scene_add_body(&scene, &sphere);
	}
	for (i32 i = 0; i < ARRAY_COUNT(links); ++i)
	{
		PhysicsConstraint joint = physics_constraint_distance_init(&scene);
		joint.body_a = links[i];
		joint.body_b = links[(i + 1) % ARRAY_COUNT(links)];
		physics_scene_add_constraint(&scene, &joint);
	}
	physics_scene_remove_body(&scene, links[1]);
	assert(sb_count(scene.bodies) == 2 && sb_count(scene.constraints) == 1);
	assert(scene.constraints[0].body_a == links[2] && scene.constraints[0].body_b == links[0]);
	physics_scene_update(&scene, REAL_RATIO(1, 60));
	physics_scene_reset(&scene);
	assert(links[0]->position.y.raw == 0 && real_eq(links[2]->position.y, REAL_INT(4)));
	physics_scene_destroy(&scene);
	printf("PASSED\n");
	return true;
}

bool test_lcp_op_begin_end()
{
	printf("  test_lcp_op_begin_end... ");

	Arena* arena = arena_create(&default_arena_desc);

	VecN a = vecn_new(arena, 3);
	a.data[0] = REAL_INT(1); a.data[1] = REAL_INT(2); a.data[2] = REAL_INT(3);

	VecN b = vecn_scale(arena, &a, REAL_INT(2));
	assert(real_nearly_equal(b.data[0], REAL_INT(2)));
	assert(real_nearly_equal(b.data[1], REAL_INT(4)));
	assert(real_nearly_equal(b.data[2], REAL_INT(6)));

	VecN c = vecn_copy(arena, &a);
	assert(real_nearly_equal(c.data[0], REAL_INT(1)));

	VecN d = vecn_add(arena, &a, &b);
	assert(real_nearly_equal(d.data[0], REAL_INT(3)));
	assert(real_nearly_equal(d.data[1], REAL_INT(6)));
	assert(real_nearly_equal(d.data[2], REAL_INT(9)));

	MatMN m1 = matmn_new(arena, 2, 3);
	m1.rows[0].data[0] = REAL_ONE;  m1.rows[0].data[1] = REAL_ZERO; m1.rows[0].data[2] = REAL_ZERO;
	m1.rows[1].data[0] = REAL_ZERO; m1.rows[1].data[1] = REAL_ONE;  m1.rows[1].data[2] = REAL_ZERO;

	MatMN m2 = matmn_new(arena, 3, 2);
	m2.rows[0].data[0] = REAL_INT(1); m2.rows[0].data[1] = REAL_INT(2);
	m2.rows[1].data[0] = REAL_INT(3); m2.rows[1].data[1] = REAL_INT(4);
	m2.rows[2].data[0] = REAL_INT(5); m2.rows[2].data[1] = REAL_INT(6);

	MatMN m3 = matmn_mul_matmn(arena, &m1, &m2);
	assert(real_nearly_equal(m3.rows[0].data[0], REAL_INT(1)));
	assert(real_nearly_equal(m3.rows[0].data[1], REAL_INT(2)));
	assert(real_nearly_equal(m3.rows[1].data[0], REAL_INT(3)));
	assert(real_nearly_equal(m3.rows[1].data[1], REAL_INT(4)));

	arena_destroy(&arena);

	printf("PASSED\n");
	return true;
}

// Exact signed area of a glyph's closed quadratic contours via Green's theorem
static f64 ttf_glyph_exact_area(const TTFFont* font, u32 codepoint)
{
	const TTFGlyphOutline* outline = &font->glyph_outlines[codepoint];
	f64 area = 0.0;
	for (u32 i = 0; i < outline->curve_count; ++i)
	{
		const TTFCurve* c = &font->curves[outline->curve_offset + i];
		const f64 p1_p2 = (f64)c->p1.x * c->p2.y - (f64)c->p1.y * c->p2.x;
		const f64 p2_p3 = (f64)c->p2.x * c->p3.y - (f64)c->p2.y * c->p3.x;
		const f64 p1_p3 = (f64)c->p1.x * c->p3.y - (f64)c->p1.y * c->p3.x;
		area += (2.0 * p1_p2 + 2.0 * p2_p3 + p1_p3) / 6.0;
	}
	return area;
}

// Integrates one ray's signed coverage: one row per font unit (TrueType's horizontal edges lie on integers, so rows
// sit between them), samples one pixel apart along the ray. Each row's sum telescopes to its exact chord length.
// Sample offsets aren't dyadic so translating control points rounds, as it does for real pixel positions.
static f64 ttf_slug_ray_area(const TTFFont* font, u32 codepoint, bool swap_axes)
{
	const f32 units_per_pixel = 32.0f;
	const f32 row_offset = 0.5f + 1.0f / 192.0f;
	const TTFGlyphOutline* o = &font->glyph_outlines[codepoint];
	const i32 row_min = swap_axes ? o->x_min : o->y_min;
	const i32 row_max = swap_axes ? o->x_max : o->y_max;
	const f32 along_min = (swap_axes ? o->y_min : o->x_min) - 2.0f * units_per_pixel + units_per_pixel / 3.0f;
	const i32 num_samples = (i32)(((swap_axes ? o->y_max : o->x_max) - along_min) / units_per_pixel) + 3;

	f64 area = 0.0;
	for (i32 row = row_min - 1; row <= row_max; ++row)
	{
		for (i32 s = 0; s < num_samples; ++s)
		{
			const GpuVec2 origin = gpu_vec2_new(along_min + s * units_per_pixel, row + row_offset);
			for (u32 i = 0; i < o->curve_count; ++i)
			{
				const TTFCurve* c = &font->curves[o->curve_offset + i];
				const GpuVec2 p1 = swap_axes ? gpu_vec2_new(c->p1.y, c->p1.x) : c->p1;
				const GpuVec2 p2 = swap_axes ? gpu_vec2_new(c->p2.y, c->p2.x) : c->p2;
				const GpuVec2 p3 = swap_axes ? gpu_vec2_new(c->p3.y, c->p3.x) : c->p3;
				area += ttf_slug_ray_coverage(p1, p2, p3, origin, 1.0f / units_per_pixel);
			}
		}
	}
	return area * units_per_pixel;
}

bool test_ttf_slug_coverage()
{
	printf("  test_ttf_slug_coverage... ");

	TTFFont font;
	if (!ttf_init(&font, "data/fonts/Menlo-Regular.ttf"))
	{
		printf("FAILED (could not load font)\n");
		return false;
	}

	const f32 pixels_per_unit = ttf_scale_for_pixel_height(&font, 24.0f);

	// Middle of the I stem is fully covered, far outside it is empty
	const TTFGlyphOutline* i_outline = &font.glyph_outlines['I'];
	const f32 i_mid_x = (i_outline->x_min + i_outline->x_max) * 0.5f;
	const f32 i_mid_y = (i_outline->y_min + i_outline->y_max) * 0.5f;
	assert(ttf_slug_coverage(&font, 'I', i_mid_x, i_mid_y, pixels_per_unit) > 0.99f);
	assert(ttf_slug_coverage(&font, 'I', i_outline->x_max + 1000.0f, i_mid_y, pixels_per_unit) == 0.0f);

	// Middle of the o's hole is empty: the inner contour cancels the outer one
	const TTFGlyphOutline* o_outline = &font.glyph_outlines['o'];
	const f32 o_mid_x = (o_outline->x_min + o_outline->x_max) * 0.5f;
	const f32 o_mid_y = (o_outline->y_min + o_outline->y_max) * 0.5f;
	assert(ttf_slug_coverage(&font, 'o', o_mid_x, o_mid_y, pixels_per_unit) < 0.01f);

	// Every printable glyph: both rays integrate to the exact area
	f64 worst_error = 0.0;
	for (u32 c = 33; c < 127; ++c)
	{
		const f64 exact = fabs(ttf_glyph_exact_area(&font, c));
		assert(exact > 0.0);
		for (i32 swap_axes = 0; swap_axes <= 1; ++swap_axes)
		{
			const f64 error = fabs(fabs(ttf_slug_ray_area(&font, c, swap_axes)) - exact) / exact;
			worst_error = error > worst_error ? error : worst_error;
			assert(error < 1e-3);
		}
	}

	ttf_free(&font);

	printf("PASSED (worst area error %.5f%%)\n", worst_error * 100.0);
	return true;
}

// Reference coverage without bands or early exit: every curve, both rays
static f32 ttf_slug_coverage_all_curves(const TTFFont* font, u32 codepoint, f32 x, f32 y, f32 pixels_per_unit)
{
	const TTFGlyphOutline* outline = &font->glyph_outlines[codepoint];
	f32 x_coverage = 0.0f;
	f32 y_coverage = 0.0f;
	for (u32 i = 0; i < outline->curve_count; ++i)
	{
		const TTFCurve* c = &font->curves[outline->curve_offset + i];
		x_coverage += ttf_slug_ray_coverage(c->p1, c->p2, c->p3, gpu_vec2_new(x, y), pixels_per_unit);
		y_coverage += ttf_slug_ray_coverage(
			gpu_vec2_new(c->p1.y, c->p1.x), gpu_vec2_new(c->p2.y, c->p2.x), gpu_vec2_new(c->p3.y, c->p3.x), gpu_vec2_new(y, x),
			pixels_per_unit);
	}
	return (ttf_saturate(fabsf(x_coverage)) + ttf_saturate(fabsf(y_coverage))) * 0.5f;
}

bool test_ttf_slug_bands()
{
	printf("  test_ttf_slug_bands... ");

	TTFFont font;
	if (!ttf_init(&font, "data/fonts/Menlo-Regular.ttf"))
	{
		printf("FAILED (could not load font)\n");
		return false;
	}

	const f32 pixel_heights[] = { 8.0f, 24.0f, 96.0f };
	const i32 grid_size = 61;
	f32 worst_difference = 0.0f;
	u32 num_samples = 0;

	for (u32 c = 33; c < 127; ++c)
	{
		const TTFGlyphOutline* o = &font.glyph_outlines[c];
		assert(o->band_count >= 1 && o->band_count <= TTF_MAX_BANDS);

		// Grid over the glyph's box plus a margin, with spacing that isn't a whole number of font units
		const f32 margin_x = (o->x_max - o->x_min) * 0.1f;
		const f32 margin_y = (o->y_max - o->y_min) * 0.1f;
		const f32 step_x = (o->x_max - o->x_min + 2.0f * margin_x) / (grid_size - 0.7f);
		const f32 step_y = (o->y_max - o->y_min + 2.0f * margin_y) / (grid_size - 0.7f);

		for (u32 h = 0; h < ARRAY_COUNT(pixel_heights); ++h)
		{
			const f32 pixels_per_unit = ttf_scale_for_pixel_height(&font, pixel_heights[h]);
			for (i32 gy = 0; gy < grid_size + (i32)o->band_count + 1; ++gy)
			{
				for (i32 gx = 0; gx < grid_size + (i32)o->band_count + 1; ++gx)
				{
					// Past the regular grid, coordinates land exactly on band boundaries
					const f32 band_x = o->x_min + (gx - grid_size) * ((f32)(o->x_max - o->x_min) / o->band_count);
					const f32 band_y = o->y_min + (gy - grid_size) * ((f32)(o->y_max - o->y_min) / o->band_count);
					const f32 x = gx < grid_size ? o->x_min - margin_x + gx * step_x : band_x;
					const f32 y = gy < grid_size ? o->y_min - margin_y + gy * step_y : band_y;

					const f32 banded = ttf_slug_coverage(&font, c, x, y, pixels_per_unit);
					const f32 reference = ttf_slug_coverage_all_curves(&font, c, x, y, pixels_per_unit);
					const f32 difference = fabsf(banded - reference);
					worst_difference = difference > worst_difference ? difference : worst_difference;
					assert(difference < 1e-5f);
					++num_samples;
				}
			}
		}
	}

	ttf_free(&font);

	printf("PASSED (%u samples, worst difference %g)\n", num_samples, worst_difference);
	return true;
}

bool test_large_floor_collision()
{
	printf("  test_large_floor_collision... ");

	PhysicsScene scene = {0};
	physics_scene_init(&scene);

	physics_scene_add_body(&scene, &(PhysicsBody){
		.position = vec3_new(REAL_ZERO, REAL_INT(-50), REAL_ZERO),
		.orientation = quat_identity,
		.shape = {
			.type = SHAPE_TYPE_BOX,
			.box = box_shape_create(vec3_new(REAL_INT(1000), REAL_INT(50), REAL_INT(1000))),
		},
		.inverse_mass = REAL_ZERO,
		.elasticity = REAL_ZERO,
		.friction = REAL_HALF,
	});

	PhysicsBody* box = physics_scene_add_body(&scene, &(PhysicsBody){
		.position = vec3_new(REAL_ZERO, REAL_INT(20), REAL_ZERO),
		.orientation = quat_identity,
		.shape = {
			.type = SHAPE_TYPE_BOX,
			.box = box_shape_create(vec3_new(REAL_INT(5), REAL_INT(5), REAL_INT(5))),
		},
		.inverse_mass = REAL_ONE,
		.elasticity = REAL_ZERO,
		.friction = REAL_HALF,
	});

	PhysicsBody* sphere = physics_scene_add_body(&scene, &(PhysicsBody){
		.position = vec3_new(REAL_INT(20), REAL_INT(20), REAL_ZERO),
		.orientation = quat_identity,
		.shape = {
			.type = SHAPE_TYPE_SPHERE,
			.sphere = { .radius = REAL_INT(5) },
		},
		.inverse_mass = REAL_ONE,
		.elasticity = REAL_ZERO,
		.friction = REAL_HALF,
	});

	const real dt = REAL_RATIO(1, 60);
	for (i32 step = 0; step < 300; ++step)
	{
		physics_scene_update(&scene, dt);
	}

	assert(real_lt(real_abs(real_sub(box->position.y, REAL_INT(5))), REAL(0.05)));
	assert(real_lt(real_abs(box->linear_velocity.y), REAL(0.1)));
	assert(real_lt(real_abs(real_sub(sphere->position.y, REAL_INT(5))), REAL(0.05)));
	assert(real_lt(real_abs(sphere->linear_velocity.y), REAL(0.1)));

	physics_scene_destroy(&scene);
	printf("PASSED\n");
	return true;
}

bool test_scene_dsl_expressions_and_control_flow()
{
	printf("  test_scene_dsl_expressions_and_control_flow... ");

	const i64 mem_before = get_allocated_memory();
	const char* src =
		"scene { seed: 42, sun_direction: vec3(0, 1, 0) }\n"
		"let base_y = 2 + 3 * 4\n"
		"entity pair_a {\n"
		"    physics_body {\n"
		"        pos: vec3(10, base_y, 0)\n"
		"        shape: box(vec3(1, 2, 3))\n"
		"        inv_mass: 0\n"
		"        color: vec3(1, 0, 0)\n"
		"    }\n"
		"}\n"
		"entity pair_b {\n"
		"    physics_body {\n"
		"        pos: vec3(20, base_y, 0)\n"
		"        shape: box(vec3(1, 2, 3))\n"
		"        inv_mass: 1\n"
		"        color: vec3(0, 1, 0)\n"
		"    }\n"
		"    array { count: vec3(2, 3, 1), offset: vec3(5, 6, 0), alt_color: vec3(0, 0, 1) }\n"
		"}\n"
		"constraint distance { a: pair_a, b: pair_b, pivot: pos_of(pair_a) }\n"
		"entity root {\n"
		"    transform { pos: vec3(1, 2, 3), rot: quat_axis_angle(vec3(0, 1, 0), 90), scale: 2 }\n"
		"}\n"
		"entity child {\n"
		"    transform { pos: vec3(0, 5, 0), parent: root, ignore_rotation: true }\n"
		"    camera { fov: 75 }\n"
		"}\n"
		"entity crowd {\n"
		"    transform { pos: local_to_world(root, vec3(10, 0, 0)) }\n"
		"    animated_model { path: \"data/meshes/cesium_man.glb\", cast_shadows: false }\n"
		"    scatter { count: 25, bounds: vec3(50, 10, 50), seed: 99, anim_rate_range: vec2(0.5, 2) }\n"
		"}\n";

	SceneData data = {0};
	char err[256] = {0};
	const bool ok = scene_parse_and_eval(src, &data, err, sizeof(err));
	if (!ok) { printf("FAILED (%s)\n", err); return false; }

	assert(data.has_sun_direction);
	assert(vec3_nearly_equal(data.sun_direction, vec3_new(REAL_ZERO, REAL_ONE, REAL_ZERO)));
	assert(data.seed == 42);
	assert(sb_count(data.entities) == 5);
	assert(sb_count(data.constraints) == 1);

	assert(vec3_nearly_equal(data.entities[0].physics_body.position, vec3_new(REAL_INT(10), REAL_INT(14), REAL_ZERO)));
	assert(data.entities[1].has_array);
	assert(data.entities[1].array.count_x == 2 && data.entities[1].array.count_y == 3 && data.entities[1].array.count_z == 1);
	assert(data.entities[1].array.has_alt_color && data.entities[1].array.alt_color.z > 0.9f);

	const i64 root_idx = scene_data_find_entity(&data, "root");
	const i64 child_idx = scene_data_find_entity(&data, "child");
	const i64 crowd_idx = scene_data_find_entity(&data, "crowd");
	assert(root_idx == 2 && child_idx == 3 && crowd_idx == 4);
	assert(data.entities[child_idx].transform.parent_entity == root_idx);
	assert(data.entities[child_idx].transform.ignore_rotation);
	assert(data.entities[child_idx].has_camera && data.entities[child_idx].camera.fov == 75.0f);
	assert(vec3_nearly_equal(data.entities[crowd_idx].transform.trs.translation, vec3_new(REAL_INT(1), REAL_INT(2), REAL_INT(-7))));
	assert(data.entities[crowd_idx].has_scatter && data.entities[crowd_idx].scatter.count == 25);
	assert(data.entities[crowd_idx].scatter.seed == 99);

	// Round-trip save via scene_write_data_file and reload
	const char* tmp_path = "/tmp/c_game_test_roundtrip.scene";
	assert(scene_write_data_file(tmp_path, &data, err, sizeof(err)));
	SceneData reloaded = {0};
	const bool reload_ok = scene_parse_and_eval_file(tmp_path, &reloaded, err, sizeof(err));
	if (!reload_ok) { printf("FAILED reload (%s)\n", err); return false; }
	assert(sb_count(reloaded.entities) == sb_count(data.entities));
	assert(sb_count(reloaded.constraints) == sb_count(data.constraints));
	assert(reloaded.entities[1].has_array && reloaded.entities[1].array.count_y == 3);
	assert(reloaded.entities[4].has_scatter && reloaded.entities[4].scatter.count == 25);
	assert(vec3_nearly_equal(reloaded.entities[4].transform.trs.translation, data.entities[4].transform.trs.translation));
	remove(tmp_path);

	scene_data_destroy(&reloaded);
	scene_data_destroy(&data);
	assert(get_allocated_memory() == mem_before);

	printf("PASSED\n");
	return true;
}

bool test_scene_dsl_errors()
{
	printf("  test_scene_dsl_errors... ");

	const i64 mem_before = get_allocated_memory();
	const char* bad_cases[] = {
		"let x = 1 / 0",
		"let x = undefined_var",
		"for i in 0..10 { }",
		"entity dup {} entity dup {}",
		"entity { array { count: 2 } scatter { count: 2 } }",
		"entity { physics_body { pos: vec3(0, 0, 0) } }",
		"entity { unknown_comp {} }",
		"entity { transform { pos: 123 } }",
		"entity a {} entity b {} constraint distance { a: a, b: b, pivot: vec3(0, 0, 0) }",
		"let s = \"unterminated",
		"entity { transform { pos: vec3(1, 2, 3) }",
	};

	for (i32 i = 0; i < (i32)ARRAY_COUNT(bad_cases); ++i)
	{
		SceneData data = {0};
		char err[256] = {0};
		const bool ok = scene_parse_and_eval(bad_cases[i], &data, err, sizeof(err));
		assert(!ok);
		assert(err[0] != '\0');
		assert(strstr(err, "line ") != NULL);
		scene_data_destroy(&data);
	}

	assert(get_allocated_memory() == mem_before);
	printf("PASSED\n");
	return true;
}

bool test_scene_load_demo_file()
{
	printf("  test_scene_load_demo_file... ");

	const i64 mem_before = get_allocated_memory();
	SceneData data = {0};
	char err[512] = {0};
	const bool ok = scene_parse_and_eval_file("data/scenes/demo.scene", &data, err, sizeof(err));
	if (!ok) { printf("FAILED (%s)\n", err); return false; }

	// Pure declarative authored entities (array & scatter expand at instantiation time):
	// 3 drop_grid + 2 red/floor + 1 box_stack + 8 chains + 2 shoulder + 10 ragdoll
	// + 3 motor + 2 platform + 2 convex + 8 character + 1 cesium_crowd = 42
	assert(sb_count(data.entities) == 42);
	// 3 unlocked chain + 5 locked chain + 1 shoulder + 9 ragdoll + 1 motor = 19
	assert(sb_count(data.constraints) == 19);

	// Verify array & scatter components on templates
	const i64 drop_grid = scene_data_find_entity(&data, "drop_grid");
	const i64 box_stack = scene_data_find_entity(&data, "box_stack");
	const i64 cesium_crowd = scene_data_find_entity(&data, "cesium_crowd");
	assert(drop_grid >= 0 && box_stack >= 0 && cesium_crowd >= 0);
	assert(data.entities[drop_grid].has_array && data.entities[drop_grid].array.count_x == 3 && data.entities[drop_grid].array.count_z == 3);
	assert(data.entities[box_stack].has_array && data.entities[box_stack].array.count_x == 4 && data.entities[box_stack].array.count_y == 4 && data.entities[box_stack].array.count_z == 4);
	assert(data.entities[box_stack].array.has_alt_color);
	assert(data.entities[cesium_crowd].has_scatter && data.entities[cesium_crowd].scatter.count == 1000);

	// Verify locked box chain constraint order: root hinge comes after outer distance+orientation constraints.
	assert(data.constraints[3].type == PHYSICS_CONSTRAINT_TYPE_DISTANCE);
	assert(data.constraints[4].type == PHYSICS_CONSTRAINT_TYPE_ORIENTATION);
	assert(data.constraints[5].type == PHYSICS_CONSTRAINT_TYPE_DISTANCE);
	assert(data.constraints[6].type == PHYSICS_CONSTRAINT_TYPE_ORIENTATION);
	assert(data.constraints[7].type == PHYSICS_CONSTRAINT_TYPE_HINGE);
	assert(data.constraints[7].limited);

	// Verify required named entities and player hierarchy
	const i64 player_root = scene_data_find_entity(&data, "player_root");
	const i64 player_body = scene_data_find_entity(&data, "player_body");
	const i64 player_legs = scene_data_find_entity(&data, "player_legs");
	const i64 camera_root = scene_data_find_entity(&data, "camera_root");
	const i64 main_camera = scene_data_find_entity(&data, "main_camera");
	assert(player_root >= 0 && player_body >= 0 && player_legs >= 0 && camera_root >= 0 && main_camera >= 0);
	assert(data.entities[player_root].has_physics_body);
	assert(data.entities[player_root].physics_body.hide_debug_draw);
	assert(data.entities[player_root].has_player_control);
	assert(data.entities[player_body].transform.parent_entity == player_root);
	assert(data.entities[player_legs].transform.parent_entity == player_body);
	assert(data.entities[player_legs].transform.ignore_rotation);
	assert(data.entities[main_camera].transform.parent_entity == camera_root);
	assert(data.entities[main_camera].has_camera);

	// Round-trip save demo.scene and reload to confirm lossless serialization
	const char* tmp_demo = "/tmp/c_game_test_demo_saved.scene";
	assert(scene_write_data_file(tmp_demo, &data, err, sizeof(err)));
	SceneData demo_reloaded = {0};
	const bool demo_reload_ok = scene_parse_and_eval_file(tmp_demo, &demo_reloaded, err, sizeof(err));
	if (!demo_reload_ok) { printf("FAILED demo roundtrip (%s)\n", err); return false; }
	assert(sb_count(demo_reloaded.entities) == sb_count(data.entities));
	assert(sb_count(demo_reloaded.constraints) == sb_count(data.constraints));
	remove(tmp_demo);
	scene_data_destroy(&demo_reloaded);

	// Populate a headless PhysicsScene from demo.scene and step it to verify all shapes and joints.
	PhysicsScene physics = {0};
	physics_scene_init(&physics);
	sbuffer(PhysicsBody*) bodies = NULL;
	sb_reserve(bodies, (i32)sb_count(data.entities));
	for (i64 i = 0; i < sb_count(data.entities); ++i)
	{
		PhysicsBody* body = NULL;
		if (data.entities[i].has_physics_body)
		{
			PhysicsBody built = scene_build_physics_body(&data.entities[i].physics_body);
			body = physics_scene_add_body(&physics, &built);
		}
		sb_push(bodies, body);
	}
	for (i32 i = 0; i < sb_count(data.constraints); ++i)
	{
		const SceneConstraintDesc* c = &data.constraints[i];
		scene_add_constraint_to_physics_scene(&physics, c, bodies[c->entity_a], bodies[c->entity_b]);
	}
	assert(sb_count(physics.bodies) == 33);
	assert(sb_count(physics.constraints) == 19);

	for (i32 step = 0; step < 10; ++step)
	{
		physics_scene_update(&physics, REAL_RATIO(1, 60));
	}

	sb_free(bodies);
	physics_scene_destroy(&physics);
	scene_data_destroy(&data);

	// Also verify minimal.scene (ground plane + single box + 8-entity mech character = 10 entities)
	SceneData minimal = {0};
	const bool minimal_ok = scene_parse_and_eval_file("data/scenes/minimal.scene", &minimal, err, sizeof(err));
	if (!minimal_ok) { printf("FAILED minimal.scene (%s)\n", err); return false; }
	assert(sb_count(minimal.entities) == 10);
	assert(sb_count(minimal.constraints) == 0);
	assert(scene_data_find_entity(&minimal, "floor") >= 0);
	assert(scene_data_find_entity(&minimal, "test_box") >= 0);
	assert(scene_data_find_entity(&minimal, "player_root") >= 0);
	assert(scene_data_find_entity(&minimal, "main_camera") >= 0);
	scene_data_destroy(&minimal);

	assert(get_allocated_memory() == mem_before);

	printf("PASSED\n");
	return true;
}

bool test_picking_and_ray_math()
{
	printf("  test_picking_and_ray_math... ");

	const i64 mem_before = get_allocated_memory();

	// Center pixel ray points straight along camera forward (-Z).
	const Vec3 cam_pos = vec3_new(REAL_ZERO, REAL_ZERO, REAL_INT(100));
	const Vec3 cam_fwd = vec3_new(REAL_ZERO, REAL_ZERO, REAL_NEG_ONE);
	const Vec3 cam_up = vec3_new(REAL_ZERO, REAL_ONE, REAL_ZERO);
	const Ray center_ray = ray_from_screen(cam_pos, cam_fwd, cam_up, 60.0f,
		REAL_INT(640), REAL_INT(360), REAL_INT(1280), REAL_INT(720));
	assert(vec3_nearly_equal(center_ray.origin, cam_pos));
	assert(vec3_nearly_equal(center_ray.dir, cam_fwd));

	// Right-top pixel ray has positive X and positive Y components.
	const Ray rt_ray = ray_from_screen(cam_pos, cam_fwd, cam_up, 60.0f,
		REAL_INT(1280), REAL_ZERO, REAL_INT(1280), REAL_INT(720));
	assert(real_gt(rt_ray.dir.x, REAL_ZERO) && real_gt(rt_ray.dir.y, REAL_ZERO) && real_lt(rt_ray.dir.z, REAL_ZERO));

	// Sphere hit & miss
	real t = REAL_ZERO;
	assert(ray_intersect_sphere(center_ray, vec3_zero, REAL_INT(10), &t));
	assert(real_nearly_equal(t, REAL_INT(90)));
	assert(!ray_intersect_sphere(center_ray, vec3_new(REAL_INT(25), REAL_ZERO, REAL_ZERO), REAL_INT(10), &t));

	// Rotated OBB hit
	const Quat rot45 = quat_new(vec3_new(REAL_ZERO, REAL_ONE, REAL_ZERO), degrees_to_radians(REAL_INT(45)));
	assert(ray_intersect_obb(center_ray, vec3_zero, rot45,
		vec3_new(REAL_INT(-5), REAL_INT(-5), REAL_INT(-5)),
		vec3_new(REAL_INT(5), REAL_INT(5), REAL_INT(5)), &t));
	// Corner of a 5x5x5 box rotated 45 deg extends sqrt(2)*5 ≈ 7.071 toward +Z -> t ≈ 92.929
	assert(real_lt(real_abs(real_sub(t, real_sub(REAL_INT(100), real_mul(REAL_INT(5), real_sqrt(REAL_TWO))))), REAL(0.05)));

	// Transformed AABB hit (scaled by 2)
	const TRS trs = {
		.scale = vec3_new(REAL_TWO, REAL_TWO, REAL_TWO),
		.rotation = quat_identity,
		.translation = vec3_new(REAL_ZERO, REAL_ZERO, REAL_ZERO),
	};
	assert(ray_intersect_transformed_aabb(center_ray, trs,
		vec3_new(REAL_INT(-3), REAL_INT(-3), REAL_INT(-3)),
		vec3_new(REAL_INT(3), REAL_INT(3), REAL_INT(3)), &t));
	assert(real_nearly_equal(t, REAL_INT(94)));

	// PhysicsBody shape scaling (box, sphere, convex)
	PhysicsBody box_body = {
		.shape = { .type = SHAPE_TYPE_BOX, .box = box_shape_create(vec3_new(REAL_INT(5), REAL_INT(5), REAL_INT(5))) },
	};
	physics_body_set_box_half_extents(&box_body, vec3_new(REAL_INT(10), REAL_INT(2), REAL_INT(5)));
	const Vec3 ext = bounds_get_half_extents(&box_body.shape.box.bounds);
	assert(vec3_nearly_equal(ext, vec3_new(REAL_INT(10), REAL_INT(2), REAL_INT(5))));

	const Vec3 tet_pts[] = {
		vec3_new(REAL_INT(5), REAL_ZERO, REAL_INT(-5)),
		vec3_new(REAL_INT(-5), REAL_ZERO, REAL_INT(-5)),
		vec3_new(REAL_ZERO, REAL_INT(5), REAL_INT(5)),
		vec3_new(REAL_ZERO, REAL_INT(-5), REAL_INT(5)),
	};
	PhysicsBody convex_body = {
		.shape = { .type = SHAPE_TYPE_CONVEX, .convex = convex_shape_create(tet_pts, 4) },
	};
	physics_body_scale_convex_from_points(&convex_body, tet_pts, 4, vec3_new(REAL_TWO, REAL_TWO, REAL_TWO));
	assert(real_nearly_equal(convex_body.shape.convex.bounds.max.x, REAL_INT(10)));
	convex_hull_destroy(&convex_body.shape.convex.hull);

	assert(get_allocated_memory() == mem_before);
	printf("PASSED\n");
	return true;
}

bool test_gizmo_math()
{
	printf("  test_gizmo_math... ");

	const Vec3 origin = vec3_zero;
	const Vec3 cam_pos = vec3_new(REAL_ZERO, REAL_INT(20), REAL_INT(100));
	const Vec3 cam_fwd = vec3_normalize(vec3_sub(origin, cam_pos));
	const Vec3 cam_up = vec3_new(REAL_ZERO, REAL_ONE, REAL_ZERO);

	// Translate X axis hit & drag
	const GizmoFrame trans_frame = gizmo_build_frame(origin, quat_identity, GIZMO_MODE_TRANSLATE, false, cam_pos, 60.0f);
	const Vec3 x_mid = vec3_scale(trans_frame.axes[0], real_half(trans_frame.size));
	const Ray hit_x = { .origin = cam_pos, .dir = vec3_normalize(vec3_sub(x_mid, cam_pos)) };
	assert(gizmo_hit_test(hit_x, GIZMO_MODE_TRANSLATE, &trans_frame) == GIZMO_HANDLE_X);

	GizmoDragState drag = {0};
	assert(gizmo_drag_begin(&drag, hit_x, GIZMO_MODE_TRANSLATE, GIZMO_HANDLE_X, &trans_frame, cam_fwd, cam_up));
	const Vec3 shifted_x = vec3_add(x_mid, vec3_new(REAL_INT(10), REAL_ZERO, REAL_ZERO));
	const Ray drag_x = { .origin = cam_pos, .dir = vec3_normalize(vec3_sub(shifted_x, cam_pos)) };
	const Vec3 delta_pos = gizmo_drag_compute_translation_delta(&drag, drag_x);
	assert(vec3_nearly_equal(delta_pos, vec3_new(REAL_INT(10), REAL_ZERO, REAL_ZERO)));

	// Rotate Y ring hit & +90 deg rotation around +Y (point at 45 deg in XZ plane -> -45 deg in XZ plane)
	const GizmoFrame rot_frame = gizmo_build_frame(origin, quat_identity, GIZMO_MODE_ROTATE, false, cam_pos, 60.0f);
	const real ring_r = real_mul(rot_frame.size, REAL(0.85));
	const real diag = real_div(ring_r, real_sqrt(REAL_TWO));
	const Vec3 ring_start_pt = vec3_new(diag, REAL_ZERO, diag);
	const Vec3 ring_end_pt = vec3_new(diag, REAL_ZERO, real_neg(diag));
	const Ray ray_rot_start = { .origin = cam_pos, .dir = vec3_normalize(vec3_sub(ring_start_pt, cam_pos)) };
	const Ray ray_rot_end = { .origin = cam_pos, .dir = vec3_normalize(vec3_sub(ring_end_pt, cam_pos)) };
	assert(gizmo_hit_test(ray_rot_start, GIZMO_MODE_ROTATE, &rot_frame) == GIZMO_HANDLE_Y);
	assert(gizmo_drag_begin(&drag, ray_rot_start, GIZMO_MODE_ROTATE, GIZMO_HANDLE_Y, &rot_frame, cam_fwd, cam_up));
	const Quat delta_rot = gizmo_drag_compute_rotation_delta(&drag, ray_rot_end);
	const Vec3 rotated_x = quat_rotate_vec3(delta_rot, vec3_new(REAL_ONE, REAL_ZERO, REAL_ZERO));
	assert(vec3_nearly_equal(rotated_x, vec3_new(REAL_ZERO, REAL_ZERO, REAL_NEG_ONE)));

	// Scale center uniform handle & X handle
	const GizmoFrame scale_frame = gizmo_build_frame(origin, quat_identity, GIZMO_MODE_SCALE, true, cam_pos, 60.0f);
	const Ray ray_center = { .origin = cam_pos, .dir = cam_fwd };
	assert(gizmo_hit_test(ray_center, GIZMO_MODE_SCALE, &scale_frame) == GIZMO_HANDLE_UNIFORM);
	const Vec3 sx_mid = vec3_scale(scale_frame.axes[0], real_half(scale_frame.size));
	const Ray ray_sx = { .origin = cam_pos, .dir = vec3_normalize(vec3_sub(sx_mid, cam_pos)) };
	assert(gizmo_hit_test(ray_sx, GIZMO_MODE_SCALE, &scale_frame) == GIZMO_HANDLE_X);
	assert(gizmo_drag_begin(&drag, ray_sx, GIZMO_MODE_SCALE, GIZMO_HANDLE_X, &scale_frame, cam_fwd, cam_up));
	const Vec3 sx_doubled = vec3_add(sx_mid, vec3_scale(scale_frame.axes[0], scale_frame.size));
	const Ray ray_sx2 = { .origin = cam_pos, .dir = vec3_normalize(vec3_sub(sx_doubled, cam_pos)) };
	const Vec3 scale_factors = gizmo_drag_compute_scale_factors(&drag, ray_sx2);
	assert(vec3_nearly_equal(scale_factors, vec3_new(REAL_TWO, REAL_ONE, REAL_ONE)));

	printf("PASSED\n");
	return true;
}

bool test_gui_slider_numeric_input()
{
	printf("  test_gui_slider_numeric_input... ");

	GuiContext gui = {0};
	gui_init(&gui);
	f32 val = 1.25f;
	const GpuVec2 pos = gpu_vec2_new(10, 10);
	const GpuVec2 size = gpu_vec2_new(200, 36);
	const GpuVec2 inside = gpu_vec2_new(50, 25);

	// Frame 1: idle hover
	gui_begin_frame(&gui, (GuiFrameState){ .screen_size = gpu_vec2_new(1280, 720), .mouse_pos = inside });
	gui_slider_f32(&gui, &val, gpu_vec2_new(-5, 5), "Rate", pos, size);
	assert(!gui_wants_keyboard(&gui));

	// Frame 2: Ctrl+Left-Click enters edit mode without changing value
	gui_begin_frame(&gui, (GuiFrameState){
		.screen_size = gpu_vec2_new(1280, 720), .mouse_pos = inside,
		.mouse_buttons = { true, false, false },
		.lmb_pressed = true, .lmb_pressed_with_ctrl = true, .ctrl_down = true,
	});
	gui_slider_f32(&gui, &val, gpu_vec2_new(-5, 5), "Rate", pos, size);
	assert(gui_wants_keyboard(&gui));
	assert(gui.dragged_slider == NULL);
	assert(fabsf(val - 1.25f) < 1e-6f);

	// Frame 2b: Releasing Ctrl while LMB is still held must not drag or change value
	gui_begin_frame(&gui, (GuiFrameState){
		.screen_size = gpu_vec2_new(1280, 720), .mouse_pos = gpu_vec2_new(190, 25),
		.mouse_buttons = { true, false, false }, .ctrl_down = false,
	});
	gui_slider_f32(&gui, &val, gpu_vec2_new(-5, 5), "Rate", pos, size);
	assert(gui_wants_keyboard(&gui));
	assert(gui.dragged_slider == NULL);
	assert(fabsf(val - 1.25f) < 1e-6f);

	// Frame 2c: Releasing LMB after Ctrl+Click must not commit or change value
	gui_begin_frame(&gui, (GuiFrameState){
		.screen_size = gpu_vec2_new(1280, 720), .mouse_pos = gpu_vec2_new(190, 25),
		.mouse_buttons = { false, false, false }, .ctrl_down = false,
	});
	assert(gui_slider_f32(&gui, &val, gpu_vec2_new(-5, 5), "Rate", pos, size) != GUI_CLICKED);
	assert(gui_wants_keyboard(&gui));
	assert(fabsf(val - 1.25f) < 1e-6f);

	// Frame 3: type "-2.5", backspace, "7", Enter -> commits -2.7
	GuiFrameState type_frame = {
		.screen_size = gpu_vec2_new(1280, 720), .mouse_pos = inside,
		.typed_chars = { '-', '2', '.', '5', '\b', '7', '\n' },
		.typed_chars_len = 7,
	};
	gui_begin_frame(&gui, type_frame);
	const GuiClickState res = gui_slider_f32(&gui, &val, gpu_vec2_new(-5, 5), "Rate", pos, size);
	assert(res == GUI_CLICKED);
	assert(!gui_wants_keyboard(&gui));
	assert(fabsf(val - (-2.7f)) < 1e-5f);

	// Frame 4: Same-frame Ctrl release race (lmb_pressed_with_ctrl latched while ctrl_down is now false)
	gui_begin_frame(&gui, (GuiFrameState){
		.screen_size = gpu_vec2_new(1280, 720), .mouse_pos = gpu_vec2_new(200, 25),
		.mouse_buttons = { true, false, false },
		.lmb_pressed = true, .lmb_pressed_with_ctrl = true, .ctrl_down = false,
	});
	gui_slider_f32(&gui, &val, gpu_vec2_new(-5, 5), "Rate", pos, size);
	assert(gui_wants_keyboard(&gui));
	assert(gui.dragged_slider == NULL);
	assert(fabsf(val - (-2.7f)) < 1e-5f);

	GuiFrameState cancel_frame = {
		.screen_size = gpu_vec2_new(1280, 720), .mouse_pos = inside,
		.escape_pressed = true,
		.typed_chars = { '9', '9' },
		.typed_chars_len = 2,
	};
	gui_begin_frame(&gui, cancel_frame);
	gui_slider_f32(&gui, &val, gpu_vec2_new(-5, 5), "Rate", pos, size);
	assert(!gui_wants_keyboard(&gui));
	assert(fabsf(val - (-2.7f)) < 1e-5f);

	// Frame 5: Fast single-frame Ctrl+Click tap (down+up in one frame), then Enter with no edits
	gui_begin_frame(&gui, (GuiFrameState){
		.screen_size = gpu_vec2_new(1280, 720), .mouse_pos = gpu_vec2_new(180, 25),
		.mouse_buttons = { false, false, false },
		.lmb_pressed = true, .lmb_pressed_with_ctrl = true, .ctrl_down = true,
	});
	gui_slider_f32(&gui, &val, gpu_vec2_new(-5, 5), "Rate", pos, size);
	assert(gui_wants_keyboard(&gui));
	assert(fabsf(val - (-2.7f)) < 1e-5f);

	GuiFrameState noop_enter = {
		.screen_size = gpu_vec2_new(1280, 720), .mouse_pos = inside,
		.typed_chars = { '\n' },
		.typed_chars_len = 1,
	};
	gui_begin_frame(&gui, noop_enter);
	assert(gui_slider_f32(&gui, &val, gpu_vec2_new(-5, 5), "Rate", pos, size) != GUI_CLICKED);
	assert(!gui_wants_keyboard(&gui));
	assert(fabsf(val - (-2.7f)) < 1e-5f);

	gui_shutdown(&gui);
	printf("PASSED\n");
	return true;
}

bool test_mesh_gallery_catalog_and_layout()
{
	printf("  test_mesh_gallery_catalog_and_layout... ");

	const size_t mem_before = get_allocated_memory();

	sbuffer(MeshGalleryCatalogEntry) entries = NULL;
	mesh_gallery_scan_directory("data/meshes", &entries);
	const i32 total = sb_count(entries);
	assert(total >= 15);

	i32 static_count = 0;
	i32 skinned_count = 0;
	bool found_monkey = false;
	bool found_cesium = false;
	for (i32 i = 0; i < total; ++i)
	{
		if (i > 0) { assert(strcmp(entries[i - 1].label, entries[i].label) <= 0); }
		if (entries[i].kind == MESH_GALLERY_ASSET_STATIC) { ++static_count; }
		if (entries[i].kind == MESH_GALLERY_ASSET_SKINNED) { ++skinned_count; }
		if (strcmp(entries[i].label, "monkey") == 0 && entries[i].kind == MESH_GALLERY_ASSET_STATIC) { found_monkey = true; }
		if (strcmp(entries[i].label, "cesium_man") == 0 && entries[i].kind == MESH_GALLERY_ASSET_SKINNED) { found_cesium = true; }
	}
	assert(static_count >= 10);
	assert(skinned_count >= 5);
	assert(found_monkey);
	assert(found_cesium);
	sb_free(entries);

	// Verify layout framing, world_to_screen projection, and round-trip ray picking for both static & skinned grids
	const i32 counts[2] = { static_count, skinned_count };
	for (i32 k = 0; k < 2; ++k)
	{
		const MeshGalleryLayout layout = mesh_gallery_compute_layout(counts[k], 1280.0f / 720.0f, 45.0f);
		for (i32 i = 0; i < counts[k]; ++i)
		{
			const Vec3 c = mesh_gallery_cell_center(&layout, i);
			GpuVec2 screen = {0};
			assert(world_to_screen(c, layout.cam_pos, layout.cam_forward, layout.cam_up, layout.cam_fov,
				REAL_INT(1280), REAL_INT(720), &screen));
			assert(screen.x > 0.0f && screen.x < 1280.0f);
			assert(screen.y > 44.0f && screen.y < 720.0f);

			const Ray ray = ray_from_screen(layout.cam_pos, layout.cam_forward, layout.cam_up, layout.cam_fov,
				real_from_f32(screen.x), real_from_f32(screen.y), REAL_INT(1280), REAL_INT(720));
			assert(mesh_gallery_pick_cell(&layout, ray) == i);
		}
	}

	// Verify cell TRS centers an off-center mesh's bounding center at cell_center + (0, 2, 0)
	const Vec3 bmin = vec3_new(REAL_INT(-1), REAL_ZERO, REAL_INT(-2));
	const Vec3 bmax = vec3_new(REAL_INT(3), REAL_INT(6), REAL_INT(2));
	const Vec3 bcenter = vec3_scale(vec3_add(bmin, bmax), REAL_HALF);
	const Vec3 cell_c = vec3_new(REAL_INT(30), REAL_INT(-15), REAL_ZERO);
	const TRS cell_trs = mesh_gallery_cell_trs(cell_c, bmin, bmax, REAL_INT(17), REAL(0.75), REAL_ONE);
	const Vec4 world_c4 = mat4_mul_vec4(trs_to_mat4(cell_trs), vec4_from_vec3(bcenter, REAL_ONE));
	const Vec3 world_c = vec3_new(world_c4.x, world_c4.y, world_c4.z);
	assert(vec3_nearly_equal(world_c, vec3_add(cell_c, vec3_new(REAL_ZERO, REAL_INT(2), REAL_ZERO))));

	assert(get_allocated_memory() == mem_before);
	printf("PASSED\n");
	return true;
}
