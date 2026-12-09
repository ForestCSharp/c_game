#pragma once

#include "debug_draw.h"
#include "uniforms.h"

static const GpuFormat gbuffer_formats[] = {GPU_FORMAT_RGBA8_UNORM, GPU_FORMAT_RGBA32_SFLOAT};

typedef struct DeferredRenderer
{
	bool cascades_enabled;
	GpuRenderPipeline mesh, mesh_shadow, solid, solid_shadow, wireframe, overlay, lighting;
	GpuTexture gbuffer[ARRAY_COUNT(gbuffer_formats)], depth, shadows[SHADOW_CASCADE_COUNT];
	GpuTextureExtent extent;
	GpuBindGroupLayout inputs_layout;
	GpuBindGroup inputs;
	GpuSampler shadow_sampler;
} DeferredRenderer;

typedef struct ViewBuffer
{
	GpuBuffer buffer;
	GpuBindGroup group;
} ViewBuffer;

static ViewBuffer create_view_buffer(GpuDevice* device, GpuBindGroupLayout* layout, u64 size)
{
	ViewBuffer view;
	gpu_create_buffer(device, &(GpuBufferCreateInfo){
		.usage = GPU_BUFFER_USAGE_STORAGE_BUFFER, .is_cpu_visible = true, .size = size,
	}, &view.buffer);
	gpu_create_bind_group(device, &(GpuBindGroupCreateInfo){layout}, &view.group);
	GpuResourceWrite write = {.binding_index = 0, .type = GPU_BINDING_TYPE_BUFFER, .buffer_binding = {&view.buffer}};
	gpu_update_bind_group(device, &(GpuBindGroupUpdateInfo){&view.group, 1, &write});
	return view;
}

static void destroy_view_buffer(GpuDevice* device, ViewBuffer* view)
{
	gpu_destroy_bind_group(device, &view->group);
	gpu_destroy_buffer(device, &view->buffer);
}

static GpuRenderPipeline create_scene_pipeline(GpuDevice* device, GpuRenderPipelineCreateInfo info,
	const char* vertex_path, const char* fragment_path)
{
	GpuShader vertex, fragment;
	gpu_create_shader(device, &(GpuShaderCreateInfo){vertex_path}, &vertex);
	info.vertex_shader = &vertex;
	if (fragment_path)
	{
		gpu_create_shader(device, &(GpuShaderCreateInfo){fragment_path}, &fragment);
		info.fragment_shader = &fragment;
	}
	GpuRenderPipeline pipeline;
	gpu_create_render_pipeline(device, &info, &pipeline);
	gpu_destroy_shader(device, &vertex);
	if (fragment_path) gpu_destroy_shader(device, &fragment);
	return pipeline;
}

static void deferred_init(DeferredRenderer* renderer, GpuDevice* device, GpuBindGroupLayout* view_layout,
	GpuBindGroupLayout* object_layout, GpuBindGroupLayout* debug_layout)
{
	GpuResourceBinding inputs[ARRAY_COUNT(gbuffer_formats) + SHADOW_CASCADE_COUNT + 1];
	for (u32 i = 0; i < ARRAY_COUNT(inputs); ++i)
		inputs[i] = (GpuResourceBinding){GPU_BINDING_TYPE_TEXTURE, GPU_SHADER_STAGE_FRAGMENT};
	inputs[ARRAY_COUNT(inputs) - 1].type = GPU_BINDING_TYPE_SAMPLER;
	gpu_create_bind_group_layout(device, &(GpuBindGroupLayoutCreateInfo){1, ARRAY_COUNT(inputs), inputs}, &renderer->inputs_layout);
	gpu_create_bind_group(device, &(GpuBindGroupCreateInfo){&renderer->inputs_layout}, &renderer->inputs);
	gpu_create_sampler(device, &(GpuSamplerCreateInfo){
		.address_modes = {GPU_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE, GPU_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE, GPU_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE},
		.compare_less_equal = true,
	}, &renderer->shadow_sampler);

	GpuBindGroupLayout* layouts[] = {view_layout, object_layout};
	GpuRenderPipelineCreateInfo geometry = {
		.num_bind_group_layouts = ARRAY_COUNT(layouts), .bind_group_layouts = layouts, .depth_test_enabled = true,
		.num_color_attachments = ARRAY_COUNT(gbuffer_formats), .color_formats = gbuffer_formats,
	};
	GpuRenderPipelineCreateInfo shadow = geometry;
	shadow.num_color_attachments = 0;
	renderer->mesh = create_scene_pipeline(device, geometry, "bin/shaders/mesh_render.vert", "bin/shaders/mesh_render.frag");
	renderer->mesh_shadow = create_scene_pipeline(device, shadow, "bin/shaders/mesh_shadow.vert", NULL);
	layouts[1] = debug_layout;
	renderer->solid = create_scene_pipeline(device, geometry, "bin/shaders/debug_draw.vert", "bin/shaders/mesh_render.frag");
	renderer->solid_shadow = create_scene_pipeline(device, shadow, "bin/shaders/debug_shadow.vert", NULL);

	GpuRenderPipelineCreateInfo screen = {
		.num_bind_group_layouts = ARRAY_COUNT(layouts), .bind_group_layouts = layouts, .num_color_attachments = 1,
	};
	GpuRenderPipelineCreateInfo wire = screen;
	wire.depth_test_enabled = true;
	wire.polygon_mode = GPU_POLYGON_MODE_LINE;
	wire.blend_enabled = true;
	renderer->wireframe = create_scene_pipeline(device, wire, "bin/shaders/debug_draw.vert", "bin/shaders/debug_draw.frag");
	GpuRenderPipelineCreateInfo overlay = screen;
	overlay.depth_test_enabled = false;
	overlay.blend_enabled = true;
	renderer->overlay = create_scene_pipeline(device, overlay, "bin/shaders/debug_draw.vert", "bin/shaders/debug_draw.frag");
	layouts[1] = &renderer->inputs_layout;
	renderer->lighting = create_scene_pipeline(device, screen, "bin/shaders/lighting.vert", "bin/shaders/lighting.frag");

	for (u32 i = 0; i < SHADOW_CASCADE_COUNT; ++i)
		gpu_create_texture(device, &(GpuTextureCreateInfo){
			.format = GPU_FORMAT_D32_SFLOAT, .extent = {SHADOW_MAP_SIZE, SHADOW_MAP_SIZE, 1},
			.usage = GPU_TEXTURE_USAGE_DEPTH_STENCIL_ATTACHMENT | GPU_TEXTURE_USAGE_SAMPLED,
		}, &renderer->shadows[i]);
}

static void destroy_gbuffer(DeferredRenderer* renderer, GpuDevice* device)
{
	if (!renderer->extent.width) return;
	for (u32 i = 0; i < ARRAY_COUNT(gbuffer_formats); ++i)
		gpu_destroy_texture(device, &renderer->gbuffer[i]);
	gpu_destroy_texture(device, &renderer->depth);
}

static void deferred_resize(DeferredRenderer* renderer, GpuDevice* device, GpuTextureExtent extent)
{
	if (renderer->extent.width == extent.width && renderer->extent.height == extent.height) return;
	if (renderer->extent.width)
	{
		gpu_device_wait_idle(device);
		destroy_gbuffer(renderer, device);
	}
	renderer->extent = extent;
	gpu_create_texture(device, &(GpuTextureCreateInfo){
		.format = GPU_FORMAT_D32_SFLOAT, .extent = extent, .usage = GPU_TEXTURE_USAGE_DEPTH_STENCIL_ATTACHMENT,
	}, &renderer->depth);

	GpuResourceWrite writes[ARRAY_COUNT(gbuffer_formats) + SHADOW_CASCADE_COUNT + 1];
	u32 count = 0;
	for (u32 i = 0; i < ARRAY_COUNT(gbuffer_formats); ++i)
	{
		gpu_create_texture(device, &(GpuTextureCreateInfo){
			.format = gbuffer_formats[i], .extent = extent, .usage = GPU_TEXTURE_USAGE_COLOR_ATTACHMENT | GPU_TEXTURE_USAGE_SAMPLED,
		}, &renderer->gbuffer[i]);
		writes[count] = (GpuResourceWrite){count, GPU_BINDING_TYPE_TEXTURE, .texture_binding = {&renderer->gbuffer[i]}};
		++count;
	}
	for (u32 i = 0; i < SHADOW_CASCADE_COUNT; ++i)
	{
		writes[count] = (GpuResourceWrite){count, GPU_BINDING_TYPE_TEXTURE, .texture_binding = {&renderer->shadows[i]}};
		++count;
	}
	writes[count] = (GpuResourceWrite){count, GPU_BINDING_TYPE_SAMPLER, .sampler_binding = {&renderer->shadow_sampler}};
	gpu_update_bind_group(device, &(GpuBindGroupUpdateInfo){&renderer->inputs, count + 1, writes});
}

static void deferred_shutdown(DeferredRenderer* renderer, GpuDevice* device)
{
	gpu_destroy_bind_group(device, &renderer->inputs);
	gpu_destroy_bind_group_layout(device, &renderer->inputs_layout);
	gpu_destroy_sampler(device, &renderer->shadow_sampler);
	destroy_gbuffer(renderer, device);
	for (u32 i = 0; i < SHADOW_CASCADE_COUNT; ++i) gpu_destroy_texture(device, &renderer->shadows[i]);
	GpuRenderPipeline* pipelines[] = {&renderer->mesh, &renderer->mesh_shadow, &renderer->solid,
		&renderer->solid_shadow, &renderer->wireframe, &renderer->overlay, &renderer->lighting};
	for (u32 i = 0; i < ARRAY_COUNT(pipelines); ++i) gpu_destroy_render_pipeline(device, pipelines[i]);
}

// Bound each camera slice with a sphere so its footprint stays constant as the camera rotates.
// Snap the light-space XY center to shadow texels and extend Z toward off-screen casters.
static void update_cascades(GlobalUniformStruct* scene, Vec3 sun, Vec3 eye, Vec3 forward, float near_plane, float far_plane)
{
	Mat4 light_basis = mat4_look_at(vec3_zero, vec3_scale(sun, REAL_NEG_ONE), vec3_new(REAL_ZERO, REAL_ONE, REAL_ZERO));
	scene->cascade_ends = (GpuVec4){0.04f * far_plane, 0.12f * far_plane, 0.32f * far_plane, far_plane};
	float start = near_plane;
	for (u32 i = 0; i < SHADOW_CASCADE_COUNT; ++i)
	{
		float end = scene->cascade_ends.v[i];
		float mid = (start + end) * 0.5f;
		Vec3 center = vec3_add(eye, vec3_scale(forward, real_from_f32(mid)));
		GpuVec4 center_ls = gpu_vec4(mat4_mul_vec4(light_basis, vec4_from_vec3(center, REAL_ONE)));
		float half_width = end / scene->projection.d[0][0];
		float half_height = end / scene->projection.d[1][1];
		float radius = ceilf(hypotf(hypotf(half_width, half_height), end - mid)) + 1.0f;
		float texel = 2.0f * radius / SHADOW_MAP_SIZE;
		float caster_margin = 1000.0f;
		float z_range = 2.0f * radius + caster_margin;

		GpuMat4 clip = gpu_mat4(light_basis);
		for (u32 col = 0; col < 3; ++col)
		{
			clip.d[col][0] /= radius;
			clip.d[col][1] /= radius;
			clip.d[col][2] /= -z_range;
		}
		clip.d[3][0] = -roundf(center_ls.x / texel) * texel / radius;
		clip.d[3][1] = -roundf(center_ls.y / texel) * texel / radius;
		clip.d[3][2] = (center_ls.z + radius + caster_margin) / z_range;
		scene->light_clip[i] = clip;
		scene->cascade_bias.v[i] = texel / z_range;
		start = end;
	}
}

typedef struct MeshDraw
{
	GpuBindGroup* object;
	u32 index_count;
	bool disable_shadow_casting;
} MeshDraw;

static void draw_scene(GpuRenderPass* pass, GpuBindGroup* view, GpuRenderPipeline* mesh_pipeline,
	GpuRenderPipeline* solid_pipeline, MeshDraw* meshes, u32 mesh_count, DebugDrawList* solids, bool shadow_pass)
{
	gpu_render_pass_set_render_pipeline(pass, mesh_pipeline);
	gpu_render_pass_set_bind_group(pass, mesh_pipeline, view);
	for (u32 i = 0; i < mesh_count; ++i)
	{
		if (shadow_pass && meshes[i].disable_shadow_casting) continue;
		gpu_render_pass_set_bind_group(pass, mesh_pipeline, meshes[i].object);
		gpu_render_pass_draw(pass, 0, meshes[i].index_count);
	}
	debug_draw_record_list(solids, pass, solid_pipeline, view);
}

static void deferred_render(DeferredRenderer* renderer, GpuDevice* device, GpuCommandBuffer* commands,
	GpuTexture* output, ViewBuffer* camera, ViewBuffer* cascades, MeshDraw* meshes, u32 mesh_count,
	DebugDrawContext* debug)
{
	DebugDrawList* solids = debug_draw_get_current_draw_list(debug, DEBUG_DRAW_TYPE_SOLID);
	GpuDepthAttachmentDescriptor depth = {
		.texture = &renderer->depth, .clear_depth = 1, .load_action = GPU_LOAD_ACTION_CLEAR, .store_action = GPU_STORE_ACTION_STORE,
	};
	GpuColorAttachmentDescriptor colors[ARRAY_COUNT(gbuffer_formats)];
	for (u32 i = 0; i < ARRAY_COUNT(colors); ++i)
		colors[i] = (GpuColorAttachmentDescriptor){.texture = &renderer->gbuffer[i],
			.load_action = GPU_LOAD_ACTION_CLEAR, .store_action = GPU_STORE_ACTION_STORE};
	GpuRenderPass pass;
	gpu_begin_render_pass(device, &(GpuRenderPassCreateInfo){ARRAY_COUNT(colors), colors, &depth, commands}, &pass);
	draw_scene(&pass, &camera->group, &renderer->mesh, &renderer->solid, meshes, mesh_count, solids, false);
	gpu_end_render_pass(&pass);
	for (u32 i = 0; i < ARRAY_COUNT(colors); ++i) gpu_prepare_texture_for_sampling(commands, colors[i].texture);

	for (u32 i = 0; i < SHADOW_CASCADE_COUNT; ++i)
	{
		if (renderer->cascades_enabled)
		{
			GpuDepthAttachmentDescriptor shadow = depth;
			shadow.texture = &renderer->shadows[i];
			gpu_begin_render_pass(device, &(GpuRenderPassCreateInfo){0, NULL, &shadow, commands}, &pass);
			draw_scene(&pass, &cascades[i].group, &renderer->mesh_shadow, &renderer->solid_shadow, meshes, mesh_count, solids, true);
			gpu_end_render_pass(&pass);
		}
		// The lighting pipeline binds all four maps even if shadows are disabled on the first frame.
		gpu_prepare_texture_for_sampling(commands, &renderer->shadows[i]);
	}

	GpuColorAttachmentDescriptor color = {.texture = output, .load_action = GPU_LOAD_ACTION_DONT_CARE, .store_action = GPU_STORE_ACTION_STORE};
	gpu_begin_render_pass(device, &(GpuRenderPassCreateInfo){1, &color, NULL, commands}, &pass);
	gpu_render_pass_set_render_pipeline(&pass, &renderer->lighting);
	gpu_render_pass_set_bind_group(&pass, &renderer->lighting, &camera->group);
	gpu_render_pass_set_bind_group(&pass, &renderer->lighting, &renderer->inputs);
	gpu_render_pass_draw(&pass, 0, 3);
	gpu_end_render_pass(&pass);

	DebugDrawList* wires = debug_draw_get_current_draw_list(debug, DEBUG_DRAW_TYPE_WIREFRAME);
	if (sb_count(wires->indices))
	{
		color.load_action = GPU_LOAD_ACTION_LOAD;
		depth.load_action = GPU_LOAD_ACTION_LOAD;
		gpu_begin_render_pass(device, &(GpuRenderPassCreateInfo){1, &color, &depth, commands}, &pass);
		debug_draw_record_list(wires, &pass, &renderer->wireframe, &camera->group);
		gpu_end_render_pass(&pass);
	}

	DebugDrawList* overlays = debug_draw_get_current_draw_list(debug, DEBUG_DRAW_TYPE_OVERLAY);
	if (sb_count(overlays->indices))
	{
		color.load_action = GPU_LOAD_ACTION_LOAD;
		gpu_begin_render_pass(device, &(GpuRenderPassCreateInfo){1, &color, NULL, commands}, &pass);
		debug_draw_record_list(overlays, &pass, &renderer->overlay, &camera->group);
		gpu_end_render_pass(&pass);
	}
}
