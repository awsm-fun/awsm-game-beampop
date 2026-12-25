// The walls. Clear, except where something hits them.
vec3 p = surface.world_position;
vec4 h = bp_half();
vec3 v = surface.surface_to_camera;
vec3 n = surface.world_normal;
float time = bp_time();
float plane = 4.0;
if (abs(abs(p.x) - h.x) < 0.05) { plane = p.x > 0.0 ? 1.0 : 0.0; } else { plane = p.z > 0.0 ? 5.0 : 4.0; }
vec2 uv = bp_plane_uv(plane, p);
float half_u = plane < 1.5 ? h.z : h.x;
// Is this wall between the camera and the balls? Then it stays out of the way.
vec3 outward = vec3(0.0, 0.0, 1.0);
if (plane < 0.5) { outward = vec3(-1.0, 0.0, 0.0); } else if (plane < 1.5) { outward = vec3(1.0, 0.0, 0.0); } else if (plane < 4.5) { outward = vec3(0.0, 0.0, -1.0); }
float front = smoothstep(-0.05, 0.12, dot(outward, v));
float quiet = mix(1.0, 0.10, front);
float flat_on = smoothstep(0.02, 0.16, abs(dot(n, v)));
float px = bp_pixel(p) / max(abs(dot(surface.world_normal, v)), 0.12);
float power = bp_power();

float side = min(half_u - abs(uv.x), min(uv.y, h.y - uv.y));
float glow = (exp(-side * 2.6) * 0.012 + exp(-side * 9.0) * 0.028) * power;
vec3 col = mix(bp_main(), bp_accent(), 0.25) * glow * quiet;
// A second, thinner frame just inside the first.
float inner = bp_line(side - 0.17, 0.009, px);
col += vec3(0.03, 0.55, 0.95) * inner * 0.30 * power * quiet * (0.55 + 0.45 * bp_noise3(vec3(uv * 1.5, time * 0.3)));
float sheen = bp_pow(1.0 - abs(dot(n, v)), 3.0);
float streak = smoothstep(0.45, 0.8, bp_noise3(vec3(uv.x * 0.6 + uv.y * 0.45, uv.y * 0.12, plane * 3.0)));
col += bp_main() * (0.0015 + 0.008 * sheen + 0.004 * streak) * quiet;
// What light finds on it: smears and scratches near something bright, and a
// frosted honeycomb along the frame and where it was just hit.
vec3 etch = bp_sample(tex_etch, uv * 0.5).rgb;
vec3 hit = bp_impacts(plane, p, px);
float hit_light = max(hit.r, max(hit.g, hit.b));
float comb = etch.b * (exp(-side * 4.5) * 0.11 + smoothstep(0.02, 0.5, hit_light) * 0.30) * power;
col += mix(bp_main(), vec3(0.05, 0.5, 1.0), 0.45) * comb * mix(1.0, 0.25, front);
vec4 foot = bp_pole();
float beam_near = bp_beam().z / (1.0 + dot(p.xz - foot.xz, p.xz - foot.xz) * 0.9);
col += (bp_main() * (0.0015 + sheen * 0.012) + bp_hot() * beam_near * 0.014) * (etch.r * 0.7 + etch.g * 1.6) * mix(1.0, 0.25, front);
vec4 sweep = bp_sweep();
float wave = distance(p.xz, sweep.xy) - sweep.z;
col += (bp_accent() + bp_main()) * sweep.w * exp(-wave * wave * 1.5) * mix(0.055, 0.008, front) * (0.35 + etch.b * 1.2 + 0.4 * bp_dash(uv.y * 5.0, 0.5, px * 10.0));
col += hit * mix(0.75, 0.4, front);
col += vec3(1.0, 0.02, 0.05) * bp_danger() * exp(-side * 3.0) * mix(0.030, 0.006, front);
col *= flat_on;
float body = mix(0.10, 0.02, front);
return vec4(col / body, body);
