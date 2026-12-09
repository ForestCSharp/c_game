#pragma once

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "basic_types.h"
#include "math/math_lib.h"
#include "scene/scene_eval.h"
#include "stretchy_buffer.h"

static void scene_write_f64(FILE* f, f64 v)
{
	if (fabs(v) < 1e-6) { v = 0.0; }
	fprintf(f, "%.6g", v);
}

static void scene_write_real(FILE* f, real v)
{
	scene_write_f64(f, real_to_f64(v));
}

static void scene_write_vec2(FILE* f, Vec2 v)
{
	fprintf(f, "vec2(");
	scene_write_real(f, v.x);
	fprintf(f, ", ");
	scene_write_real(f, v.y);
	fprintf(f, ")");
}

static void scene_write_vec3(FILE* f, Vec3 v)
{
	fprintf(f, "vec3(");
	scene_write_real(f, v.x);
	fprintf(f, ", ");
	scene_write_real(f, v.y);
	fprintf(f, ", ");
	scene_write_real(f, v.z);
	fprintf(f, ")");
}

static void scene_write_gpu_vec3(FILE* f, GpuVec3 v)
{
	fprintf(f, "vec3(");
	scene_write_f64(f, (f64)v.x);
	fprintf(f, ", ");
	scene_write_f64(f, (f64)v.y);
	fprintf(f, ", ");
	scene_write_f64(f, (f64)v.z);
	fprintf(f, ")");
}

static bool scene_quat_is_identity(Quat q)
{
	const Quat n = quat_normalize(q);
	const f64 w = fabs(real_to_f64(n.w));
	return w >= 0.999999;
}

static void scene_write_quat(FILE* f, Quat q)
{
	Quat n = quat_normalize(q);
	if (real_lt(n.w, REAL_ZERO))
	{
		n = quat_scale(n, REAL_NEG_ONE);
	}
	const f64 w = CLAMP(real_to_f64(n.w), -1.0, 1.0);
	const f64 angle_deg = 2.0 * acos(w) * (180.0 / 3.14159265358979323846);
	const Vec3 v = vec3_new(n.x, n.y, n.z);
	const real vlen = vec3_length(v);
	if (angle_deg < 1e-4 || real_lt(vlen, REAL(1e-6)))
	{
		fprintf(f, "quat_identity()");
		return;
	}
	const Vec3 axis = vec3_scale(v, real_inv(vlen));
	fprintf(f, "quat_axis_angle(");
	scene_write_vec3(f, axis);
	fprintf(f, ", ");
	scene_write_f64(f, angle_deg);
	fprintf(f, ")");
}

static void scene_write_escaped_string(FILE* f, const char* s)
{
	fputc('"', f);
	for (const char* p = s; p && *p; ++p)
	{
		if (*p == '\\' || *p == '"') { fputc('\\', f); }
		fputc(*p, f);
	}
	fputc('"', f);
}

static bool scene_write_data_file(const char* path, const SceneData* data, char* error_buf, size_t error_buf_size)
{
	assert(path && data);
	FILE* f = fopen(path, "wb");
	if (!f)
	{
		if (error_buf && error_buf_size > 0)
		{
			snprintf(error_buf, error_buf_size, "failed to open '%s' for writing", path);
		}
		return false;
	}

	const i64 count = sb_count(data->entities);

	// Determine which entities are referenced by a parent link or constraint so unnamed targets get synthesized IDs.
	sbuffer(bool) needs_name = NULL;
	sb_reserve(needs_name, (i32)count);
	for (i64 i = 0; i < count; ++i) { sb_push(needs_name, data->entities[i].name != NULL); }
	for (i64 i = 0; i < count; ++i)
	{
		if (data->entities[i].has_transform && data->entities[i].transform.parent_entity >= 0)
		{
			needs_name[data->entities[i].transform.parent_entity] = true;
		}
	}
	for (i32 i = 0; i < sb_count(data->constraints); ++i)
	{
		const SceneConstraintDesc* c = &data->constraints[i];
		if (c->entity_a >= 0 && c->entity_a < count) { needs_name[c->entity_a] = true; }
		if (c->entity_b >= 0 && c->entity_b < count) { needs_name[c->entity_b] = true; }
	}

	// Build resolved names array
	char (*auto_names)[32] = count > 0 ? FCS_MEM_ALLOC_ZEROED((size_t)count * 32) : NULL;
	sbuffer(const char*) entity_names = NULL;
	sb_reserve(entity_names, (i32)count);
	for (i64 i = 0; i < count; ++i)
	{
		if (data->entities[i].name)
		{
			sb_push(entity_names, data->entities[i].name);
		}
		else if (needs_name[i])
		{
			snprintf(auto_names[i], 32, "entity_%lld", (long long)i);
			sb_push(entity_names, (const char*)auto_names[i]);
		}
		else
		{
			sb_push(entity_names, (const char*)NULL);
		}
	}

	fprintf(f, "scene {\n");
	fprintf(f, "\tseed: %llu\n", (unsigned long long)data->seed);
	fprintf(f, "\tsun_direction: ");
	scene_write_vec3(f, data->sun_direction);
	fprintf(f, "\n}\n");

	for (i64 i = 0; i < count; ++i)
	{
		const SceneEntityDesc* e = &data->entities[i];
		fprintf(f, "\nentity ");
		if (entity_names[i]) { fprintf(f, "%s ", entity_names[i]); }
		fprintf(f, "{\n");

		if (e->has_transform)
		{
			const SceneTransformDesc* t = &e->transform;
			fprintf(f, "\ttransform {\n");
			if (!vec3_nearly_equal(t->trs.translation, vec3_zero))
			{
				fprintf(f, "\t\tpos: "); scene_write_vec3(f, t->trs.translation); fprintf(f, "\n");
			}
			if (!scene_quat_is_identity(t->trs.rotation))
			{
				fprintf(f, "\t\trot: "); scene_write_quat(f, t->trs.rotation); fprintf(f, "\n");
			}
			if (!vec3_nearly_equal(t->trs.scale, vec3_one))
			{
				fprintf(f, "\t\tscale: "); scene_write_vec3(f, t->trs.scale); fprintf(f, "\n");
			}
			if (t->parent_entity >= 0)
			{
				fprintf(f, "\t\tparent: %s\n", entity_names[t->parent_entity]);
			}
			if (t->ignore_translation) { fprintf(f, "\t\tignore_translation: true\n"); }
			if (t->ignore_rotation)    { fprintf(f, "\t\tignore_rotation: true\n"); }
			if (t->ignore_scale)       { fprintf(f, "\t\tignore_scale: true\n"); }
			fprintf(f, "\t}\n");
		}

		if (e->has_static_model)
		{
			fprintf(f, "\tstatic_model {\n");
			fprintf(f, "\t\tpath: "); scene_write_escaped_string(f, e->static_model.path); fprintf(f, "\n");
			if (e->static_model.disable_shadow_casting) { fprintf(f, "\t\tcast_shadows: false\n"); }
			fprintf(f, "\t}\n");
		}

		if (e->has_animated_model)
		{
			fprintf(f, "\tanimated_model {\n");
			fprintf(f, "\t\tpath: "); scene_write_escaped_string(f, e->animated_model.path); fprintf(f, "\n");
			if (!real_nearly_equal(e->animated_model.animation_rate, REAL_ONE))
			{
				fprintf(f, "\t\trate: "); scene_write_real(f, e->animated_model.animation_rate); fprintf(f, "\n");
			}
			if (!real_nearly_zero(e->animated_model.current_anim_time))
			{
				fprintf(f, "\t\tstart_time: "); scene_write_real(f, e->animated_model.current_anim_time); fprintf(f, "\n");
			}
			if (e->animated_model.disable_shadow_casting) { fprintf(f, "\t\tcast_shadows: false\n"); }
			fprintf(f, "\t}\n");
		}

		if (e->has_camera)
		{
			fprintf(f, "\tcamera {\n");
			fprintf(f, "\t\tup: "); scene_write_vec3(f, e->camera.up); fprintf(f, "\n");
			fprintf(f, "\t\tforward: "); scene_write_vec3(f, e->camera.forward); fprintf(f, "\n");
			fprintf(f, "\t\tfov: "); scene_write_f64(f, (f64)e->camera.fov); fprintf(f, "\n");
			fprintf(f, "\t}\n");
		}

		if (e->has_player_control)
		{
			fprintf(f, "\tplayer_control {\n");
			fprintf(f, "\t\tmove_speed: "); scene_write_real(f, e->player_control.move_speed); fprintf(f, "\n");
			fprintf(f, "\t}\n");
		}

		if (e->has_physics_body)
		{
			const ScenePhysicsBodyDesc* pb = &e->physics_body;
			fprintf(f, "\tphysics_body {\n");
			fprintf(f, "\t\tpos: "); scene_write_vec3(f, pb->position); fprintf(f, "\n");
			if (!scene_quat_is_identity(pb->orientation))
			{
				fprintf(f, "\t\trot: "); scene_write_quat(f, pb->orientation); fprintf(f, "\n");
			}
			if (!vec3_nearly_equal(pb->linear_velocity, vec3_zero))
			{
				fprintf(f, "\t\tlinear_velocity: "); scene_write_vec3(f, pb->linear_velocity); fprintf(f, "\n");
			}
			if (!vec3_nearly_equal(pb->angular_velocity, vec3_zero))
			{
				fprintf(f, "\t\tangular_velocity: "); scene_write_vec3(f, pb->angular_velocity); fprintf(f, "\n");
			}

			fprintf(f, "\t\tshape: ");
			switch (pb->shape.type)
			{
				case SHAPE_TYPE_SPHERE:
					fprintf(f, "sphere("); scene_write_real(f, pb->shape.radius); fprintf(f, ")\n");
					break;
				case SHAPE_TYPE_BOX:
					fprintf(f, "box("); scene_write_vec3(f, pb->shape.half_extents); fprintf(f, ")\n");
					break;
				case SHAPE_TYPE_CONVEX:
					fprintf(f, "convex([\n");
					for (i32 p = 0; p < pb->shape.num_convex_points; ++p)
					{
						fprintf(f, "\t\t\t"); scene_write_vec3(f, pb->shape.convex_points[p]); fprintf(f, ",\n");
					}
					fprintf(f, "\t\t])\n");
					break;
			}

			fprintf(f, "\t\tinv_mass: "); scene_write_real(f, pb->inverse_mass); fprintf(f, "\n");
			if (!real_nearly_zero(pb->elasticity))
			{
				fprintf(f, "\t\telasticity: "); scene_write_real(f, pb->elasticity); fprintf(f, "\n");
			}
			if (!real_nearly_zero(pb->friction))
			{
				fprintf(f, "\t\tfriction: "); scene_write_real(f, pb->friction); fprintf(f, "\n");
			}
			fprintf(f, "\t\tcolor: "); scene_write_gpu_vec3(f, pb->debug_color); fprintf(f, "\n");
			if (pb->hide_debug_draw) { fprintf(f, "\t\tdebug_draw: false\n"); }
			if (real_gt(pb->mover.period, REAL_ZERO))
			{
				fprintf(f, "\t\tmover {\n");
				fprintf(f, "\t\t\ttravel: "); scene_write_vec3(f, pb->mover.travel); fprintf(f, "\n");
				fprintf(f, "\t\t\tperiod: "); scene_write_real(f, pb->mover.period); fprintf(f, "\n");
				fprintf(f, "\t\t}\n");
			}
			fprintf(f, "\t}\n");
		}

		if (e->has_array)
		{
			const SceneArrayDesc* arr = &e->array;
			fprintf(f, "\tarray {\n");
			fprintf(f, "\t\tcount: vec3(%d, %d, %d)\n", arr->count_x, arr->count_y, arr->count_z);
			fprintf(f, "\t\toffset: "); scene_write_vec3(f, arr->offset); fprintf(f, "\n");
			if (arr->has_alt_color)
			{
				fprintf(f, "\t\talt_color: "); scene_write_gpu_vec3(f, arr->alt_color); fprintf(f, "\n");
			}
			fprintf(f, "\t}\n");
		}

		if (e->has_scatter)
		{
			const SceneScatterDesc* sc = &e->scatter;
			fprintf(f, "\tscatter {\n");
			fprintf(f, "\t\tcount: %d\n", sc->count);
			fprintf(f, "\t\tbounds: "); scene_write_vec3(f, sc->bounds); fprintf(f, "\n");
			fprintf(f, "\t\tseed: %llu\n", (unsigned long long)sc->seed);
			if (sc->has_anim_rate_range)
			{
				fprintf(f, "\t\tanim_rate_range: "); scene_write_vec2(f, sc->anim_rate_range); fprintf(f, "\n");
			}
			fprintf(f, "\t}\n");
		}

		fprintf(f, "}\n");
	}

	for (i32 i = 0; i < sb_count(data->constraints); ++i)
	{
		const SceneConstraintDesc* c = &data->constraints[i];
		if (c->entity_a < 0 || c->entity_b < 0 || c->entity_a >= count || c->entity_b >= count) { continue; }
		const char* name_a = entity_names[c->entity_a];
		const char* name_b = entity_names[c->entity_b];
		if (!name_a || !name_b) { continue; }

		if (c->type == PHYSICS_CONSTRAINT_TYPE_DISTANCE)
		{
			fprintf(f, "\nconstraint distance {\n");
			fprintf(f, "\ta: %s\n\tb: %s\n", name_a, name_b);
			if (c->has_anchors)
			{
				fprintf(f, "\tanchor_a: "); scene_write_vec3(f, c->anchor_a); fprintf(f, "\n");
				fprintf(f, "\tanchor_b: "); scene_write_vec3(f, c->anchor_b); fprintf(f, "\n");
			}
			else
			{
				fprintf(f, "\tpivot: "); scene_write_vec3(f, c->pivot); fprintf(f, "\n");
			}
			fprintf(f, "}\n");
		}
		else if (c->type == PHYSICS_CONSTRAINT_TYPE_ORIENTATION)
		{
			fprintf(f, "\nconstraint orientation {\n");
			fprintf(f, "\ta: %s\n\tb: %s\n", name_a, name_b);
			fprintf(f, "}\n");
		}
		else if (c->type == PHYSICS_CONSTRAINT_TYPE_HINGE)
		{
			const bool is_motor_only = c->has_motor_speed && !c->limited;
			fprintf(f, "\nconstraint %s {\n", is_motor_only ? "motor" : "hinge");
			fprintf(f, "\ta: %s\n\tb: %s\n", name_a, name_b);
			fprintf(f, "\tpivot: "); scene_write_vec3(f, c->pivot); fprintf(f, "\n");
			fprintf(f, "\taxis: "); scene_write_vec3(f, c->axis); fprintf(f, "\n");
			if (c->limited)
			{
				fprintf(f, "\tlimits: ");
				scene_write_vec2(f, vec2_new(radians_to_degrees(c->limits.x), radians_to_degrees(c->limits.y)));
				fprintf(f, "\n");
			}
			if (c->has_motor_speed)
			{
				fprintf(f, "\tspeed: "); scene_write_real(f, c->motor_speed); fprintf(f, "\n");
			}
			fprintf(f, "}\n");
		}
		else if (c->type == PHYSICS_CONSTRAINT_TYPE_CONSTANT_VELOCITY)
		{
			fprintf(f, "\nconstraint cv {\n");
			fprintf(f, "\ta: %s\n\tb: %s\n", name_a, name_b);
			fprintf(f, "\tpivot: "); scene_write_vec3(f, c->pivot); fprintf(f, "\n");
			fprintf(f, "\taxis: "); scene_write_vec3(f, c->axis); fprintf(f, "\n");
			if (c->limited)
			{
				fprintf(f, "\tswing_u: "); scene_write_vec3(f, c->swing_u); fprintf(f, "\n");
				fprintf(f, "\tlimits: ");
				scene_write_vec2(f, vec2_new(radians_to_degrees(c->limits.x), radians_to_degrees(c->limits.y)));
				fprintf(f, "\n");
			}
			fprintf(f, "}\n");
		}
	}

	fclose(f);
	sb_free(needs_name);
	sb_free(entity_names);
	if (auto_names) { FCS_MEM_FREE(auto_names); }
	return true;
}
