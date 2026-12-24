// Black, cracked and wet. Almost all of its light is what it mirrors.
let m = input.material;
let p = input.world_position;
let v = input.surface_to_camera;
let h = bp_half(m);
let time = bp_time(m);
let past = length(max(abs(p.xz) - h.xz, vec2<f32>(0.0)));
// Out there it is black: nothing to work out.
if (past > 40.0) { return OpaqueShadingOutput(vec3<f32>(0.0), 1.0); }
let simple = bp_simple(m);
let far = exp(-past * 0.045) * (1.0 - smoothstep(26.0, 40.0, past));
let ndv0 = clamp(v.y, 0.05, 1.0);
let px = bp_pixel(m, p) / mix(ndv0, 1.0, 0.5);

// Four metres of slabs, seams, cracks, puddles and light lines, from two
// textures. Far away they fade out by themselves: that is what mips are for.
let uv = p.xz * 0.25;
let shape = material_sample_shape(m, uv).rgb;
let wear = material_sample_wear(m, uv).rgb;
// Dirt at another size, so that the tiles don't show.
let stain = material_sample_wear(m, uv * 0.37 + 0.31).g;
let cut = shape.b;
let rough = clamp(wear.r + stain * 0.25, 0.0, 1.0);
let water = 1.0 - smoothstep(0.02, 0.22, wear.r);
let wave = vec2<f32>(sin(p.x * 3.1 + time * 0.9) + sin(p.z * 4.3 - time * 0.7), cos(p.z * 3.7 + time * 0.8) + sin(p.x * 5.1 + time * 0.6)) * 0.0022;
let slope = (0.5 - shape.rg) * 0.26 * (1.0 - water * 0.85) + wave * water;
let n = normalize(vec3<f32>(slope.x, 1.0, slope.y));
let r0 = reflect(-v, n);
let r = normalize(vec3<f32>(r0.x, max(r0.y, 0.01), r0.z));
let ndv = clamp(dot(n, v), 0.0, 1.0);
let blur = 0.004 + rough * 0.085 + cut * 0.06;
let mirror = mix(0.30, 0.15, smoothstep(0.1, 0.8, rough)) + 0.70 * bp_pow(1.0 - ndv, 3.2);

var seen = vec3<f32>(0.0);
if (!simple || past < 9.0) { seen = bp_trace(m, p + vec3<f32>(0.0, 0.004, 0.0), r, -1, blur, 1.0, 0.0); }
var col = seen * mix(1.0, 1.0 - smoothstep(5.0, 9.0, past), select(0.0, 1.0, simple)) * mirror * mix(1.0, 0.25, cut) * (1.0 - wear.g * 0.35);
// Light that spills onto it.
col += bp_floor_light(m, p, px) * mix(1.0, 0.4, cut);
let foot = bp_pole(m);
let beam = bp_beam(m);
let d = distance(p.xz, foot.xz);
let hot = bp_pole_color(m);
col += hot * beam.z * 0.05 / (0.10 + d * d * d * 1.5) * mix(1.0, 0.5, cut);
// Raking light from the beam on scratches and edges.
let to_pole = normalize(vec3<f32>(foot.x - p.x, 0.5, foot.z - p.z));
let rake = max(dot(n, to_pole) - to_pole.y, 0.0) + wear.g * 0.05;
col += hot * beam.z * rake * 0.9 / (0.4 + d * 0.5 + d * d * 0.12);
// The light lines in the slabs answer the beam and every pulse.
let front0 = distance(p.xz, bp_sweep(m).xy) - bp_sweep(m).z;
let pulse = bp_sweep(m).w * exp(-front0 * front0 * 0.12);
let run = bp_pow(0.5 + 0.5 * sin((p.x + p.z) * 0.7 - time * 1.3), 8.0);
col += (mix(bp_main(m), vec3<f32>(0.03, 0.4, 0.9), 0.4) * (0.10 + run * 0.30 + pulse * 3.0) + hot * beam.z * 1.1 * exp(-d * 0.30)) * wear.b * bp_power(m);
// Two faint lines under the bridge and across it: where the pole stands, seen
// from any side.
let in_x = 1.0 - smoothstep(h.x - 0.2, h.x, abs(p.x));
let in_z = 1.0 - smoothstep(h.z - 0.2, h.z, abs(p.z));
let guide = bp_line(p.x - foot.x, 0.010, px) * in_z * bp_dash(p.z * 1.6, 0.55, px * 3.0) + bp_line(p.z - foot.z, 0.010, px) * in_x * bp_dash(p.x * 1.6, 0.55, px * 3.0);
col += vec3<f32>(0.03, 0.40, 0.65) * guide * in_x * in_z * (0.10 + 0.55 * exp(-d * 0.35)) * step(1.05, d) * bp_power(m);
// The pole's own mark: how close is too close.
let turn = atan2(p.z - foot.z, p.x - foot.x) / BP_TAU + 0.5;
let alarm = foot.w;
let round = px / max(d * BP_TAU, 0.05) * 2.0;
let mark = bp_ring(d, 1.02, 0.030, px) * bp_dash(turn * 8.0 + time * 0.15, 0.8, round * 8.0) + bp_ring(d, 0.86, 0.012, px) * 0.8;
col += mix(vec3<f32>(0.05, 0.6, 1.0), vec3<f32>(1.0, 0.1, 0.2), alarm) * mark * (1.1 + alarm * 1.2) * bp_power(m);
col += bp_impacts(m, 2.0, p, px) * 0.45;
// Glow of the frame's feet on the slabs.
let edge = min(abs(abs(p.x) - h.x) + step(h.z + 0.4, abs(p.z)) * 9.0, abs(abs(p.z) - h.z) + step(h.x + 0.4, abs(p.x)) * 9.0);
col += bp_main(m) * 0.006 / (0.05 + edge * edge * 3.0) * bp_power(m) * mix(1.0, 0.45, cut);
// A pulse that runs over it when a wave starts or ends.
let sweep = bp_sweep(m);
let front = distance(p.xz, sweep.xy) - sweep.z;
col += (bp_main(m) + bp_accent(m)) * sweep.w * exp(-front * front * 0.8) * (0.05 + cut * 0.8);
col *= far;
return OpaqueShadingOutput(max(col, vec3<f32>(0.0)), 1.0);
