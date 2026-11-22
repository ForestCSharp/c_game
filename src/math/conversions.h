#pragma once

#include "vec.h"
#include "quat.h"
#include "matrix.h"

static inline Mat3 quat_to_mat3(const Quat in_q)
{
	Quat q = in_q;

	// check normalized
	if (real_gt(real_abs(real_sub(quat_size_squared(q), REAL_ONE)), REAL(0.001)))
	{
		printf("quat_to_mat4 error: quaternion should be normalized \n");
		q = quat_normalize(q);
	}

	real x = q.x; real x2 = real_mul(x, x);
	real y = q.y; real y2 = real_mul(y, y);
	real z = q.z; real z2 = real_mul(z, z);
	real w = q.w;

	real xy = real_mul(x, y); real wy = real_mul(w, y);
	real wx = real_mul(w, x); real yz = real_mul(y, z);
	real xz = real_mul(x, z); real wz = real_mul(w, z);

	return (Mat3){
		.d = {
			{ real_sub(REAL_ONE, real_double(real_add(y2, z2))), real_double(real_add(xy, wz)),                  real_double(real_sub(xz, wy))                  },
			{ real_double(real_sub(xy, wz)),                       real_sub(REAL_ONE, real_double(real_add(x2, z2))), real_double(real_add(yz, wx))             },
			{ real_double(real_add(xz, wy)),                       real_double(real_sub(yz, wx)),                  real_sub(REAL_ONE, real_double(real_add(x2, y2))) },
		},
	};
}

static inline Mat4 quat_to_mat4(const Quat in_q)
{
	return mat3_to_mat4(quat_to_mat3(in_q));
}

// Hamilton products on vectors in (x, y, z, w) order: L(a)b = R(b)a = a*b.
static inline Mat4 quat_left_matrix(Quat q)
{
	return (Mat4){ .d = {
		{ q.w,           q.z,           real_neg(q.y), real_neg(q.x) },
		{ real_neg(q.z), q.w,          q.x,            real_neg(q.y) },
		{ q.y,           real_neg(q.x), q.w,           real_neg(q.z) },
		{ q.x,           q.y,           q.z,            q.w            },
	} };
}

static inline Mat4 quat_right_matrix(Quat q)
{
	return (Mat4){ .d = {
		{ q.w,           real_neg(q.z), q.y,           real_neg(q.x) },
		{ q.z,           q.w,           real_neg(q.x), real_neg(q.y) },
		{ real_neg(q.y), q.x,          q.w,            real_neg(q.z) },
		{ q.x,           q.y,           q.z,            q.w            },
	} };
}

static inline Quat mat4_to_quat(const Mat4 in_mat)
{
	const real tr = real_add(real_add(in_mat.d[0][0], in_mat.d[1][1]), in_mat.d[2][2]);
	const real quarter = REAL(0.25);
	if (real_gt(tr, REAL_ZERO))
	{
		const real s = real_double(real_sqrt(real_add(tr, REAL_ONE))); // S = 4*qw
		return (Quat){
			.x = real_div(real_sub(in_mat.d[1][2], in_mat.d[2][1]), s),
			.y = real_div(real_sub(in_mat.d[2][0], in_mat.d[0][2]), s),
			.z = real_div(real_sub(in_mat.d[0][1], in_mat.d[1][0]), s),
			.w = real_mul(quarter, s),
		};
	}
	else if (real_gt(in_mat.d[0][0], in_mat.d[1][1]) && real_gt(in_mat.d[0][0], in_mat.d[2][2]))
	{
		const real s = real_double(real_sqrt(real_sub(real_sub(real_add(REAL_ONE, in_mat.d[0][0]), in_mat.d[1][1]), in_mat.d[2][2])));
		return (Quat){
			.x = real_mul(quarter, s),
			.y = real_div(real_add(in_mat.d[1][0], in_mat.d[0][1]), s),
			.z = real_div(real_add(in_mat.d[2][0], in_mat.d[0][2]), s),
			.w = real_div(real_sub(in_mat.d[1][2], in_mat.d[2][1]), s),
		};
	}
	else if (real_gt(in_mat.d[1][1], in_mat.d[2][2]))
	{
		const real s = real_double(real_sqrt(real_sub(real_sub(real_add(REAL_ONE, in_mat.d[1][1]), in_mat.d[0][0]), in_mat.d[2][2])));
		return (Quat){
			.x = real_div(real_add(in_mat.d[1][0], in_mat.d[0][1]), s),
			.y = real_mul(quarter, s),
			.z = real_div(real_add(in_mat.d[2][1], in_mat.d[1][2]), s),
			.w = real_div(real_sub(in_mat.d[2][0], in_mat.d[0][2]), s),
		};
	}
	else
	{
		const real s = real_double(real_sqrt(real_sub(real_sub(real_add(REAL_ONE, in_mat.d[2][2]), in_mat.d[0][0]), in_mat.d[1][1])));
		return (Quat){
			.x = real_div(real_add(in_mat.d[2][0], in_mat.d[0][2]), s),
			.y = real_div(real_add(in_mat.d[2][1], in_mat.d[1][2]), s),
			.z = real_mul(quarter, s),
			.w = real_div(real_sub(in_mat.d[0][1], in_mat.d[1][0]), s),
		};
	}
}
