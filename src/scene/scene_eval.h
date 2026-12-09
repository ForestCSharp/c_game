#pragma once

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "basic_types.h"
#include "math/math_lib.h"
#include "memory/arena.h"
#include "physics/physics.h"
#include "stretchy_buffer.h"
#include "scene/scene_parser.h"

// ---- Evaluated Scene Data (Backend-Neutral IR) ---- //

typedef struct SceneShapeDesc
{
	ShapeType type;
	real radius;           // SHAPE_TYPE_SPHERE
	Vec3 half_extents;     // SHAPE_TYPE_BOX
	Vec3* convex_points;   // SHAPE_TYPE_CONVEX (owned by SceneData.arena)
	i32 num_convex_points;
} SceneShapeDesc;

typedef struct SceneTransformDesc
{
	TRS trs;
	i64 parent_entity; // index into SceneData.entities, or -1
	bool ignore_translation;
	bool ignore_rotation;
	bool ignore_scale;
} SceneTransformDesc;

typedef struct SceneStaticModelDesc
{
	const char* path; // owned by SceneData.arena
	bool disable_shadow_casting;
} SceneStaticModelDesc;

typedef struct SceneAnimatedModelDesc
{
	const char* path; // owned by SceneData.arena
	real animation_rate;
	real current_anim_time;
	bool disable_shadow_casting;
} SceneAnimatedModelDesc;

typedef struct SceneCameraDesc
{
	Vec3 up;
	Vec3 forward;
	f32 fov;
} SceneCameraDesc;

typedef struct ScenePlayerControlDesc
{
	real move_speed;
} ScenePlayerControlDesc;

typedef struct ScenePhysicsBodyDesc
{
	SceneShapeDesc shape;
	Vec3 position;
	Quat orientation;
	Vec3 linear_velocity;
	Vec3 angular_velocity;
	real inverse_mass;
	real elasticity;
	real friction;
	GpuVec3 debug_color;
	bool hide_debug_draw;
	PhysicsLinearMover mover;
} ScenePhysicsBodyDesc;

typedef struct SceneEntityDesc
{
	const char* name; // NULL if anonymous; owned by SceneData.arena

	bool has_transform;
	SceneTransformDesc transform;

	bool has_static_model;
	SceneStaticModelDesc static_model;

	bool has_animated_model;
	SceneAnimatedModelDesc animated_model;

	bool has_camera;
	SceneCameraDesc camera;

	bool has_player_control;
	ScenePlayerControlDesc player_control;

	bool has_physics_body;
	ScenePhysicsBodyDesc physics_body;
} SceneEntityDesc;

typedef struct SceneConstraintDesc
{
	PhysicsConstraintType type;
	i64 entity_a;
	i64 entity_b;

	bool has_pivot;
	Vec3 pivot;

	bool has_anchors;
	Vec3 anchor_a;
	Vec3 anchor_b;

	Vec3 axis;
	Vec3 swing_u;

	bool limited;
	Vec2 limits; // radians

	bool has_motor_speed;
	real motor_speed;
} SceneConstraintDesc;

typedef struct SceneData
{
	Arena* arena;

	bool has_sun_direction;
	Vec3 sun_direction;
	u64 seed;

	sbuffer(SceneEntityDesc) entities;
	sbuffer(SceneConstraintDesc) constraints;
} SceneData;

static void scene_data_destroy(SceneData* data)
{
	if (!data) { return; }
	sb_free(data->entities);
	sb_free(data->constraints);
	if (data->arena)
	{
		arena_destroy(&data->arena);
		data->arena = NULL;
	}
	*data = (SceneData){0};
}

static i64 scene_data_find_entity(const SceneData* data, const char* name)
{
	if (!data || !name) { return -1; }
	for (i64 i = 0; i < sb_count(data->entities); ++i)
	{
		if (data->entities[i].name && strcmp(data->entities[i].name, name) == 0)
		{
			return i;
		}
	}
	return -1;
}

static PhysicsBody scene_build_physics_body(const ScenePhysicsBodyDesc* desc)
{
	Shape shape = {0};
	shape.type = desc->shape.type;
	switch (desc->shape.type)
	{
		case SHAPE_TYPE_SPHERE:
			shape.sphere.radius = desc->shape.radius;
			break;
		case SHAPE_TYPE_BOX:
			shape.box = box_shape_create(desc->shape.half_extents);
			break;
		case SHAPE_TYPE_CONVEX:
			shape.convex = convex_shape_create(desc->shape.convex_points, desc->shape.num_convex_points);
			break;
	}
	return (PhysicsBody){
		.position = desc->position,
		.orientation = desc->orientation,
		.linear_velocity = desc->linear_velocity,
		.angular_velocity = desc->angular_velocity,
		.shape = shape,
		.inverse_mass = desc->inverse_mass,
		.elasticity = desc->elasticity,
		.friction = desc->friction,
		.debug_color = desc->debug_color,
		.hide_debug_draw = desc->hide_debug_draw,
		.mover = desc->mover,
	};
}

static void scene_add_constraint_to_physics_scene(PhysicsScene* physics_scene,
	const SceneConstraintDesc* desc, PhysicsBody* body_a, PhysicsBody* body_b)
{
	assert(physics_scene && desc && body_a && body_b);
	PhysicsConstraint joint = {0};
	switch (desc->type)
	{
		case PHYSICS_CONSTRAINT_TYPE_DISTANCE:
			joint = physics_constraint_distance_init(physics_scene);
			joint.body_a = body_a;
			joint.body_b = body_b;
			if (desc->has_anchors)
			{
				joint.anchor_a = desc->anchor_a;
				joint.anchor_b = desc->anchor_b;
			}
			else
			{
				joint.anchor_a = physics_body_world_to_local_space(body_a, desc->pivot);
				joint.anchor_b = physics_body_world_to_local_space(body_b, desc->pivot);
			}
			break;

		case PHYSICS_CONSTRAINT_TYPE_ORIENTATION:
			joint = physics_constraint_orientation_init(body_a, body_b);
			break;

		case PHYSICS_CONSTRAINT_TYPE_HINGE:
			if (desc->limited)
			{
				joint = physics_constraint_limited_hinge_init(body_a, body_b, desc->pivot, desc->axis,
					desc->limits.x, desc->limits.y);
			}
			else
			{
				joint = physics_constraint_hinge_init(body_a, body_b, desc->pivot, desc->axis);
			}
			if (desc->has_motor_speed)
			{
				optional_set(joint.hinge.motor_speed, desc->motor_speed);
			}
			break;

		case PHYSICS_CONSTRAINT_TYPE_CONSTANT_VELOCITY:
			if (desc->limited)
			{
				joint = physics_constraint_limited_cv_init(body_a, body_b, desc->pivot, desc->axis,
					desc->swing_u, desc->limits);
			}
			else
			{
				joint = physics_constraint_cv_init(body_a, body_b, desc->pivot, desc->axis);
			}
			break;
	}
	physics_scene_add_constraint(physics_scene, &joint);
}

// ---- Evaluator Runtime ---- //

typedef enum SceneValKind
{
	SCENE_VAL_NONE = 0,
	SCENE_VAL_NUM,
	SCENE_VAL_BOOL,
	SCENE_VAL_STRING,
	SCENE_VAL_VEC2,
	SCENE_VAL_VEC3,
	SCENE_VAL_QUAT,
	SCENE_VAL_ENTITY,
	SCENE_VAL_SHAPE,
	SCENE_VAL_LIST,
} SceneValKind;

typedef struct SceneList SceneList;

typedef struct SceneValue
{
	SceneValKind kind;
	union
	{
		real num;
		bool boolean;
		const char* string;
		Vec2 vec2;
		Vec3 vec3;
		Quat quat;
		i64 entity_idx;
		SceneShapeDesc shape;
		SceneList* list;
	};
} SceneValue;

struct SceneList
{
	sbuffer(SceneValue) items;
};

typedef struct SceneVar
{
	const char* name;
	SceneValue value;
} SceneVar;

typedef struct SceneDefEntry
{
	const char* name;
	const SceneStmt* stmt;
} SceneDefEntry;

enum
{
	SCENE_EVAL_MAX_CALL_DEPTH = 64,
	SCENE_EVAL_MAX_LOOP_ITERS = 1000000,
};

typedef struct SceneEval
{
	SceneData* out;
	Arena* scratch; // AST / eval temporary storage (not out->arena)

	sbuffer(SceneVar) globals;
	sbuffer(SceneVar) locals;
	sbuffer(SceneDefEntry) defs;
	sbuffer(SceneList*) allocated_lists;

	i32 scope_depth;
	i32 frame_base;
	i32 call_depth;
	u64 rng_state;

	bool has_error;
	char* error_buf;
	size_t error_buf_size;
} SceneEval;

static const char* scene_val_kind_name(SceneValKind kind)
{
	switch (kind)
	{
		case SCENE_VAL_NONE:   return "none";
		case SCENE_VAL_NUM:    return "number";
		case SCENE_VAL_BOOL:   return "bool";
		case SCENE_VAL_STRING: return "string";
		case SCENE_VAL_VEC2:   return "vec2";
		case SCENE_VAL_VEC3:   return "vec3";
		case SCENE_VAL_QUAT:   return "quat";
		case SCENE_VAL_ENTITY: return "entity";
		case SCENE_VAL_SHAPE:  return "shape";
		case SCENE_VAL_LIST:   return "list";
	}
	return "unknown";
}

static void scene_eval_error(SceneEval* ev, i32 line, i32 col, const char* fmt, ...)
{
	if (ev->has_error) { return; }
	ev->has_error = true;
	if (!ev->error_buf || ev->error_buf_size == 0) { return; }

	int prefix = snprintf(ev->error_buf, ev->error_buf_size, "line %d:%d: ", line, col);
	if (prefix < 0 || (size_t)prefix >= ev->error_buf_size) { return; }

	va_list args;
	va_start(args, fmt);
	vsnprintf(ev->error_buf + prefix, ev->error_buf_size - (size_t)prefix, fmt, args);
	va_end(args);
}

static u64 scene_rng_next_u64(u64* state)
{
	u64 x = *state;
	if (x == 0) { x = 0x9e3779b97f4a7c15ULL; }
	x ^= x >> 12;
	x ^= x << 25;
	x ^= x >> 27;
	*state = x;
	return x * 2685821657736338717ULL;
}

static real scene_rng_range(SceneEval* ev, real lo, real hi)
{
	const u32 r = (u32)(scene_rng_next_u64(&ev->rng_state) >> 32);
#if USE_FIXED_PRECISION
	const real span = real_sub(hi, lo);
	const real offset = (real){ .raw = (i64)(((__int128)r * (__int128)span.raw) >> 32) };
	return real_add(lo, offset);
#else
	const f64 t = (f64)r * (1.0 / 4294967296.0);
	return real_add(lo, real_mul(real_sub(hi, lo), real_from_f64(t)));
#endif
}

static SceneList* scene_eval_new_list(SceneEval* ev)
{
	SceneList* list = (SceneList*)scene_arena_alloc(ev->scratch, sizeof(SceneList));
	list->items = NULL;
	sb_push(ev->allocated_lists, list);
	return list;
}

static void scene_eval_bind_var(SceneEval* ev, const char* name, SceneValue value)
{
	SceneVar v = { .name = name, .value = value };
	if (ev->scope_depth == 0)
	{
		for (i32 i = sb_count(ev->globals) - 1; i >= 0; --i)
		{
			if (strcmp(ev->globals[i].name, name) == 0)
			{
				ev->globals[i].value = value;
				return;
			}
		}
		sb_push(ev->globals, v);
	}
	else
	{
		sb_push(ev->locals, v);
	}
}

static bool scene_eval_lookup_var(const SceneEval* ev, const char* name, SceneValue* out_val)
{
	for (i32 i = sb_count(ev->locals) - 1; i >= ev->frame_base; --i)
	{
		if (strcmp(ev->locals[i].name, name) == 0)
		{
			*out_val = ev->locals[i].value;
			return true;
		}
	}
	for (i32 i = sb_count(ev->globals) - 1; i >= 0; --i)
	{
		if (strcmp(ev->globals[i].name, name) == 0)
		{
			*out_val = ev->globals[i].value;
			return true;
		}
	}
	return false;
}

static const SceneStmt* scene_eval_lookup_def(const SceneEval* ev, const char* name)
{
	for (i32 i = sb_count(ev->defs) - 1; i >= 0; --i)
	{
		if (strcmp(ev->defs[i].name, name) == 0)
		{
			return ev->defs[i].stmt;
		}
	}
	return NULL;
}

static void scene_eval_pop_locals(SceneEval* ev, i32 mark)
{
	if (ev->locals && sb_count(ev->locals) > mark)
	{
		stb__sbn(ev->locals) = mark;
	}
}

static TRS scene_data_compute_entity_world_trs(const SceneData* data, i64 entity_idx)
{
	assert(entity_idx >= 0 && entity_idx < sb_count(data->entities));
	const SceneEntityDesc* e = &data->entities[entity_idx];
	if (e->has_physics_body && !e->has_transform)
	{
		return (TRS){
			.scale = vec3_one,
			.rotation = e->physics_body.orientation,
			.translation = e->physics_body.position,
		};
	}
	if (!e->has_transform)
	{
		return trs_identity;
	}
	TRS my_trs = e->transform.trs;
	TRS parent_trs = trs_identity;
	if (e->transform.parent_entity >= 0)
	{
		parent_trs = scene_data_compute_entity_world_trs(data, e->transform.parent_entity);
		if (e->transform.ignore_translation) { parent_trs.translation = vec3_zero; }
		if (e->transform.ignore_rotation)    { parent_trs.rotation = quat_identity; }
		if (e->transform.ignore_scale)       { parent_trs.scale = vec3_one; }
	}
	return trs_combine(parent_trs, my_trs);
}

static void scene_entity_world_pose(const SceneData* data, i64 entity_idx, Vec3* out_pos, Quat* out_rot)
{
	const SceneEntityDesc* e = &data->entities[entity_idx];
	if (e->has_physics_body)
	{
		*out_pos = e->physics_body.position;
		*out_rot = e->physics_body.orientation;
		return;
	}
	const TRS world = scene_data_compute_entity_world_trs(data, entity_idx);
	*out_pos = world.translation;
	*out_rot = world.rotation;
}

// Forward declarations
static SceneValue scene_eval_expr(SceneEval* ev, const SceneExpr* expr);
static void scene_eval_stmt_list(SceneEval* ev, const SceneStmt* stmts);

static bool scene_expect_val(SceneEval* ev, SceneValue v, SceneValKind expected, i32 line, i32 col, const char* context)
{
	if (ev->has_error) { return false; }
	if (v.kind != expected)
	{
		scene_eval_error(ev, line, col, "%s expects %s, got %s",
			context, scene_val_kind_name(expected), scene_val_kind_name(v.kind));
		return false;
	}
	return true;
}

static SceneValue scene_eval_entity_expr(SceneEval* ev, const SceneExpr* expr)
{
	SceneEntityDesc desc = {0};
	desc.transform.trs = trs_identity;
	desc.transform.parent_entity = -1;
	desc.camera.up = vec3_new(REAL_ZERO, REAL_ONE, REAL_ZERO);
	desc.camera.forward = vec3_new(REAL_ZERO, REAL_ZERO, REAL_ONE);
	desc.camera.fov = 60.0f;
	desc.player_control.move_speed = REAL_INT(200);
	desc.animated_model.animation_rate = REAL_ONE;
	desc.physics_body.orientation = quat_identity;
	desc.physics_body.debug_color = (GpuVec3){ .x = 1.0f, .y = 1.0f, .z = 1.0f };

	bool pb_pos_set = false;
	bool pb_rot_set = false;
	bool pb_shape_set = false;

	if (expr->entity.name)
	{
		if (scene_data_find_entity(ev->out, expr->entity.name) >= 0)
		{
			scene_eval_error(ev, expr->line, expr->col, "duplicate entity name '%s'", expr->entity.name);
			return (SceneValue){0};
		}
		desc.name = scene_arena_strndup(ev->out->arena, expr->entity.name, strlen(expr->entity.name));
	}

	for (const SceneComponentBlock* comp = expr->entity.components; comp && !ev->has_error; comp = comp->next)
	{
		if (strcmp(comp->name, "transform") == 0)
		{
			if (desc.has_transform)
			{
				scene_eval_error(ev, comp->line, comp->col, "duplicate 'transform' component on entity");
				return (SceneValue){0};
			}
			desc.has_transform = true;
			for (const SceneField* f = comp->fields; f && !ev->has_error; f = f->next)
			{
				if (f->is_block)
				{
					scene_eval_error(ev, f->line, f->col, "unexpected nested block '%s' in transform", f->name);
					return (SceneValue){0};
				}
				SceneValue v = scene_eval_expr(ev, f->value);
				if (ev->has_error) { return (SceneValue){0}; }

				if (strcmp(f->name, "pos") == 0 || strcmp(f->name, "translation") == 0)
				{
					if (!scene_expect_val(ev, v, SCENE_VAL_VEC3, f->line, f->col, "transform.pos")) { return (SceneValue){0}; }
					desc.transform.trs.translation = v.vec3;
				}
				else if (strcmp(f->name, "rot") == 0 || strcmp(f->name, "rotation") == 0)
				{
					if (!scene_expect_val(ev, v, SCENE_VAL_QUAT, f->line, f->col, "transform.rot")) { return (SceneValue){0}; }
					desc.transform.trs.rotation = v.quat;
				}
				else if (strcmp(f->name, "scale") == 0)
				{
					if (v.kind == SCENE_VAL_NUM)
					{
						desc.transform.trs.scale = vec3_new(v.num, v.num, v.num);
					}
					else if (v.kind == SCENE_VAL_VEC3)
					{
						desc.transform.trs.scale = v.vec3;
					}
					else
					{
						scene_eval_error(ev, f->line, f->col, "transform.scale expects vec3 or number, got %s", scene_val_kind_name(v.kind));
						return (SceneValue){0};
					}
				}
				else if (strcmp(f->name, "parent") == 0)
				{
					if (!scene_expect_val(ev, v, SCENE_VAL_ENTITY, f->line, f->col, "transform.parent")) { return (SceneValue){0}; }
					desc.transform.parent_entity = v.entity_idx;
				}
				else if (strcmp(f->name, "ignore_translation") == 0)
				{
					if (!scene_expect_val(ev, v, SCENE_VAL_BOOL, f->line, f->col, "transform.ignore_translation")) { return (SceneValue){0}; }
					desc.transform.ignore_translation = v.boolean;
				}
				else if (strcmp(f->name, "ignore_rotation") == 0)
				{
					if (!scene_expect_val(ev, v, SCENE_VAL_BOOL, f->line, f->col, "transform.ignore_rotation")) { return (SceneValue){0}; }
					desc.transform.ignore_rotation = v.boolean;
				}
				else if (strcmp(f->name, "ignore_scale") == 0)
				{
					if (!scene_expect_val(ev, v, SCENE_VAL_BOOL, f->line, f->col, "transform.ignore_scale")) { return (SceneValue){0}; }
					desc.transform.ignore_scale = v.boolean;
				}
				else
				{
					scene_eval_error(ev, f->line, f->col, "unknown field '%s' in transform", f->name);
					return (SceneValue){0};
				}
			}
		}
		else if (strcmp(comp->name, "static_model") == 0)
		{
			if (desc.has_static_model || desc.has_animated_model)
			{
				scene_eval_error(ev, comp->line, comp->col, "entity already has a model component");
				return (SceneValue){0};
			}
			desc.has_static_model = true;
			for (const SceneField* f = comp->fields; f && !ev->has_error; f = f->next)
			{
				if (f->is_block)
				{
					scene_eval_error(ev, f->line, f->col, "unexpected nested block '%s' in static_model", f->name);
					return (SceneValue){0};
				}
				SceneValue v = scene_eval_expr(ev, f->value);
				if (ev->has_error) { return (SceneValue){0}; }

				if (strcmp(f->name, "path") == 0)
				{
					if (!scene_expect_val(ev, v, SCENE_VAL_STRING, f->line, f->col, "static_model.path")) { return (SceneValue){0}; }
					desc.static_model.path = scene_arena_strndup(ev->out->arena, v.string, strlen(v.string));
				}
				else if (strcmp(f->name, "cast_shadows") == 0)
				{
					if (!scene_expect_val(ev, v, SCENE_VAL_BOOL, f->line, f->col, "static_model.cast_shadows")) { return (SceneValue){0}; }
					desc.static_model.disable_shadow_casting = !v.boolean;
				}
				else
				{
					scene_eval_error(ev, f->line, f->col, "unknown field '%s' in static_model", f->name);
					return (SceneValue){0};
				}
			}
			if (!desc.static_model.path)
			{
				scene_eval_error(ev, comp->line, comp->col, "static_model requires 'path'");
				return (SceneValue){0};
			}
		}
		else if (strcmp(comp->name, "animated_model") == 0)
		{
			if (desc.has_static_model || desc.has_animated_model)
			{
				scene_eval_error(ev, comp->line, comp->col, "entity already has a model component");
				return (SceneValue){0};
			}
			desc.has_animated_model = true;
			for (const SceneField* f = comp->fields; f && !ev->has_error; f = f->next)
			{
				if (f->is_block)
				{
					scene_eval_error(ev, f->line, f->col, "unexpected nested block '%s' in animated_model", f->name);
					return (SceneValue){0};
				}
				SceneValue v = scene_eval_expr(ev, f->value);
				if (ev->has_error) { return (SceneValue){0}; }

				if (strcmp(f->name, "path") == 0)
				{
					if (!scene_expect_val(ev, v, SCENE_VAL_STRING, f->line, f->col, "animated_model.path")) { return (SceneValue){0}; }
					desc.animated_model.path = scene_arena_strndup(ev->out->arena, v.string, strlen(v.string));
				}
				else if (strcmp(f->name, "rate") == 0 || strcmp(f->name, "animation_rate") == 0)
				{
					if (!scene_expect_val(ev, v, SCENE_VAL_NUM, f->line, f->col, "animated_model.rate")) { return (SceneValue){0}; }
					desc.animated_model.animation_rate = v.num;
				}
				else if (strcmp(f->name, "start_time") == 0)
				{
					if (!scene_expect_val(ev, v, SCENE_VAL_NUM, f->line, f->col, "animated_model.start_time")) { return (SceneValue){0}; }
					desc.animated_model.current_anim_time = v.num;
				}
				else if (strcmp(f->name, "cast_shadows") == 0)
				{
					if (!scene_expect_val(ev, v, SCENE_VAL_BOOL, f->line, f->col, "animated_model.cast_shadows")) { return (SceneValue){0}; }
					desc.animated_model.disable_shadow_casting = !v.boolean;
				}
				else
				{
					scene_eval_error(ev, f->line, f->col, "unknown field '%s' in animated_model", f->name);
					return (SceneValue){0};
				}
			}
			if (!desc.animated_model.path)
			{
				scene_eval_error(ev, comp->line, comp->col, "animated_model requires 'path'");
				return (SceneValue){0};
			}
		}
		else if (strcmp(comp->name, "camera") == 0)
		{
			if (desc.has_camera)
			{
				scene_eval_error(ev, comp->line, comp->col, "duplicate 'camera' component on entity");
				return (SceneValue){0};
			}
			desc.has_camera = true;
			for (const SceneField* f = comp->fields; f && !ev->has_error; f = f->next)
			{
				if (f->is_block)
				{
					scene_eval_error(ev, f->line, f->col, "unexpected nested block '%s' in camera", f->name);
					return (SceneValue){0};
				}
				SceneValue v = scene_eval_expr(ev, f->value);
				if (ev->has_error) { return (SceneValue){0}; }

				if (strcmp(f->name, "up") == 0)
				{
					if (!scene_expect_val(ev, v, SCENE_VAL_VEC3, f->line, f->col, "camera.up")) { return (SceneValue){0}; }
					desc.camera.up = v.vec3;
				}
				else if (strcmp(f->name, "forward") == 0)
				{
					if (!scene_expect_val(ev, v, SCENE_VAL_VEC3, f->line, f->col, "camera.forward")) { return (SceneValue){0}; }
					desc.camera.forward = v.vec3;
				}
				else if (strcmp(f->name, "fov") == 0)
				{
					if (!scene_expect_val(ev, v, SCENE_VAL_NUM, f->line, f->col, "camera.fov")) { return (SceneValue){0}; }
					desc.camera.fov = real_to_f32(v.num);
				}
				else
				{
					scene_eval_error(ev, f->line, f->col, "unknown field '%s' in camera", f->name);
					return (SceneValue){0};
				}
			}
		}
		else if (strcmp(comp->name, "player_control") == 0)
		{
			if (desc.has_player_control)
			{
				scene_eval_error(ev, comp->line, comp->col, "duplicate 'player_control' component on entity");
				return (SceneValue){0};
			}
			desc.has_player_control = true;
			for (const SceneField* f = comp->fields; f && !ev->has_error; f = f->next)
			{
				if (f->is_block)
				{
					scene_eval_error(ev, f->line, f->col, "unexpected nested block '%s' in player_control", f->name);
					return (SceneValue){0};
				}
				SceneValue v = scene_eval_expr(ev, f->value);
				if (ev->has_error) { return (SceneValue){0}; }

				if (strcmp(f->name, "move_speed") == 0)
				{
					if (!scene_expect_val(ev, v, SCENE_VAL_NUM, f->line, f->col, "player_control.move_speed")) { return (SceneValue){0}; }
					desc.player_control.move_speed = v.num;
				}
				else
				{
					scene_eval_error(ev, f->line, f->col, "unknown field '%s' in player_control", f->name);
					return (SceneValue){0};
				}
			}
		}
		else if (strcmp(comp->name, "physics_body") == 0)
		{
			if (desc.has_physics_body)
			{
				scene_eval_error(ev, comp->line, comp->col, "duplicate 'physics_body' component on entity");
				return (SceneValue){0};
			}
			desc.has_physics_body = true;
			bool inv_mass_set = false;
			bool mass_set = false;
			for (const SceneField* f = comp->fields; f && !ev->has_error; f = f->next)
			{
				if (f->is_block)
				{
					if (strcmp(f->name, "mover") == 0)
					{
						for (const SceneField* mf = f->sub_fields; mf && !ev->has_error; mf = mf->next)
						{
							if (mf->is_block)
							{
								scene_eval_error(ev, mf->line, mf->col, "unexpected nested block '%s' in mover", mf->name);
								return (SceneValue){0};
							}
							SceneValue mv = scene_eval_expr(ev, mf->value);
							if (ev->has_error) { return (SceneValue){0}; }
							if (strcmp(mf->name, "travel") == 0)
							{
								if (!scene_expect_val(ev, mv, SCENE_VAL_VEC3, mf->line, mf->col, "mover.travel")) { return (SceneValue){0}; }
								desc.physics_body.mover.travel = mv.vec3;
							}
							else if (strcmp(mf->name, "period") == 0)
							{
								if (!scene_expect_val(ev, mv, SCENE_VAL_NUM, mf->line, mf->col, "mover.period")) { return (SceneValue){0}; }
								desc.physics_body.mover.period = mv.num;
							}
							else
							{
								scene_eval_error(ev, mf->line, mf->col, "unknown field '%s' in mover", mf->name);
								return (SceneValue){0};
							}
						}
						continue;
					}
					scene_eval_error(ev, f->line, f->col, "unknown nested block '%s' in physics_body", f->name);
					return (SceneValue){0};
				}

				SceneValue v = scene_eval_expr(ev, f->value);
				if (ev->has_error) { return (SceneValue){0}; }

				if (strcmp(f->name, "shape") == 0)
				{
					if (!scene_expect_val(ev, v, SCENE_VAL_SHAPE, f->line, f->col, "physics_body.shape")) { return (SceneValue){0}; }
					desc.physics_body.shape = v.shape;
					pb_shape_set = true;
				}
				else if (strcmp(f->name, "pos") == 0 || strcmp(f->name, "position") == 0)
				{
					if (!scene_expect_val(ev, v, SCENE_VAL_VEC3, f->line, f->col, "physics_body.pos")) { return (SceneValue){0}; }
					desc.physics_body.position = v.vec3;
					pb_pos_set = true;
				}
				else if (strcmp(f->name, "rot") == 0 || strcmp(f->name, "orientation") == 0)
				{
					if (!scene_expect_val(ev, v, SCENE_VAL_QUAT, f->line, f->col, "physics_body.rot")) { return (SceneValue){0}; }
					desc.physics_body.orientation = v.quat;
					pb_rot_set = true;
				}
				else if (strcmp(f->name, "linear_velocity") == 0)
				{
					if (!scene_expect_val(ev, v, SCENE_VAL_VEC3, f->line, f->col, "physics_body.linear_velocity")) { return (SceneValue){0}; }
					desc.physics_body.linear_velocity = v.vec3;
				}
				else if (strcmp(f->name, "angular_velocity") == 0)
				{
					if (!scene_expect_val(ev, v, SCENE_VAL_VEC3, f->line, f->col, "physics_body.angular_velocity")) { return (SceneValue){0}; }
					desc.physics_body.angular_velocity = v.vec3;
				}
				else if (strcmp(f->name, "inv_mass") == 0 || strcmp(f->name, "inverse_mass") == 0)
				{
					if (mass_set)
					{
						scene_eval_error(ev, f->line, f->col, "physics_body cannot specify both 'mass' and 'inv_mass'");
						return (SceneValue){0};
					}
					if (!scene_expect_val(ev, v, SCENE_VAL_NUM, f->line, f->col, "physics_body.inv_mass")) { return (SceneValue){0}; }
					desc.physics_body.inverse_mass = v.num;
					inv_mass_set = true;
				}
				else if (strcmp(f->name, "mass") == 0)
				{
					if (inv_mass_set)
					{
						scene_eval_error(ev, f->line, f->col, "physics_body cannot specify both 'mass' and 'inv_mass'");
						return (SceneValue){0};
					}
					if (!scene_expect_val(ev, v, SCENE_VAL_NUM, f->line, f->col, "physics_body.mass")) { return (SceneValue){0}; }
					desc.physics_body.inverse_mass = real_gt(v.num, REAL_ZERO) ? real_inv(v.num) : REAL_ZERO;
					mass_set = true;
				}
				else if (strcmp(f->name, "elasticity") == 0)
				{
					if (!scene_expect_val(ev, v, SCENE_VAL_NUM, f->line, f->col, "physics_body.elasticity")) { return (SceneValue){0}; }
					desc.physics_body.elasticity = v.num;
				}
				else if (strcmp(f->name, "friction") == 0)
				{
					if (!scene_expect_val(ev, v, SCENE_VAL_NUM, f->line, f->col, "physics_body.friction")) { return (SceneValue){0}; }
					desc.physics_body.friction = v.num;
				}
				else if (strcmp(f->name, "color") == 0 || strcmp(f->name, "debug_color") == 0)
				{
					if (!scene_expect_val(ev, v, SCENE_VAL_VEC3, f->line, f->col, "physics_body.color")) { return (SceneValue){0}; }
					desc.physics_body.debug_color = gpu_vec3(v.vec3);
				}
				else if (strcmp(f->name, "debug_draw") == 0)
				{
					if (!scene_expect_val(ev, v, SCENE_VAL_BOOL, f->line, f->col, "physics_body.debug_draw")) { return (SceneValue){0}; }
					desc.physics_body.hide_debug_draw = !v.boolean;
				}
				else
				{
					scene_eval_error(ev, f->line, f->col, "unknown field '%s' in physics_body", f->name);
					return (SceneValue){0};
				}
			}
			if (!pb_shape_set)
			{
				scene_eval_error(ev, comp->line, comp->col, "physics_body requires 'shape'");
				return (SceneValue){0};
			}
		}
		else
		{
			scene_eval_error(ev, comp->line, comp->col, "unknown component '%s'", comp->name);
			return (SceneValue){0};
		}
	}

	// Default physics_body pose to entity's transform if omitted
	if (desc.has_physics_body && desc.has_transform)
	{
		if (!pb_pos_set) { desc.physics_body.position = desc.transform.trs.translation; }
		if (!pb_rot_set) { desc.physics_body.orientation = desc.transform.trs.rotation; }
	}

	const i64 entity_idx = sb_count(ev->out->entities);
	sb_push(ev->out->entities, desc);

	SceneValue val = { .kind = SCENE_VAL_ENTITY, .entity_idx = entity_idx };
	if (desc.name)
	{
		scene_eval_bind_var(ev, desc.name, val);
	}
	return val;
}

static SceneValue scene_eval_builtin_call(SceneEval* ev, const char* name,
	const SceneValue* args, i32 arg_count, i32 line, i32 col)
{
	if (strcmp(name, "vec2") == 0)
	{
		if (arg_count != 2)
		{
			scene_eval_error(ev, line, col, "vec2() expects 2 arguments, got %d", arg_count);
			return (SceneValue){0};
		}
		if (!scene_expect_val(ev, args[0], SCENE_VAL_NUM, line, col, "vec2 arg 1") ||
			!scene_expect_val(ev, args[1], SCENE_VAL_NUM, line, col, "vec2 arg 2"))
		{
			return (SceneValue){0};
		}
		return (SceneValue){ .kind = SCENE_VAL_VEC2, .vec2 = vec2_new(args[0].num, args[1].num) };
	}

	if (strcmp(name, "vec3") == 0)
	{
		if (arg_count == 1)
		{
			if (!scene_expect_val(ev, args[0], SCENE_VAL_NUM, line, col, "vec3 arg 1")) { return (SceneValue){0}; }
			return (SceneValue){ .kind = SCENE_VAL_VEC3, .vec3 = vec3_new(args[0].num, args[0].num, args[0].num) };
		}
		if (arg_count != 3)
		{
			scene_eval_error(ev, line, col, "vec3() expects 1 or 3 arguments, got %d", arg_count);
			return (SceneValue){0};
		}
		if (!scene_expect_val(ev, args[0], SCENE_VAL_NUM, line, col, "vec3 arg 1") ||
			!scene_expect_val(ev, args[1], SCENE_VAL_NUM, line, col, "vec3 arg 2") ||
			!scene_expect_val(ev, args[2], SCENE_VAL_NUM, line, col, "vec3 arg 3"))
		{
			return (SceneValue){0};
		}
		return (SceneValue){ .kind = SCENE_VAL_VEC3, .vec3 = vec3_new(args[0].num, args[1].num, args[2].num) };
	}

	if (strcmp(name, "quat_identity") == 0)
	{
		if (arg_count != 0)
		{
			scene_eval_error(ev, line, col, "quat_identity() expects 0 arguments, got %d", arg_count);
			return (SceneValue){0};
		}
		return (SceneValue){ .kind = SCENE_VAL_QUAT, .quat = quat_identity };
	}

	if (strcmp(name, "quat_axis_angle") == 0)
	{
		if (arg_count != 2)
		{
			scene_eval_error(ev, line, col, "quat_axis_angle(axis, degrees) expects 2 arguments, got %d", arg_count);
			return (SceneValue){0};
		}
		if (!scene_expect_val(ev, args[0], SCENE_VAL_VEC3, line, col, "quat_axis_angle axis") ||
			!scene_expect_val(ev, args[1], SCENE_VAL_NUM, line, col, "quat_axis_angle degrees"))
		{
			return (SceneValue){0};
		}
		return (SceneValue){
			.kind = SCENE_VAL_QUAT,
			.quat = quat_new(args[0].vec3, degrees_to_radians(args[1].num)),
		};
	}

	if (strcmp(name, "quat_rotate") == 0)
	{
		if (arg_count != 2)
		{
			scene_eval_error(ev, line, col, "quat_rotate(quat, vec3) expects 2 arguments, got %d", arg_count);
			return (SceneValue){0};
		}
		if (!scene_expect_val(ev, args[0], SCENE_VAL_QUAT, line, col, "quat_rotate quat") ||
			!scene_expect_val(ev, args[1], SCENE_VAL_VEC3, line, col, "quat_rotate vec3"))
		{
			return (SceneValue){0};
		}
		return (SceneValue){ .kind = SCENE_VAL_VEC3, .vec3 = quat_rotate_vec3(args[0].quat, args[1].vec3) };
	}

	if (strcmp(name, "normalize") == 0)
	{
		if (arg_count != 1)
		{
			scene_eval_error(ev, line, col, "normalize() expects 1 argument, got %d", arg_count);
			return (SceneValue){0};
		}
		if (args[0].kind == SCENE_VAL_VEC3)
		{
			return (SceneValue){ .kind = SCENE_VAL_VEC3, .vec3 = vec3_normalize(args[0].vec3) };
		}
		if (args[0].kind == SCENE_VAL_VEC2)
		{
			return (SceneValue){ .kind = SCENE_VAL_VEC2, .vec2 = vec2_normalize(args[0].vec2) };
		}
		scene_eval_error(ev, line, col, "normalize() expects vec2 or vec3, got %s", scene_val_kind_name(args[0].kind));
		return (SceneValue){0};
	}

	if (strcmp(name, "cross") == 0)
	{
		if (arg_count != 2)
		{
			scene_eval_error(ev, line, col, "cross() expects 2 arguments, got %d", arg_count);
			return (SceneValue){0};
		}
		if (!scene_expect_val(ev, args[0], SCENE_VAL_VEC3, line, col, "cross arg 1") ||
			!scene_expect_val(ev, args[1], SCENE_VAL_VEC3, line, col, "cross arg 2"))
		{
			return (SceneValue){0};
		}
		return (SceneValue){ .kind = SCENE_VAL_VEC3, .vec3 = vec3_cross(args[0].vec3, args[1].vec3) };
	}

	if (strcmp(name, "dot") == 0)
	{
		if (arg_count != 2)
		{
			scene_eval_error(ev, line, col, "dot() expects 2 arguments, got %d", arg_count);
			return (SceneValue){0};
		}
		if (!scene_expect_val(ev, args[0], SCENE_VAL_VEC3, line, col, "dot arg 1") ||
			!scene_expect_val(ev, args[1], SCENE_VAL_VEC3, line, col, "dot arg 2"))
		{
			return (SceneValue){0};
		}
		return (SceneValue){ .kind = SCENE_VAL_NUM, .num = vec3_dot(args[0].vec3, args[1].vec3) };
	}

	if (strcmp(name, "length") == 0)
	{
		if (arg_count != 1)
		{
			scene_eval_error(ev, line, col, "length() expects 1 argument, got %d", arg_count);
			return (SceneValue){0};
		}
		if (args[0].kind == SCENE_VAL_VEC3) { return (SceneValue){ .kind = SCENE_VAL_NUM, .num = vec3_length(args[0].vec3) }; }
		if (args[0].kind == SCENE_VAL_VEC2) { return (SceneValue){ .kind = SCENE_VAL_NUM, .num = vec2_length(args[0].vec2) }; }
		scene_eval_error(ev, line, col, "length() expects vec2 or vec3, got %s", scene_val_kind_name(args[0].kind));
		return (SceneValue){0};
	}

	if (strcmp(name, "sqrt") == 0)
	{
		if (arg_count != 1 || !scene_expect_val(ev, args[0], SCENE_VAL_NUM, line, col, "sqrt"))
		{
			if (!ev->has_error) { scene_eval_error(ev, line, col, "sqrt() expects 1 argument"); }
			return (SceneValue){0};
		}
		if (real_lt(args[0].num, REAL_ZERO))
		{
			scene_eval_error(ev, line, col, "sqrt() of negative number");
			return (SceneValue){0};
		}
		return (SceneValue){ .kind = SCENE_VAL_NUM, .num = real_sqrt(args[0].num) };
	}

	if (strcmp(name, "abs") == 0)
	{
		if (arg_count != 1 || !scene_expect_val(ev, args[0], SCENE_VAL_NUM, line, col, "abs"))
		{
			if (!ev->has_error) { scene_eval_error(ev, line, col, "abs() expects 1 argument"); }
			return (SceneValue){0};
		}
		return (SceneValue){ .kind = SCENE_VAL_NUM, .num = real_abs(args[0].num) };
	}

	if (strcmp(name, "floor") == 0)
	{
		if (arg_count != 1 || !scene_expect_val(ev, args[0], SCENE_VAL_NUM, line, col, "floor"))
		{
			if (!ev->has_error) { scene_eval_error(ev, line, col, "floor() expects 1 argument"); }
			return (SceneValue){0};
		}
		return (SceneValue){ .kind = SCENE_VAL_NUM, .num = real_floor(args[0].num) };
	}

	if (strcmp(name, "ceil") == 0)
	{
		if (arg_count != 1 || !scene_expect_val(ev, args[0], SCENE_VAL_NUM, line, col, "ceil"))
		{
			if (!ev->has_error) { scene_eval_error(ev, line, col, "ceil() expects 1 argument"); }
			return (SceneValue){0};
		}
		return (SceneValue){ .kind = SCENE_VAL_NUM, .num = real_ceil(args[0].num) };
	}

	if (strcmp(name, "trunc") == 0)
	{
		if (arg_count != 1 || !scene_expect_val(ev, args[0], SCENE_VAL_NUM, line, col, "trunc"))
		{
			if (!ev->has_error) { scene_eval_error(ev, line, col, "trunc() expects 1 argument"); }
			return (SceneValue){0};
		}
		return (SceneValue){ .kind = SCENE_VAL_NUM, .num = real_from_i64(real_to_i64(args[0].num)) };
	}

	if (strcmp(name, "min") == 0)
	{
		if (arg_count != 2 || !scene_expect_val(ev, args[0], SCENE_VAL_NUM, line, col, "min arg 1") ||
			!scene_expect_val(ev, args[1], SCENE_VAL_NUM, line, col, "min arg 2"))
		{
			if (!ev->has_error) { scene_eval_error(ev, line, col, "min() expects 2 arguments"); }
			return (SceneValue){0};
		}
		return (SceneValue){ .kind = SCENE_VAL_NUM, .num = real_min(args[0].num, args[1].num) };
	}

	if (strcmp(name, "max") == 0)
	{
		if (arg_count != 2 || !scene_expect_val(ev, args[0], SCENE_VAL_NUM, line, col, "max arg 1") ||
			!scene_expect_val(ev, args[1], SCENE_VAL_NUM, line, col, "max arg 2"))
		{
			if (!ev->has_error) { scene_eval_error(ev, line, col, "max() expects 2 arguments"); }
			return (SceneValue){0};
		}
		return (SceneValue){ .kind = SCENE_VAL_NUM, .num = real_max(args[0].num, args[1].num) };
	}

	if (strcmp(name, "rand") == 0)
	{
		if (arg_count != 2 || !scene_expect_val(ev, args[0], SCENE_VAL_NUM, line, col, "rand min") ||
			!scene_expect_val(ev, args[1], SCENE_VAL_NUM, line, col, "rand max"))
		{
			if (!ev->has_error) { scene_eval_error(ev, line, col, "rand(min, max) expects 2 arguments"); }
			return (SceneValue){0};
		}
		return (SceneValue){ .kind = SCENE_VAL_NUM, .num = scene_rng_range(ev, args[0].num, args[1].num) };
	}

	if (strcmp(name, "sphere") == 0)
	{
		if (arg_count != 1 || !scene_expect_val(ev, args[0], SCENE_VAL_NUM, line, col, "sphere radius"))
		{
			if (!ev->has_error) { scene_eval_error(ev, line, col, "sphere(radius) expects 1 argument"); }
			return (SceneValue){0};
		}
		if (!real_gt(args[0].num, REAL_ZERO))
		{
			scene_eval_error(ev, line, col, "sphere radius must be positive");
			return (SceneValue){0};
		}
		return (SceneValue){
			.kind = SCENE_VAL_SHAPE,
			.shape = { .type = SHAPE_TYPE_SPHERE, .radius = args[0].num },
		};
	}

	if (strcmp(name, "box") == 0)
	{
		if (arg_count != 1 || !scene_expect_val(ev, args[0], SCENE_VAL_VEC3, line, col, "box half_extents"))
		{
			if (!ev->has_error) { scene_eval_error(ev, line, col, "box(half_extents) expects 1 vec3 argument"); }
			return (SceneValue){0};
		}
		return (SceneValue){
			.kind = SCENE_VAL_SHAPE,
			.shape = { .type = SHAPE_TYPE_BOX, .half_extents = args[0].vec3 },
		};
	}

	if (strcmp(name, "convex") == 0)
	{
		if (arg_count != 1 || !scene_expect_val(ev, args[0], SCENE_VAL_LIST, line, col, "convex points"))
		{
			if (!ev->has_error) { scene_eval_error(ev, line, col, "convex(points_list) expects 1 list argument"); }
			return (SceneValue){0};
		}
		SceneList* list = args[0].list;
		const i32 count = sb_count(list->items);
		if (count < 4)
		{
			scene_eval_error(ev, line, col, "convex() requires at least 4 vec3 points, got %d", count);
			return (SceneValue){0};
		}
		Vec3* points = (Vec3*)scene_arena_alloc(ev->out->arena, (u64)count * sizeof(Vec3));
		for (i32 i = 0; i < count; ++i)
		{
			if (!scene_expect_val(ev, list->items[i], SCENE_VAL_VEC3, line, col, "convex point"))
			{
				return (SceneValue){0};
			}
			points[i] = list->items[i].vec3;
		}
		return (SceneValue){
			.kind = SCENE_VAL_SHAPE,
			.shape = {
				.type = SHAPE_TYPE_CONVEX,
				.convex_points = points,
				.num_convex_points = count,
			},
		};
	}

	if (strcmp(name, "push") == 0)
	{
		if (arg_count != 2 || !scene_expect_val(ev, args[0], SCENE_VAL_LIST, line, col, "push list"))
		{
			if (!ev->has_error) { scene_eval_error(ev, line, col, "push(list, value) expects 2 arguments"); }
			return (SceneValue){0};
		}
		sb_push(args[0].list->items, args[1]);
		return (SceneValue){ .kind = SCENE_VAL_NONE };
	}

	if (strcmp(name, "len") == 0)
	{
		if (arg_count != 1 || !scene_expect_val(ev, args[0], SCENE_VAL_LIST, line, col, "len list"))
		{
			if (!ev->has_error) { scene_eval_error(ev, line, col, "len(list) expects 1 argument"); }
			return (SceneValue){0};
		}
		return (SceneValue){ .kind = SCENE_VAL_NUM, .num = real_from_i32(sb_count(args[0].list->items)) };
	}

	if (strcmp(name, "pos_of") == 0)
	{
		if (arg_count != 1 || !scene_expect_val(ev, args[0], SCENE_VAL_ENTITY, line, col, "pos_of entity"))
		{
			if (!ev->has_error) { scene_eval_error(ev, line, col, "pos_of(entity) expects 1 argument"); }
			return (SceneValue){0};
		}
		Vec3 pos;
		Quat rot;
		scene_entity_world_pose(ev->out, args[0].entity_idx, &pos, &rot);
		return (SceneValue){ .kind = SCENE_VAL_VEC3, .vec3 = pos };
	}

	if (strcmp(name, "rot_of") == 0)
	{
		if (arg_count != 1 || !scene_expect_val(ev, args[0], SCENE_VAL_ENTITY, line, col, "rot_of entity"))
		{
			if (!ev->has_error) { scene_eval_error(ev, line, col, "rot_of(entity) expects 1 argument"); }
			return (SceneValue){0};
		}
		Vec3 pos;
		Quat rot;
		scene_entity_world_pose(ev->out, args[0].entity_idx, &pos, &rot);
		return (SceneValue){ .kind = SCENE_VAL_QUAT, .quat = rot };
	}

	if (strcmp(name, "local_to_world") == 0)
	{
		if (arg_count != 2 || !scene_expect_val(ev, args[0], SCENE_VAL_ENTITY, line, col, "local_to_world entity") ||
			!scene_expect_val(ev, args[1], SCENE_VAL_VEC3, line, col, "local_to_world offset"))
		{
			if (!ev->has_error) { scene_eval_error(ev, line, col, "local_to_world(entity, offset) expects 2 arguments"); }
			return (SceneValue){0};
		}
		Vec3 pos;
		Quat rot;
		scene_entity_world_pose(ev->out, args[0].entity_idx, &pos, &rot);
		return (SceneValue){
			.kind = SCENE_VAL_VEC3,
			.vec3 = vec3_add(quat_rotate_vec3(rot, args[1].vec3), pos),
		};
	}

	// User-defined template (`def`)
	const SceneStmt* def = scene_eval_lookup_def(ev, name);
	if (def)
	{
		if (arg_count != def->def_stmt.param_count)
		{
			scene_eval_error(ev, line, col, "'%s' expects %d argument(s), got %d",
				name, def->def_stmt.param_count, arg_count);
			return (SceneValue){0};
		}
		if (ev->call_depth >= SCENE_EVAL_MAX_CALL_DEPTH)
		{
			scene_eval_error(ev, line, col, "maximum template call depth exceeded in '%s'", name);
			return (SceneValue){0};
		}

		const i32 prev_frame_base = ev->frame_base;
		const i32 prev_scope_depth = ev->scope_depth;
		const i32 locals_mark = sb_count(ev->locals);

		ev->frame_base = locals_mark;
		ev->scope_depth = prev_scope_depth + 1;
		ev->call_depth++;

		const SceneIdentListNode* param = def->def_stmt.params;
		for (i32 i = 0; i < arg_count; ++i, param = param->next)
		{
			scene_eval_bind_var(ev, param->name, args[i]);
		}

		scene_eval_stmt_list(ev, def->def_stmt.body);

		ev->call_depth--;
		ev->scope_depth = prev_scope_depth;
		ev->frame_base = prev_frame_base;
		scene_eval_pop_locals(ev, locals_mark);

		return (SceneValue){ .kind = SCENE_VAL_NONE };
	}

	scene_eval_error(ev, line, col, "unknown function or template '%s'", name);
	return (SceneValue){0};
}

static bool scene_values_equal(SceneValue a, SceneValue b)
{
	if (a.kind != b.kind) { return false; }
	switch (a.kind)
	{
		case SCENE_VAL_NONE:   return true;
		case SCENE_VAL_NUM:    return real_eq(a.num, b.num);
		case SCENE_VAL_BOOL:   return a.boolean == b.boolean;
		case SCENE_VAL_STRING: return strcmp(a.string, b.string) == 0;
		case SCENE_VAL_VEC2:   return vec2_equals(a.vec2, b.vec2);
		case SCENE_VAL_VEC3:   return real_eq(a.vec3.x, b.vec3.x) && real_eq(a.vec3.y, b.vec3.y) && real_eq(a.vec3.z, b.vec3.z);
		case SCENE_VAL_ENTITY: return a.entity_idx == b.entity_idx;
		default:               return false;
	}
}

static SceneValue scene_eval_expr(SceneEval* ev, const SceneExpr* expr)
{
	if (ev->has_error || !expr) { return (SceneValue){0}; }

	switch (expr->kind)
	{
		case SCENE_EXPR_NUMBER:
			return (SceneValue){ .kind = SCENE_VAL_NUM, .num = expr->number_val };
		case SCENE_EXPR_BOOL:
			return (SceneValue){ .kind = SCENE_VAL_BOOL, .boolean = expr->bool_val };
		case SCENE_EXPR_STRING:
			return (SceneValue){ .kind = SCENE_VAL_STRING, .string = expr->string_val };
		case SCENE_EXPR_IDENT:
		{
			SceneValue v = {0};
			if (!scene_eval_lookup_var(ev, expr->ident_name, &v))
			{
				scene_eval_error(ev, expr->line, expr->col, "undefined identifier '%s'", expr->ident_name);
				return (SceneValue){0};
			}
			return v;
		}
		case SCENE_EXPR_LIST:
		{
			SceneList* list = scene_eval_new_list(ev);
			for (const SceneExprListNode* n = expr->list.items; n && !ev->has_error; n = n->next)
			{
				SceneValue item = scene_eval_expr(ev, n->expr);
				if (ev->has_error) { return (SceneValue){0}; }
				sb_push(list->items, item);
			}
			return (SceneValue){ .kind = SCENE_VAL_LIST, .list = list };
		}
		case SCENE_EXPR_ENTITY:
			return scene_eval_entity_expr(ev, expr);

		case SCENE_EXPR_UNARY:
		{
			SceneValue v = scene_eval_expr(ev, expr->unary.operand);
			if (ev->has_error) { return (SceneValue){0}; }
			if (expr->unary.op == SCENE_TOK_MINUS)
			{
				if (v.kind == SCENE_VAL_NUM)  { return (SceneValue){ .kind = SCENE_VAL_NUM, .num = real_neg(v.num) }; }
				if (v.kind == SCENE_VAL_VEC2) { return (SceneValue){ .kind = SCENE_VAL_VEC2, .vec2 = vec2_negate(v.vec2) }; }
				if (v.kind == SCENE_VAL_VEC3) { return (SceneValue){ .kind = SCENE_VAL_VEC3, .vec3 = vec3_negate(v.vec3) }; }
				scene_eval_error(ev, expr->line, expr->col, "cannot negate %s", scene_val_kind_name(v.kind));
				return (SceneValue){0};
			}
			if (expr->unary.op == SCENE_TOK_NOT)
			{
				if (!scene_expect_val(ev, v, SCENE_VAL_BOOL, expr->line, expr->col, "'!'")) { return (SceneValue){0}; }
				return (SceneValue){ .kind = SCENE_VAL_BOOL, .boolean = !v.boolean };
			}
			return (SceneValue){0};
		}

		case SCENE_EXPR_BINARY:
		{
			const SceneTokenKind op = expr->binary.op;

			// Short-circuit boolean operators
			if (op == SCENE_TOK_AND)
			{
				SceneValue l = scene_eval_expr(ev, expr->binary.left);
				if (!scene_expect_val(ev, l, SCENE_VAL_BOOL, expr->line, expr->col, "'&&' left")) { return (SceneValue){0}; }
				if (!l.boolean) { return (SceneValue){ .kind = SCENE_VAL_BOOL, .boolean = false }; }
				SceneValue r = scene_eval_expr(ev, expr->binary.right);
				if (!scene_expect_val(ev, r, SCENE_VAL_BOOL, expr->line, expr->col, "'&&' right")) { return (SceneValue){0}; }
				return (SceneValue){ .kind = SCENE_VAL_BOOL, .boolean = r.boolean };
			}
			if (op == SCENE_TOK_OR)
			{
				SceneValue l = scene_eval_expr(ev, expr->binary.left);
				if (!scene_expect_val(ev, l, SCENE_VAL_BOOL, expr->line, expr->col, "'||' left")) { return (SceneValue){0}; }
				if (l.boolean) { return (SceneValue){ .kind = SCENE_VAL_BOOL, .boolean = true }; }
				SceneValue r = scene_eval_expr(ev, expr->binary.right);
				if (!scene_expect_val(ev, r, SCENE_VAL_BOOL, expr->line, expr->col, "'||' right")) { return (SceneValue){0}; }
				return (SceneValue){ .kind = SCENE_VAL_BOOL, .boolean = r.boolean };
			}

			SceneValue l = scene_eval_expr(ev, expr->binary.left);
			if (ev->has_error) { return (SceneValue){0}; }
			SceneValue r = scene_eval_expr(ev, expr->binary.right);
			if (ev->has_error) { return (SceneValue){0}; }

			if (op == SCENE_TOK_EQ)  { return (SceneValue){ .kind = SCENE_VAL_BOOL, .boolean = scene_values_equal(l, r) }; }
			if (op == SCENE_TOK_NEQ) { return (SceneValue){ .kind = SCENE_VAL_BOOL, .boolean = !scene_values_equal(l, r) }; }

			if (op == SCENE_TOK_LT || op == SCENE_TOK_LE || op == SCENE_TOK_GT || op == SCENE_TOK_GE)
			{
				if (!scene_expect_val(ev, l, SCENE_VAL_NUM, expr->line, expr->col, "comparison left") ||
					!scene_expect_val(ev, r, SCENE_VAL_NUM, expr->line, expr->col, "comparison right"))
				{
					return (SceneValue){0};
				}
				bool res = false;
				if (op == SCENE_TOK_LT) { res = real_lt(l.num, r.num); }
				else if (op == SCENE_TOK_LE) { res = real_le(l.num, r.num); }
				else if (op == SCENE_TOK_GT) { res = real_gt(l.num, r.num); }
				else { res = real_ge(l.num, r.num); }
				return (SceneValue){ .kind = SCENE_VAL_BOOL, .boolean = res };
			}

			if (op == SCENE_TOK_PLUS)
			{
				if (l.kind == SCENE_VAL_NUM && r.kind == SCENE_VAL_NUM)
					return (SceneValue){ .kind = SCENE_VAL_NUM, .num = real_add(l.num, r.num) };
				if (l.kind == SCENE_VAL_VEC2 && r.kind == SCENE_VAL_VEC2)
					return (SceneValue){ .kind = SCENE_VAL_VEC2, .vec2 = vec2_add(l.vec2, r.vec2) };
				if (l.kind == SCENE_VAL_VEC3 && r.kind == SCENE_VAL_VEC3)
					return (SceneValue){ .kind = SCENE_VAL_VEC3, .vec3 = vec3_add(l.vec3, r.vec3) };
			}
			else if (op == SCENE_TOK_MINUS)
			{
				if (l.kind == SCENE_VAL_NUM && r.kind == SCENE_VAL_NUM)
					return (SceneValue){ .kind = SCENE_VAL_NUM, .num = real_sub(l.num, r.num) };
				if (l.kind == SCENE_VAL_VEC2 && r.kind == SCENE_VAL_VEC2)
					return (SceneValue){ .kind = SCENE_VAL_VEC2, .vec2 = vec2_sub(l.vec2, r.vec2) };
				if (l.kind == SCENE_VAL_VEC3 && r.kind == SCENE_VAL_VEC3)
					return (SceneValue){ .kind = SCENE_VAL_VEC3, .vec3 = vec3_sub(l.vec3, r.vec3) };
			}
			else if (op == SCENE_TOK_STAR)
			{
				if (l.kind == SCENE_VAL_NUM && r.kind == SCENE_VAL_NUM)
					return (SceneValue){ .kind = SCENE_VAL_NUM, .num = real_mul(l.num, r.num) };
				if (l.kind == SCENE_VAL_VEC2 && r.kind == SCENE_VAL_NUM)
					return (SceneValue){ .kind = SCENE_VAL_VEC2, .vec2 = vec2_scale(l.vec2, r.num) };
				if (l.kind == SCENE_VAL_NUM && r.kind == SCENE_VAL_VEC2)
					return (SceneValue){ .kind = SCENE_VAL_VEC2, .vec2 = vec2_scale(r.vec2, l.num) };
				if (l.kind == SCENE_VAL_VEC2 && r.kind == SCENE_VAL_VEC2)
					return (SceneValue){ .kind = SCENE_VAL_VEC2, .vec2 = vec2_new(real_mul(l.vec2.x, r.vec2.x), real_mul(l.vec2.y, r.vec2.y)) };
				if (l.kind == SCENE_VAL_VEC3 && r.kind == SCENE_VAL_NUM)
					return (SceneValue){ .kind = SCENE_VAL_VEC3, .vec3 = vec3_scale(l.vec3, r.num) };
				if (l.kind == SCENE_VAL_NUM && r.kind == SCENE_VAL_VEC3)
					return (SceneValue){ .kind = SCENE_VAL_VEC3, .vec3 = vec3_scale(r.vec3, l.num) };
				if (l.kind == SCENE_VAL_VEC3 && r.kind == SCENE_VAL_VEC3)
					return (SceneValue){ .kind = SCENE_VAL_VEC3, .vec3 = vec3_mul_componentwise(l.vec3, r.vec3) };
				if (l.kind == SCENE_VAL_QUAT && r.kind == SCENE_VAL_QUAT)
					return (SceneValue){ .kind = SCENE_VAL_QUAT, .quat = quat_mul(l.quat, r.quat) };
			}
			else if (op == SCENE_TOK_SLASH)
			{
				if (r.kind == SCENE_VAL_NUM && real_is_zero(r.num))
				{
					scene_eval_error(ev, expr->line, expr->col, "division by zero");
					return (SceneValue){0};
				}
				if (l.kind == SCENE_VAL_NUM && r.kind == SCENE_VAL_NUM)
					return (SceneValue){ .kind = SCENE_VAL_NUM, .num = real_div(l.num, r.num) };
				if (l.kind == SCENE_VAL_VEC2 && r.kind == SCENE_VAL_NUM)
					return (SceneValue){ .kind = SCENE_VAL_VEC2, .vec2 = vec2_scale(l.vec2, real_inv(r.num)) };
				if (l.kind == SCENE_VAL_VEC3 && r.kind == SCENE_VAL_NUM)
					return (SceneValue){ .kind = SCENE_VAL_VEC3, .vec3 = vec3_scale(l.vec3, real_inv(r.num)) };
			}
			else if (op == SCENE_TOK_PERCENT)
			{
				if (l.kind == SCENE_VAL_NUM && r.kind == SCENE_VAL_NUM)
				{
					if (real_is_zero(r.num))
					{
						scene_eval_error(ev, expr->line, expr->col, "modulo by zero");
						return (SceneValue){0};
					}
					const i64 q = real_to_i64(real_div(l.num, r.num));
					return (SceneValue){
						.kind = SCENE_VAL_NUM,
						.num = real_sub(l.num, real_mul(real_from_i64(q), r.num)),
					};
				}
			}

			scene_eval_error(ev, expr->line, expr->col, "invalid operands (%s, %s) for operator",
				scene_val_kind_name(l.kind), scene_val_kind_name(r.kind));
			return (SceneValue){0};
		}

		case SCENE_EXPR_TERNARY:
		{
			SceneValue cond = scene_eval_expr(ev, expr->ternary.cond);
			if (!scene_expect_val(ev, cond, SCENE_VAL_BOOL, expr->line, expr->col, "ternary condition"))
			{
				return (SceneValue){0};
			}
			return cond.boolean
				? scene_eval_expr(ev, expr->ternary.then_expr)
				: scene_eval_expr(ev, expr->ternary.else_expr);
		}

		case SCENE_EXPR_CALL:
		{
			if (expr->call.callee->kind != SCENE_EXPR_IDENT)
			{
				scene_eval_error(ev, expr->line, expr->col, "callee must be a function or template name");
				return (SceneValue){0};
			}
			const char* name = expr->call.callee->ident_name;
			SceneValue stack_args[16];
			SceneValue* args = stack_args;
			sbuffer(SceneValue) heap_args = NULL;
			if (expr->call.arg_count > (i32)ARRAY_COUNT(stack_args))
			{
				sb_reserve(heap_args, expr->call.arg_count);
				args = heap_args;
			}
			i32 idx = 0;
			for (const SceneExprListNode* n = expr->call.args; n && !ev->has_error; n = n->next)
			{
				args[idx++] = scene_eval_expr(ev, n->expr);
			}
			SceneValue result = {0};
			if (!ev->has_error)
			{
				result = scene_eval_builtin_call(ev, name, args, idx, expr->line, expr->col);
			}
			sb_free(heap_args);
			return result;
		}

		case SCENE_EXPR_INDEX:
		{
			SceneValue target = scene_eval_expr(ev, expr->index.target);
			SceneValue idx_val = scene_eval_expr(ev, expr->index.index);
			if (ev->has_error) { return (SceneValue){0}; }
			if (!scene_expect_val(ev, target, SCENE_VAL_LIST, expr->line, expr->col, "index target") ||
				!scene_expect_val(ev, idx_val, SCENE_VAL_NUM, expr->line, expr->col, "list index"))
			{
				return (SceneValue){0};
			}
			const i64 idx = real_to_i64(idx_val.num);
			const i32 count = sb_count(target.list->items);
			if (idx < 0 || idx >= count)
			{
				scene_eval_error(ev, expr->line, expr->col, "list index %lld out of range [0, %d)", (long long)idx, count);
				return (SceneValue){0};
			}
			return target.list->items[idx];
		}

		case SCENE_EXPR_MEMBER:
		{
			SceneValue target = scene_eval_expr(ev, expr->member.target);
			if (ev->has_error) { return (SceneValue){0}; }
			const char* m = expr->member.member;
			if (target.kind == SCENE_VAL_VEC2)
			{
				if (strcmp(m, "x") == 0) { return (SceneValue){ .kind = SCENE_VAL_NUM, .num = target.vec2.x }; }
				if (strcmp(m, "y") == 0) { return (SceneValue){ .kind = SCENE_VAL_NUM, .num = target.vec2.y }; }
			}
			else if (target.kind == SCENE_VAL_VEC3)
			{
				if (strcmp(m, "x") == 0 || strcmp(m, "r") == 0) { return (SceneValue){ .kind = SCENE_VAL_NUM, .num = target.vec3.x }; }
				if (strcmp(m, "y") == 0 || strcmp(m, "g") == 0) { return (SceneValue){ .kind = SCENE_VAL_NUM, .num = target.vec3.y }; }
				if (strcmp(m, "z") == 0 || strcmp(m, "b") == 0) { return (SceneValue){ .kind = SCENE_VAL_NUM, .num = target.vec3.z }; }
			}
			else if (target.kind == SCENE_VAL_QUAT)
			{
				if (strcmp(m, "x") == 0) { return (SceneValue){ .kind = SCENE_VAL_NUM, .num = target.quat.x }; }
				if (strcmp(m, "y") == 0) { return (SceneValue){ .kind = SCENE_VAL_NUM, .num = target.quat.y }; }
				if (strcmp(m, "z") == 0) { return (SceneValue){ .kind = SCENE_VAL_NUM, .num = target.quat.z }; }
				if (strcmp(m, "w") == 0) { return (SceneValue){ .kind = SCENE_VAL_NUM, .num = target.quat.w }; }
			}
			else if (target.kind == SCENE_VAL_LIST)
			{
				if (strcmp(m, "len") == 0) { return (SceneValue){ .kind = SCENE_VAL_NUM, .num = real_from_i32(sb_count(target.list->items)) }; }
			}
			scene_eval_error(ev, expr->line, expr->col, "no member '.%s' on %s", m, scene_val_kind_name(target.kind));
			return (SceneValue){0};
		}
	}
	return (SceneValue){0};
}

static void scene_eval_constraint_stmt(SceneEval* ev, const SceneStmt* stmt)
{
	const char* type_name = stmt->constraint_stmt.type_name;
	SceneConstraintDesc desc = {0};
	desc.entity_a = -1;
	desc.entity_b = -1;

	bool is_motor = false;
	if (strcmp(type_name, "distance") == 0)         { desc.type = PHYSICS_CONSTRAINT_TYPE_DISTANCE; }
	else if (strcmp(type_name, "orientation") == 0) { desc.type = PHYSICS_CONSTRAINT_TYPE_ORIENTATION; }
	else if (strcmp(type_name, "hinge") == 0)       { desc.type = PHYSICS_CONSTRAINT_TYPE_HINGE; }
	else if (strcmp(type_name, "motor") == 0)       { desc.type = PHYSICS_CONSTRAINT_TYPE_HINGE; is_motor = true; }
	else if (strcmp(type_name, "cv") == 0)          { desc.type = PHYSICS_CONSTRAINT_TYPE_CONSTANT_VELOCITY; }
	else
	{
		scene_eval_error(ev, stmt->line, stmt->col, "unknown constraint type '%s'", type_name);
		return;
	}

	bool has_axis = false;
	bool has_swing_u = false;
	bool has_anchor_a = false;
	bool has_anchor_b = false;

	for (const SceneField* f = stmt->constraint_stmt.fields; f && !ev->has_error; f = f->next)
	{
		if (f->is_block)
		{
			scene_eval_error(ev, f->line, f->col, "unexpected nested block '%s' in constraint", f->name);
			return;
		}
		SceneValue v = scene_eval_expr(ev, f->value);
		if (ev->has_error) { return; }

		if (strcmp(f->name, "a") == 0 || strcmp(f->name, "body_a") == 0)
		{
			if (!scene_expect_val(ev, v, SCENE_VAL_ENTITY, f->line, f->col, "constraint.a")) { return; }
			desc.entity_a = v.entity_idx;
		}
		else if (strcmp(f->name, "b") == 0 || strcmp(f->name, "body_b") == 0)
		{
			if (!scene_expect_val(ev, v, SCENE_VAL_ENTITY, f->line, f->col, "constraint.b")) { return; }
			desc.entity_b = v.entity_idx;
		}
		else if (strcmp(f->name, "pivot") == 0)
		{
			if (!scene_expect_val(ev, v, SCENE_VAL_VEC3, f->line, f->col, "constraint.pivot")) { return; }
			desc.pivot = v.vec3;
			desc.has_pivot = true;
		}
		else if (strcmp(f->name, "anchor_a") == 0)
		{
			if (!scene_expect_val(ev, v, SCENE_VAL_VEC3, f->line, f->col, "constraint.anchor_a")) { return; }
			desc.anchor_a = v.vec3;
			has_anchor_a = true;
		}
		else if (strcmp(f->name, "anchor_b") == 0)
		{
			if (!scene_expect_val(ev, v, SCENE_VAL_VEC3, f->line, f->col, "constraint.anchor_b")) { return; }
			desc.anchor_b = v.vec3;
			has_anchor_b = true;
		}
		else if (strcmp(f->name, "axis") == 0 || strcmp(f->name, "twist_axis") == 0)
		{
			if (!scene_expect_val(ev, v, SCENE_VAL_VEC3, f->line, f->col, "constraint.axis")) { return; }
			desc.axis = v.vec3;
			has_axis = true;
		}
		else if (strcmp(f->name, "swing_u") == 0)
		{
			if (!scene_expect_val(ev, v, SCENE_VAL_VEC3, f->line, f->col, "constraint.swing_u")) { return; }
			desc.swing_u = v.vec3;
			has_swing_u = true;
		}
		else if (strcmp(f->name, "limits") == 0)
		{
			if (!scene_expect_val(ev, v, SCENE_VAL_VEC2, f->line, f->col, "constraint.limits")) { return; }
			desc.limits = vec2_new(degrees_to_radians(v.vec2.x), degrees_to_radians(v.vec2.y));
			desc.limited = true;
		}
		else if (strcmp(f->name, "speed") == 0 || strcmp(f->name, "motor_speed") == 0)
		{
			if (!scene_expect_val(ev, v, SCENE_VAL_NUM, f->line, f->col, "constraint.speed")) { return; }
			desc.motor_speed = v.num;
			desc.has_motor_speed = true;
		}
		else
		{
			scene_eval_error(ev, f->line, f->col, "unknown field '%s' in constraint %s", f->name, type_name);
			return;
		}
	}

	if (desc.entity_a < 0 || desc.entity_b < 0)
	{
		scene_eval_error(ev, stmt->line, stmt->col, "constraint %s requires both 'a' and 'b' entities", type_name);
		return;
	}
	if (!ev->out->entities[desc.entity_a].has_physics_body || !ev->out->entities[desc.entity_b].has_physics_body)
	{
		scene_eval_error(ev, stmt->line, stmt->col, "constraint %s bodies must have physics_body components", type_name);
		return;
	}

	if (desc.type == PHYSICS_CONSTRAINT_TYPE_DISTANCE)
	{
		if (has_anchor_a || has_anchor_b)
		{
			if (!has_anchor_a || !has_anchor_b)
			{
				scene_eval_error(ev, stmt->line, stmt->col, "constraint distance requires both anchor_a and anchor_b");
				return;
			}
			desc.has_anchors = true;
		}
		else if (!desc.has_pivot)
		{
			scene_eval_error(ev, stmt->line, stmt->col, "constraint distance requires 'pivot' (or anchor_a/anchor_b)");
			return;
		}
	}
	else if (desc.type == PHYSICS_CONSTRAINT_TYPE_HINGE)
	{
		if (!desc.has_pivot || !has_axis)
		{
			scene_eval_error(ev, stmt->line, stmt->col, "constraint %s requires 'pivot' and 'axis'", type_name);
			return;
		}
		if (is_motor && !desc.has_motor_speed)
		{
			scene_eval_error(ev, stmt->line, stmt->col, "constraint motor requires 'speed'");
			return;
		}
		if (desc.limited && (real_lt(desc.limits.x, real_neg(PI)) || real_gt(desc.limits.x, desc.limits.y) || real_gt(desc.limits.y, PI)))
		{
			scene_eval_error(ev, stmt->line, stmt->col, "hinge limits must satisfy -180 <= min <= max <= 180");
			return;
		}
	}
	else if (desc.type == PHYSICS_CONSTRAINT_TYPE_CONSTANT_VELOCITY)
	{
		if (!desc.has_pivot || !has_axis)
		{
			scene_eval_error(ev, stmt->line, stmt->col, "constraint cv requires 'pivot' and 'axis'");
			return;
		}
		if (desc.limited && !has_swing_u)
		{
			scene_eval_error(ev, stmt->line, stmt->col, "limited cv constraint requires 'swing_u'");
			return;
		}
		if (desc.limited && (desc.limits.x.raw < 0 || real_gt(desc.limits.x, PI) || desc.limits.y.raw < 0 || real_gt(desc.limits.y, PI)))
		{
			scene_eval_error(ev, stmt->line, stmt->col, "cv swing limits must be in [0, 180] degrees");
			return;
		}
	}

	sb_push(ev->out->constraints, desc);
}

static void scene_eval_stmt(SceneEval* ev, const SceneStmt* stmt)
{
	if (ev->has_error || !stmt) { return; }

	switch (stmt->kind)
	{
		case SCENE_STMT_SCENE:
		{
			for (const SceneField* f = stmt->scene_block.fields; f && !ev->has_error; f = f->next)
			{
				if (f->is_block)
				{
					scene_eval_error(ev, f->line, f->col, "unexpected nested block '%s' in scene settings", f->name);
					return;
				}
				SceneValue v = scene_eval_expr(ev, f->value);
				if (ev->has_error) { return; }

				if (strcmp(f->name, "sun_direction") == 0)
				{
					if (!scene_expect_val(ev, v, SCENE_VAL_VEC3, f->line, f->col, "scene.sun_direction")) { return; }
					ev->out->sun_direction = vec3_normalize(v.vec3);
					ev->out->has_sun_direction = true;
				}
				else if (strcmp(f->name, "seed") == 0)
				{
					if (!scene_expect_val(ev, v, SCENE_VAL_NUM, f->line, f->col, "scene.seed")) { return; }
					ev->out->seed = (u64)real_to_i64(v.num);
					ev->rng_state = ev->out->seed;
				}
				else
				{
					scene_eval_error(ev, f->line, f->col, "unknown scene setting '%s'", f->name);
					return;
				}
			}
			break;
		}

		case SCENE_STMT_LET:
		{
			SceneValue v = scene_eval_expr(ev, stmt->let_stmt.value);
			if (ev->has_error) { return; }
			scene_eval_bind_var(ev, stmt->let_stmt.name, v);
			break;
		}

		case SCENE_STMT_FOR_RANGE:
		{
			SceneValue start_v = scene_eval_expr(ev, stmt->for_range.start);
			SceneValue end_v = scene_eval_expr(ev, stmt->for_range.end);
			real step = REAL_ONE;
			if (stmt->for_range.step)
			{
				SceneValue step_v = scene_eval_expr(ev, stmt->for_range.step);
				if (!scene_expect_val(ev, step_v, SCENE_VAL_NUM, stmt->line, stmt->col, "for step")) { return; }
				step = step_v.num;
			}
			if (!scene_expect_val(ev, start_v, SCENE_VAL_NUM, stmt->line, stmt->col, "for start") ||
				!scene_expect_val(ev, end_v, SCENE_VAL_NUM, stmt->line, stmt->col, "for end"))
			{
				return;
			}
			if (real_is_zero(step))
			{
				scene_eval_error(ev, stmt->line, stmt->col, "for loop step cannot be zero");
				return;
			}

			const bool ascending = real_is_pos(step);
			i32 iters = 0;
			for (real cur = start_v.num;
				!ev->has_error && (ascending ? real_lt(cur, end_v.num) : real_gt(cur, end_v.num));
				cur = real_add(cur, step))
			{
				if (++iters > SCENE_EVAL_MAX_LOOP_ITERS)
				{
					scene_eval_error(ev, stmt->line, stmt->col, "for loop exceeded maximum iteration count (%d)", SCENE_EVAL_MAX_LOOP_ITERS);
					return;
				}
				const i32 locals_mark = sb_count(ev->locals);
				ev->scope_depth++;
				scene_eval_bind_var(ev, stmt->for_range.var_name, (SceneValue){ .kind = SCENE_VAL_NUM, .num = cur });
				scene_eval_stmt_list(ev, stmt->for_range.body);
				ev->scope_depth--;
				scene_eval_pop_locals(ev, locals_mark);
			}
			break;
		}

		case SCENE_STMT_FOR_LIST:
		{
			SceneValue iter_v = scene_eval_expr(ev, stmt->for_list.iterable);
			if (!scene_expect_val(ev, iter_v, SCENE_VAL_LIST, stmt->line, stmt->col, "for-in iterable")) { return; }
			const i32 count = sb_count(iter_v.list->items);
			for (i32 i = 0; i < count && !ev->has_error; ++i)
			{
				const i32 locals_mark = sb_count(ev->locals);
				ev->scope_depth++;
				scene_eval_bind_var(ev, stmt->for_list.var_name, iter_v.list->items[i]);
				scene_eval_stmt_list(ev, stmt->for_list.body);
				ev->scope_depth--;
				scene_eval_pop_locals(ev, locals_mark);
			}
			break;
		}

		case SCENE_STMT_IF:
		{
			SceneValue cond = scene_eval_expr(ev, stmt->if_stmt.cond);
			if (!scene_expect_val(ev, cond, SCENE_VAL_BOOL, stmt->line, stmt->col, "if condition")) { return; }
			const SceneStmt* branch = cond.boolean ? stmt->if_stmt.then_body : stmt->if_stmt.else_body;
			if (branch)
			{
				const i32 locals_mark = sb_count(ev->locals);
				ev->scope_depth++;
				scene_eval_stmt_list(ev, branch);
				ev->scope_depth--;
				scene_eval_pop_locals(ev, locals_mark);
			}
			break;
		}

		case SCENE_STMT_DEF:
		{
			sb_push(ev->defs, ((SceneDefEntry){ .name = stmt->def_stmt.name, .stmt = stmt }));
			break;
		}

		case SCENE_STMT_CONSTRAINT:
			scene_eval_constraint_stmt(ev, stmt);
			break;

		case SCENE_STMT_EXPR:
			(void)scene_eval_expr(ev, stmt->expr_stmt.expr);
			break;
	}
}

static void scene_eval_stmt_list(SceneEval* ev, const SceneStmt* stmts)
{
	for (const SceneStmt* s = stmts; s && !ev->has_error; s = s->next)
	{
		scene_eval_stmt(ev, s);
	}
}

static bool scene_parse_and_eval(const char* source, SceneData* out_data, char* error_buf, size_t error_buf_size)
{
	assert(source && out_data);
	*out_data = (SceneData){0};
	out_data->seed = 1;
	out_data->sun_direction = vec3_normalize(vec3_new(REAL(-0.55), REAL_ONE, REAL(0.4)));
	out_data->arena = arena_create(&(ArenaDesc){ .size = 16 KiB, .allow_growth = true });

	Arena* scratch = arena_create(&(ArenaDesc){ .size = 32 KiB, .allow_growth = true });
	SceneAst ast = {0};
	if (!scene_parse(source, scratch, &ast, error_buf, error_buf_size))
	{
		arena_destroy(&scratch);
		scene_data_destroy(out_data);
		return false;
	}

	SceneEval ev = {
		.out = out_data,
		.scratch = scratch,
		.rng_state = out_data->seed,
		.error_buf = error_buf,
		.error_buf_size = error_buf_size,
	};

	scene_eval_stmt_list(&ev, ast.statements);

	for (i32 i = 0; i < sb_count(ev.allocated_lists); ++i)
	{
		sb_free(ev.allocated_lists[i]->items);
	}
	sb_free(ev.allocated_lists);
	sb_free(ev.globals);
	sb_free(ev.locals);
	sb_free(ev.defs);
	arena_destroy(&scratch);

	if (ev.has_error)
	{
		scene_data_destroy(out_data);
		return false;
	}
	return true;
}

static bool scene_parse_and_eval_file(const char* path, SceneData* out_data, char* error_buf, size_t error_buf_size)
{
	FILE* f = fopen(path, "rb");
	if (!f)
	{
		if (error_buf && error_buf_size > 0)
		{
			snprintf(error_buf, error_buf_size, "failed to open scene file '%s'", path);
		}
		return false;
	}
	fseek(f, 0L, SEEK_END);
	const long raw_size = ftell(f);
	rewind(f);
	if (raw_size < 0)
	{
		fclose(f);
		if (error_buf && error_buf_size > 0)
		{
			snprintf(error_buf, error_buf_size, "failed to read scene file '%s'", path);
		}
		return false;
	}
	const size_t file_size = (size_t)raw_size;
	char* source = (char*)FCS_MEM_ALLOC_ZEROED(file_size + 1);
	if (file_size > 0 && fread(source, 1, file_size, f) != file_size)
	{
		fclose(f);
		FCS_MEM_FREE(source);
		if (error_buf && error_buf_size > 0)
		{
			snprintf(error_buf, error_buf_size, "failed to read scene file '%s'", path);
		}
		return false;
	}
	fclose(f);
	source[file_size] = '\0';

	const bool ok = scene_parse_and_eval(source, out_data, error_buf, error_buf_size);
	FCS_MEM_FREE(source);
	return ok;
}
