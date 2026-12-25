// Black, cracked and wet. Almost all of its light is what it mirrors.
vec3 p = surface.world_position;
vec3 v = surface.surface_to_camera;
vec4 h = bp_half();
float time = bp_time();
float past = length(max(abs(p.xz) - h.xz, vec2(0.0)));
// Out there it is black: nothing to work out.
if (past > 40.0) { return vec4(vec3(0.0), 1.0); }
bool simple = bp_simple();
float far = exp(-past * 0.045) * (1.0 - smoothstep(simple ? 1.0 : 26.0, simple ? 4.8 : 40.0, past));
float ndv0 = clamp(v.y, 0.05, 1.0);
float px = bp_pixel(p) / mix(ndv0, 1.0, 0.5);

// Four metres of slabs, seams, cracks, puddles and light lines, from two
// textures. Far away they fade out by themselves: that is what mips are for.
vec2 uv = p.xz * 0.25;
vec3 shape = bp_sample(tex_shape, uv).rgb;
vec3 wear = bp_sample(tex_wear, uv).rgb;
// Dirt at another size, so that the tiles don't show.
float stain = bp_sample(tex_wear, uv * 0.37 + 0.31).g;
float cut = shape.b;
float rough = clamp(wear.r + stain * 0.25, 0.0, 1.0);
float water = 1.0 - smoothstep(0.02, 0.22, wear.r);
vec2 wave = vec2(sin(p.x * 3.1 + time * 0.9) + sin(p.z * 4.3 - time * 0.7), cos(p.z * 3.7 + time * 0.8) + sin(p.x * 5.1 + time * 0.6)) * 0.0022;
vec2 slope = (0.5 - shape.rg) * 0.26 * (1.0 - water * 0.85) + wave * water;
vec3 n = normalize(vec3(slope.x, 1.0, slope.y));
vec3 r0 = reflect(-v, n);
vec3 r = normalize(vec3(r0.x, max(r0.y, 0.01), r0.z));
float ndv = clamp(dot(n, v), 0.0, 1.0);
float blur = 0.004 + rough * 0.085 + cut * 0.06;
float mirror = mix(0.30, 0.15, smoothstep(0.1, 0.8, rough)) + 0.70 * bp_pow(1.0 - ndv, 3.2);

vec3 seen = bp_trace(p + vec3(0.0, 0.004, 0.0), r, -1, blur, 1.0, 0.0);
vec3 col = seen * mirror * mix(1.0, 0.25, cut) * (1.0 - wear.g * 0.35);
// Light that spills onto it.
col += bp_floor_light(p, px) * mix(1.0, 0.4, cut);
vec4 foot = bp_pole();
vec4 beam = bp_beam();
float d = distance(p.xz, foot.xz);
vec3 hot = bp_pole_color();
col += hot * beam.z * 0.05 / (0.10 + d * d * d * 1.5) * mix(1.0, 0.5, cut);
// Raking light from the beam on scratches and edges.
vec3 to_pole = normalize(vec3(foot.x - p.x, 0.5, foot.z - p.z));
float rake = max(dot(n, to_pole) - to_pole.y, 0.0) + wear.g * 0.05;
col += hot * beam.z * rake * 0.9 / (0.4 + d * 0.5 + d * d * 0.12);
// The light lines in the slabs answer the beam and every pulse.
float front0 = distance(p.xz, bp_sweep().xy) - bp_sweep().z;
float pulse = bp_sweep().w * exp(-front0 * front0 * 0.12);
float run = bp_pow(0.5 + 0.5 * sin((p.x + p.z) * 0.7 - time * 1.3), 8.0);
col += (mix(bp_main(), vec3(0.03, 0.4, 0.9), 0.4) * (0.10 + run * 0.30 + pulse * 3.0) + hot * beam.z * 1.1 * exp(-d * 0.30)) * wear.b * bp_power();
// Two faint lines under the bridge and across it: where the pole stands, seen
// from any side.
float in_x = 1.0 - smoothstep(h.x - 0.2, h.x, abs(p.x));
float in_z = 1.0 - smoothstep(h.z - 0.2, h.z, abs(p.z));
float guide = bp_line(p.x - foot.x, 0.010, px) * in_z * bp_dash(p.z * 1.6, 0.55, px * 3.0) + bp_line(p.z - foot.z, 0.010, px) * in_x * bp_dash(p.x * 1.6, 0.55, px * 3.0);
col += vec3(0.03, 0.40, 0.65) * guide * in_x * in_z * (0.10 + 0.55 * exp(-d * 0.35)) * step(1.05, d) * bp_power();
// The pole's own mark: how close is too close.
float turn = atan(p.z - foot.z, p.x - foot.x) / BP_TAU + 0.5;
float alarm = foot.w;
float soft = px / max(d * BP_TAU, 0.05) * 2.0;
float mark = bp_ring(d, 1.02, 0.030, px) * bp_dash(turn * 8.0 + time * 0.15, 0.8, soft * 8.0) + bp_ring(d, 0.86, 0.012, px) * 0.8;
col += mix(vec3(0.05, 0.6, 1.0), vec3(1.0, 0.1, 0.2), alarm) * mark * (1.1 + alarm * 1.2) * bp_power();
col += bp_impacts(2.0, p, px) * 0.45;
// Glow of the frame's feet on the slabs.
float edge = min(abs(abs(p.x) - h.x) + step(h.z + 0.4, abs(p.z)) * 9.0, abs(abs(p.z) - h.z) + step(h.x + 0.4, abs(p.x)) * 9.0);
col += bp_main() * 0.006 / (0.05 + edge * edge * 3.0) * bp_power() * mix(1.0, 0.45, cut);
// A pulse that runs over it when a wave starts or ends.
vec4 sweep = bp_sweep();
float front = distance(p.xz, sweep.xy) - sweep.z;
col += (bp_main() + bp_accent()) * sweep.w * exp(-front * front * 0.8) * (0.05 + cut * 0.8);
col *= far;
return vec4(max(col, vec3(0.0)), 1.0);
