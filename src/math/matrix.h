#pragma once

#include "assert.h"
#include "basic_math.h"
#include "basic_types.h"
#include "vec.h"
#include "quat.h"

// ---- Float Matrix Type for Rendering ---- //

typedef struct GpuMat4
{
	union
	{
		GpuVec4 columns[4];
		f32 d[4][4];
	};
} GpuMat4;

// ---- Fixed-Point Mat3 ---- //

typedef struct Mat3
{
	union
	{
		Vec3 columns[3];
		real d[3][3];
	};
} Mat3;

typedef struct GpuMat3
{
	GpuVec3 columns[3];
} GpuMat3;

static inline GpuMat3 gpu_mat3(Mat3 m)
{
	return (GpuMat3){ .columns = {
		gpu_vec3(m.columns[0]), gpu_vec3(m.columns[1]), gpu_vec3(m.columns[2])
	} };
}

static inline GpuVec3 gpu_mat3_mul_vec3(GpuMat3 m, GpuVec3 v)
{
	GpuVec3 result;
	for (i32 row = 0; row < 3; ++row)
	{
		result.v[row] = m.columns[0].v[row] * v.x + m.columns[1].v[row] * v.y + m.columns[2].v[row] * v.z;
	}
	return result;
}

declare_optional_type(Mat3);

static const Mat3 mat3_identity = {
	.d = {
		{ { REAL_ONE_RAW }, { 0 }, { 0 } },
		{ { 0 }, { REAL_ONE_RAW }, { 0 } },
		{ { 0 }, { 0 }, { REAL_ONE_RAW } },
	},
};

static const Mat3 mat3_zero = {
	.d = {
		{ { 0 }, { 0 }, { 0 } },
		{ { 0 }, { 0 }, { 0 } },
		{ { 0 }, { 0 }, { 0 } },
	},
};

static inline void mat3_print(const Mat3 m)
{
	printf("[");
	for (i32 col = 0; col < 3; ++col)
	{
		if (col > 0) printf(" ");
		for (i32 row = 0; row < 3; ++row)
		{
			printf("%f", real_to_f64(m.d[col][row]));
			if (col < 2 || row < 2) printf(", ");
		}
		if (col < 2) printf("\n");
	}
	printf("]\n");
}

static inline Mat3 mat3_mul_mat3(const Mat3 a, const Mat3 b)
{
	Mat3 result = {0};
#if USE_FIXED_PRECISION
	__int128 half = (__int128)1 << (FIXED_FRAC_BITS - 1);
	for (i32 col = 0; col < 3; ++col)
	{
		for (i32 row = 0; row < 3; ++row)
		{
			__int128 sum = 0;
			for (i32 i = 0; i < 3; ++i)
			{
				sum += (__int128)a.d[col][i].raw * b.d[i][row].raw;
			}
			result.d[col][row].raw = (i64)((sum + half) >> FIXED_FRAC_BITS);
		}
	}
#else
	for (i32 col = 0; col < 3; ++col)
	{
		for (i32 row = 0; row < 3; ++row)
		{
			f32 sum = 0.0f;
			for (i32 i = 0; i < 3; ++i)
			{
				sum += a.d[col][i].raw * b.d[i][row].raw;
			}
			result.d[col][row].raw = sum;
		}
	}
#endif
	return result;
}

static inline Mat3 mat3_add_mat3(const Mat3 a, const Mat3 b)
{
	Mat3 result = {0};
	for (i32 col = 0; col < 3; ++col)
	{
		result.columns[col] = vec3_add(a.columns[col], b.columns[col]);
	}
	return result;
}

static inline Vec3 mat3_mul_vec3(const Mat3 m, const Vec3 v)
{
#if USE_FIXED_PRECISION
	__int128 half = (__int128)1 << (FIXED_FRAC_BITS - 1);
	__int128 rx = (__int128)m.d[0][0].raw * v.x.raw + (__int128)m.d[1][0].raw * v.y.raw + (__int128)m.d[2][0].raw * v.z.raw;
	__int128 ry = (__int128)m.d[0][1].raw * v.x.raw + (__int128)m.d[1][1].raw * v.y.raw + (__int128)m.d[2][1].raw * v.z.raw;
	__int128 rz = (__int128)m.d[0][2].raw * v.x.raw + (__int128)m.d[1][2].raw * v.y.raw + (__int128)m.d[2][2].raw * v.z.raw;
	return (Vec3){
		.x = { .raw = (i64)((rx + half) >> FIXED_FRAC_BITS) },
		.y = { .raw = (i64)((ry + half) >> FIXED_FRAC_BITS) },
		.z = { .raw = (i64)((rz + half) >> FIXED_FRAC_BITS) },
	};
#else
	return (Vec3){
		.x = { .raw = m.d[0][0].raw * v.x.raw + m.d[1][0].raw * v.y.raw + m.d[2][0].raw * v.z.raw },
		.y = { .raw = m.d[0][1].raw * v.x.raw + m.d[1][1].raw * v.y.raw + m.d[2][1].raw * v.z.raw },
		.z = { .raw = m.d[0][2].raw * v.x.raw + m.d[1][2].raw * v.y.raw + m.d[2][2].raw * v.z.raw },
	};
#endif
}

static inline Mat3 mat3_mul_real(const Mat3 m, const real f)
{
	Mat3 result = m;
	for (i32 col = 0; col < 3; ++col)
	{
		for (i32 row = 0; row < 3; ++row)
		{
			result.d[col][row] = real_mul(result.d[col][row], f);
		}
	}
	return result;
}

static inline Mat3 mat3_transpose(const Mat3 in_mat)
{
	Mat3 result = {0};
	for (i32 col = 0; col < 3; ++col)
	{
		for (i32 row = 0; row < 3; ++row)
		{
			result.d[col][row] = in_mat.d[row][col];
		}
	}
	return result;
}

static inline real mat3_determinant(const Mat3 m_in)
{
	const real* m = (const real*)m_in.d;
	real t0 = real_sub(real_mul(m[4], m[8]), real_mul(m[5], m[7]));
	real t1 = real_sub(real_mul(m[3], m[8]), real_mul(m[5], m[6]));
	real t2 = real_sub(real_mul(m[3], m[7]), real_mul(m[4], m[6]));
	return real_add(real_sub(real_mul(m[0], t0), real_mul(m[1], t1)), real_mul(m[2], t2));
}

static inline Mat3 mat3_adjoint(const Mat3 m_in)
{
	Mat3 res = {0};
	const real* m = (const real*)m_in.d;
	real* adj = (real*)res.d;

	// Row 0
	adj[0] = real_sub(real_mul(m[4], m[8]), real_mul(m[5], m[7]));
	adj[3] = real_neg(real_sub(real_mul(m[3], m[8]), real_mul(m[5], m[6])));
	adj[6] = real_sub(real_mul(m[3], m[7]), real_mul(m[4], m[6]));

	// Row 1
	adj[1] = real_neg(real_sub(real_mul(m[1], m[8]), real_mul(m[2], m[7])));
	adj[4] = real_sub(real_mul(m[0], m[8]), real_mul(m[2], m[6]));
	adj[7] = real_neg(real_sub(real_mul(m[0], m[7]), real_mul(m[1], m[6])));

	// Row 2
	adj[2] = real_sub(real_mul(m[1], m[5]), real_mul(m[2], m[4]));
	adj[5] = real_neg(real_sub(real_mul(m[0], m[5]), real_mul(m[2], m[3])));
	adj[8] = real_sub(real_mul(m[0], m[4]), real_mul(m[1], m[3]));

	return res;
}

static inline optional(Mat3) mat3_inverse(Mat3 in_mat)
{
	optional(Mat3) out_matrix = {0};

	const real determinant = mat3_determinant(in_mat);
	if (determinant.raw != 0)
	{
		Mat3 adj = mat3_adjoint(in_mat);
		Mat3 result = {0};
		for (i32 col = 0; col < 3; ++col)
		{
			for (i32 row = 0; row < 3; ++row)
			{
				result.d[col][row] = real_div(adj.d[col][row], determinant);
			}
		}
		optional_set(out_matrix, result);
	}

	return out_matrix;
}

static inline real mat3_minor(const Mat3 m, i32 row, i32 col)
{
	Mat3 sub = {0};
	i32 sub_row = 0;
	for (i32 i = 0; i < 3; ++i)
	{
		if (i == row) { continue; }
		i32 sub_col = 0;
		for (i32 j = 0; j < 3; ++j)
		{
			if (j == col) { continue; }
			sub.d[sub_row][sub_col] = m.d[i][j];
			sub_col++;
		}
		sub_row++;
	}
	return real_sub(real_mul(sub.d[0][0], sub.d[1][1]), real_mul(sub.d[0][1], sub.d[1][0]));
}

static inline real mat3_cofactor(const Mat3 m, i32 row, i32 col)
{
	real minor = mat3_minor(m, row, col);
	return ((row + col) % 2 == 0) ? minor : real_neg(minor);
}

static inline bool mat3_nearly_equal(const Mat3 a, const Mat3 b)
{
	for (i32 column_idx = 0; column_idx < 3; ++column_idx)
	{
		if (!vec3_nearly_equal(a.columns[column_idx], b.columns[column_idx]))
		{
			return false;
		}
	}
	return true;
}

static inline Mat3 mat3_lerp(real t, const Mat3 a, const Mat3 b)
{
	t = real_clamp(t, REAL_ZERO, REAL_ONE);
	Mat3 result = {0};
	for (i32 col = 0; col < 3; ++col)
	{
		result.columns[col] = vec3_lerp(t, a.columns[col], b.columns[col]);
	}
	return result;
}

// ---- Fixed-Point Mat4 ---- //

typedef struct Mat4
{
	union
	{
		Vec4 columns[4];
		real d[4][4];
	};
} Mat4;

declare_optional_type(Mat4);

static const Mat4 mat4_identity = {
	.d = {
		{ { REAL_ONE_RAW }, { 0 }, { 0 }, { 0 } },
		{ { 0 }, { REAL_ONE_RAW }, { 0 }, { 0 } },
		{ { 0 }, { 0 }, { REAL_ONE_RAW }, { 0 } },
		{ { 0 }, { 0 }, { 0 }, { REAL_ONE_RAW } },
	},
};

static const Mat4 mat4_zero = {
	.d = {
		{ { 0 }, { 0 }, { 0 }, { 0 } },
		{ { 0 }, { 0 }, { 0 }, { 0 } },
		{ { 0 }, { 0 }, { 0 }, { 0 } },
		{ { 0 }, { 0 }, { 0 }, { 0 } },
	},
};

static inline GpuMat4 gpu_mat4(const Mat4 m)
{
	GpuMat4 out;
	for (i32 col = 0; col < 4; ++col)
	{
		for (i32 row = 0; row < 4; ++row)
		{
			out.d[col][row] = real_to_f32(m.d[col][row]);
		}
	}
	return out;
}

static inline Mat4 mat4_from_gpu(const GpuMat4 m)
{
	Mat4 out;
	for (i32 col = 0; col < 4; ++col)
	{
		for (i32 row = 0; row < 4; ++row)
		{
			out.d[col][row] = real_from_f32(m.d[col][row]);
		}
	}
	return out;
}

static inline void mat4_print(const Mat4 m)
{
	printf("[");
	for (i32 col = 0; col < 4; ++col)
	{
		if (col > 0) { printf(" "); }
		for (i32 row = 0; row < 4; ++row)
		{
			printf("%f", real_to_f64(m.d[col][row]));
			if (row < 3 || col < 3) { printf(", "); }
		}
		if (col < 3) { printf("\n"); }
	}
	printf("]\n");
}

static inline Mat4 mat4_mul_mat4(const Mat4 a, const Mat4 b)
{
	Mat4 result = {0};
#if USE_FIXED_PRECISION
	__int128 half = (__int128)1 << (FIXED_FRAC_BITS - 1);
	for (i32 col = 0; col < 4; ++col)
	{
		for (i32 row = 0; row < 4; ++row)
		{
			__int128 sum = 0;
			for (i32 i = 0; i < 4; ++i)
			{
				sum += (__int128)a.d[col][i].raw * b.d[i][row].raw;
			}
			result.d[col][row].raw = (i64)((sum + half) >> FIXED_FRAC_BITS);
		}
	}
#else
	for (i32 col = 0; col < 4; ++col)
	{
		for (i32 row = 0; row < 4; ++row)
		{
			f32 sum = 0.0f;
			for (i32 i = 0; i < 4; ++i)
			{
				sum += a.d[col][i].raw * b.d[i][row].raw;
			}
			result.d[col][row].raw = sum;
		}
	}
#endif
	return result;
}

static inline Vec4 mat4_mul_vec4(const Mat4 m, const Vec4 v)
{
#if USE_FIXED_PRECISION
	__int128 half = (__int128)1 << (FIXED_FRAC_BITS - 1);
	__int128 rx = (__int128)m.d[0][0].raw * v.x.raw + (__int128)m.d[1][0].raw * v.y.raw
	            + (__int128)m.d[2][0].raw * v.z.raw + (__int128)m.d[3][0].raw * v.w.raw;
	__int128 ry = (__int128)m.d[0][1].raw * v.x.raw + (__int128)m.d[1][1].raw * v.y.raw
	            + (__int128)m.d[2][1].raw * v.z.raw + (__int128)m.d[3][1].raw * v.w.raw;
	__int128 rz = (__int128)m.d[0][2].raw * v.x.raw + (__int128)m.d[1][2].raw * v.y.raw
	            + (__int128)m.d[2][2].raw * v.z.raw + (__int128)m.d[3][2].raw * v.w.raw;
	__int128 rw = (__int128)m.d[0][3].raw * v.x.raw + (__int128)m.d[1][3].raw * v.y.raw
	            + (__int128)m.d[2][3].raw * v.z.raw + (__int128)m.d[3][3].raw * v.w.raw;
	return (Vec4){
		.x = { .raw = (i64)((rx + half) >> FIXED_FRAC_BITS) },
		.y = { .raw = (i64)((ry + half) >> FIXED_FRAC_BITS) },
		.z = { .raw = (i64)((rz + half) >> FIXED_FRAC_BITS) },
		.w = { .raw = (i64)((rw + half) >> FIXED_FRAC_BITS) },
	};
#else
	return (Vec4){
		.x = { .raw = m.d[0][0].raw * v.x.raw + m.d[1][0].raw * v.y.raw + m.d[2][0].raw * v.z.raw + m.d[3][0].raw * v.w.raw },
		.y = { .raw = m.d[0][1].raw * v.x.raw + m.d[1][1].raw * v.y.raw + m.d[2][1].raw * v.z.raw + m.d[3][1].raw * v.w.raw },
		.z = { .raw = m.d[0][2].raw * v.x.raw + m.d[1][2].raw * v.y.raw + m.d[2][2].raw * v.z.raw + m.d[3][2].raw * v.w.raw },
		.w = { .raw = m.d[0][3].raw * v.x.raw + m.d[1][3].raw * v.y.raw + m.d[2][3].raw * v.z.raw + m.d[3][3].raw * v.w.raw },
	};
#endif
}

static inline Mat4 mat4_mul_real(const Mat4 m, const real f)
{
	Mat4 result = m;
	for (i32 col = 0; col < 4; ++col)
	{
		for (i32 row = 0; row < 4; ++row)
		{
			result.d[col][row] = real_mul(result.d[col][row], f);
		}
	}
	return result;
}

static inline Mat4 mat4_transpose(const Mat4 in_mat)
{
	Mat4 result = {0};
	for (i32 col = 0; col < 4; ++col)
	{
		for (i32 row = 0; row < 4; ++row)
		{
			result.d[col][row] = in_mat.d[row][col];
		}
	}
	return result;
}

static inline Mat4 mat4_translation(const Vec3 position)
{
	Mat4 result = mat4_identity;
	result.d[3][0] = position.x;
	result.d[3][1] = position.y;
	result.d[3][2] = position.z;
	return result;
}

static inline Mat4 mat4_scale(const Vec3 scale)
{
	Mat4 result = mat4_identity;
	result.d[0][0] = scale.x;
	result.d[1][1] = scale.y;
	result.d[2][2] = scale.z;
	return result;
}

static inline Mat4 mat4_from_axes(const Vec3 in_forward, const Vec3 in_up)
{
	const Vec3 right = vec3_normalize(vec3_cross(in_forward, in_up));
	const Vec3 forward = vec3_normalize(vec3_cross(in_up, right));
	const Vec3 up = vec3_normalize(vec3_cross(right, forward));

	return (Mat4){
		.d = {
			{ right.x,              right.y,              right.z,              REAL_ZERO },
			{ up.x,                 up.y,                 up.z,                 REAL_ZERO },
			{ real_neg(forward.x), real_neg(forward.y), real_neg(forward.z), REAL_ZERO },
			{ REAL_ZERO,           REAL_ZERO,           REAL_ZERO,           REAL_ONE  },
		},
	};
}

static inline Mat4 mat4_look_at(const Vec3 from, const Vec3 to, const Vec3 in_up)
{
	const Vec3 f = vec3_normalize(vec3_sub(to, from));
	const Vec3 s = vec3_normalize(vec3_cross(f, in_up));
	const Vec3 u = vec3_cross(s, f);

	return (Mat4){
		.d = {
			{ s.x,                         u.x,                         real_neg(f.x),    REAL_ZERO },
			{ s.y,                         u.y,                         real_neg(f.y),    REAL_ZERO },
			{ s.z,                         u.z,                         real_neg(f.z),    REAL_ZERO },
			{ real_neg(vec3_dot(s, from)), real_neg(vec3_dot(u, from)), vec3_dot(f, from), REAL_ONE  },
		},
	};
}

static inline GpuMat4 gpu_mat4_perspective(f32 fov_degrees, f32 aspect_ratio, f32 near_plane, f32 far_plane)
{
	const f32 half_fov = fov_degrees * (3.14159265358979323846f / 360.0f);
	const f32 y_scale = 1.0f / tanf(half_fov);
	const f32 depth = near_plane - far_plane;
	return (GpuMat4){ .d = {
		{ y_scale / aspect_ratio, 0, 0, 0 },
		{ 0, y_scale, 0, 0 },
		{ 0, 0, (far_plane + near_plane) / depth, -1 },
		{ 0, 0, 2.0f * far_plane * near_plane / depth, 0 },
	} };
}

static inline Vec3 mat4_get_translation(const Mat4 in_mat)
{
	return vec3_new(in_mat.d[3][0], in_mat.d[3][1], in_mat.d[3][2]);
}

static inline real mat4_mul3(real a, real b, real c)
{
	return real_mul(real_mul(a, b), c);
}

static inline real mat4_cofactor_term(
	real a0, real b0, real c0,
	real a1, real b1, real c1,
	real a2, real b2, real c2,
	real a3, real b3, real c3,
	real a4, real b4, real c4,
	real a5, real b5, real c5)
{
	real r = mat4_mul3(a0, b0, c0);
	r = real_sub(r, mat4_mul3(a1, b1, c1));
	r = real_sub(r, mat4_mul3(a2, b2, c2));
	r = real_add(r, mat4_mul3(a3, b3, c3));
	r = real_add(r, mat4_mul3(a4, b4, c4));
	r = real_sub(r, mat4_mul3(a5, b5, c5));
	return r;
}

static inline real mat4_determinant(const Mat4 m_in)
{
	const real* m = (const real*)m_in.d;

	real c0  =            mat4_cofactor_term(m[5],m[10],m[15], m[5],m[11],m[14], m[9],m[6],m[15], m[9],m[7],m[14], m[13],m[6],m[11], m[13],m[7],m[10]);
	real c4  = real_neg( mat4_cofactor_term(m[4],m[10],m[15], m[4],m[11],m[14], m[8],m[6],m[15], m[8],m[7],m[14], m[12],m[6],m[11], m[12],m[7],m[10]));
	real c8  =            mat4_cofactor_term(m[4],m[9], m[15], m[4],m[11],m[13], m[8],m[5],m[15], m[8],m[7],m[13], m[12],m[5],m[11], m[12],m[7],m[9]);
	real c12 = real_neg( mat4_cofactor_term(m[4],m[9], m[14], m[4],m[10],m[13], m[8],m[5],m[14], m[8],m[6],m[13], m[12],m[5],m[10], m[12],m[6],m[9]));

	return real_add(
		real_add(real_mul(m[0], c0), real_mul(m[1], c4)),
		real_add(real_mul(m[2], c8), real_mul(m[3], c12))
	);
}

static inline Mat4 mat4_adjoint(const Mat4 m_in)
{
	Mat4 res = {0};
	const real* m = (const real*)m_in.d;
	real* adj = (real*)res.d;

	adj[0]  =            mat4_cofactor_term(m[5],m[10],m[15], m[5],m[11],m[14], m[9],m[6],m[15], m[9],m[7],m[14], m[13],m[6],m[11], m[13],m[7],m[10]);
	adj[4]  = real_neg( mat4_cofactor_term(m[4],m[10],m[15], m[4],m[11],m[14], m[8],m[6],m[15], m[8],m[7],m[14], m[12],m[6],m[11], m[12],m[7],m[10]));
	adj[8]  =            mat4_cofactor_term(m[4],m[9], m[15], m[4],m[11],m[13], m[8],m[5],m[15], m[8],m[7],m[13], m[12],m[5],m[11], m[12],m[7],m[9]);
	adj[12] = real_neg( mat4_cofactor_term(m[4],m[9], m[14], m[4],m[10],m[13], m[8],m[5],m[14], m[8],m[6],m[13], m[12],m[5],m[10], m[12],m[6],m[9]));

	adj[1]  = real_neg( mat4_cofactor_term(m[1],m[10],m[15], m[1],m[11],m[14], m[9],m[2],m[15], m[9],m[3],m[14], m[13],m[2],m[11], m[13],m[3],m[10]));
	adj[5]  =            mat4_cofactor_term(m[0],m[10],m[15], m[0],m[11],m[14], m[8],m[2],m[15], m[8],m[3],m[14], m[12],m[2],m[11], m[12],m[3],m[10]);
	adj[9]  = real_neg( mat4_cofactor_term(m[0],m[9], m[15], m[0],m[11],m[13], m[8],m[1],m[15], m[8],m[3],m[13], m[12],m[1],m[11], m[12],m[3],m[9]));
	adj[13] =            mat4_cofactor_term(m[0],m[9], m[14], m[0],m[10],m[13], m[8],m[1],m[14], m[8],m[2],m[13], m[12],m[1],m[10], m[12],m[2],m[9]);

	adj[2]  =            mat4_cofactor_term(m[1],m[6], m[15], m[1],m[7], m[14], m[5],m[2],m[15], m[5],m[3],m[14], m[13],m[2],m[7],  m[13],m[3],m[6]);
	adj[6]  = real_neg( mat4_cofactor_term(m[0],m[6], m[15], m[0],m[7], m[14], m[4],m[2],m[15], m[4],m[3],m[14], m[12],m[2],m[7],  m[12],m[3],m[6]));
	adj[10] =            mat4_cofactor_term(m[0],m[5], m[15], m[0],m[7], m[13], m[4],m[1],m[15], m[4],m[3],m[13], m[12],m[1],m[7],  m[12],m[3],m[5]);
	adj[14] = real_neg( mat4_cofactor_term(m[0],m[5], m[14], m[0],m[6], m[13], m[4],m[1],m[14], m[4],m[2],m[13], m[12],m[1],m[6],  m[12],m[2],m[5]));

	adj[3]  = real_neg( mat4_cofactor_term(m[1],m[6], m[11], m[1],m[7], m[10], m[5],m[2],m[11], m[5],m[3],m[10], m[9], m[2],m[7],  m[9], m[3],m[6]));
	adj[7]  =            mat4_cofactor_term(m[0],m[6], m[11], m[0],m[7], m[10], m[4],m[2],m[11], m[4],m[3],m[10], m[8], m[2],m[7],  m[8], m[3],m[6]);
	adj[11] = real_neg( mat4_cofactor_term(m[0],m[5], m[11], m[0],m[7], m[9],  m[4],m[1],m[11], m[4],m[3],m[9],  m[8], m[1],m[7],  m[8], m[3],m[5]));
	adj[15] =            mat4_cofactor_term(m[0],m[5], m[10], m[0],m[6], m[9],  m[4],m[1],m[10], m[4],m[2],m[9],  m[8], m[1],m[6],  m[8], m[2],m[5]);

	return res;
}

static inline optional(Mat4) mat4_inverse(Mat4 in_mat)
{
	optional(Mat4) out_matrix = {0};

	const real determinant = mat4_determinant(in_mat);
	if (determinant.raw != 0)
	{
		Mat4 adj = mat4_adjoint(in_mat);
		Mat4 result = {0};
		for (i32 col = 0; col < 4; ++col)
		{
			for (i32 row = 0; row < 4; ++row)
			{
				result.d[col][row] = real_div(adj.d[col][row], determinant);
			}
		}
		optional_set(out_matrix, result);
	}

	return out_matrix;
}

static inline real mat4_minor(const Mat4 m, i32 row, i32 col)
{
	Mat3 sub = {0};
	i32 sub_row = 0;
	for (i32 i = 0; i < 4; ++i)
	{
		if (i == row) { continue; }
		i32 sub_col = 0;
		for (i32 j = 0; j < 4; ++j)
		{
			if (j == col) { continue; }
			sub.d[sub_row][sub_col] = m.d[i][j];
			sub_col++;
		}
		sub_row++;
	}
	return mat3_determinant(sub);
}

static inline real mat4_cofactor(const Mat4 m, i32 row, i32 col)
{
	real minor = mat4_minor(m, row, col);
	return ((row + col) % 2 == 0) ? minor : real_neg(minor);
}

static inline bool mat4_nearly_equal(const Mat4 a, const Mat4 b)
{
	for (i32 column_idx = 0; column_idx < 4; ++column_idx)
	{
		if (!vec4_nearly_equal(a.columns[column_idx], b.columns[column_idx]))
		{
			return false;
		}
	}
	return true;
}

static inline Mat4 mat4_lerp(real t, const Mat4 a, const Mat4 b)
{
	t = real_clamp(t, REAL_ZERO, REAL_ONE);
	Mat4 result = {0};
	for (i32 col = 0; col < 4; ++col)
	{
		result.columns[col] = vec4_lerp(t, a.columns[col], b.columns[col]);
	}
	return result;
}

static inline Mat4 mat3_to_mat4(const Mat3 m)
{
	return (Mat4){
		.d = {
			{ m.d[0][0],  m.d[0][1],  m.d[0][2],  REAL_ZERO },
			{ m.d[1][0],  m.d[1][1],  m.d[1][2],  REAL_ZERO },
			{ m.d[2][0],  m.d[2][1],  m.d[2][2],  REAL_ZERO },
			{ REAL_ZERO, REAL_ZERO, REAL_ZERO, REAL_ONE  },
		},
	};
}
