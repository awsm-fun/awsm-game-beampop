// The beam, worked out along the view ray: a white-hot core, a lattice around
// it, and the air that glows. The mesh is only the space it needs.
let m = input.material;
let p = input.world_position;
let v = input.surface_to_camera;
let foot = bp_pole(m);
let beam = bp_beam(m);
let time = bp_time(m);
let over = bp_overdrive(m);
let rd = -v;
let o = p.xz - foot.xz;
let flat_len = max(length(rd.xz), 0.05);
let d = rd.xz / flat_len;
let miss = abs(o.x * d.y - o.y * d.x);           // how far the ray passes the axis
let t_mid = -dot(o, d);
let y_mid = p.y + rd.y / flat_len * t_mid;
let head = beam.x;
let ends = smoothstep(0.12, 0.35, y_mid) * (1.0 - smoothstep(head - 0.12, head + 0.02, y_mid));
let hot = mix(bp_hot(m), vec3<f32>(0.08, 1.0, 0.22), over * 0.8);
let wobble = 0.85 + 0.15 * sin(y_mid * 14.0 - time * 46.0) + 0.1 * bp_noise3(vec3<f32>(y_mid * 5.0, time * 24.0, 0.0));
let px = bp_pixel(m, p);
let wide = 1.0 + over * 0.45;

var col = vec3<f32>(0.0);
// Core.
let core = exp(-pow(miss / (0.045 * wide), 2.0));
col += (vec3<f32>(1.3, 1.0, 1.5) + hot * 1.6) * core * ends * wobble;
// Glow in the air.
col += hot * (exp(-miss * miss * 40.0) * 0.38 + exp(-miss * 6.0) * 0.07) * ends * wobble;
// The lattice: two spirals on a tube, seen on its near and its far side.
let tube = 0.36 * (1.0 + over * 0.3);
let inside = tube * tube - miss * miss;
if (inside > 0.0) {
    let half_w = sqrt(inside);
    let sharp = smoothstep(0.0, px * tube * 3.0, inside);
    for (var i = 0; i < 2; i++) {
        let t = t_mid + (f32(i) * 2.0 - 1.0) * half_w;
        let y = p.y + rd.y / flat_len * t;
        let q = o + d * t;
        let a = atan2(q.y, q.x) / BP_TAU;
        let climb = y * 1.15;
        let s1 = abs(fract(a * 3.0 + climb - time * 1.1) - 0.5) * 2.0;
        let s2 = abs(fract(a * 3.0 - climb + time * 1.1) - 0.5) * 2.0;
        let wires = smoothstep(0.86 - px * 6.0, 0.95, s1) + smoothstep(0.86 - px * 6.0, 0.95, s2);
        let hoop = smoothstep(0.93, 0.99, abs(fract(y * 0.9 - time * 1.4) - 0.5) * 2.0);
        let live = smoothstep(0.2, 0.3, y) * (1.0 - smoothstep(head - 0.03, head, y));
        let side = mix(0.45, 1.0, f32(1 - i));
        col += mix(hot, bp_accent(m), 0.45 * (1.0 - over)) * (wires * 1.35 + hoop * 0.9) * live * side * sharp;
        col += hot * 0.045 * live * sharp / max(half_w / tube, 0.25);
    }
}
// Fades where the mesh ends, so its outline never shows.
let rim = 1.0 - smoothstep(0.60, 0.85, miss);
col *= beam.z * rim;
let a = 0.05;
return TransparentShadingOutput(vec4<f32>(max(col, vec3<f32>(0.0)) / a, a * clamp(beam.z, 0.0, 1.0) * rim));
