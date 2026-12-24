// A soap bubble with a heart in it.
let m = input.material;
let time = bp_time(m);
let n0 = normalize(input.world_normal);
let v = input.surface_to_camera;
let n = n0;
let ndv = clamp(dot(n, v), 0.0, 1.0);
let r = reflect(-v, n);
let flow = bp_fbm3(n * 1.6 + vec3<f32>(time * 0.12, -time * 0.2, input.material.seed));
let thick = 1.2 + 1.8 * flow + (1.0 - ndv) * 1.4 + n.y * 0.5;
let film = 0.5 + 0.5 * cos(BP_TAU * (thick + vec3<f32>(0.0, 0.33, 0.67)));
let rim = bp_pow(1.0 - ndv, 2.6);
var col = mix(vec3<f32>(1.0, 0.18, 0.72), film * vec3<f32>(1.0, 0.45, 1.2), 0.40) * (0.05 + rim * 1.25);
col += bp_sky(m, r, 0.05, 1.0) * (0.30 + rim * 0.4);
col += bp_frame(m, input.world_position, r, 60.0, 0.05) * (0.10 + rim * 0.5);
// The heart, always facing the viewer.
let right = normalize(cross(vec3<f32>(0.0, 1.0, 0.0), v));
let up = cross(v, right);
let beat = 1.0 + 0.10 * bp_pow(max(sin(time * 5.0), 0.0), 6.0);
var q = vec2<f32>(dot(n, right), dot(n, up)) / (0.42 * beat) + vec2<f32>(0.0, 0.12);
q.x = abs(q.x);
let k = q.x * q.x + bp_sq(q.y - sqrt(q.x) * 0.62) - 0.42;
let heart = 1.0 - smoothstep(-0.03, 0.06, k);
let line = 1.0 - smoothstep(0.03, 0.14, abs(k));
col += vec3<f32>(1.0, 0.12, 0.42) * (heart * 1.1 + line * 1.7);
let a = clamp(0.05 + rim * 0.62 + heart * 0.5, 0.0, 0.9) * smoothstep(0.0, 0.8, input.material.formed);
return TransparentShadingOutput(vec4<f32>(col / max(a, 0.12), a));
