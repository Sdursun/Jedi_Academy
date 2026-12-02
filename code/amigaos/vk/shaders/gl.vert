#version 450
// Fixed function vertex: position through the GL matrices, turned into
// Vulkan's clip space (y down, depth 0..1); the distance to the clip plane.
layout(location = 0) in vec3 a_pos;
layout(location = 1) in vec4 a_col;
layout(location = 2) in vec2 a_tc0;
layout(location = 3) in vec2 a_tc1;
layout(push_constant) uniform Push {
	mat4 mvp;
	vec4 clip;
	int env0;
	int env1;
	int afunc;
	float aref;
	vec4 tcmod;     // unit 0: coordinates * xy + zw
	uint scolor;    // multiplies the vertex colour (r in the low byte)
	int vflags;     // 1: no vertex rgb, 2: no vertex alpha, 4: unit 0 takes the second coordinates
} pc;
layout(location = 0) out vec4 v_col;
layout(location = 1) out vec2 v_tc0;
layout(location = 2) out vec2 v_tc1;
layout(location = 3) out float v_clip;
void main()
{
	vec4 p = pc.mvp * vec4(a_pos, 1.0);
	p.y = -p.y;
	p.z = (p.z + p.w) * 0.5;
	gl_Position = p;
	vec4 c = a_col;
	if ((pc.vflags & 1) != 0) c.rgb = vec3(1.0);
	if ((pc.vflags & 2) != 0) c.a = 1.0;
	v_col = c * unpackUnorm4x8(pc.scolor);
	v_tc0 = ((pc.vflags & 4) != 0 ? a_tc1 : a_tc0) * pc.tcmod.xy + pc.tcmod.zw;
	v_tc1 = a_tc1;
	v_clip = dot(pc.clip, vec4(a_pos, 1.0));
}
