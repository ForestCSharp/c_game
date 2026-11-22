#pragma once

#include <limits.h>
#include "basic_types.h"

#ifndef USE_FIXED_PRECISION
#define USE_FIXED_PRECISION 0
#endif

#if USE_FIXED_PRECISION

// 64-bit signed fixed-point math (Q32.32: 1 sign bit, 31 integer bits, 32 fractional bits)
// All arithmetic and transcendental functions are hand-rolled using integer math only.

#define FIXED_TOTAL_BITS 64
#define FIXED_FRAC_BITS  32
#define FIXED_INT_BITS   (FIXED_TOTAL_BITS - FIXED_FRAC_BITS)

#define REAL_ONE_RAW    ((i64)1 << FIXED_FRAC_BITS)
#define FIXED_HALF_RAW   ((i64)1 << (FIXED_FRAC_BITS - 1))
#define FIXED_FRAC_MASK  (REAL_ONE_RAW - 1)

typedef struct real
{
	i64 raw;
} real;

declare_optional_type(real);

// Compile-time constant constructors (evaluated at compile time to 64-bit integer immediates)
#define REAL_RAW(r)        ((real){ .raw = (i64)(r) })
#define REAL_INT(n)        ((real){ .raw = ((i64)(n) * REAL_ONE_RAW) })
#define REAL_RATIO(n, d)   ((real){ .raw = (i64)((((__int128)(n)) * REAL_ONE_RAW) / (__int128)(d)) })
#define REAL_CONST(x)      { .raw = (i64)((double)(x) * (double)REAL_ONE_RAW + ((double)(x) >= 0.0 ? 0.5 : -0.5)) }
#define REAL(x)            ((real)REAL_CONST(x))

static const real REAL_ZERO     = { .raw = 0 };
static const real REAL_ONE      = { .raw = REAL_ONE_RAW };
static const real REAL_TWO      = { .raw = REAL_ONE_RAW * 2 };
static const real REAL_HALF     = { .raw = FIXED_HALF_RAW };
static const real REAL_NEG_ONE  = { .raw = -REAL_ONE_RAW };
static const real REAL_MAX      = { .raw = INT64_MAX };
static const real REAL_MIN      = { .raw = INT64_MIN + 1 };
static const real REAL_EPSILON  = { .raw = 1 };

// High-precision constants
static const real REAL_PI          = { .raw = 13493037705LL }; // 3.14159265358979323846 * 2^32
static const real REAL_TWO_PI      = { .raw = 26986075409LL }; // 6.28318530717958647692 * 2^32
static const real REAL_HALF_PI     = { .raw =  6746518852LL }; // 1.57079632679489661923 * 2^32
static const real REAL_QUARTER_PI  = { .raw =  3373259426LL }; // 0.78539816339744830962 * 2^32
static const real REAL_DEG_TO_RAD  = { .raw =    74961321LL }; // (PI / 180) * 2^32
static const real REAL_RAD_TO_DEG  = { .raw = 246083499208LL }; // (180 / PI) * 2^32

// ---- Integer Conversions ---- //

static inline real real_from_i32(i32 v)
{
	return (real){ .raw = (i64)v * REAL_ONE_RAW };
}

static inline real real_from_u32(u32 v)
{
	return (real){ .raw = (i64)v * REAL_ONE_RAW };
}

static inline real real_from_i64(i64 v)
{
	return (real){ .raw = v * REAL_ONE_RAW };
}

static inline real real_from_u64(u64 v)
{
	return (real){ .raw = (i64)(v * (u64)REAL_ONE_RAW) };
}

static inline real real_from_ratio(i64 num, i64 den)
{
	assert(den != 0);
	__int128 scaled = (__int128)num * REAL_ONE_RAW;
	__int128 abs_den = den >= 0 ? (__int128)den : -(__int128)den;
	if ((num >= 0) == (den >= 0))
	{
		scaled += abs_den >> 1;
	}
	else
	{
		scaled -= abs_den >> 1;
	}
	return (real){ .raw = (i64)(scaled / (__int128)den) };
}

// Truncating toward zero (matches C float-to-int cast)
static inline i32 real_to_i32(real a)
{
	if (a.raw >= 0)
	{
		return (i32)(a.raw >> FIXED_FRAC_BITS);
	}
	return (i32)(-(((-a.raw) >> FIXED_FRAC_BITS)));
}

static inline u32 real_to_u32(real a)
{
	return (u32)(a.raw >> FIXED_FRAC_BITS);
}

static inline i64 real_to_i64(real a)
{
	if (a.raw >= 0)
	{
		return a.raw >> FIXED_FRAC_BITS;
	}
	return -(((-a.raw) >> FIXED_FRAC_BITS));
}

// ---- Boundary Conversions (GPU / File I/O / OS / Formatting ONLY) ---- //

static inline real real_from_f32(f32 v)
{
	double scaled = (double)v * (double)REAL_ONE_RAW;
	if (scaled >= (double)INT64_MAX) { return REAL_MAX; }
	if (scaled <= (double)(INT64_MIN + 1)) { return REAL_MIN; }
	return (real){ .raw = (i64)(scaled >= 0.0 ? scaled + 0.5 : scaled - 0.5) };
}

static inline real real_from_f64(f64 v)
{
	double scaled = v * (double)REAL_ONE_RAW;
	if (scaled >= (double)INT64_MAX) { return REAL_MAX; }
	if (scaled <= (double)(INT64_MIN + 1)) { return REAL_MIN; }
	return (real){ .raw = (i64)(scaled >= 0.0 ? scaled + 0.5 : scaled - 0.5) };
}

static inline f32 real_to_f32(real a)
{
	return (f32)((double)a.raw * (1.0 / (double)REAL_ONE_RAW));
}

static inline f64 real_to_f64(real a)
{
	return (f64)a.raw * (1.0 / (f64)REAL_ONE_RAW);
}

// ---- Comparisons ---- //

static inline bool real_eq(real a, real b) { return a.raw == b.raw; }
static inline bool real_ne(real a, real b) { return a.raw != b.raw; }
static inline bool real_lt(real a, real b) { return a.raw <  b.raw; }
static inline bool real_le(real a, real b) { return a.raw <= b.raw; }
static inline bool real_gt(real a, real b) { return a.raw >  b.raw; }
static inline bool real_ge(real a, real b) { return a.raw >= b.raw; }

static inline bool real_is_zero(real a) { return a.raw == 0; }
static inline bool real_is_pos(real a)  { return a.raw > 0; }
static inline bool real_is_neg(real a)  { return a.raw < 0; }

// ---- Basic Arithmetic ---- //

static inline real real_add(real a, real b)
{
	return (real){ .raw = a.raw + b.raw };
}

static inline real real_sub(real a, real b)
{
	return (real){ .raw = a.raw - b.raw };
}

static inline real real_neg(real a)
{
	return (real){ .raw = -a.raw };
}

static inline real real_abs(real a)
{
	return (real){ .raw = a.raw < 0 ? -a.raw : a.raw };
}

static inline real real_min(real a, real b)
{
	return a.raw < b.raw ? a : b;
}

static inline real real_max(real a, real b)
{
	return a.raw > b.raw ? a : b;
}

static inline real real_clamp(real v, real lo, real hi)
{
	if (v.raw < lo.raw) { return lo; }
	if (v.raw > hi.raw) { return hi; }
	return v;
}

static inline real real_copysign(real mag, real sgn)
{
	i64 abs_mag = mag.raw < 0 ? -mag.raw : mag.raw;
	return (real){ .raw = sgn.raw < 0 ? -abs_mag : abs_mag };
}

static inline real real_mul(real a, real b)
{
	__int128 prod = (__int128)a.raw * (__int128)b.raw;
	return (real){ .raw = (i64)((prod + ((__int128)1 << (FIXED_FRAC_BITS - 1))) >> FIXED_FRAC_BITS) };
}

static inline real real_div(real a, real b)
{
	assert(b.raw != 0);
	bool neg = (a.raw < 0) != (b.raw < 0);
	u64 ua = (u64)(a.raw < 0 ? -a.raw : a.raw);
	u64 ub = (u64)(b.raw < 0 ? -b.raw : b.raw);
	u64 q;
	if (ua < ((u64)1 << 31))
	{
		// Single 64-bit hardware division
		q = ((ua << FIXED_FRAC_BITS) + (ub >> 1)) / ub;
	}
	else if (ub < ((u64)1 << 47))
	{
		// Exact 128/64 division via three 64-bit hardware divisions (avoids __udivti3)
		u64 q0 = ua / ub;
		u64 r0 = (ua - q0 * ub) << 16;
		u64 q1 = r0 / ub;
		u64 r1 = ((r0 - q1 * ub) << 16) + (ub >> 1);
		u64 q2 = r1 / ub;
		q = (q0 << 32) + (q1 << 16) + q2;
	}
	else
	{
		unsigned __int128 num = ((unsigned __int128)ua << FIXED_FRAC_BITS) + (ub >> 1);
		q = (u64)(num / ub);
	}
	return (real){ .raw = neg ? -(i64)q : (i64)q };
}

static inline real real_mul_div(real a, real b, real c)
{
	assert(c.raw != 0);
	__int128 prod = (__int128)a.raw * (__int128)b.raw;
	__int128 abs_c = c.raw >= 0 ? (__int128)c.raw : -(__int128)c.raw;
	if ((prod >= 0) == (c.raw >= 0))
	{
		prod += abs_c >> 1;
	}
	else
	{
		prod -= abs_c >> 1;
	}
	return (real){ .raw = (i64)(prod / (__int128)c.raw) };
}

static inline real real_mul_i32(real a, i32 b)
{
	return (real){ .raw = a.raw * (i64)b };
}

static inline real real_div_i32(real a, i32 b)
{
	assert(b != 0);
	return (real){ .raw = a.raw / (i64)b };
}

static inline real real_half(real a)
{
	return (real){ .raw = a.raw >> 1 };
}

static inline real real_double(real a)
{
	return (real){ .raw = a.raw * 2 };
}

static inline real real_sq(real a)
{
	return real_mul(a, a);
}

static inline real real_inv(real a)
{
	return real_div(REAL_ONE, a);
}

// ---- Rounding & Modulo ---- //

static inline real real_floor(real a)
{
	return (real){ .raw = a.raw & ~FIXED_FRAC_MASK };
}

static inline real real_ceil(real a)
{
	return (real){ .raw = (a.raw + FIXED_FRAC_MASK) & ~FIXED_FRAC_MASK };
}

static inline real real_trunc(real a)
{
	return a.raw >= 0 ? real_floor(a) : real_ceil(a);
}

static inline real real_round(real a)
{
	if (a.raw >= 0)
	{
		return real_floor(real_add(a, REAL_HALF));
	}
	return real_neg(real_floor(real_add(real_neg(a), REAL_HALF)));
}

static inline real real_frac(real a)
{
	return real_sub(a, real_trunc(a));
}

static inline real real_fmod(real a, real b)
{
	assert(b.raw != 0);
	return (real){ .raw = a.raw % b.raw };
}

// IEEE-style remainder: returns a - round(a / b) * b in [-|b|/2, |b|/2]
static inline real real_remainder(real a, real b)
{
	assert(b.raw != 0);
	i64 r = a.raw % b.raw;
	i64 abs_b = b.raw < 0 ? -b.raw : b.raw;
	i64 half_b = abs_b >> 1;
	if (r > half_b)
	{
		r -= abs_b;
	}
	else if (r < -half_b)
	{
		r += abs_b;
	}
	return (real){ .raw = r };
}

// ---- Exact 128-bit Integer Square Root & Hypot ---- //

static inline u64 real_isqrt64_floor(u64 n)
{
	if (n == 0) { return 0; }
	int bit = 63 - __builtin_clzll(n);
	u64 x = (u64)1 << ((bit >> 1) + 1);
	for (;;)
	{
		u64 y = (x + n / x) >> 1;
		if (y >= x) { break; }
		x = y;
	}
	return x;
}

static inline u64 real_isqrt128(unsigned __int128 n)
{
	if (n == 0) { return 0; }

	u64 hi = (u64)(n >> 64);
	if (hi == 0)
	{
		u64 n64 = (u64)n;
		u64 x = real_isqrt64_floor(n64);
		if (n64 - x * x > x) { x += 1; }
		return x;
	}

	// Shift n right by 2*k so the top 63-64 bits fit in u64, compute top 32 bits of root
	// using 64-bit hardware division, then refine to 64 bits with one 64-bit hardware division.
	int bit = 127 - __builtin_clzll(hi);
	int k = (bit - 62) >> 1; // 1 <= k <= 32
	u64 n_hi = (u64)(n >> (2 * k));
	u64 r = real_isqrt64_floor(n_hi); // 2^31 <= r <= 2^32 - 1
	u64 x = r << k;

	unsigned __int128 rem = n - (unsigned __int128)x * x;
	u64 delta = (u64)(rem >> (k + 1)) / r;
	if (delta > UINT64_MAX - x) { x = UINT64_MAX; }
	else { x += delta; }

	while ((unsigned __int128)x * x > n) { --x; }
	while (x < UINT64_MAX && (n - (unsigned __int128)x * x) > ((unsigned __int128)x << 1)) { ++x; }

	// Round to nearest integer: (x + 0.5)^2 = x^2 + x + 0.25 -> round up iff n - x^2 > x
	if (x < UINT64_MAX && (n - (unsigned __int128)x * x) > x)
	{
		x += 1;
	}
	return x;
}

static inline real real_sqrt(real a)
{
	if (a.raw <= 0) { return REAL_ZERO; }
	unsigned __int128 scaled = ((unsigned __int128)(u64)a.raw) << FIXED_FRAC_BITS;
	return (real){ .raw = (i64)real_isqrt128(scaled) };
}

static inline real real_hypot(real a, real b)
{
	u64 ax = (u64)(a.raw < 0 ? -a.raw : a.raw);
	u64 by = (u64)(b.raw < 0 ? -b.raw : b.raw);
	// Guard against 128-bit overflow when |a| or |b| >= 2^30 (raw >= 2^62)
	if ((ax | by) >= ((u64)1 << 62))
	{
		unsigned __int128 s = ((unsigned __int128)(ax >> 1) * (ax >> 1)) +
		                      ((unsigned __int128)(by >> 1) * (by >> 1));
		return (real){ .raw = (i64)(real_isqrt128(s) << 1) };
	}
	unsigned __int128 s = (unsigned __int128)ax * ax + (unsigned __int128)by * by;
	return (real){ .raw = (i64)real_isqrt128(s) };
}

// ---- Hand-Rolled Fixed-Point Trigonometry (Q2.62 internal precision) ---- //

static inline i64 real_q62_mul(i64 a, i64 b)
{
	__int128 p = (__int128)a * (__int128)b;
	return (i64)(p >> 62);
}

static inline i64 real_q62_div(i64 a, i64 b)
{
	__int128 num = ((__int128)a) << 62;
	return (i64)(num / (__int128)b);
}

static inline real real_q62_to_real(i64 v)
{
	const int shift = 62 - FIXED_FRAC_BITS; // 30
	if (v >= 0)
	{
		return (real){ .raw = (v + ((i64)1 << (shift - 1))) >> shift };
	}
	return (real){ .raw = -((-v + ((i64)1 << (shift - 1))) >> shift) };
}

// Evaluate sin(r) and cos(r) for |r| <= pi/4 in Q2.62
static inline i64 real_sin_poly_q62(i64 r)
{
	// sin(r) = r * (1 - r^2/3! + r^4/5! - r^6/7! + r^8/9! - r^10/11! + r^12/13!)
	// Coefficients in Q2.62: round(2^62 / k!)
	const i64 c1  =  4611686018427387904LL; // 1/1!
	const i64 c3  =   768614336404564651LL; // 1/3!
	const i64 c5  =    38430716820228233LL; // 1/5!
	const i64 c7  =      915017067148291LL; // 1/7!
	const i64 c9  =       12708570377060LL; // 1/9!
	const i64 c11 =         115532457973LL; // 1/11!
	const i64 c13 =            740592679LL; // 1/13!

	i64 r2 = real_q62_mul(r, r);
	i64 p = c13;
	p = c11 - real_q62_mul(r2, p);
	p = c9  - real_q62_mul(r2, p);
	p = c7  - real_q62_mul(r2, p);
	p = c5  - real_q62_mul(r2, p);
	p = c3  - real_q62_mul(r2, p);
	p = c1  - real_q62_mul(r2, p);
	return real_q62_mul(r, p);
}

static inline i64 real_cos_poly_q62(i64 r)
{
	// cos(r) = 1 - r^2/2! + r^4/4! - r^6/6! + r^8/8! - r^10/10! + r^12/12!
	const i64 c0  =  4611686018427387904LL; // 1/0!
	const i64 c2  =  2305843009213693952LL; // 1/2!
	const i64 c4  =   192153584101141163LL; // 1/4!
	const i64 c6  =     6405119470038039LL; // 1/6!
	const i64 c8  =      114377133393536LL; // 1/8!
	const i64 c10 =        1270857037706LL; // 1/10!
	const i64 c12 =           9627704831LL; // 1/12!

	i64 r2 = real_q62_mul(r, r);
	i64 p = c12;
	p = c10 - real_q62_mul(r2, p);
	p = c8  - real_q62_mul(r2, p);
	p = c6  - real_q62_mul(r2, p);
	p = c4  - real_q62_mul(r2, p);
	p = c2  - real_q62_mul(r2, p);
	p = c0  - real_q62_mul(r2, p);
	return p;
}

static inline void real_sincos(real x, real* out_sin, real* out_cos)
{
	// Range reduction: q = round(x / (pi/2)), r = x - q * (pi/2) in [-pi/4, pi/4]
	const i64 HALF_PI_Q62     = 7244019458077122842LL; // (pi/2) * 2^62
	const i64 INV_HALF_PI_Q62 = 2935890503282001226LL; // (2/pi) * 2^62

	// x.raw (scale 2^32) * INV_HALF_PI_Q62 (scale 2^62) has scale 2^94
	__int128 prod = (__int128)x.raw * (__int128)INV_HALF_PI_Q62;
	__int128 half = (__int128)1 << 93;
	i64 q = (prod >= 0) ? (i64)((prod + half) >> 94) : -(i64)(((-prod) + half) >> 94);

	__int128 x_q62 = (__int128)x.raw * ((__int128)1 << (62 - FIXED_FRAC_BITS));
	i64 r_q62 = (i64)(x_q62 - (__int128)q * (__int128)HALF_PI_Q62);

	i64 s_q62 = real_sin_poly_q62(r_q62);
	i64 c_q62 = real_cos_poly_q62(r_q62);

	i64 res_s, res_c;
	switch (q & 3)
	{
		case 0:  res_s =  s_q62; res_c =  c_q62; break;
		case 1:  res_s =  c_q62; res_c = -s_q62; break;
		case 2:  res_s = -s_q62; res_c = -c_q62; break;
		default: res_s = -c_q62; res_c =  s_q62; break;
	}

	if (out_sin) { *out_sin = real_q62_to_real(res_s); }
	if (out_cos) { *out_cos = real_q62_to_real(res_c); }
}

static inline real real_sin(real x)
{
	real s;
	real_sincos(x, &s, NULL);
	return s;
}

static inline real real_cos(real x)
{
	real c;
	real_sincos(x, NULL, &c);
	return c;
}

static inline real real_tan(real x)
{
	real s, c;
	real_sincos(x, &s, &c);
	return real_div(s, c);
}

// ---- Hand-Rolled Fixed-Point Inverse Trigonometry ---- //

static inline real real_atan(real x)
{
	if (x.raw == 0) { return REAL_ZERO; }

	bool neg = x.raw < 0;
	u64 ax = (u64)(neg ? -x.raw : x.raw);

	const i64 ONE_Q62       = 4611686018427387904LL; // 1.0 * 2^62
	const i64 HALF_PI_Q62   = 7244019458077122842LL; // (pi/2) * 2^62
	const i64 SIXTH_PI_Q62  = 2414673152692374281LL; // (pi/6) * 2^62
	const i64 SQRT3_Q62     = 7987674492471257088LL; // sqrt(3) * 2^62
	const i64 TAN_PI_12_Q62 = 1235697544383518720LL; // (2 - sqrt(3)) * 2^62

	// Step 1: reduce to [0, 1] using atan(x) = pi/2 - atan(1/x)
	bool recip = false;
	i64 u;
	if (ax > (u64)REAL_ONE_RAW)
	{
		recip = true;
		// (1.0 / x) in Q2.62 = 2^(62 + 32) / ax = 2^94 / ax
		u = (i64)((((unsigned __int128)1 << (62 + FIXED_FRAC_BITS)) + (ax >> 1)) / ax);
	}
	else
	{
		u = (i64)(ax << (62 - FIXED_FRAC_BITS));
	}

	// Step 2: reduce [0, 1] to [-tan(pi/12), tan(pi/12)] using:
	// atan(u) = pi/6 + atan((u*sqrt(3) - 1) / (sqrt(3) + u))
	bool shifted = false;
	if (u > TAN_PI_12_Q62)
	{
		shifted = true;
		// Note: u*sqrt(3) can exceed 2^62 slightly (up to 1.732 * 2^62 < 2^63), fits in i64
		__int128 num = ((__int128)u * (__int128)SQRT3_Q62 >> 62) - (__int128)ONE_Q62;
		__int128 den = (__int128)SQRT3_Q62 + (__int128)u;
		u = (i64)((num << 62) / den);
	}

	// Step 3: Taylor series atan(u) = u * (1 - u^2/3 + u^4/5 - ... + u^16/17)
	// For |u| <= 0.268, |u^19/19| < 8e-13 (well below Q32.32 ULP)
	const i64 a1  = 4611686018427387904LL; // 1/1
	const i64 a3  = 1537228672809129301LL; // 1/3
	const i64 a5  =  922337203685477581LL; // 1/5
	const i64 a7  =  658812288346769701LL; // 1/7
	const i64 a9  =  512409557603043100LL; // 1/9
	const i64 a11 =  419244183493398900LL; // 1/11
	const i64 a13 =  354745078340568300LL; // 1/13
	const i64 a15 =  307445734561825860LL; // 1/15
	const i64 a17 =  271275648142787524LL; // 1/17

	i64 u2 = real_q62_mul(u, u);
	i64 p = a17;
	p = a15 - real_q62_mul(u2, p);
	p = a13 - real_q62_mul(u2, p);
	p = a11 - real_q62_mul(u2, p);
	p = a9  - real_q62_mul(u2, p);
	p = a7  - real_q62_mul(u2, p);
	p = a5  - real_q62_mul(u2, p);
	p = a3  - real_q62_mul(u2, p);
	p = a1  - real_q62_mul(u2, p);
	i64 res = real_q62_mul(u, p);

	if (shifted) { res += SIXTH_PI_Q62; }
	if (recip)   { res = HALF_PI_Q62 - res; }
	if (neg)     { res = -res; }

	return real_q62_to_real(res);
}

static inline real real_atan2(real y, real x)
{
	if (x.raw == 0)
	{
		if (y.raw > 0) { return REAL_HALF_PI; }
		if (y.raw < 0) { return real_neg(REAL_HALF_PI); }
		return REAL_ZERO;
	}
	if (y.raw == 0)
	{
		return x.raw > 0 ? REAL_ZERO : REAL_PI;
	}

	u64 ax = (u64)(x.raw < 0 ? -x.raw : x.raw);
	u64 ay = (u64)(y.raw < 0 ? -y.raw : y.raw);

	real angle;
	if (ay <= ax)
	{
		// |y/x| <= 1, no overflow in fixed_div
		real ratio = (real){ .raw = (i64)((((unsigned __int128)ay << FIXED_FRAC_BITS) + (ax >> 1)) / ax) };
		angle = real_atan(ratio);
	}
	else
	{
		real ratio = (real){ .raw = (i64)((((unsigned __int128)ax << FIXED_FRAC_BITS) + (ay >> 1)) / ay) };
		angle = real_sub(REAL_HALF_PI, real_atan(ratio));
	}

	if (x.raw < 0)
	{
		angle = real_sub(REAL_PI, angle);
	}
	if (y.raw < 0)
	{
		angle = real_neg(angle);
	}
	return angle;
}

static inline real real_asin(real x)
{
	x = real_clamp(x, REAL_NEG_ONE, REAL_ONE);
	real one_minus_x2 = real_sub(REAL_ONE, real_mul(x, x));
	if (one_minus_x2.raw < 0) { one_minus_x2 = REAL_ZERO; }
	return real_atan2(x, real_sqrt(one_minus_x2));
}

static inline real real_acos(real x)
{
	x = real_clamp(x, REAL_NEG_ONE, REAL_ONE);
	real one_minus_x2 = real_sub(REAL_ONE, real_mul(x, x));
	if (one_minus_x2.raw < 0) { one_minus_x2 = REAL_ZERO; }
	return real_atan2(real_sqrt(one_minus_x2), x);
}

#else // !USE_FIXED_PRECISION: fallback to standard 32-bit IEEE float + <math.h>

#include <math.h>
#include <float.h>

#define REAL_ONE_RAW 1.0f

typedef struct real
{
	f32 raw;
} real;

declare_optional_type(real);

#define REAL_RAW(r)        ((real){ .raw = (f32)(r) })
#define REAL_INT(n)        ((real){ .raw = (f32)(n) })
#define REAL_RATIO(n, d)   ((real){ .raw = (f32)(n) / (f32)(d) })
#define REAL_CONST(x)      { .raw = (f32)(x) }
#define REAL(x)            ((real){ .raw = (f32)(x) })

static const real REAL_ZERO     = { .raw = 0.0f };
static const real REAL_ONE      = { .raw = 1.0f };
static const real REAL_TWO      = { .raw = 2.0f };
static const real REAL_HALF     = { .raw = 0.5f };
static const real REAL_NEG_ONE  = { .raw = -1.0f };
static const real REAL_MAX      = { .raw = FLT_MAX };
static const real REAL_MIN      = { .raw = -FLT_MAX };
static const real REAL_EPSILON  = { .raw = FLT_EPSILON };

static const real REAL_PI          = { .raw = 3.14159265358979323846f };
static const real REAL_TWO_PI      = { .raw = 6.28318530717958647692f };
static const real REAL_HALF_PI     = { .raw = 1.57079632679489661923f };
static const real REAL_QUARTER_PI  = { .raw = 0.78539816339744830962f };
static const real REAL_DEG_TO_RAD  = { .raw = 0.01745329251994329577f };
static const real REAL_RAD_TO_DEG  = { .raw = 57.2957795130823208768f };

// ---- Conversions ---- //

static inline real real_from_i32(i32 v)             { return (real){ .raw = (f32)v }; }
static inline real real_from_u32(u32 v)             { return (real){ .raw = (f32)v }; }
static inline real real_from_i64(i64 v)             { return (real){ .raw = (f32)v }; }
static inline real real_from_u64(u64 v)             { return (real){ .raw = (f32)v }; }
static inline real real_from_ratio(i64 num, i64 den){ assert(den != 0); return (real){ .raw = (f32)((f64)num / (f64)den) }; }
static inline i32   real_to_i32(real v)             { return (i32)v.raw; }
static inline u32   real_to_u32(real v)             { return v.raw <= 0.0f ? 0u : (u32)v.raw; }
static inline i64   real_to_i64(real v)             { return (i64)v.raw; }
static inline i32   real_to_i32_round(real v)       { return (i32)roundf(v.raw); }
static inline real real_from_f32(f32 v)             { return (real){ .raw = v }; }
static inline real real_from_f64(f64 v)             { return (real){ .raw = (f32)v }; }
static inline f32   real_to_f32(real v)             { return v.raw; }
static inline f64   real_to_f64(real v)             { return (f64)v.raw; }

// ---- Comparisons ---- //

static inline bool real_eq(real a, real b) { return a.raw == b.raw; }
static inline bool real_ne(real a, real b) { return a.raw != b.raw; }
static inline bool real_lt(real a, real b) { return a.raw <  b.raw; }
static inline bool real_le(real a, real b) { return a.raw <= b.raw; }
static inline bool real_gt(real a, real b) { return a.raw >  b.raw; }
static inline bool real_ge(real a, real b) { return a.raw >= b.raw; }

static inline bool real_is_zero(real a) { return a.raw == 0.0f; }
static inline bool real_is_pos(real a)  { return a.raw > 0.0f; }
static inline bool real_is_neg(real a)  { return a.raw < 0.0f; }

// ---- Basic Arithmetic ---- //

static inline real real_add(real a, real b)            { return (real){ .raw = a.raw + b.raw }; }
static inline real real_sub(real a, real b)            { return (real){ .raw = a.raw - b.raw }; }
static inline real real_neg(real a)                     { return (real){ .raw = -a.raw }; }
static inline real real_abs(real a)                     { return (real){ .raw = fabsf(a.raw) }; }
static inline real real_min(real a, real b)            { return a.raw < b.raw ? a : b; }
static inline real real_max(real a, real b)            { return a.raw > b.raw ? a : b; }
static inline real real_clamp(real v, real lo, real hi)
{
	if (v.raw < lo.raw) { return lo; }
	if (v.raw > hi.raw) { return hi; }
	return v;
}
static inline real real_copysign(real mag, real sgn)   { return (real){ .raw = copysignf(mag.raw, sgn.raw) }; }
static inline real real_mul(real a, real b)            { return (real){ .raw = a.raw * b.raw }; }
static inline real real_div(real a, real b)            { return (real){ .raw = a.raw / b.raw }; }
static inline real real_mul_div(real a, real b, real c) { return (real){ .raw = (a.raw * b.raw) / c.raw }; }
static inline real real_mul_i32(real a, i32 b)          { return (real){ .raw = a.raw * (f32)b }; }
static inline real real_div_i32(real a, i32 b)          { return (real){ .raw = a.raw / (f32)b }; }
static inline real real_half(real a)                    { return (real){ .raw = a.raw * 0.5f }; }
static inline real real_double(real a)                  { return (real){ .raw = a.raw * 2.0f }; }
static inline real real_sq(real a)                      { return (real){ .raw = a.raw * a.raw }; }
static inline real real_inv(real a)                     { return (real){ .raw = 1.0f / a.raw }; }

// ---- Rounding & Modulo ---- //

static inline real real_floor(real a)                   { return (real){ .raw = floorf(a.raw) }; }
static inline real real_ceil(real a)                    { return (real){ .raw = ceilf(a.raw) }; }
static inline real real_trunc(real a)                   { return (real){ .raw = truncf(a.raw) }; }
static inline real real_round(real a)                   { return (real){ .raw = roundf(a.raw) }; }
static inline real real_frac(real a)                    { return (real){ .raw = a.raw - truncf(a.raw) }; }
static inline real real_fmod(real a, real b)           { return (real){ .raw = fmodf(a.raw, b.raw) }; }
static inline real real_remainder(real a, real b)      { return (real){ .raw = remainderf(a.raw, b.raw) }; }

// ---- Transcendentals ---- //

static inline real real_sqrt(real a)                    { return (real){ .raw = a.raw <= 0.0f ? 0.0f : sqrtf(a.raw) }; }
static inline real real_hypot(real a, real b)          { return (real){ .raw = hypotf(a.raw, b.raw) }; }
static inline void  real_sincos(real angle, real* out_sin, real* out_cos)
{
	*out_sin = (real){ .raw = sinf(angle.raw) };
	*out_cos = (real){ .raw = cosf(angle.raw) };
}
static inline real real_sin(real angle)                 { return (real){ .raw = sinf(angle.raw) }; }
static inline real real_cos(real angle)                 { return (real){ .raw = cosf(angle.raw) }; }
static inline real real_tan(real angle)                 { return (real){ .raw = tanf(angle.raw) }; }
static inline real real_atan(real x)                    { return (real){ .raw = atanf(x.raw) }; }
static inline real real_atan2(real y, real x)          { return (real){ .raw = atan2f(y.raw, x.raw) }; }
static inline real real_asin(real x)                    { return (real){ .raw = asinf(real_clamp(x, REAL_NEG_ONE, REAL_ONE).raw) }; }
static inline real real_acos(real x)                    { return (real){ .raw = acosf(real_clamp(x, REAL_NEG_ONE, REAL_ONE).raw) }; }

#endif // USE_FIXED_PRECISION
