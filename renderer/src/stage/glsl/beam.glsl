// The pole as light, worked out along the view ray: a thin, fragile line that
// must not be touched. It reddens where a ball comes near. In overdrive it is a
// thick green lattice that pops everything. The mesh is only the space it needs.
vec3 p = surface.world_position;
vec3 v = surface.surface_to_camera;
vec4 foot = bp_pole();
vec4 beam = bp_beam();
float time = bp_time();
float over = smoothstep(0.0, 0.08, bp_overdrive());
vec3 rd = -v;
vec2 o = p.xz - foot.xz;
float flat_len = max(length(rd.xz), 0.05);
vec2 d = rd.xz / flat_len;
float miss = abs(o.x * d.y - o.y * d.x);           // how far the ray passes the axis
float t_mid = -dot(o, d);
float y_mid = p.y + rd.y / flat_len * t_mid;
float low = beam.x;                                // the carriage, from here
float high = beam.x + 1.25;                        // to here
float top = bp_half().y;
float gap = max(max(low - y_mid, y_mid - high), 0.0); // to the carriage's end
float ends = smoothstep(0.12, 0.35, y_mid) * (1.0 - smoothstep(top - 0.35, top - 0.1, y_mid)) * smoothstep(0.0, 0.06, gap);
float px = bp_pixel(p);

// The nearest ball that can hurt it here.
float near = 9.0;
int count = int(bp_half().w);
for (int i = 0; i < count; i++) {
    vec4 look = bp_world[BP_LOOKS + i];
    if (bp_is_bubble(look.x) || (look.x > 1.5 && look.x < 2.5)) { continue; }
    vec4 b = bp_world[BP_BALLS + i];
    vec3 off = vec3(foot.x - b.x, (y_mid - b.y) * 0.8, foot.z - b.z);
    near = min(near, length(off) - b.w + (1.0 - look.z) * 3.0);
}
float alarm = (1.0 - smoothstep(0.15, 1.9, near)) * (1.0 - over);

vec3 calm = mix(bp_hot(), bp_accent(), 0.35);
vec3 red = vec3(1.0, 0.06, 0.10);
vec3 hot = mix(mix(calm, red, alarm), vec3(0.08, 1.0, 0.22), over * 0.8);
float wobble = 0.9 + 0.1 * sin(y_mid * 9.0 - time * 7.0) + alarm * 0.35 * sin(time * 34.0);

vec3 col = vec3(0.0);
// The line, never thinner than a pixel.
float wide = max(0.040 + 0.045 * alarm + 0.030 * over, px * 1.2);
float core = exp(-bp_sq(miss / wide));
col += (vec3(0.70, 0.55, 0.85) * (1.0 - alarm) + hot * (1.4 + 1.2 * alarm)) * core * wobble;
// The air around it.
col += hot * (exp(-miss * miss * 30.0) * (0.18 + 1.5 * alarm + 0.20 * over) + exp(-miss * 6.0) * (0.04 + 0.10 * alarm));
col *= ends;

// What the carriage leaves behind it on its way: a streak of its own light.
float up = step(0.5, beam.y) * (1.0 - step(1.5, beam.y));
float down = step(2.5, beam.y);
float behind = up > 0.5 ? low - y_mid : y_mid - high;
if (up + down > 0.5 && behind > 0.0) {
    // It grows again after every turn (the ends: docs/design.md).
    float gone = up > 0.5 ? low - 0.5 : 4.7 - low;
    float trail = exp(-behind * 1.5) * smoothstep(0.0, 1.0, gone) * smoothstep(0.1, 0.3, y_mid) * (1.0 - smoothstep(top - 0.35, top - 0.1, y_mid));
    float streak = 1.0 - smoothstep(0.10, 0.50, miss);
    col += vec3(0.10, 0.75, 1.0) * trail * streak * (0.7 + 0.5 * exp(-miss * miss * 60.0));
}

// Overdrive's lattice: two spirals on a tube, its near and its far side.
float tube = 0.42;
float inside = tube * tube - miss * miss;
if (over > 0.01 && inside > 0.0) {
    float half_w = sqrt(inside);
    float sharp = smoothstep(0.0, px * tube * 3.0, inside);
    for (int i = 0; i < 2; i++) {
        float t = t_mid + (float(i) * 2.0 - 1.0) * half_w;
        float y = p.y + rd.y / flat_len * t;
        vec2 q = o + d * t;
        float a = atan(q.y, q.x) / BP_TAU;
        float climb = y * 1.15;
        float s1 = abs(fract(a * 3.0 + climb - time * 1.1) - 0.5) * 2.0;
        float s2 = abs(fract(a * 3.0 - climb + time * 1.1) - 0.5) * 2.0;
        float wires = smoothstep(0.86 - px * 6.0, 0.95, s1) + smoothstep(0.86 - px * 6.0, 0.95, s2);
        float hoop = smoothstep(0.93, 0.99, abs(fract(y * 0.9 - time * 1.4) - 0.5) * 2.0);
        float live = smoothstep(0.2, 0.3, y) * (1.0 - smoothstep(top - 0.3, top - 0.1, y)) * smoothstep(0.0, 0.05, max(low - y, y - high));
        float side = mix(0.45, 1.0, float(1 - i));
        col += hot * (wires * 1.35 + hoop * 0.9) * live * side * sharp * over;
        col += hot * 0.045 * live * sharp * over / max(half_w / tube, 0.25);
    }
}
// Fades where the mesh ends, so its outline never shows.
float rim = 1.0 - smoothstep(0.60, 0.85, miss);
col *= beam.z * rim;
float a = 0.05;
return vec4(max(col, vec3(0.0)) / a, a * clamp(beam.z, 0.0, 1.0) * rim);
