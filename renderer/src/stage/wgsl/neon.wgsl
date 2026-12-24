// The neon along the edges of the box. The mesh is only a sleeve around each
// edge: the light in it is worked out from how far the view ray passes the
// edge, so it is smooth at any distance and never has steps.
let m = input.material;
let p = input.world_position;
let v = input.surface_to_camera;
let h = bp_half(m);
let time = bp_time(m);
let px = bp_pixel(m, p);
// Which edge this sleeve is around: two of the three are at their ends.
let off = vec3<f32>(abs(p.x) - h.x, min(p.y, h.y - p.y), abs(p.z) - h.z);
let far = abs(off);
var o = p.yz - vec2<f32>(select(0.0, h.y, p.y > h.y * 0.5), sign(p.z) * h.z);
var d = -v.yz;
var along = p.x;
var ink = bp_main(m);
var strength = 1.0;
let upright = far.x < 0.2 && far.z < 0.2;
if (upright) {
    o = vec2<f32>(p.x - sign(p.x) * h.x, p.z - sign(p.z) * h.z);
    d = -v.xz;
    along = p.y;
    ink = mix(bp_main(m), bp_accent(m), 0.35);
    strength = 0.75;
} else if (far.x < 0.2) {
    o = vec2<f32>(p.x - sign(p.x) * h.x, p.y - select(0.0, h.y, p.y > h.y * 0.5));
    d = -v.xy;
    along = p.z;
}
if (!upright && p.y < h.y * 0.5) {
    ink = mix(bp_main(m), vec3<f32>(0.02, 0.50, 1.0), 0.6);
    strength = 0.55;
}
let miss = abs(o.x * d.y - o.y * d.x) / max(length(d), 0.05);
// The edges between the viewer and the balls step back.
let out = normalize(vec3<f32>(p.x / h.x, 0.0, p.z / h.z));
let near = smoothstep(0.15, 0.75, dot(out, normalize(vec3<f32>(v.x, 0.0, v.z))));
strength *= mix(0.58, 0.22, near);
let core = bp_line(miss, mix(0.013, 0.009, near), px);
// The sleeves stop at the brackets; the glow is gone by then.
var left = h.x - abs(p.x);
if (upright) { left = min(p.y, h.y - p.y); } else if (far.x < 0.2) { left = h.z - abs(p.z); }
let glow = smoothstep(0.17, 0.5, left) * (exp(-miss * miss * 700.0) * 0.20 + exp(-miss * 24.0) * 0.085);
let run = bp_pow(0.5 + 0.5 * sin(along * 0.8 - time * 1.4), 16.0);
var col = (ink * 1.05 + vec3<f32>(0.05, 0.09, 0.10)) * core * (1.0 + run * 0.8) + ink * glow;
let sweep = bp_sweep(m);
let front = distance(p.xz, sweep.xy) - sweep.z;
col += (ink + 0.35) * (core + glow) * sweep.w * exp(-front * front * 0.6) * 1.2;
let fade = 1.0 - smoothstep(0.10, 0.16, miss);
col *= strength * bp_power(m) * fade;
let a = 0.05;
return TransparentShadingOutput(vec4<f32>(max(col, vec3<f32>(0.0)) / a, a * clamp(core + glow, 0.0, 1.0) * fade));
