#pragma once

#include "gpu/gpu.h"
#include "model/static_model.h"
#include "model/animated_model.h"
#include "stretchy_buffer.h"
#include "basic_types.h"
#include "math/math_lib.h"
#include "uniforms.h"
#include "physics/physics.h"

const i64 INVALID_INDEX = -1;

#define COMPONENT_TYPE(type) COMPONENT_TYPE_##type
#define COMPONENT_HANDLE_STRUCT_NAME(type) type##Handle
#define COMPONENT_ENTRY_STRUCT_NAME(type) struct ComponentEntry##type
#define COMPONENT_DATA_VAR_NAME(type) type##_storage

#define DEFINE_COMPONENT_STORAGE(type)\
struct {\
	sbuffer(COMPONENT_ENTRY_STRUCT_NAME(type){\
		type component;\
		i64 ref_count;\
	}) component_array;\
	sbuffer(i64) free_list;\
} COMPONENT_DATA_VAR_NAME(type);

#define COPY_COMPONENT_VALUE(manager, value) (value)
#define RELEASE_COMPONENT_VALUE(manager, component) ((void)0)
#define DEFINE_COMPONENT_INTERFACE(type) DEFINE_COMPONENT_INTERFACE_WITH_LIFETIME(type, type, COPY_COMPONENT_VALUE, RELEASE_COMPONENT_VALUE)
#define DEFINE_COMPONENT_INTERFACE_WITH_LIFETIME(type, input_type, create_value, release_value) \
	typedef struct { i64 idx; } COMPONENT_HANDLE_STRUCT_NAME(type);\
	type* game_object_manager_get_##type(GameObjectManager* manager, i64 component_idx)\
	{\
		bool is_valid_index = component_idx >= 0 && component_idx < sb_count(manager->COMPONENT_DATA_VAR_NAME(type).component_array);\
		return is_valid_index ? &manager->COMPONENT_DATA_VAR_NAME(type).component_array[component_idx].component : NULL;\
	}\
	type* game_object_manager_get_##type##_from_object(GameObjectManager* manager, GameObjectHandle object_handle)\
	{\
		GameObject* object = &manager->game_object_array[object_handle.idx];\
		const i64 component_idx = object->component_ids[COMPONENT_TYPE(type)];\
		return game_object_manager_get_##type(manager, component_idx);\
	}\
	COMPONENT_HANDLE_STRUCT_NAME(type) game_object_manager_create_##type(GameObjectManager* manager, input_type input)\
	{\
		type value = create_value(manager, input);\
		COMPONENT_HANDLE_STRUCT_NAME(type) out_handle = {};\
		if (sb_count(manager->COMPONENT_DATA_VAR_NAME(type).free_list) > 0)\
		{\
			i64 found_idx = manager->COMPONENT_DATA_VAR_NAME(type).free_list[0];\
			manager->COMPONENT_DATA_VAR_NAME(type).component_array[found_idx].component = value;\
			sb_del(manager->COMPONENT_DATA_VAR_NAME(type).free_list, 0);\
			out_handle.idx = found_idx;\
		}\
		else\
		{\
			COMPONENT_ENTRY_STRUCT_NAME(type) new_component_entry = {.component = value, .ref_count = 0};\
			sb_push(manager->COMPONENT_DATA_VAR_NAME(type).component_array, new_component_entry);\
			out_handle.idx = sb_count(manager->COMPONENT_DATA_VAR_NAME(type).component_array) - 1;\
		}\
		return out_handle;\
	}\
	void game_object_manager_destroy_##type(GameObjectManager* manager, i64 idx)\
	{\
		assert(idx > INVALID_INDEX && idx < sb_count(manager->COMPONENT_DATA_VAR_NAME(type).component_array));\
		assert(manager->COMPONENT_DATA_VAR_NAME(type).component_array[idx].ref_count == 0);\
		release_value(manager, &manager->COMPONENT_DATA_VAR_NAME(type).component_array[idx].component);\
		sb_push(manager->COMPONENT_DATA_VAR_NAME(type).free_list, idx);\
	}\
	void game_object_manager_set_##type(GameObjectManager* manager, GameObjectHandle object_handle, COMPONENT_HANDLE_STRUCT_NAME(type)* component_handle)\
	{\
		GameObject* object = &manager->game_object_array[object_handle.idx];\
		i64 new_idx = component_handle ? component_handle->idx : INVALID_INDEX;\
		if (new_idx != INVALID_INDEX)\
		{\
			assert(new_idx >= 0 && new_idx < sb_count(manager->COMPONENT_DATA_VAR_NAME(type).component_array));\
		}\
		i64 old_idx = object->component_ids[COMPONENT_TYPE(type)];\
		if (new_idx != old_idx)\
		{\
			if (old_idx != INVALID_INDEX) {\
				manager->COMPONENT_DATA_VAR_NAME(type).component_array[old_idx].ref_count--;\
				if (manager->COMPONENT_DATA_VAR_NAME(type).component_array[old_idx].ref_count == 0)\
				{\
					game_object_manager_destroy_##type(manager, old_idx);\
				}\
			}\
			if (new_idx != INVALID_INDEX) { manager->COMPONENT_DATA_VAR_NAME(type).component_array[new_idx].ref_count++; }\
			object->component_ids[COMPONENT_TYPE(type)] = new_idx;\
		}\
	}\

// Adds a new object
#define ADD_OBJECT(manager_ptr) game_object_manager_add_object(manager_ptr)

// Checks if object handle points to a valid object
#define OBJECT_IS_VALID(manager_ptr, object_handle) game_object_manager_is_valid_object(manager_ptr, object_handle)

// Removes an existing object
#define REMOVE_OBJECT(manager_ptr, object_handle) game_object_manager_remove_object(manager_ptr, object_handle)

// Creates a component but doesn't yet associate it with an object
#define CREATE_COMPONENT(type, manager_ptr, value) game_object_manager_create_##type(manager_ptr, value)

// Associates a previously created component to an object. pass NULL to component_handle_ptr to remove an existing component
#define OBJECT_SET_COMPONENT(type, manager_ptr, object_handle, component_handle_ptr) game_object_manager_set_##type(manager_ptr, object_handle, component_handle_ptr)

// Creates a component and sets it to an object
#define OBJECT_CREATE_COMPONENT(type, manager_ptr, object_handle, value)\
{\
	COMPONENT_HANDLE_STRUCT_NAME(type) new_component_handle = CREATE_COMPONENT(type, manager_ptr, value);\
	OBJECT_SET_COMPONENT(type, manager_ptr, object_handle, &new_component_handle);\
}

// Used to get pointer to objects current component. Pointer may grow stale on component modfications
#define OBJECT_GET_COMPONENT(type, manager_ptr, object_handle) game_object_manager_get_##type##_from_object(manager_ptr, object_handle)

//FCS TODO: Function to compact GameObject and Component arrays (properly fixes up references...)

typedef struct {i64 idx; } GameObjectHandle;
declare_optional_type(GameObjectHandle);

typedef struct AttachmentPoint
{
	GameObjectHandle object_handle;	
	optional(String) name;
	bool ignore_translation;
	bool ignore_rotation;
	bool ignore_scale;
} AttachmentPoint;
declare_optional_type(AttachmentPoint);

typedef struct TransformComponent
{
	TRS trs;
	optional(AttachmentPoint) parent;
} TransformComponent;

typedef struct StaticModelComponent
{
	StaticModel static_model;
	const char* asset_path;
	bool disable_shadow_casting;
} StaticModelComponent;

typedef struct AnimatedModelComponent
{
	AnimatedModel animated_model;
	const char* asset_path;
	GpuBuffer joint_matrices_buffer;
	GpuMat4* mapped_buffer_data;
	real animation_rate;
	real current_anim_time;
	bool disable_shadow_casting;
} AnimatedModelComponent;

typedef struct ObjectRenderDataComponent
{
	sbuffer(GpuBuffer) uniform_buffers;
	sbuffer(ObjectUniformStruct*) uniform_data;
	sbuffer(GpuBindGroup) bind_groups;
} ObjectRenderDataComponent;

typedef struct PlayerControlComponent
{
	real move_speed;
} PlayerControlComponent;


typedef struct CameraComponent
{
	Vec3 camera_up;
	Vec3 camera_forward;
	f32 fov;
} CameraComponent;

typedef struct PhysicsBodyComponent
{
	PhysicsBody* body;
} PhysicsBodyComponent;

typedef struct ArrayComponent
{
	i32 count_x;
	i32 count_y;
	i32 count_z;
	Vec3 offset;
	bool has_alt_color;
	GpuVec3 alt_color;
} ArrayComponent;

typedef struct ScatterComponent
{
	i32 count;
	Vec3 bounds; // half-extents around template position
	u64 seed;
	bool has_anim_rate_range;
	Vec2 anim_rate_range;
} ScatterComponent;

typedef enum ComponentType
{
	COMPONENT_TYPE(TransformComponent),
	COMPONENT_TYPE(AnimatedModelComponent),
	COMPONENT_TYPE(StaticModelComponent),
	COMPONENT_TYPE(ObjectRenderDataComponent),
	COMPONENT_TYPE(PlayerControlComponent),
	COMPONENT_TYPE(CameraComponent),
	COMPONENT_TYPE(PhysicsBodyComponent),
	COMPONENT_TYPE(ArrayComponent),
	COMPONENT_TYPE(ScatterComponent),
	COMPONENT_TYPE_COUNT,
} ComponentType;

typedef struct GameObject
{
	bool is_valid;
	GameObjectHandle generated_by; // INVALID_INDEX for authored entities
	i64 component_ids[COMPONENT_TYPE_COUNT];
} GameObject;

typedef struct GameObjectManager
{
	PhysicsScene physics_scene;
	sbuffer(GameObject) game_object_array;
	sbuffer(GameObjectHandle) game_object_free_list;
	
	DEFINE_COMPONENT_STORAGE(TransformComponent);
	DEFINE_COMPONENT_STORAGE(StaticModelComponent);
	DEFINE_COMPONENT_STORAGE(AnimatedModelComponent);
	DEFINE_COMPONENT_STORAGE(ObjectRenderDataComponent);
	DEFINE_COMPONENT_STORAGE(PlayerControlComponent);
	DEFINE_COMPONENT_STORAGE(CameraComponent);
	DEFINE_COMPONENT_STORAGE(PhysicsBodyComponent);
	DEFINE_COMPONENT_STORAGE(ArrayComponent);
	DEFINE_COMPONENT_STORAGE(ScatterComponent);

} GameObjectManager;

DEFINE_COMPONENT_INTERFACE(TransformComponent);
DEFINE_COMPONENT_INTERFACE(StaticModelComponent);
DEFINE_COMPONENT_INTERFACE(AnimatedModelComponent);
DEFINE_COMPONENT_INTERFACE(ObjectRenderDataComponent);
DEFINE_COMPONENT_INTERFACE(PlayerControlComponent);
DEFINE_COMPONENT_INTERFACE(CameraComponent);
DEFINE_COMPONENT_INTERFACE(ArrayComponent);
DEFINE_COMPONENT_INTERFACE(ScatterComponent);

static PhysicsBodyComponent physics_body_component_create(GameObjectManager* manager, const PhysicsBody* body)
{
	return (PhysicsBodyComponent){ .body = physics_scene_add_body(&manager->physics_scene, body) };
}

static void physics_body_component_release(GameObjectManager* manager, PhysicsBodyComponent* component)
{
	physics_scene_remove_body(&manager->physics_scene, component->body);
	component->body = NULL;
}

DEFINE_COMPONENT_INTERFACE_WITH_LIFETIME(PhysicsBodyComponent, const PhysicsBody*, physics_body_component_create, physics_body_component_release);

void game_object_manager_init(GameObjectManager* manager)
{
	assert(manager);
	*manager = (GameObjectManager){};
	physics_scene_init(&manager->physics_scene);
}

void game_object_manager_destroy(GameObjectManager* manager)
{
	assert(manager);

	physics_scene_destroy(&manager->physics_scene);
	sb_free(manager->game_object_array);
	sb_free(manager->game_object_free_list);

	sb_free(manager->COMPONENT_DATA_VAR_NAME(TransformComponent).component_array);
	sb_free(manager->COMPONENT_DATA_VAR_NAME(TransformComponent).free_list);

	sb_free(manager->COMPONENT_DATA_VAR_NAME(StaticModelComponent).component_array);
	sb_free(manager->COMPONENT_DATA_VAR_NAME(StaticModelComponent).free_list);

	sb_free(manager->COMPONENT_DATA_VAR_NAME(AnimatedModelComponent).component_array);
	sb_free(manager->COMPONENT_DATA_VAR_NAME(AnimatedModelComponent).free_list);

	sb_free(manager->COMPONENT_DATA_VAR_NAME(ObjectRenderDataComponent).component_array);
	sb_free(manager->COMPONENT_DATA_VAR_NAME(ObjectRenderDataComponent).free_list);

	sb_free(manager->COMPONENT_DATA_VAR_NAME(PlayerControlComponent).component_array);
	sb_free(manager->COMPONENT_DATA_VAR_NAME(PlayerControlComponent).free_list);
	sb_free(manager->COMPONENT_DATA_VAR_NAME(CameraComponent).component_array);
	sb_free(manager->COMPONENT_DATA_VAR_NAME(CameraComponent).free_list);
	sb_free(manager->COMPONENT_DATA_VAR_NAME(PhysicsBodyComponent).component_array);
	sb_free(manager->COMPONENT_DATA_VAR_NAME(PhysicsBodyComponent).free_list);
	sb_free(manager->COMPONENT_DATA_VAR_NAME(ArrayComponent).component_array);
	sb_free(manager->COMPONENT_DATA_VAR_NAME(ArrayComponent).free_list);
	sb_free(manager->COMPONENT_DATA_VAR_NAME(ScatterComponent).component_array);
	sb_free(manager->COMPONENT_DATA_VAR_NAME(ScatterComponent).free_list);
}

GameObjectHandle game_object_manager_add_object(GameObjectManager* manager)
{	
	GameObject new_object = {
		.is_valid = true,
		.generated_by = { .idx = INVALID_INDEX },
	};
	memset(new_object.component_ids, -1, sizeof(i64) * COMPONENT_TYPE_COUNT);

	GameObjectHandle out_handle = {};

	if (sb_count(manager->game_object_free_list) > 0)
	{
		out_handle.idx = manager->game_object_free_list[0].idx;
		sb_del(manager->game_object_free_list, 0);
		manager->game_object_array[out_handle.idx] = new_object;
	}
	else
	{
		out_handle.idx = sb_count(manager->game_object_array);
		sb_push(manager->game_object_array, new_object);
	}

	return out_handle;
}

PhysicsBody* game_object_spawn_physics_body(GameObjectManager* manager, const PhysicsBody* body)
{
	const GameObjectHandle object = ADD_OBJECT(manager);
	OBJECT_CREATE_COMPONENT(PhysicsBodyComponent, manager, object, body);
	return OBJECT_GET_COMPONENT(PhysicsBodyComponent, manager, object)->body;
}

bool game_object_manager_is_valid_object(GameObjectManager* manager, GameObjectHandle in_handle)
{
	i64 obj_idx = in_handle.idx;
	assert(obj_idx >= 0 && obj_idx < sb_count(manager->game_object_array));
	return manager->game_object_array[obj_idx].is_valid;
}

void game_object_manager_remove_object(GameObjectManager* manager, GameObjectHandle in_handle)
{
	i64 obj_idx = in_handle.idx;
	assert(obj_idx >= 0 && obj_idx < sb_count(manager->game_object_array));
	if (!manager->game_object_array[obj_idx].is_valid) { return; }
	OBJECT_SET_COMPONENT(PhysicsBodyComponent, manager, in_handle, NULL);
	OBJECT_SET_COMPONENT(TransformComponent, manager, in_handle, NULL);
	OBJECT_SET_COMPONENT(StaticModelComponent, manager, in_handle, NULL);
	OBJECT_SET_COMPONENT(AnimatedModelComponent, manager, in_handle, NULL);
	OBJECT_SET_COMPONENT(ObjectRenderDataComponent, manager, in_handle, NULL);
	OBJECT_SET_COMPONENT(PlayerControlComponent, manager, in_handle, NULL);
	OBJECT_SET_COMPONENT(CameraComponent, manager, in_handle, NULL);
	OBJECT_SET_COMPONENT(ArrayComponent, manager, in_handle, NULL);
	OBJECT_SET_COMPONENT(ScatterComponent, manager, in_handle, NULL);
	manager->game_object_array[obj_idx].is_valid = false;
	manager->game_object_array[obj_idx].generated_by.idx = INVALID_INDEX;
	sb_push(manager->game_object_free_list, ((GameObjectHandle){.idx = obj_idx }));
}

static inline bool game_object_is_generated(const GameObjectManager* manager, GameObjectHandle handle)
{
	return handle.idx >= 0 && handle.idx < sb_count(manager->game_object_array)
		&& manager->game_object_array[handle.idx].generated_by.idx != INVALID_INDEX;
}

static inline GameObjectHandle game_object_resolve_authored(GameObjectManager* manager, GameObjectHandle handle)
{
	if (!OBJECT_IS_VALID(manager, handle)) { return handle; }
	const GameObjectHandle source = manager->game_object_array[handle.idx].generated_by;
	if (source.idx != INVALID_INDEX && OBJECT_IS_VALID(manager, source))
	{
		return source;
	}
	return handle;
}

// Component Helper Functions
TRS game_object_compute_global_transform(GameObjectManager* manager, GameObjectHandle object_handle)
{
	TransformComponent* my_transform = OBJECT_GET_COMPONENT(TransformComponent, manager, object_handle);
	assert(my_transform);
	TRS my_trs = my_transform->trs;

	TRS parent_trs = trs_identity;
	if (optional_is_set(my_transform->parent))
	{
		const AttachmentPoint* parent = &optional_get(my_transform->parent);
		GameObjectHandle parent_object_handle = parent->object_handle;

		parent_trs = game_object_compute_global_transform(manager, parent_object_handle);

		// Check ignore flags
		if (parent->ignore_translation)
		{
			parent_trs.translation = vec3_zero;
		}

		if (parent->ignore_rotation)
		{
			parent_trs.rotation = quat_identity;
		}

		if (parent->ignore_scale)
		{
			parent_trs.scale = vec3_one;
		}
	}

	return trs_combine(parent_trs, my_trs);
}

void game_object_render_data_setup(GameObjectManager* manager, GpuDevice* in_gpu_device, GameObjectHandle object_handle, GpuBindGroupLayout* per_object_bind_group_layout)
{
	ObjectRenderDataComponent object_render_data = {};

	StaticModelComponent* static_model_component = OBJECT_GET_COMPONENT(StaticModelComponent, manager, object_handle);
	AnimatedModelComponent* animated_model_component = OBJECT_GET_COMPONENT(AnimatedModelComponent, manager, object_handle);
	if (!static_model_component && !animated_model_component) { return; }

	//For each backbuffer...
	u32 swapchain_count = gpu_get_swapchain_count(in_gpu_device);
	for (i32 swapchain_idx = 0; swapchain_idx < swapchain_count; ++swapchain_idx)
	{
		// Shouldn't have both types of models
		assert(static_model_component == NULL || animated_model_component == NULL);

		ObjectUniformStruct initial_uniform_data = {
			.model = gpu_mat4(mat4_identity),
			.is_skinned = animated_model_component != NULL,
			.joint_offset = animated_model_component ? swapchain_idx * animated_model_component->animated_model.num_joints : 0,
		};

		// Create Uniform Buffer
		GpuBufferCreateInfo uniform_buffer_create_info = {
			.usage = GPU_BUFFER_USAGE_STORAGE_BUFFER,
			.is_cpu_visible = true,
			.size = sizeof(ObjectUniformStruct),
			.data = &initial_uniform_data,
		};
		GpuBuffer uniform_buffer;
		gpu_create_buffer(in_gpu_device, &uniform_buffer_create_info, &uniform_buffer);
		sb_push(
			object_render_data.uniform_buffers,
			uniform_buffer
		);

		// Map Uniform Buffer
		sb_push(
			object_render_data.uniform_data,
			(ObjectUniformStruct*) gpu_map_buffer(in_gpu_device, &uniform_buffer)
		);

		// Create Descriptor Set
		GpuBindGroupCreateInfo per_object_bind_group_create_info = {
			.layout = per_object_bind_group_layout,
		};
		GpuBindGroup per_object_bind_group;
		gpu_create_bind_group(in_gpu_device, &per_object_bind_group_create_info, &per_object_bind_group);

		// Write uniform buffer to descriptor set
	   sbuffer(GpuResourceWrite) resource_writes = NULL;

		sb_push(resource_writes, ((GpuResourceWrite){
			.binding_index = 0,
			.type = GPU_BINDING_TYPE_BUFFER,
			.buffer_binding = {
				.buffer = &uniform_buffer,
			},
		}));

		if (static_model_component)
		{
			sb_push(resource_writes, ((GpuResourceWrite){
				.binding_index = 1,
				.type = GPU_BINDING_TYPE_BUFFER,
				.buffer_binding = {
					.buffer = &static_model_component->static_model.vertex_buffer,
				},
			}));
			
			sb_push(resource_writes, ((GpuResourceWrite){
				.binding_index = 2,
				.type = GPU_BINDING_TYPE_BUFFER,
				.buffer_binding = {
					.buffer = &static_model_component->static_model.index_buffer,
				},
			}));
		}
		else if(animated_model_component)
		{
			sb_push(resource_writes, ((GpuResourceWrite){
				.binding_index = 1,
				.type = GPU_BINDING_TYPE_BUFFER,
				.buffer_binding = {
					.buffer = &animated_model_component->animated_model.static_vertex_buffer,
				},
			}));
			
			sb_push(resource_writes, ((GpuResourceWrite){
				.binding_index = 2,
				.type = GPU_BINDING_TYPE_BUFFER,
				.buffer_binding = {
					.buffer = &animated_model_component->animated_model.index_buffer,
				},
			}));

			sb_push(resource_writes, ((GpuResourceWrite){
				.binding_index = 3,
				.type = GPU_BINDING_TYPE_BUFFER,
				.buffer_binding = {
					.buffer = &animated_model_component->animated_model.skinned_vertex_buffer,
				},
			}));

			sb_push(resource_writes, ((GpuResourceWrite){
				.binding_index = 4,
				.type = GPU_BINDING_TYPE_BUFFER,
				.buffer_binding = {
					.buffer = &animated_model_component->animated_model.inverse_bind_matrices_buffer,
				},
			}));

			sb_push(resource_writes, ((GpuResourceWrite){	
				.binding_index = 5,
				.type = GPU_BINDING_TYPE_BUFFER,
				.buffer_binding = {
					.buffer = &animated_model_component->joint_matrices_buffer,
				},	
			}));
		}

		const GpuBindGroupUpdateInfo per_object_bind_group_update_info = {
			.bind_group = &per_object_bind_group,
			.num_writes = sb_count(resource_writes),
			.writes = resource_writes,
		};
		gpu_update_bind_group(in_gpu_device, &per_object_bind_group_update_info);
		sb_push(object_render_data.bind_groups, per_object_bind_group);	
		sb_free(resource_writes);
	}

	OBJECT_CREATE_COMPONENT(ObjectRenderDataComponent, manager, object_handle, object_render_data);
}

static void game_object_render_data_destroy(GameObjectManager* manager, GpuDevice* gpu_device, GameObjectHandle object_handle)
{
	ObjectRenderDataComponent* render_data = OBJECT_GET_COMPONENT(ObjectRenderDataComponent, manager, object_handle);
	if (!render_data) { return; }
	for (i32 i = 0; i < sb_count(render_data->bind_groups); ++i)
	{
		gpu_destroy_bind_group(gpu_device, &render_data->bind_groups[i]);
	}
	for (i32 i = 0; i < sb_count(render_data->uniform_buffers); ++i)
	{
		gpu_destroy_buffer(gpu_device, &render_data->uniform_buffers[i]);
	}
	sb_free(render_data->bind_groups);
	sb_free(render_data->uniform_buffers);
	sb_free(render_data->uniform_data);
	OBJECT_SET_COMPONENT(ObjectRenderDataComponent, manager, object_handle, NULL);
}

//FCS TODO: Would like to get rid of render data component
//FCS TODO: Unify Static/Animated model components and put render data there (3 components down to 1)

