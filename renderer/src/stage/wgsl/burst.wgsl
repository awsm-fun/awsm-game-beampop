// Shells that live for a moment: a ball bursting (0), a blast (1), a ball
// about to form (2), a shield (3).
let m = input.material;
let time = bp_time(m);
let n = normalize(input.world_normal);
let v = input.surface_to_camera;
let ndv = abs(dot(n, v));
let rim = bp_pow(1.0 - ndv, 2.0);
let a = m.age;
let ink = m.ink;
var col = vec3<f32>(0.0);
var body = 0.05;
if (m.kind < 0.5) {
    // The skin tears: holes grow with bright edges.
    let tear = bp_fbm3(n * 3.4 + m.seed * 17.0);
    let edge = tear - (0.18 + a * 0.62);
    let left = smoothstep(0.0, 0.02, edge);
    let burn = left * (1.0 - smoothstep(0.02, 0.11, edge));
    let fade = 1.0 - a;
    col = (ink + 0.25) * burn * 5.0 * fade + ink * left * (0.15 + rim * 1.6) * fade;
    col += vec3<f32>(1.0, 1.0, 1.2) * exp(-a * 16.0) * (0.6 + rim);
    body = 0.05 + left * 0.10 * fade;
} else if (m.kind < 1.5) {
    let fire = bp_fbm3(n * 2.6 + vec3<f32>(0.0, -time * 1.2, m.seed * 9.0));
    let fade = bp_pow(1.0 - a, 1.4);
    let crackle = smoothstep(0.55 + a * 0.2, 0.60 + a * 0.2, fire) * (1.0 - smoothstep(0.62 + a * 0.2, 0.68 + a * 0.2, fire));
    let edge = bp_pow(1.0 - ndv, 5.0);
    col = ink * (edge * 1.5 + rim * 0.10 + crackle * 0.55) * fade + vec3<f32>(0.8, 0.45, 0.15) * edge * edge * fade;
    col += vec3<f32>(1.0, 0.5, 0.2) * exp(-a * 18.0) * 0.7;
    body = 0.06;
} else if (m.kind < 2.5) {
    // A cage of light that closes.
    let lat = bp_dash(n.y * 5.0 + a * 3.0, 0.12, 0.08);
    let lon = bp_dash(atan2(n.z, n.x) / BP_TAU * 12.0 + a, 0.10, 0.08);
    let fade = smoothstep(0.0, 0.2, a) * (1.0 - smoothstep(0.75, 1.0, a));
    col = ink * (max(lat, lon) * 0.8 + rim * 0.6) * fade;
} else {
    let q = vec2<f32>(atan2(n.z, n.x) * 3.2, n.y * 5.0);
    let hexes = 1.0 - smoothstep(0.02, 0.10, bp_cells(q).x);
    let fade = bp_pow(1.0 - a, 1.2);
    col = ink * (rim * 1.8 + hexes * 0.9) * fade * (0.7 + 0.3 * sin(time * 40.0));
}
return TransparentShadingOutput(vec4<f32>(max(col, vec3<f32>(0.0)) / body, body));
