#pragma once

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#include <windows.h>
#else
#include <dirent.h>
#endif

#include "basic_types.h"
#include "editor/picking.h"
#include "gltf.h"
#include "math/math_lib.h"
#include "memory/allocator.h"
#include "stretchy_buffer.h"

typedef enum MeshGalleryAssetKind
{
	MESH_GALLERY_ASSET_INVALID = 0,
	MESH_GALLERY_ASSET_STATIC,
	MESH_GALLERY_ASSET_SKINNED,
} MeshGalleryAssetKind;

typedef struct MeshGalleryCatalogEntry
{
	char path[256];
	char label[96];
	MeshGalleryAssetKind kind;
} MeshGalleryCatalogEntry;

typedef struct MeshGalleryLayout
{
	i32 count;
	i32 cols;
	i32 rows;
	real cell_w;
	real cell_h;
	real target_mesh_size;
	Vec3 cam_pos;
	Vec3 cam_forward;
	Vec3 cam_up;
	f32 cam_fov;
} MeshGalleryLayout;

static bool mesh_gallery_has_glb_extension(const char* name)
{
	if (!name) { return false; }
	const size_t len = strlen(name);
	if (len < 5) { return false; }
	const char* ext = name + len - 4;
	return ext[0] == '.'
		&& tolower((unsigned char)ext[1]) == 'g'
		&& tolower((unsigned char)ext[2]) == 'l'
		&& tolower((unsigned char)ext[3]) == 'b';
}

static MeshGalleryAssetKind mesh_gallery_classify_glb(const char* path)
{
	if (!path || !path[0]) { return MESH_GALLERY_ASSET_INVALID; }
	FILE* file = fopen(path, "rb");
	if (!file) { return MESH_GALLERY_ASSET_INVALID; }

	u32 header[3] = {0};
	u32 chunk_header[2] = {0};
	if (fread(header, sizeof(u32), 3, file) != 3
		|| header[0] != GLTF_MAGIC_NUMBER
		|| fread(chunk_header, sizeof(u32), 2, file) != 2
		|| chunk_header[1] != GLTF_CHUNK_TYPE_JSON
		|| chunk_header[0] == 0
		|| chunk_header[0] > (16u * 1024u * 1024u))
	{
		fclose(file);
		return MESH_GALLERY_ASSET_INVALID;
	}

	const u32 json_len = chunk_header[0];
	char* json_buf = (char*)FCS_MEM_ALLOC_ZEROED((size_t)json_len + 1);
	if (!json_buf)
	{
		fclose(file);
		return MESH_GALLERY_ASSET_INVALID;
	}

	const bool read_ok = (fread(json_buf, 1, json_len, file) == json_len);
	fclose(file);
	if (!read_ok)
	{
		FCS_MEM_FREE(json_buf);
		return MESH_GALLERY_ASSET_INVALID;
	}

	JsonObject root = {0};
	char* cursor = json_buf;
	const bool parsed = parse_json_object(&cursor, &root);
	FCS_MEM_FREE(json_buf);
	if (!parsed)
	{
		return MESH_GALLERY_ASSET_INVALID;
	}

	MeshGalleryAssetKind kind = MESH_GALLERY_ASSET_INVALID;
	const JsonArray* meshes = json_object_get_array(&root, "meshes");
	const JsonArray* nodes = json_object_get_array(&root, "nodes");
	if (meshes && meshes->count > 0 && nodes && nodes->count > 0)
	{
		bool has_skinned_node = false;
		for (i32 i = 0; i < nodes->count; ++i)
		{
			const JsonObject* node = json_array_get_object(nodes, i);
			if (!node) { continue; }
			if (json_object_get_value(node, "mesh") && json_object_get_value(node, "skin"))
			{
				has_skinned_node = true;
				break;
			}
		}

		const JsonArray* skins = json_object_get_array(&root, "skins");
		const JsonArray* anims = json_object_get_array(&root, "animations");
		if (has_skinned_node && skins && skins->count > 0 && anims && anims->count > 0)
		{
			kind = MESH_GALLERY_ASSET_SKINNED;
		}
		else if (!has_skinned_node)
		{
			kind = MESH_GALLERY_ASSET_STATIC;
		}
	}

	free_json_object(&root);
	return kind;
}

static int mesh_gallery_compare_entries(const void* a, const void* b)
{
	const MeshGalleryCatalogEntry* ea = (const MeshGalleryCatalogEntry*)a;
	const MeshGalleryCatalogEntry* eb = (const MeshGalleryCatalogEntry*)b;
	return strcmp(ea->label, eb->label);
}

static void mesh_gallery_make_label(const char* filename, char* out_label, size_t out_size)
{
	size_t len = strlen(filename);
	if (len >= 4 && mesh_gallery_has_glb_extension(filename))
	{
		len -= 4;
	}
	if (len >= out_size) { len = out_size - 1; }
	memcpy(out_label, filename, len);
	out_label[len] = '\0';
}

static void mesh_gallery_scan_directory(const char* dir_path, sbuffer(MeshGalleryCatalogEntry)* out_entries)
{
	if (!dir_path || !out_entries) { return; }

#if defined(_WIN32)
	char pattern[300];
	snprintf(pattern, sizeof(pattern), "%s\\*.glb", dir_path);
	WIN32_FIND_DATAA fd;
	HANDLE hfind = FindFirstFileA(pattern, &fd);
	if (hfind != INVALID_HANDLE_VALUE)
	{
		do
		{
			if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) { continue; }
			if (fd.cFileName[0] == '.' || !mesh_gallery_has_glb_extension(fd.cFileName)) { continue; }
			MeshGalleryCatalogEntry entry = {0};
			snprintf(entry.path, sizeof(entry.path), "%s/%s", dir_path, fd.cFileName);
			mesh_gallery_make_label(fd.cFileName, entry.label, sizeof(entry.label));
			entry.kind = mesh_gallery_classify_glb(entry.path);
			if (entry.kind != MESH_GALLERY_ASSET_INVALID)
			{
				sb_push(*out_entries, entry);
			}
		} while (FindNextFileA(hfind, &fd));
		FindClose(hfind);
	}
#else
	DIR* dir = opendir(dir_path);
	if (dir)
	{
		struct dirent* ent;
		while ((ent = readdir(dir)) != NULL)
		{
			if (ent->d_name[0] == '.' || !mesh_gallery_has_glb_extension(ent->d_name)) { continue; }
			MeshGalleryCatalogEntry entry = {0};
			snprintf(entry.path, sizeof(entry.path), "%s/%s", dir_path, ent->d_name);
			mesh_gallery_make_label(ent->d_name, entry.label, sizeof(entry.label));
			entry.kind = mesh_gallery_classify_glb(entry.path);
			if (entry.kind != MESH_GALLERY_ASSET_INVALID)
			{
				sb_push(*out_entries, entry);
			}
		}
		closedir(dir);
	}
#endif

	const i32 n = sb_count(*out_entries);
	if (n > 1)
	{
		qsort(*out_entries, (size_t)n, sizeof(MeshGalleryCatalogEntry), mesh_gallery_compare_entries);
	}
}

static MeshGalleryLayout mesh_gallery_compute_layout(i32 count, f32 aspect, f32 fov_deg)
{
	const i32 safe_count = count > 0 ? count : 1;
	i32 cols = 1;
	if (safe_count <= 3)      { cols = safe_count; }
	else if (safe_count <= 6) { cols = 3; }
	else if (safe_count <= 12){ cols = 4; }
	else                      { cols = (i32)ceilf(sqrtf((f32)safe_count * 1.4f)); }

	const i32 rows = (safe_count + cols - 1) / cols;
	const real cell_w = REAL_INT(30);
	const real cell_h = REAL_INT(32);
	const real target_mesh_size = REAL_INT(17);

	const f32 safe_aspect = aspect > 0.1f ? aspect : 1.0f;
	const f32 half_fov_rad = (fov_deg * 0.5f) * (3.14159265f / 180.0f);
	const f32 tan_v = tanf(half_fov_rad);
	const f32 tan_h = tan_v * safe_aspect;

	const f32 half_w = 0.5f * (f32)cols * real_to_f32(cell_w) + 6.0f;
	const f32 half_h = 0.5f * (f32)rows * real_to_f32(cell_h) + 12.0f;
	const f32 dist_v = half_h / (tan_v > 1e-4f ? tan_v : 0.5f);
	const f32 dist_h = half_w / (tan_h > 1e-4f ? tan_h : 0.5f);
	const f32 dist = (dist_v > dist_h ? dist_v : dist_h) * 1.12f;

	// Slight upward camera target shifts the grid slightly downward, clearing the top gallery HUD bar.
	const Vec3 cam_pos = vec3_new(REAL_ZERO, REAL_INT(4), real_from_f32(dist));
	const Vec3 cam_target = vec3_new(REAL_ZERO, REAL_INT(3), REAL_ZERO);
	const Vec3 cam_forward = vec3_normalize(vec3_sub(cam_target, cam_pos));

	return (MeshGalleryLayout){
		.count = count,
		.cols = cols,
		.rows = rows,
		.cell_w = cell_w,
		.cell_h = cell_h,
		.target_mesh_size = target_mesh_size,
		.cam_pos = cam_pos,
		.cam_forward = cam_forward,
		.cam_up = vec3_new(REAL_ZERO, REAL_ONE, REAL_ZERO),
		.cam_fov = fov_deg,
	};
}

static Vec3 mesh_gallery_cell_center(const MeshGalleryLayout* layout, i32 index)
{
	if (!layout || layout->cols <= 0 || layout->rows <= 0) { return vec3_zero; }
	const i32 row = index / layout->cols;
	const i32 col = index % layout->cols;
	const i32 remaining = layout->count - row * layout->cols;
	const i32 cols_in_row = remaining < layout->cols ? remaining : layout->cols;

	const real x = real_mul(real_sub(real_from_i32(col), real_half(real_from_i32(cols_in_row - 1))), layout->cell_w);
	const real y = real_mul(real_sub(real_half(real_from_i32(layout->rows - 1)), real_from_i32(row)), layout->cell_h);
	return vec3_new(x, y, REAL_ZERO);
}

static real mesh_gallery_fit_scale(Vec3 bounds_min, Vec3 bounds_max, real target_size)
{
	const Vec3 ext = vec3_sub(bounds_max, bounds_min);
	const real max_dim = real_max(ext.x, real_max(ext.y, ext.z));
	if (real_le(max_dim, REAL(0.001))) { return REAL_ONE; }
	return real_div(target_size, max_dim);
}

static TRS mesh_gallery_cell_trs(Vec3 cell_center, Vec3 bounds_min, Vec3 bounds_max,
	real target_size, real yaw_rad, real scale_mult)
{
	const Vec3 bcenter = vec3_scale(vec3_add(bounds_min, bounds_max), REAL_HALF);
	const real s = real_mul(mesh_gallery_fit_scale(bounds_min, bounds_max, target_size), scale_mult);
	const Quat rot = quat_new(vec3_new(REAL_ZERO, REAL_ONE, REAL_ZERO), yaw_rad);
	const Vec3 offset = quat_rotate_vec3(rot, vec3_scale(bcenter, s));
	// Shift mesh slightly above cell center so the bottom label has clean room beneath it.
	const Vec3 lifted_center = vec3_add(cell_center, vec3_new(REAL_ZERO, REAL_INT(2), REAL_ZERO));
	return (TRS){
		.translation = vec3_sub(lifted_center, offset),
		.rotation = rot,
		.scale = vec3_new(s, s, s),
	};
}

static Vec3 mesh_gallery_default_spawn_scale(Vec3 bounds_min, Vec3 bounds_max, bool is_skinned)
{
	const real target = is_skinned ? REAL_INT(18) : REAL_INT(12);
	const real s = real_clamp(mesh_gallery_fit_scale(bounds_min, bounds_max, target), REAL(0.05), REAL_INT(25));
	return vec3_new(s, s, s);
}

static i32 mesh_gallery_pick_cell(const MeshGalleryLayout* layout, Ray ray)
{
	if (!layout || layout->count <= 0) { return -1; }
	const Vec3 half = vec3_new(
		real_mul(layout->cell_w, REAL(0.45)),
		real_mul(layout->cell_h, REAL(0.45)),
		real_mul(layout->target_mesh_size, REAL(0.65)));

	i32 best = -1;
	real best_t = REAL_INT(1000000);
	for (i32 i = 0; i < layout->count; ++i)
	{
		const Vec3 c = mesh_gallery_cell_center(layout, i);
		const Vec3 bmin = vec3_sub(c, half);
		const Vec3 bmax = vec3_add(c, half);
		real t = REAL_ZERO;
		if (ray_intersect_aabb(ray, bmin, bmax, &t) && real_lt(t, best_t))
		{
			best_t = t;
			best = i;
		}
	}
	return best;
}
