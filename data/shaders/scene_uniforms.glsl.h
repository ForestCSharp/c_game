layout(std430, set = 0, binding = 0) readonly buffer SceneUniforms {
	mat4 view;
	mat4 projection;
	vec4 eye;
	vec4 light_dir;
	mat4 light_clip[4];
	vec4 cascade_ends;
	vec4 cascade_bias;
} scene;
