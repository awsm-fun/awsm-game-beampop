// The pillars of the hall. Only their seams and the arena light them, and most
// of them stays in the dark: they are there for the size of the place.
vec3 p = surface.world_position;
vec3 n = normalize(surface.world_normal);
vec3 v = surface.surface_to_camera;
vec4 c = surface.color;
float time = bp_time();
float turn = atan(p.z, p.x) / BP_TAU;
vec4 sweep = bp_sweep();
float front = distance(p.xz, sweep.xy) - sweep.z;
float wave = sweep.w * exp(-front * front * 0.02);
vec3 main = bp_main();
// A slow pulse climbs the seams, one pillar after the other.
float climb = bp_pow(0.5 + 0.5 * sin(p.y * 0.35 - time * 1.1 + turn * BP_TAU * 3.0), 6.0);
float high = exp(-max(p.y - 6.0, 0.0) * 0.10);
vec3 seam = mix(main, bp_accent(), 0.35) * (0.45 + climb * 0.8 + wave * 5.0 + bp_danger() * 1.2) * bp_power() * high;
if (c.b > 1.5) { return vec4(seam * 1.5 + vec3(0.3) * wave, 1.0); }
vec4 t = bp_sample(tex_metal, surface.metres * 0.16);
vec3 back = normalize(vec3(-p.x, 0.0, -p.z));
float lit = max(dot(n, back), 0.0);
float grazing = bp_pow(1.0 - clamp(dot(n, v), 0.0, 1.0), 3.0);
float plate = (0.35 + 0.65 * t.r) * (1.0 - t.g * 0.85) + t.b * 0.5;
vec3 col = main * lit * plate * 0.030 * exp(-max(p.y - 2.0, 0.0) * 0.16);
col += seam * plate * (0.05 * lit + 0.10 * grazing);
return vec4(col, 1.0);
