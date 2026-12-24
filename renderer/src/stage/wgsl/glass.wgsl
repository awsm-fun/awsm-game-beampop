// The walls. Clear, except where something hits them.
let m = input.material;
let p = input.world_position;
let h = bp_half(m);
let v = input.surface_to_camera;
let n = input.world_normal;
let time = bp_time(m);
var plane = 4.0;
if (abs(abs(p.x) - h.x) < 0.05) { plane = select(0.0, 1.0, p.x > 0.0); } else { plane = select(4.0, 5.0, p.z > 0.0); }
let uv = bp_plane_uv(plane, p);
let half_u = select(h.x, h.z, plane < 1.5);
// Is this wall between the camera and the balls? Then it stays out of the way.
var out = vec3<f32>(0.0, 0.0, 1.0);
if (plane < 0.5) { out = vec3<f32>(-1.0, 0.0, 0.0); } else if (plane < 1.5) { out = vec3<f32>(1.0, 0.0, 0.0); } else if (plane < 4.5) { out = vec3<f32>(0.0, 0.0, -1.0); }
let front = smoothstep(-0.05, 0.12, dot(out, v));
let quiet = mix(1.0, 0.10, front);
let flat_on = smoothstep(0.02, 0.16, abs(dot(n, v)));
let px = bp_pixel(m, p) / max(abs(dot(input.world_normal, v)), 0.12);
let power = bp_power(m);

let side = min(half_u - abs(uv.x), min(uv.y, h.y - uv.y));
let glow = (exp(-side * 2.6) * 0.012 + exp(-side * 9.0) * 0.028) * power;
var col = mix(bp_main(m), bp_accent(m), 0.25) * glow * quiet;
// A second, thinner frame just inside the first.
let inner = bp_line(side - 0.17, 0.009, px);
col += vec3<f32>(0.03, 0.55, 0.95) * inner * 0.30 * power * quiet * (0.55 + 0.45 * bp_noise3(vec3<f32>(uv * 1.5, time * 0.3)));
let sheen = bp_pow(1.0 - abs(dot(n, v)), 3.0);
let streak = smoothstep(0.45, 0.8, bp_noise3(vec3<f32>(uv.x * 0.6 + uv.y * 0.45, uv.y * 0.12, plane * 3.0)));
col += bp_main(m) * (0.0015 + 0.008 * sheen + 0.004 * streak) * quiet;
// What light finds on it: smears and scratches near something bright, and a
// frosted honeycomb along the frame and where it was just hit.
let etch = material_sample_etch(m, uv * 0.5).rgb;
let hit = bp_impacts(m, plane, p, px);
let hit_light = max(hit.r, max(hit.g, hit.b));
let comb = etch.b * (exp(-side * 4.5) * 0.11 + smoothstep(0.02, 0.5, hit_light) * 0.30) * power;
col += mix(bp_main(m), vec3<f32>(0.05, 0.5, 1.0), 0.45) * comb * mix(1.0, 0.25, front);
let foot = bp_pole(m);
let beam_near = bp_beam(m).z / (1.0 + dot(p.xz - foot.xz, p.xz - foot.xz) * 0.9);
col += (bp_main(m) * (0.0015 + sheen * 0.012) + bp_hot(m) * beam_near * 0.014) * (etch.r * 0.7 + etch.g * 1.6) * mix(1.0, 0.25, front);
let sweep = bp_sweep(m);
let wave = distance(p.xz, sweep.xy) - sweep.z;
col += (bp_accent(m) + bp_main(m)) * sweep.w * exp(-wave * wave * 1.5) * mix(0.055, 0.008, front) * (0.35 + etch.b * 1.2 + 0.4 * bp_dash(uv.y * 5.0, 0.5, px * 10.0));
col += hit * mix(0.75, 0.4, front);
col += vec3<f32>(1.0, 0.02, 0.05) * bp_danger(m) * exp(-side * 3.0) * mix(0.030, 0.006, front);
col *= flat_on;
let body = mix(0.10, 0.02, front);
return TransparentShadingOutput(vec4<f32>(col / body, body));
