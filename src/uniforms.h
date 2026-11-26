#pragma once

#include "math/math_lib.h"

enum { SHADOW_CASCADE_COUNT = 4, SHADOW_MAP_SIZE = 4096 };

typedef struct GlobalUniformStruct
{
	GpuMat4 view;
	GpuMat4 projection;
	GpuVec4 eye;
	GpuVec4 light_dir;
	GpuMat4 light_clip[SHADOW_CASCADE_COUNT];
	GpuVec4 cascade_ends;
	GpuVec4 cascade_bias;
} GlobalUniformStruct;

typedef struct ObjectUniformStruct
{
	GpuMat4 model;
	u32 is_skinned;
	u32 joint_offset;
	u32 padding[2];
} ObjectUniformStruct;
