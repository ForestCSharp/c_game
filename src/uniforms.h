#pragma once

#include "math/math_lib.h"

typedef struct GlobalUniformStruct
{
	GpuMat4 view;
	GpuMat4 projection;
	GpuVec4 eye;
	GpuVec4 light_dir;
} GlobalUniformStruct;

typedef struct ObjectUniformStruct
{
	GpuMat4 model;
	bool is_skinned;
	u32 padding[3];
} ObjectUniformStruct;
