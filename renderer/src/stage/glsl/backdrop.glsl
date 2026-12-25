// The dark around the arena: rings and streaks far away, hardly there.
vec3 d = normalize(surface.world_position);
float time = bp_time();
float px = bp_beam().w;
vec3 main = bp_main();
vec3 accent = bp_accent();
float turn = atan(d.z, d.x);
float up = d.y;
vec3 col = main * 0.0035 * exp(-max(up, 0.0) * 6.0);
// Two dials standing at the sides of the view.
for (int i = 0; i < 2; i++) {
    float s = float(i) * 2.0 - 1.0;
    vec3 c = normalize(vec3(s * 0.80, 0.10, -0.60));
    vec3 right = normalize(cross(vec3(0.0, 1.0, 0.0), c));
    vec2 q = vec2(dot(d, right), dot(d, cross(c, right)));
    if (dot(d, c) < 0.0) { continue; }
    float r = length(q);
    float a = atan(q.y, q.x) / BP_TAU + 0.5;
    float v = bp_ring(r, 0.26, 0.004 * 0.5, px) * bp_dash(a * 60.0 + time * 0.10, 0.45, 0.12) * 0.9;
    v += bp_ring(r, 0.20, 0.003 * 0.5, px) * bp_dash(a * 3.0 - time * 0.03, 0.7, 0.12) * 0.6;
    v += bp_ring(r, 0.35, 0.003 * 0.5, px) * bp_dash(a * 5.0 + time * 0.02, 0.5, 0.12) * 0.4;
    v += bp_ring(r, 0.15, 0.002 * 0.5, px) * 0.4;
    // Streaks that fly out of the dial.
    float lane = floor(a * 70.0);
    float rnd = bp_hash1(lane + float(i) * 31.0);
    float run = fract(rnd * 7.0 + time * (0.03 + 0.05 * rnd));
    float at = 0.3 + run * 0.55;
    float across = 1.0 - smoothstep(0.35, 0.9, abs(fract(a * 70.0) - 0.5) * r * 14.0);
    float streak = smoothstep(at - 0.09, at, r) * (1.0 - smoothstep(at, at + 0.004, r));
    v += step(0.72, rnd) * across * streak * (1.0 - run) * 2.4;
    col += mix(accent, main, rnd) * v * 0.09;
}
col *= smoothstep(0.02, 0.22, up);
vec2 g = vec2(turn * 22.0, up * 26.0);
vec2 cell = floor(g);
vec2 rnd = bp_hash22(cell);
float star = (1.0 - smoothstep(0.0, 0.09, length(fract(g) - (0.2 + 0.6 * rnd)))) * step(0.90, bp_hash2(cell + 4.0)) * smoothstep(0.05, 0.25, up);
col += mix(accent, vec3(0.2, 0.5, 1.0), rnd.x) * star * (0.20 + 0.15 * sin(time + rnd.y * 30.0));
return vec4(col, 1.0);
