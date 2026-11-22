#pragma once

#include <math.h>
#include "basic_types.h"

// Float vectors shared by CPU rendering code and shader buffers.
typedef union GpuVec2
{
	struct { f32 x; f32 y; };
	f32 v[2];
} GpuVec2;

typedef union GpuVec3
{
	struct { f32 x; f32 y; f32 z; };
	f32 v[3];
} GpuVec3;

typedef union GpuVec4
{
	struct { f32 x; f32 y; f32 z; f32 w; };
	f32 v[4];
} GpuVec4;

static inline GpuVec2 gpu_vec2_new(f32 x, f32 y)
{
    return (GpuVec2){ .x = x, .y = y };
}

static inline GpuVec2 gpu_vec2_add(GpuVec2 a, GpuVec2 b)
{
    return gpu_vec2_new(a.x + b.x, a.y + b.y);
}

static inline GpuVec2 gpu_vec2_sub(GpuVec2 a, GpuVec2 b)
{
    return gpu_vec2_new(a.x - b.x, a.y - b.y);
}

static inline GpuVec2 gpu_vec2_scale(GpuVec2 v, f32 scale)
{
    return gpu_vec2_new(v.x * scale, v.y * scale);
}

static inline GpuVec2 gpu_vec2_lerp(f32 t, GpuVec2 a, GpuVec2 b)
{
    return gpu_vec2_add(gpu_vec2_scale(a, 1.0f - t), gpu_vec2_scale(b, t));
}

static inline GpuVec3 gpu_vec3_add(GpuVec3 a, GpuVec3 b)
{
    return (GpuVec3){ .x = a.x + b.x, .y = a.y + b.y, .z = a.z + b.z };
}

static inline GpuVec3 gpu_vec3_scale(GpuVec3 v, f32 scale)
{
    return (GpuVec3){ .x = v.x * scale, .y = v.y * scale, .z = v.z * scale };
}

static inline GpuVec4 gpu_vec4_from_vec3(GpuVec3 v, f32 w)
{
    return (GpuVec4){ .x = v.x, .y = v.y, .z = v.z, .w = w };
}

static inline GpuVec4 gpu_vec4_lerp(f32 t, GpuVec4 a, GpuVec4 b)
{
    GpuVec4 result;
    for (i32 i = 0; i < 4; ++i)
    {
        result.v[i] = (1.0f - t) * a.v[i] + t * b.v[i];
    }
    return result;
}
