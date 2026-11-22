#pragma once

#include <stdlib.h>

#include "assert.h"
#include "basic_types.h"
#include "math/real.h"

#ifndef MAX
#define MAX(x, y) (((x) > (y)) ? (x) : (y))
#endif

#ifndef MIN
#define MIN(x, y) (((x) < (y)) ? (x) : (y))
#endif

#ifndef CLAMP
#define CLAMP(value, min, max) (MAX(min, MIN(max, value)))
#endif

#ifndef ABS
#define ABS(value) ((value) < 0 ? -(value) : (value))
#endif

static inline real lerp(real t, real a, real b)
{
	return real_add(real_mul(a, real_sub(REAL_ONE, t)), real_mul(b, t));
}

static inline real unlerp(real t, real a, real b)
{
	if (real_ne(a, b))
	{
		return real_div(real_sub(t, a), real_sub(b, a));
	}
	else
	{
		return REAL_ZERO;
	}
}

static inline real remap(real x, real in_range_min, real in_range_max, real out_range_min, real out_range_max)
{
	return lerp(unlerp(x, in_range_min, in_range_max), out_range_min, out_range_max);
}

static inline real remap_clamped(real x, real in_range_min, real in_range_max, real out_range_min, real out_range_max)
{
	return remap(real_clamp(x, in_range_min, in_range_max), in_range_min, in_range_max, out_range_min, out_range_max);
}

#define PI REAL_PI
#define DEGREES_TO_RADIANS REAL_DEG_TO_RAD
#define RADIANS_TO_DEGREES REAL_RAD_TO_DEG

static inline real degrees_to_radians(const real degrees)
{
	return real_mul(degrees, DEGREES_TO_RADIANS);
}

static inline real radians_to_degrees(const real radians)
{
	return real_mul(radians, RADIANS_TO_DEGREES);
}

static inline real real_fractional(const real input)
{
	return real_frac(input);
}

static const real ZERO_TOLERANCE = REAL_CONST(0.0001);

static inline bool real_nearly_zero(const real value)
{
	return real_le(real_abs(value), ZERO_TOLERANCE);
}

static inline bool real_nearly_equal(const real a, const real b)
{
	return real_nearly_zero(real_sub(a, b));
}

static inline real rand_real(real lower_bound, real upper_bound)
{
#if USE_FIXED_PRECISION
	i64 r = (i64)rand();
	real span = real_sub(upper_bound, lower_bound);
	real offset = (real){ .raw = (i64)(((__int128)r * (__int128)span.raw) / (__int128)RAND_MAX) };
	return real_add(lower_bound, offset);
#else
	f32 t = (f32)rand() / (f32)RAND_MAX;
	return (real){ .raw = lower_bound.raw + t * (upper_bound.raw - lower_bound.raw) };
#endif
}

static inline i32 rand_i32(i32 lower_bound, i32 upper_bound)
{
	if (upper_bound <= lower_bound) { return lower_bound; }
	return lower_bound + (i32)((i64)rand() * (i64)(upper_bound - lower_bound) / (i64)RAND_MAX);
}

static inline i64 rand_i64(i64 lower_bound, i64 upper_bound)
{
	if (upper_bound <= lower_bound) { return lower_bound; }
	return lower_bound + (i64)((__int128)rand() * (__int128)(upper_bound - lower_bound) / (__int128)RAND_MAX);
}
