// A soap bubble with a heart in it.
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
vec3 col = mix(vec3(1.0, 0.18, 0.72), film * vec3(1.0, 0.45, 1.2), 0.40) * (0.05 + rim * 1.25);
col += bp_sky(r, 0.05, 1.0) * (0.30 + rim * 0.4);
col += bp_frame(surface.world_position, r, 60.0, 0.05) * (0.10 + rim * 0.5);
// The heart, always facing the viewer.
vec3 right = normalize(cross(vec3(0.0, 1.0, 0.0), v));
vec3 up = cross(v, right);
float beat = 1.0 + 0.10 * bp_pow(max(sin(time * 5.0), 0.0), 6.0);
vec2 q = vec2(dot(n, right), dot(n, up)) / (0.42 * beat) + vec2(0.0, 0.12);
q.x = abs(q.x);
float k = q.x * q.x + bp_sq(q.y - sqrt(q.x) * 0.62) - 0.42;
float heart = 1.0 - smoothstep(-0.03, 0.06, k);
float line = 1.0 - smoothstep(0.03, 0.14, abs(k));
col += vec3(1.0, 0.12, 0.42) * (heart * 1.1 + line * 1.7);
float a = clamp(0.05 + rim * 0.62 + heart * 0.5, 0.0, 0.9) * smoothstep(0.0, 0.8, surface.formed);
return vec4(col / max(a, 0.12), a);
