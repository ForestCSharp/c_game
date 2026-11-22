#pragma once

#include "vec.h"
#include "math/basic_math.h"

typedef struct Quat
{
	real x;
	real y;
	real z;
	real w;
} Quat;

declare_optional_type(Quat);

static const Quat quat_identity = {
	.x = { 0 },
	.y = { 0 },
	.z = { 0 },
	.w = { REAL_ONE_RAW },
};

static inline void quat_print(const Quat q)
{
	printf("[%f %f %f] [%f] ",
		real_to_f64(q.x), real_to_f64(q.y),
		real_to_f64(q.z), real_to_f64(q.w));
}

// Construct quaternion from axis angle representation
static inline Quat quat_new(Vec3 axis, real angle)
{
	axis = vec3_normalize(axis);
	real s, c;
	real_sincos(real_half(angle), &s, &c);
	return (Quat){
		.x = real_mul(axis.x, s),
		.y = real_mul(axis.y, s),
		.z = real_mul(axis.z, s),
		.w = c,
	};
}

static inline Quat quat_scale(const Quat q, real s)
{
	return (Quat){
		.x = real_mul(q.x, s),
		.y = real_mul(q.y, s),
		.z = real_mul(q.z, s),
		.w = real_mul(q.w, s),
	};
}

static inline real quat_size_squared(const Quat q)
{
#if USE_FIXED_PRECISION
	__int128 sum = (__int128)q.x.raw * q.x.raw
	             + (__int128)q.y.raw * q.y.raw
	             + (__int128)q.z.raw * q.z.raw
	             + (__int128)q.w.raw * q.w.raw;
	return (real){ .raw = (i64)((sum + ((__int128)1 << (FIXED_FRAC_BITS - 1))) >> FIXED_FRAC_BITS) };
#else
	return (real){ .raw = q.x.raw * q.x.raw + q.y.raw * q.y.raw + q.z.raw * q.z.raw + q.w.raw * q.w.raw };
#endif
}

static inline real quat_size(const Quat q)
{
#if USE_FIXED_PRECISION
	u64 ax = (u64)(q.x.raw < 0 ? -q.x.raw : q.x.raw);
	u64 ay = (u64)(q.y.raw < 0 ? -q.y.raw : q.y.raw);
	u64 az = (u64)(q.z.raw < 0 ? -q.z.raw : q.z.raw);
	u64 aw = (u64)(q.w.raw < 0 ? -q.w.raw : q.w.raw);
	unsigned __int128 sum = (unsigned __int128)ax * ax
	                      + (unsigned __int128)ay * ay
	                      + (unsigned __int128)az * az
	                      + (unsigned __int128)aw * aw;
	return (real){ .raw = (i64)real_isqrt128(sum) };
#else
	return (real){ .raw = sqrtf(q.x.raw * q.x.raw + q.y.raw * q.y.raw + q.z.raw * q.z.raw + q.w.raw * q.w.raw) };
#endif
}

static inline Quat quat_normalize(const Quat q)
{
	real size = quat_size(q);
	if (size.raw == 0) { return quat_identity; }
	return (Quat){
		.x = real_div(q.x, size),
		.y = real_div(q.y, size),
		.z = real_div(q.z, size),
		.w = real_div(q.w, size),
	};
}

static inline Quat quat_conjugate(const Quat q)
{
	return (Quat){
		.x = real_neg(q.x),
		.y = real_neg(q.y),
		.z = real_neg(q.z),
		.w = q.w,
	};
}

static inline Quat quat_mul(const Quat q1, const Quat q2)
{
#if USE_FIXED_PRECISION
	__int128 rx = (__int128)q1.x.raw * q2.w.raw + (__int128)q1.y.raw * q2.z.raw
	            - (__int128)q1.z.raw * q2.y.raw + (__int128)q1.w.raw * q2.x.raw;
	__int128 ry = -(__int128)q1.x.raw * q2.z.raw + (__int128)q1.y.raw * q2.w.raw
	            + (__int128)q1.z.raw * q2.x.raw + (__int128)q1.w.raw * q2.y.raw;
	__int128 rz = (__int128)q1.x.raw * q2.y.raw - (__int128)q1.y.raw * q2.x.raw
	            + (__int128)q1.z.raw * q2.w.raw + (__int128)q1.w.raw * q2.z.raw;
	__int128 rw = -(__int128)q1.x.raw * q2.x.raw - (__int128)q1.y.raw * q2.y.raw
	            - (__int128)q1.z.raw * q2.z.raw + (__int128)q1.w.raw * q2.w.raw;
	__int128 half = (__int128)1 << (FIXED_FRAC_BITS - 1);
	return (Quat){
		.x = { .raw = (i64)((rx + half) >> FIXED_FRAC_BITS) },
		.y = { .raw = (i64)((ry + half) >> FIXED_FRAC_BITS) },
		.z = { .raw = (i64)((rz + half) >> FIXED_FRAC_BITS) },
		.w = { .raw = (i64)((rw + half) >> FIXED_FRAC_BITS) },
	};
#else
	return (Quat){
		.x = { .raw =  q1.x.raw * q2.w.raw + q1.y.raw * q2.z.raw - q1.z.raw * q2.y.raw + q1.w.raw * q2.x.raw },
		.y = { .raw = -q1.x.raw * q2.z.raw + q1.y.raw * q2.w.raw + q1.z.raw * q2.x.raw + q1.w.raw * q2.y.raw },
		.z = { .raw =  q1.x.raw * q2.y.raw - q1.y.raw * q2.x.raw + q1.z.raw * q2.w.raw + q1.w.raw * q2.z.raw },
		.w = { .raw = -q1.x.raw * q2.x.raw - q1.y.raw * q2.y.raw - q1.z.raw * q2.z.raw + q1.w.raw * q2.w.raw },
	};
#endif
}

static inline real quat_dot(const Quat a, const Quat b)
{
#if USE_FIXED_PRECISION
	__int128 sum = (__int128)a.x.raw * b.x.raw
	             + (__int128)a.y.raw * b.y.raw
	             + (__int128)a.z.raw * b.z.raw
	             + (__int128)a.w.raw * b.w.raw;
	__int128 half = (__int128)1 << (FIXED_FRAC_BITS - 1);
	return (real){ .raw = (i64)((sum + half) >> FIXED_FRAC_BITS) };
#else
	return (real){ .raw = a.x.raw * b.x.raw + a.y.raw * b.y.raw + a.z.raw * b.z.raw + a.w.raw * b.w.raw };
#endif
}

static inline Quat quat_add(const Quat a, const Quat b)
{
	return (Quat){
		.x = real_add(a.x, b.x),
		.y = real_add(a.y, b.y),
		.z = real_add(a.z, b.z),
		.w = real_add(a.w, b.w),
	};
}

static inline Quat quat_nlerp(real t, Quat a, Quat b)
{
	t = real_clamp(t, REAL_ZERO, REAL_ONE);

	if (real_lt(quat_dot(a, b), REAL_ZERO))
	{
		b = quat_scale(b, REAL_NEG_ONE);
	}

	const Quat r = quat_normalize(
		quat_add(
			quat_scale(a, real_sub(REAL_ONE, t)),
			quat_scale(b, t)
		)
	);
	return r;
}

static inline Quat quat_slerp(real t, Quat a, Quat b)
{
	t = real_clamp(t, REAL_ZERO, REAL_ONE);
	real dot = quat_dot(a, b);

	if (real_lt(dot, REAL_ZERO))
	{
		a = quat_scale(a, REAL_NEG_ONE);
		dot = real_neg(dot);
	}

	dot = real_clamp(dot, REAL_NEG_ONE, REAL_ONE);

	const real angle = real_acos(dot);
	const real denom = real_sin(angle);

	if (real_nearly_equal(denom, REAL_ZERO))
	{
		return b;
	}

	Quat a_scaled = quat_scale(a, real_sin(real_mul(real_sub(REAL_ONE, t), angle)));
	Quat b_scaled = quat_scale(b, real_sin(real_mul(t, angle)));
	Quat result = quat_scale(quat_add(a_scaled, b_scaled), real_div(REAL_ONE, denom));

	return quat_normalize(result);
}

static inline Quat quat_inverse(const Quat q)
{
	real len_sq = quat_size_squared(q);

	if (real_lt(len_sq, REAL(0.000001)))
	{
		return quat_identity;
	}

	Quat conj = quat_conjugate(q);
	return quat_scale(conj, real_div(REAL_ONE, len_sq));
}

static inline bool quat_nearly_equal(const Quat a, const Quat b)
{
	return real_nearly_equal(a.x, b.x)
		&& real_nearly_equal(a.y, b.y)
		&& real_nearly_equal(a.z, b.z)
		&& real_nearly_equal(a.w, b.w);
}

static inline Vec3 quat_rotate_vec3(const Quat q, const Vec3 v)
{
	const Quat vector_quat = {
		.x = v.x,
		.y = v.y,
		.z = v.z,
		.w = REAL_ZERO,
	};

	const Quat q_conjugate = quat_conjugate(q);
	const Quat result_quat = quat_mul(quat_mul(q, vector_quat), q_conjugate);

	return vec3_new(result_quat.x, result_quat.y, result_quat.z);
}
