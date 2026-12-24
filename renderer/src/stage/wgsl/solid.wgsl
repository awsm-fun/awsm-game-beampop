// The frame, its corners and the pole: dark metal and light.
// Vertex colour: r light, g which colour (0 main, 1 accent, 2 hot, 3 cyan),
// b part (0 metal, 1 the carriage's screen, 2 tube, 3 the trolley's top),
// a finish (0 polished, 1 plate, 2 plate with stripes, 3 with a printed scale).
let m = input.material;
let p = input.world_position;
let n = normalize(input.world_normal);
let v = input.surface_to_camera;
let ndv = clamp(dot(n, v), 0.0, 1.0);
let c = material_vertex_color(input, 0u);
let uv = material_uv(input, 1u);
let metres = material_uv(input, 0u);
let t = material_sample_metal(m, metres).rgb;
let time = bp_time(m);
let power = bp_power(m);
let foot = bp_pole(m);
let beam = bp_beam(m);
let over = bp_overdrive(m);

var tone = bp_main(m);
if (c.g > 0.5) { tone = bp_accent(m); }
if (c.g > 1.5) { tone = bp_hot(m); }
if (c.g > 2.5) { tone = vec3<f32>(0.03, 0.62, 1.0); }

let sweep = bp_sweep(m);
let front = distance(p.xz, sweep.xy) - sweep.z;
let flash = sweep.w * exp(-front * front * 1.5);
var col = vec3<f32>(0.0);

if (c.b > 1.5 && c.b < 2.5) {
    // A tube: white hot in the middle, its colour at the sides.
    let flicker = 0.93 + 0.07 * sin(time * 2.0 + p.x * 1.7 + p.z * 2.3 + p.y);
    let run = bp_pow(0.5 + 0.5 * sin((p.x + p.y * 1.3 + p.z) * 0.9 - time * 1.6), 12.0);
    let core = bp_pow(ndv, 1.5);
    col = tone * c.r * (0.9 + run * 0.9) * flicker + vec3<f32>(0.30, 0.42, 1.0) * core * c.r * 0.20;
    col = col * power + (tone + 0.5) * flash * c.r;
    // The far side of the arena is a step quieter.
    return OpaqueShadingOutput(col, 1.0);
}

// Dark metal that mirrors the arena.
let r = reflect(-v, n);
let fres = 0.45 + 0.55 * bp_pow(1.0 - ndv, 4.0);
let px = bp_pixel(m, p);
let local = p - vec3<f32>(foot.x, 0.0, foot.z);
let on_pole = step(length(local.xz), 0.95);
// The thinner the part, the more of the room one pixel mirrors.
let bend = mix(0.10, max(length(local.xz), 0.08), on_pole);
let plate = step(0.5, c.a);
let blur = 0.07 + plate * (0.06 + 0.10 * t.r) + 3.0 * px / (bend * max(ndv, 0.25));
let seen = bp_trace(m, p + n * 0.02, r, select(-1, -2, bend < 0.2), blur, 0.0, 1.0);
col = seen * mix(vec3<f32>(0.80, 0.84, 1.05), vec3<f32>(0.50, 0.53, 0.66) * (0.55 + 0.75 * t.r), plate) * fres;
// Plate: seams and bolts are dark, worn edges are bright, and a soft light
// from above shows its shape.
let sky_light = 0.5 + 0.5 * n.y;
col += vec3<f32>(0.030, 0.034, 0.060) * plate * (0.4 + sky_light) * (0.5 + 0.8 * t.r + t.b * 1.3);
col *= 1.0 - t.g * plate * 0.8;
col += vec3<f32>(0.20, 0.24, 0.36) * t.b * plate * bp_pow(1.0 - ndv, 2.0);
if (c.a > 1.5 && c.a < 2.5) {
    let stripes = material_sample_signs(m, vec2<f32>(metres.x * 0.5, mix(0.955, 0.845, uv.y))).g;
    col = mix(col, vec3<f32>(0.42, 0.20, 0.015) * (0.45 + 0.75 * sky_light) * (0.75 + 0.35 * t.r) + seen * 0.25, stripes * (1.0 - t.b * 0.6) * 0.85);
}
if (c.a > 2.5) {
    let print = material_sample_signs(m, vec2<f32>(uv.x, mix(0.115, 0.0, uv.y))).r;
    col += vec3<f32>(0.25, 0.75, 0.9) * print * 0.6;
}
col += mix(bp_accent(m), vec3<f32>(0.4, 0.7, 1.1), 0.5) * bp_pow(1.0 - ndv, 2.5) * mix(0.7, 0.14, step(0.5, c.a)) + vec3<f32>(0.010, 0.012, 0.03);
// The pole's light on the parts next to it.
let hot = bp_pole_color(m);
col += hot * beam.z * on_pole * 0.08 * (1.0 - ndv * 0.6);

// A lit band is soft at both sides, so it never shows steps.
let band = clamp(px * 22.0, 0.05, 0.5);
var glow = c.r * smoothstep(0.0, band, uv.y) * (1.0 - smoothstep(1.0 - band, 1.0, uv.y));
if (c.b > 2.5) {
    // The cap from above: rings, turning.
    let q = length(local.xz);
    let turn = atan2(local.z, local.x) / BP_TAU;
    glow = bp_ring(q, 0.39, 0.022, px) * 1.3 + bp_ring(q, 0.27, 0.020, px) * bp_dash(turn * 3.0 + time * 0.25, 0.75, px * 4.0) * 1.2 + bp_ring(q, 0.15, 0.030, px) * 1.3;
}
if (c.b > 0.5 && c.b < 1.5) {
    // The carriage's screen, on three sides: arrows for where the next press
    // sends it, or where it is going.
    // This is what the player drives, so it is the brightest thing there is.
    let u = (fract(uv.x * 3.0 + 0.75) - 0.5) * 2.0;    // -1..1 across a side
    let y = uv.y;                                        // 0..1 up the carriage
    let soft = px * 2.3;
    let wide = 1.0 - smoothstep(0.86 - soft, 0.86 + soft, abs(u));
    let tall = smoothstep(0.09 - soft, 0.09 + soft, y) * (1.0 - smoothstep(0.91 - soft, 0.91 + soft, y));
    let pane = wide * tall;
    let inner = (1.0 - smoothstep(0.80 - soft, 0.80 + soft, abs(u))) * smoothstep(0.14 - soft, 0.14 + soft, y) * (1.0 - smoothstep(0.86 - soft, 0.86 + soft, y));
    let state = beam.y;
    let way = select(1.0, -1.0, state > 1.5);            // up: at the foot, or rising
    let moving = select(0.0, 1.0, (state > 0.5 && state < 1.5) || state > 2.5);
    let speed = mix(0.9, 3.2, moving);
    let k = (y - 0.5) * way * 3.3 + abs(u) * 1.15 - time * speed;
    let arrow = bp_dash(k, 0.42, soft * 6.0) * (1.0 - smoothstep(0.60 - soft, 0.60 + soft, abs(u))) * smoothstep(0.18, 0.24, y) * (1.0 - smoothstep(0.76, 0.82, y));
    var ink = vec3<f32>(0.10, 0.80, 1.0);
    ink = mix(ink, vec3<f32>(0.75, 1.0, 1.1), moving * 0.6);
    ink = mix(ink, vec3<f32>(0.15, 1.0, 0.3), smoothstep(0.0, 0.08, over) * 0.8);
    col = mix(col, ink * 0.26, pane);
    col += ink * (arrow * 1.6 + (pane - inner) * 0.9) + vec3<f32>(0.9) * arrow;
}
col += (tone * glow * 1.5 + vec3<f32>(0.25) * glow) * power;
// Hurt: the whole pole blinks and can't be touched.
let blink = foot.w * on_pole * (0.5 + 0.5 * sin(time * 38.0));
col = mix(col, vec3<f32>(1.0, 0.10, 0.18) * (0.5 + 2.0 * bp_pow(1.0 - ndv, 2.0)), blink * 0.8);
col += (tone + 0.2) * flash * 0.25;
return OpaqueShadingOutput(max(col, vec3<f32>(0.0)), 1.0);
