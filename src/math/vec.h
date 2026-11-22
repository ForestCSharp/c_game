#pragma once
#include <stdio.h>
#include "math/basic_math.h"

#include "math/float_vec.h"

// ---- Fixed-Point Vec2 ---- //

typedef union Vec2
{
	struct {
		real x;
		real y;
	};
	real v[2];
} Vec2;

static const Vec2 vec2_zero = { .x = { 0 }, .y = { 0 } };

static inline GpuVec2 gpu_vec2(const Vec2 v)
{
	return (GpuVec2){ .x = real_to_f32(v.x), .y = real_to_f32(v.y) };
}

static inline Vec2 vec2_from_gpu(const GpuVec2 v)
{
	return (Vec2){ .x = real_from_f32(v.x), .y = real_from_f32(v.y) };
}

static inline void vec2_print(const Vec2 vec)
{
	printf("[%f %f] ", real_to_f64(vec.x), real_to_f64(vec.y));
}

static inline Vec2 vec2_new(real x, real y)
{
	return (Vec2){ .x = x, .y = y };
}

static inline Vec2 vec2_negate(const Vec2 v)
{
	return (Vec2){ .x = real_neg(v.x), .y = real_neg(v.y) };
}

static inline Vec2 vec2_scale(const Vec2 v, real a)
{
	return (Vec2){ .x = real_mul(v.x, a), .y = real_mul(v.y, a) };
}

static inline Vec2 vec2_add(const Vec2 a, const Vec2 b)
{
	return (Vec2){ .x = real_add(a.x, b.x), .y = real_add(a.y, b.y) };
}

static inline Vec2 vec2_sub(const Vec2 a, const Vec2 b)
{
	return (Vec2){ .x = real_sub(a.x, b.x), .y = real_sub(a.y, b.y) };
}

static inline real vec2_length_squared(const Vec2 v)
{
#if USE_FIXED_PRECISION
	__int128 sum = (__int128)v.x.raw * v.x.raw + (__int128)v.y.raw * v.y.raw;
	return (real){ .raw = (i64)((sum + ((__int128)1 << (FIXED_FRAC_BITS - 1))) >> FIXED_FRAC_BITS) };
#else
	return (real){ .raw = v.x.raw * v.x.raw + v.y.raw * v.y.raw };
#endif
}

static inline real vec2_length(const Vec2 v)
{
	return real_hypot(v.x, v.y);
}

static inline Vec2 vec2_normalize(const Vec2 v)
{
	real length = vec2_length(v);
	if (length.raw == 0) { return v; }
	return (Vec2){
		.x = real_div(v.x, length),
		.y = real_div(v.y, length),
	};
}

static inline Vec2 vec2_lerp(const real t, const Vec2 a, const Vec2 b)
{
	return vec2_add(vec2_scale(a, real_sub(REAL_ONE, t)), vec2_scale(b, t));
}

static inline Vec2 vec2_rotate(const Vec2 v, const real radians)
{
	real s, c;
	real_sincos(radians, &s, &c);
	return (Vec2){
		.x = real_sub(real_mul(v.x, c), real_mul(v.y, s)),
		.y = real_sub(real_mul(v.x, s), real_mul(v.y, c)),
	};
}

static inline bool vec2_is_valid(const Vec2 v)
{
	(void)v;
	return true;
}

static inline bool vec2_nearly_equal(const Vec2 a, const Vec2 b)
{
	return real_nearly_equal(a.x, b.x)
		&& real_nearly_equal(a.y, b.y);
}

static inline Vec2 vec2_componentwise_min(const Vec2 a, const Vec2 b)
{
	return (Vec2){
		.x = real_min(a.x, b.x),
		.y = real_min(a.y, b.y),
	};
}

static inline Vec2 vec2_componentwise_max(const Vec2 a, const Vec2 b)
{
	return (Vec2){
		.x = real_max(a.x, b.x),
		.y = real_max(a.y, b.y),
	};
}

static inline bool vec2_equals(const Vec2 a, const Vec2 b)
{
	return real_eq(a.x, b.x) && real_eq(a.y, b.y);
}

// ---- Fixed-Point Vec3 ---- //

typedef union Vec3
{
	struct {
		real x;
		real y;
		real z;
	};
	real v[3];
} Vec3;

declare_optional_type(Vec3);

static const Vec3 vec3_zero = { .x = { 0 }, .y = { 0 }, .z = { 0 } };
static const Vec3 vec3_one  = { .x = { REAL_ONE_RAW }, .y = { REAL_ONE_RAW }, .z = { REAL_ONE_RAW } };

static inline GpuVec3 gpu_vec3(const Vec3 v)
{
	return (GpuVec3){ .x = real_to_f32(v.x), .y = real_to_f32(v.y), .z = real_to_f32(v.z) };
}

static inline Vec3 vec3_from_gpu(const GpuVec3 v)
{
	return (Vec3){ .x = real_from_f32(v.x), .y = real_from_f32(v.y), .z = real_from_f32(v.z) };
}

static inline void vec3_print(const Vec3 vec)
{
	printf("[%f %f %f] ", real_to_f64(vec.x), real_to_f64(vec.y), real_to_f64(vec.z));
}

static inline Vec3 vec3_new(real x, real y, real z)
{
	return (Vec3){ .x = x, .y = y, .z = z };
}

static inline Vec3 vec3_negate(const Vec3 v)
{
	return (Vec3){ .x = real_neg(v.x), .y = real_neg(v.y), .z = real_neg(v.z) };
}

static inline Vec3 vec3_scale(const Vec3 v, real a)
{
	return (Vec3){
		.x = real_mul(v.x, a),
		.y = real_mul(v.y, a),
		.z = real_mul(v.z, a),
	};
}

static inline Vec3 vec3_add(const Vec3 a, const Vec3 b)
{
	return (Vec3){
		.x = real_add(a.x, b.x),
		.y = real_add(a.y, b.y),
		.z = real_add(a.z, b.z),
	};
}

static inline Vec3 vec3_sub(const Vec3 a, const Vec3 b)
{
	return (Vec3){
		.x = real_sub(a.x, b.x),
		.y = real_sub(a.y, b.y),
		.z = real_sub(a.z, b.z),
	};
}

static inline Vec3 vec3_mul_componentwise(const Vec3 a, const Vec3 b)
{
	return (Vec3){
		.x = real_mul(a.x, b.x),
		.y = real_mul(a.y, b.y),
		.z = real_mul(a.z, b.z),
	};
}

static inline real vec3_dot(const Vec3 a, const Vec3 b)
{
#if USE_FIXED_PRECISION
	__int128 sum = (__int128)a.x.raw * b.x.raw
	             + (__int128)a.y.raw * b.y.raw
	             + (__int128)a.z.raw * b.z.raw;
	__int128 half = (__int128)1 << (FIXED_FRAC_BITS - 1);
	return (real){ .raw = (i64)((sum + half) >> FIXED_FRAC_BITS) };
#else
	return (real){ .raw = a.x.raw * b.x.raw + a.y.raw * b.y.raw + a.z.raw * b.z.raw };
#endif
}

static inline Vec3 vec3_cross(const Vec3 a, const Vec3 b)
{
#if USE_FIXED_PRECISION
	__int128 cx = (__int128)a.y.raw * b.z.raw - (__int128)a.z.raw * b.y.raw;
	__int128 cy = (__int128)a.z.raw * b.x.raw - (__int128)a.x.raw * b.z.raw;
	__int128 cz = (__int128)a.x.raw * b.y.raw - (__int128)a.y.raw * b.x.raw;
	__int128 half = (__int128)1 << (FIXED_FRAC_BITS - 1);
	return (Vec3){
		.x = { .raw = (i64)((cx + half) >> FIXED_FRAC_BITS) },
		.y = { .raw = (i64)((cy + half) >> FIXED_FRAC_BITS) },
		.z = { .raw = (i64)((cz + half) >> FIXED_FRAC_BITS) },
	};
#else
	return (Vec3){
		.x = { .raw = a.y.raw * b.z.raw - a.z.raw * b.y.raw },
		.y = { .raw = a.z.raw * b.x.raw - a.x.raw * b.z.raw },
		.z = { .raw = a.x.raw * b.y.raw - a.y.raw * b.x.raw },
	};
#endif
}

static inline real vec3_length_squared(const Vec3 v)
{
	return vec3_dot(v, v);
}

static inline real vec3_length(const Vec3 v)
{
#if USE_FIXED_PRECISION
	u64 ax = (u64)(v.x.raw < 0 ? -v.x.raw : v.x.raw);
	u64 ay = (u64)(v.y.raw < 0 ? -v.y.raw : v.y.raw);
	u64 az = (u64)(v.z.raw < 0 ? -v.z.raw : v.z.raw);
	// Guard against 128-bit overflow if any component >= 2^62
	if ((ax | ay | az) >= ((u64)1 << 61))
	{
		unsigned __int128 sum = ((unsigned __int128)(ax >> 2) * (ax >> 2))
		                      + ((unsigned __int128)(ay >> 2) * (ay >> 2))
		                      + ((unsigned __int128)(az >> 2) * (az >> 2));
		return (real){ .raw = (i64)(real_isqrt128(sum) << 2) };
	}
	unsigned __int128 sum = (unsigned __int128)ax * ax
	                      + (unsigned __int128)ay * ay
	                      + (unsigned __int128)az * az;
	return (real){ .raw = (i64)real_isqrt128(sum) };
#else
	return (real){ .raw = sqrtf(v.x.raw * v.x.raw + v.y.raw * v.y.raw + v.z.raw * v.z.raw) };
#endif
}

static inline Vec3 vec3_normalize(const Vec3 v)
{
	real length = vec3_length(v);
	if (length.raw == 0)
	{
		return v;
	}
#if USE_FIXED_PRECISION
	// Single 64-bit hardware division instead of three 128-bit divisions.
	u64 ulen = (u64)length.raw;
	int msb = 63 - __builtin_clzll(ulen);
	u64 denom = msb >= 31 ? (ulen >> (msb - 31)) : (ulen << (31 - msb));
	u64 inv = (((u64)1 << 63) + (denom >> 1)) / denom;
	__int128 half = msb > 0 ? ((__int128)1 << (msb - 1)) : 0;
	__int128 px = (__int128)v.x.raw * inv;
	__int128 py = (__int128)v.y.raw * inv;
	__int128 pz = (__int128)v.z.raw * inv;
	return (Vec3){
		.x = { .raw = px >= 0 ? (i64)((px + half) >> msb) : -(i64)(((-px) + half) >> msb) },
		.y = { .raw = py >= 0 ? (i64)((py + half) >> msb) : -(i64)(((-py) + half) >> msb) },
		.z = { .raw = pz >= 0 ? (i64)((pz + half) >> msb) : -(i64)(((-pz) + half) >> msb) },
	};
#else
	f32 inv = 1.0f / length.raw;
	return (Vec3){
		.x = { .raw = v.x.raw * inv },
		.y = { .raw = v.y.raw * inv },
		.z = { .raw = v.z.raw * inv },
	};
#endif
}

static inline Vec3 vec3_lerp(const real t, const Vec3 a, const Vec3 b)
{
	return vec3_add(vec3_scale(a, real_sub(REAL_ONE, t)), vec3_scale(b, t));
}

static inline Vec3 vec3_projection(const Vec3 v, const Vec3 dir)
{
	real dir_length_squared = vec3_length_squared(dir);
	return vec3_scale(dir, real_div(vec3_dot(v, dir), dir_length_squared));
}

static inline Vec3 vec3_plane_projection(const Vec3 v, const Vec3 plane_normal)
{
	return vec3_sub(v, vec3_projection(v, plane_normal));
}

static inline void vec3_get_ortho(const Vec3 in_vec, Vec3* out_u, Vec3* out_v)
{
	const Vec3 n = vec3_normalize(in_vec);
	const Vec3 w = real_gt(real_mul(n.z, n.z), REAL(0.81))
		? vec3_new(REAL_ONE, REAL_ZERO, REAL_ZERO)
		: vec3_new(REAL_ZERO, REAL_ZERO, REAL_ONE);
	Vec3 u = vec3_normalize(vec3_cross(w, n));
	Vec3 v = vec3_normalize(vec3_cross(n, u));
	u = vec3_normalize(vec3_cross(v, n));

	*out_u = u;
	*out_v = v;
}

static inline bool vec3_is_valid(const Vec3 v)
{
	(void)v;
	return true;
}

static inline bool vec3_nearly_equal(const Vec3 a, const Vec3 b)
{
	return real_nearly_equal(a.x, b.x)
		&& real_nearly_equal(a.y, b.y)
		&& real_nearly_equal(a.z, b.z);
}

static inline Vec3 vec3_componentwise_min(const Vec3 a, const Vec3 b)
{
	return (Vec3){
		.x = real_min(a.x, b.x),
		.y = real_min(a.y, b.y),
		.z = real_min(a.z, b.z),
	};
}

static inline Vec3 vec3_componentwise_max(const Vec3 a, const Vec3 b)
{
	return (Vec3){
		.x = real_max(a.x, b.x),
		.y = real_max(a.y, b.y),
		.z = real_max(a.z, b.z),
	};
}

static inline bool vec3_equals(const Vec3 a, const Vec3 b)
{
	return real_eq(a.x, b.x) && real_eq(a.y, b.y) && real_eq(a.z, b.z);
}

// ---- Fixed-Point Vec4 ---- //

typedef union Vec4
{
	struct {
		real x;
		real y;
		real z;
		real w;
	};
	real v[4];
} Vec4;

declare_optional_type(Vec4);

static const Vec4 vec4_zero = { .x = { 0 }, .y = { 0 }, .z = { 0 }, .w = { 0 } };

static inline GpuVec4 gpu_vec4(const Vec4 v)
{
	return (GpuVec4){
		.x = real_to_f32(v.x),
		.y = real_to_f32(v.y),
		.z = real_to_f32(v.z),
		.w = real_to_f32(v.w),
	};
}

static inline Vec4 vec4_from_gpu(const GpuVec4 v)
{
	return (Vec4){
		.x = real_from_f32(v.x),
		.y = real_from_f32(v.y),
		.z = real_from_f32(v.z),
		.w = real_from_f32(v.w),
	};
}

static inline void vec4_print(const Vec4 vec)
{
	printf("[%f %f %f %f] \n",
		real_to_f64(vec.x), real_to_f64(vec.y),
		real_to_f64(vec.z), real_to_f64(vec.w));
}

static inline Vec4 vec4_new(real x, real y, real z, real w)
{
	return (Vec4){ .x = x, .y = y, .z = z, .w = w };
}

static inline Vec4 vec4_from_vec3(const Vec3 v, const real w)
{
	return (Vec4){ .x = v.x, .y = v.y, .z = v.z, .w = w };
}

static inline Vec4 vec4_negate(const Vec4 v)
{
	return (Vec4){
		.x = real_neg(v.x),
		.y = real_neg(v.y),
		.z = real_neg(v.z),
		.w = real_neg(v.w),
	};
}

static inline Vec4 vec4_scale(const Vec4 v, real a)
{
	return (Vec4){
		.x = real_mul(v.x, a),
		.y = real_mul(v.y, a),
		.z = real_mul(v.z, a),
		.w = real_mul(v.w, a),
	};
}

static inline Vec4 vec4_add(const Vec4 a, const Vec4 b)
{
	return (Vec4){
		.x = real_add(a.x, b.x),
		.y = real_add(a.y, b.y),
		.z = real_add(a.z, b.z),
		.w = real_add(a.w, b.w),
	};
}

static inline Vec4 vec4_sub(const Vec4 a, const Vec4 b)
{
	return (Vec4){
		.x = real_sub(a.x, b.x),
		.y = real_sub(a.y, b.y),
		.z = real_sub(a.z, b.z),
		.w = real_sub(a.w, b.w),
	};
}

static inline real vec4_dot(const Vec4 a, const Vec4 b)
{
#if USE_FIXED_PRECISION
	__int128 sum = (__int128)a.x.raw * b.x.raw
	             + (__int128)a.y.raw * b.y.raw
	             + (__int128)a.z.raw * b.z.raw
	             + (__int128)a.w.raw * b.w.raw;
	return (real){ .raw = (i64)((sum + ((__int128)1 << (FIXED_FRAC_BITS - 1))) >> FIXED_FRAC_BITS) };
#else
	return (real){ .raw = a.x.raw * b.x.raw + a.y.raw * b.y.raw + a.z.raw * b.z.raw + a.w.raw * b.w.raw };
#endif
}

static inline Vec4 vec4_lerp(const real t, const Vec4 a, const Vec4 b)
{
	return vec4_add(vec4_scale(a, real_sub(REAL_ONE, t)), vec4_scale(b, t));
}

static inline Vec3 vec4_xyz(const Vec4 v)
{
	return (Vec3){ .x = v.x, .y = v.y, .z = v.z };
}

static inline bool vec4_is_valid(const Vec4 v)
{
	(void)v;
	return true;
}

static inline bool vec4_nearly_equal(const Vec4 a, const Vec4 b)
{
	return real_nearly_equal(a.x, b.x)
		&& real_nearly_equal(a.y, b.y)
		&& real_nearly_equal(a.z, b.z)
		&& real_nearly_equal(a.w, b.w);
}

static inline Vec4 vec4_componentwise_min(const Vec4 a, const Vec4 b)
{
	return (Vec4){
		.x = real_min(a.x, b.x),
		.y = real_min(a.y, b.y),
		.z = real_min(a.z, b.z),
		.w = real_min(a.w, b.w),
	};
}

static inline Vec4 vec4_componentwise_max(const Vec4 a, const Vec4 b)
{
	return (Vec4){
		.x = real_max(a.x, b.x),
		.y = real_max(a.y, b.y),
		.z = real_max(a.z, b.z),
		.w = real_max(a.w, b.w),
	};
}

static inline bool vec4_equals(const Vec4 a, const Vec4 b)
{
	return real_eq(a.x, b.x) && real_eq(a.y, b.y) && real_eq(a.z, b.z) && real_eq(a.w, b.w);
}

// Fixed-point LHS division

static inline Vec2 real_div_vec2(real a, const Vec2 v)
{
	return (Vec2){
		.x = real_div(a, v.x),
		.y = real_div(a, v.y),
	};
}

static inline Vec3 real_div_vec3(real a, const Vec3 v)
{
	return (Vec3){
		.x = real_div(a, v.x),
		.y = real_div(a, v.y),
		.z = real_div(a, v.z),
	};
}

static inline Vec4 real_div_vec4(real a, const Vec4 v)
{
	return (Vec4){
		.x = real_div(a, v.x),
		.y = real_div(a, v.y),
		.z = real_div(a, v.z),
		.w = real_div(a, v.w),
	};
}
