// The pillars of the hall. Only their seams and the arena light them, and most
// of them stays in the dark: they are there for the size of the place.
let m = input.material;
let p = input.world_position;
let n = normalize(input.world_normal);
let v = input.surface_to_camera;
let c = material_vertex_color(input, 0u);
let time = bp_time(m);
let turn = atan2(p.z, p.x) / BP_TAU;
let sweep = bp_sweep(m);
let front = distance(p.xz, sweep.xy) - sweep.z;
let wave = sweep.w * exp(-front * front * 0.02);
let main = bp_main(m);
// A slow pulse climbs the seams, one pillar after the other.
let climb = bp_pow(0.5 + 0.5 * sin(p.y * 0.35 - time * 1.1 + turn * BP_TAU * 3.0), 6.0);
let high = exp(-max(p.y - 6.0, 0.0) * 0.10);
let seam = mix(main, bp_accent(m), 0.35) * (0.45 + climb * 0.8 + wave * 5.0 + bp_danger(m) * 1.2) * bp_power(m) * high;
if (c.b > 1.5) { return OpaqueShadingOutput(seam * 1.5 + vec3<f32>(0.3) * wave, 1.0); }
let t = material_sample_metal(m, material_uv(input, 0u) * 0.16);
let back = normalize(vec3<f32>(-p.x, 0.0, -p.z));
let lit = max(dot(n, back), 0.0);
let grazing = bp_pow(1.0 - clamp(dot(n, v), 0.0, 1.0), 3.0);
let plate = (0.35 + 0.65 * t.r) * (1.0 - t.g * 0.85) + t.b * 0.5;
var col = main * lit * plate * 0.030 * exp(-max(p.y - 2.0, 0.0) * 0.16);
col += seam * plate * (0.05 * lit + 0.10 * grazing);
return OpaqueShadingOutput(col, 1.0);
