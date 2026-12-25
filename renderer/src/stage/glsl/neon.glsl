// The neon along the edges of the box. The mesh is only a sleeve around each
// edge: the light in it is worked out from how far the view ray passes the
// edge, so it is smooth at any distance and never has steps.
vec3 p = surface.world_position;
vec3 v = surface.surface_to_camera;
vec4 h = bp_half();
float time = bp_time();
float px = bp_pixel(p);
// Which edge this sleeve is around: two of the three are at their ends.
vec3 off = vec3(abs(p.x) - h.x, min(p.y, h.y - p.y), abs(p.z) - h.z);
vec3 far = abs(off);
vec2 o = p.yz - vec2(p.y > h.y * 0.5 ? h.y : 0.0, sign(p.z) * h.z);
vec2 d = -v.yz;
float along = p.x;
vec3 ink = bp_main();
float strength = 1.0;
bool upright = far.x < 0.2 && far.z < 0.2;
if (upright) {
    o = vec2(p.x - sign(p.x) * h.x, p.z - sign(p.z) * h.z);
    d = -v.xz;
    along = p.y;
    ink = mix(bp_main(), bp_accent(), 0.35);
    strength = 0.75;
} else if (far.x < 0.2) {
    o = vec2(p.x - sign(p.x) * h.x, p.y - (p.y > h.y * 0.5 ? h.y : 0.0));
    d = -v.xy;
    along = p.z;
}
if (!upright && p.y < h.y * 0.5) {
    ink = mix(bp_main(), vec3(0.02, 0.50, 1.0), 0.6);
    strength = 0.55;
}
float miss = abs(o.x * d.y - o.y * d.x) / max(length(d), 0.05);
// The edges between the viewer and the balls step back.
vec3 outward = normalize(vec3(p.x / h.x, 0.0, p.z / h.z));
float near = smoothstep(0.15, 0.75, dot(outward, normalize(vec3(v.x, 0.0, v.z))));
strength *= mix(0.58, 0.22, near);
float core = bp_line(miss, mix(0.013, 0.009, near), px);
// The sleeves stop at the brackets; the glow is gone by then.
float left = h.x - abs(p.x);
if (upright) { left = min(p.y, h.y - p.y); } else if (far.x < 0.2) { left = h.z - abs(p.z); }
float glow = smoothstep(0.17, 0.5, left) * (exp(-miss * miss * 700.0) * 0.20 + exp(-miss * 24.0) * 0.085);
float run = bp_pow(0.5 + 0.5 * sin(along * 0.8 - time * 1.4), 16.0);
vec3 col = (ink * 1.05 + vec3(0.05, 0.09, 0.10)) * core * (1.0 + run * 0.8) + ink * glow;
vec4 sweep = bp_sweep();
float front = distance(p.xz, sweep.xy) - sweep.z;
col += (ink + 0.35) * (core + glow) * sweep.w * exp(-front * front * 0.6) * 1.2;
float fade = 1.0 - smoothstep(0.10, 0.16, miss);
col *= strength * bp_power() * fade;
float a = 0.05;
return vec4(max(col, vec3(0.0)) / a, a * clamp(core + glow, 0.0, 1.0) * fade);
