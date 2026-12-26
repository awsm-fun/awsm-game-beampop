// A soap bubble with a sign in it: a heart, two arrows up for Rush, an
// hourglass for Drag.
float time = bp_time();
vec3 n0 = normalize(surface.world_normal);
vec3 v = surface.surface_to_camera;
vec3 n = n0;
float ndv = clamp(dot(n, v), 0.0, 1.0);
vec3 r = reflect(-v, n);
float flow = bp_fbm3(n * 1.6 + vec3(time * 0.12, -time * 0.2, surface.seed));
float thick = 1.2 + 1.8 * flow + (1.0 - ndv) * 1.4 + n.y * 0.5;
vec3 film = 0.5 + 0.5 * cos(BP_TAU * (thick + vec3(0.0, 0.33, 0.67)));
float rim = bp_pow(1.0 - ndv, 2.6);
bool is_heart = surface.kind < 4.0;
vec3 own = is_heart ? vec3(1.0, 0.18, 0.72) : bp_kind_color(surface.kind);
vec3 col = mix(own, film * mix(own, vec3(1.0), 0.35), 0.40) * (0.05 + rim * 1.25);
col += bp_sky(r, 0.05, 1.0) * (0.30 + rim * 0.4);
col += bp_frame(surface.world_position, r, 60.0, 0.05) * (0.10 + rim * 0.5);
// The sign, always facing the viewer.
vec3 right = normalize(cross(vec3(0.0, 1.0, 0.0), v));
vec3 up = cross(v, right);
float beat = 1.0 + 0.10 * bp_pow(max(sin(time * 5.0), 0.0), 6.0);
vec2 q = vec2(dot(n, right), dot(n, up)) / (0.42 * beat) + vec2(0.0, is_heart ? 0.12 : 0.0);
q.x = abs(q.x);
float k; // below 0 inside the sign
if (is_heart) {
    k = q.x * q.x + bp_sq(q.y - sqrt(q.x) * 0.62) - 0.42;
} else if (surface.kind < 5.5) {
    float lean = q.y + q.x * 0.9;
    k = max(min(abs(lean - 0.80), abs(lean + 0.05)) - 0.20, q.x - 0.80);
} else {
    k = max(q.x - 0.10 - abs(q.y) * 0.80, abs(q.y) - 0.88);
}
float mark = 1.0 - smoothstep(-0.03, 0.06, k);
float line = 1.0 - smoothstep(0.03, 0.14, abs(k));
col += (is_heart ? vec3(1.0, 0.12, 0.42) : own) * (mark * 1.1 + line * 1.7);
float a = clamp(0.05 + rim * 0.62 + mark * 0.5, 0.0, 0.9) * smoothstep(0.0, 0.8, surface.formed);
return vec4(col / max(a, 0.12), a);
