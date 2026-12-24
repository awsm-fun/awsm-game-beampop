// The dark around the arena: rings and streaks far away, hardly there.
let m = input.material;
let d = normalize(input.world_position);
let time = bp_time(m);
let px = bp_beam(m).w;
let main = bp_main(m);
let accent = bp_accent(m);
let turn = atan2(d.z, d.x);
let up = d.y;
var col = main * 0.0035 * exp(-max(up, 0.0) * 6.0);
// Two dials standing at the sides of the view.
for (var i = 0; i < 2; i++) {
    let s = f32(i) * 2.0 - 1.0;
    let c = normalize(vec3<f32>(s * 0.80, 0.10, -0.60));
    let right = normalize(cross(vec3<f32>(0.0, 1.0, 0.0), c));
    let q = vec2<f32>(dot(d, right), dot(d, cross(c, right)));
    if (dot(d, c) < 0.0) { continue; }
    let r = length(q);
    let a = atan2(q.y, q.x) / BP_TAU + 0.5;
    var v = bp_ring(r, 0.26, 0.004 * 0.5, px) * bp_dash(a * 60.0 + time * 0.10, 0.45, 0.12) * 0.9;
    v += bp_ring(r, 0.20, 0.003 * 0.5, px) * bp_dash(a * 3.0 - time * 0.03, 0.7, 0.12) * 0.6;
    v += bp_ring(r, 0.35, 0.003 * 0.5, px) * bp_dash(a * 5.0 + time * 0.02, 0.5, 0.12) * 0.4;
    v += bp_ring(r, 0.15, 0.002 * 0.5, px) * 0.4;
    // Streaks that fly out of the dial.
    let lane = floor(a * 70.0);
    let rnd = bp_hash1(lane + f32(i) * 31.0);
    let run = fract(rnd * 7.0 + time * (0.03 + 0.05 * rnd));
    let at = 0.3 + run * 0.55;
    let across = 1.0 - smoothstep(0.35, 0.9, abs(fract(a * 70.0) - 0.5) * r * 14.0);
    let long = smoothstep(at - 0.09, at, r) * (1.0 - smoothstep(at, at + 0.004, r));
    v += step(0.72, rnd) * across * long * (1.0 - run) * 2.4;
    col += mix(accent, main, rnd) * v * 0.09;
}
col *= smoothstep(0.02, 0.22, up);
let g = vec2<f32>(turn * 22.0, up * 26.0);
let cell = floor(g);
let rnd = bp_hash22(cell);
let star = (1.0 - smoothstep(0.0, 0.09, length(fract(g) - (0.2 + 0.6 * rnd)))) * step(0.90, bp_hash2(cell + 4.0)) * smoothstep(0.05, 0.25, up);
col += mix(accent, vec3<f32>(0.2, 0.5, 1.0), rnd.x) * star * (0.20 + 0.15 * sin(time + rnd.y * 30.0));
return OpaqueShadingOutput(col, 1.0);
