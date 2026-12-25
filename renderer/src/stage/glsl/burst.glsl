// Shells that live for a moment: a ball bursting (0), a blast (1), a ball
// about to form (2), a shield (3).
float time = bp_time();
vec3 n = normalize(surface.world_normal);
vec3 v = surface.surface_to_camera;
float ndv = abs(dot(n, v));
float rim = bp_pow(1.0 - ndv, 2.0);
float a = surface.age;
vec3 ink = surface.ink;
vec3 col = vec3(0.0);
float body = 0.05;
if (surface.kind < 0.5) {
    // The skin tears: holes grow with bright edges.
    float tear = bp_fbm3(n * 3.4 + surface.seed * 17.0);
    float edge = tear - (0.18 + a * 0.62);
    float left = smoothstep(0.0, 0.02, edge);
    float burn = left * (1.0 - smoothstep(0.02, 0.11, edge));
    float fade = 1.0 - a;
    col = (ink + 0.25) * burn * 5.0 * fade + ink * left * (0.15 + rim * 1.6) * fade;
    col += vec3(1.0, 1.0, 1.2) * exp(-a * 16.0) * (0.6 + rim);
    body = 0.05 + left * 0.10 * fade;
} else if (surface.kind < 1.5) {
    float fire = bp_fbm3(n * 2.6 + vec3(0.0, -time * 1.2, surface.seed * 9.0));
    float fade = bp_pow(1.0 - a, 1.4);
    float crackle = smoothstep(0.55 + a * 0.2, 0.60 + a * 0.2, fire) * (1.0 - smoothstep(0.62 + a * 0.2, 0.68 + a * 0.2, fire));
    float edge = bp_pow(1.0 - ndv, 5.0);
    col = ink * (edge * 1.5 + rim * 0.10 + crackle * 0.55) * fade + vec3(0.8, 0.45, 0.15) * edge * edge * fade;
    col += vec3(1.0, 0.5, 0.2) * exp(-a * 18.0) * 0.7;
    body = 0.06;
} else if (surface.kind < 2.5) {
    // A cage of light that closes.
    float lat = bp_dash(n.y * 5.0 + a * 3.0, 0.12, 0.08);
    float lon = bp_dash(atan(n.z, n.x) / BP_TAU * 12.0 + a, 0.10, 0.08);
    float fade = smoothstep(0.0, 0.2, a) * (1.0 - smoothstep(0.75, 1.0, a));
    col = ink * (max(lat, lon) * 0.8 + rim * 0.6) * fade;
} else {
    vec2 q = vec2(atan(n.z, n.x) * 3.2, n.y * 5.0);
    float hexes = 1.0 - smoothstep(0.02, 0.10, bp_cells(q).x);
    float fade = bp_pow(1.0 - a, 1.2);
    col = ink * (rim * 1.8 + hexes * 0.9) * fade * (0.7 + 0.3 * sin(time * 40.0));
}
return vec4(max(col, vec3(0.0)) / body, body);
