// The pole as light, worked out along the view ray: a thin, fragile line that
// must not be touched. It reddens where a ball comes near. In overdrive it is a
// thick green lattice that pops everything. The mesh is only the space it needs.
let m = input.material;
let p = input.world_position;
let v = input.surface_to_camera;
let foot = bp_pole(m);
let beam = bp_beam(m);
let time = bp_time(m);
let over = smoothstep(0.0, 0.08, bp_overdrive(m));
let rd = -v;
let o = p.xz - foot.xz;
let flat_len = max(length(rd.xz), 0.05);
let d = rd.xz / flat_len;
let miss = abs(o.x * d.y - o.y * d.x);           // how far the ray passes the axis
let t_mid = -dot(o, d);
let y_mid = p.y + rd.y / flat_len * t_mid;
let low = beam.x;                                // the carriage, from here
let high = beam.x + 1.25;                        // to here
let top = bp_half(m).y;
let gap = max(max(low - y_mid, y_mid - high), 0.0); // to the carriage's end
let ends = smoothstep(0.12, 0.35, y_mid) * (1.0 - smoothstep(top - 0.35, top - 0.1, y_mid)) * smoothstep(0.0, 0.06, gap);
let px = bp_pixel(m, p);

// The nearest ball that can hurt it here.
var near = 9.0;
let count = i32(bp_half(m).w);
for (var i = 0; i < count; i++) {
    let look = bp_w(m, BP_LOOKS + u32(i));
    if (look.x > 1.5 && look.x < 3.5) { continue; }
    let b = bp_w(m, BP_BALLS + u32(i));
    let off = vec3<f32>(foot.x - b.x, (y_mid - b.y) * 0.8, foot.z - b.z);
    near = min(near, length(off) - b.w + (1.0 - look.z) * 3.0);
}
let alarm = (1.0 - smoothstep(0.15, 1.9, near)) * (1.0 - over);

let calm = mix(bp_hot(m), bp_accent(m), 0.35);
let red = vec3<f32>(1.0, 0.06, 0.10);
let hot = mix(mix(calm, red, alarm), vec3<f32>(0.08, 1.0, 0.22), over * 0.8);
let wobble = 0.9 + 0.1 * sin(y_mid * 9.0 - time * 7.0) + alarm * 0.35 * sin(time * 34.0);

var col = vec3<f32>(0.0);
// The line, never thinner than a pixel.
let wide = max(0.040 + 0.045 * alarm + 0.030 * over, px * 1.2);
let core = exp(-bp_sq(miss / wide));
col += (vec3<f32>(0.70, 0.55, 0.85) * (1.0 - alarm) + hot * (1.4 + 1.2 * alarm)) * core * wobble;
// The air around it.
col += hot * (exp(-miss * miss * 30.0) * (0.18 + 1.5 * alarm + 0.20 * over) + exp(-miss * 6.0) * (0.04 + 0.10 * alarm));
col *= ends;

// What the carriage leaves behind it on its way: a streak of its own light.
let up = step(0.5, beam.y) * (1.0 - step(1.5, beam.y));
let down = step(2.5, beam.y);
let behind = select(y_mid - high, low - y_mid, up > 0.5);
if (up + down > 0.5 && behind > 0.0) {
    let trail = exp(-behind * 1.5) * smoothstep(0.1, 0.3, y_mid) * (1.0 - smoothstep(top - 0.35, top - 0.1, y_mid));
    let streak = 1.0 - smoothstep(0.10, 0.50, miss);
    col += vec3<f32>(0.10, 0.75, 1.0) * trail * streak * (0.7 + 0.5 * exp(-miss * miss * 60.0));
}

// Overdrive's lattice: two spirals on a tube, its near and its far side.
let tube = 0.42;
let inside = tube * tube - miss * miss;
if (over > 0.01 && inside > 0.0) {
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
        let live = smoothstep(0.2, 0.3, y) * (1.0 - smoothstep(top - 0.3, top - 0.1, y)) * smoothstep(0.0, 0.05, max(low - y, y - high));
        let side = mix(0.45, 1.0, f32(1 - i));
        col += hot * (wires * 1.35 + hoop * 0.9) * live * side * sharp * over;
        col += hot * 0.045 * live * sharp * over / max(half_w / tube, 0.25);
    }
}
// Fades where the mesh ends, so its outline never shows.
let rim = 1.0 - smoothstep(0.60, 0.85, miss);
col *= beam.z * rim;
let a = 0.05;
return TransparentShadingOutput(vec4<f32>(max(col, vec3<f32>(0.0)) / a, a * clamp(beam.z, 0.0, 1.0) * rim));
