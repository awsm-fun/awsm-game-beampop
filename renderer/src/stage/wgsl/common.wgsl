// Shared by every material of the stage: the world block (what the CPU says
// about this frame), noise, and a small ray tracer.
//
// The arena is a box, some spheres and a pole, so a ray can be tested against
// all of it exactly. That is what makes the balls real mirrors and the floor
// wet: no screen-space tricks, nothing missing at the edge of the picture.
//
// The layout of the world block is written by stage/world.rs. Change them together.

const BP_TAU: f32 = 6.28318530718;
const BP_BALLS: u32 = 8u;       // xyz centre, w radius
const BP_LOOKS: u32 = 40u;      // kind, heat, formed, seed
const BP_SPINS: u32 = 72u;      // quaternion
const BP_RIPPLES: u32 = 104u;   // xyz centre, w age 0..1
const BP_RIPPLES_B: u32 = 128u; // plane, size, kind, seed
const BP_RIPPLE_MAX: u32 = 24u;
const BP_MODE: u32 = 152u;      // simple

fn bp_w(m: MaterialData, i: u32) -> vec4<f32> {
    return extras_load_vec4_f32(m.world_offset + i * 4u);
}
fn bp_time(m: MaterialData) -> f32 { return bp_w(m, 0u).x; }
fn bp_danger(m: MaterialData) -> f32 { return bp_w(m, 0u).y; }
fn bp_overdrive(m: MaterialData) -> f32 { return bp_w(m, 0u).z; }
fn bp_power(m: MaterialData) -> f32 { return bp_w(m, 0u).w; }
fn bp_pole(m: MaterialData) -> vec4<f32> { return bp_w(m, 1u); }  // xyz foot, w hurt
fn bp_beam(m: MaterialData) -> vec4<f32> { return bp_w(m, 2u); }  // head height, state, glow, angle of a pixel
fn bp_eye(m: MaterialData) -> vec3<f32> { return vec3<f32>(bp_w(m, 5u).w, bp_w(m, 6u).w, bp_w(m, 7u).w); }
// How wide a pixel is at `p`, in metres. Nothing is drawn thinner than that:
// it gets fainter instead, which is what keeps lines from crawling.
fn bp_pixel(m: MaterialData, p: vec3<f32>) -> f32 { return distance(bp_eye(m), p) * bp_beam(m).w; }
fn bp_half(m: MaterialData) -> vec4<f32> { return bp_w(m, 3u); }  // half x, height, half z, balls
fn bp_sweep(m: MaterialData) -> vec4<f32> { return bp_w(m, 4u); } // xz centre, radius, strength
fn bp_main(m: MaterialData) -> vec3<f32> { return bp_w(m, 5u).rgb; }
fn bp_accent(m: MaterialData) -> vec3<f32> { return bp_w(m, 6u).rgb; }
fn bp_hot(m: MaterialData) -> vec3<f32> { return bp_w(m, 7u).rgb; }

// Simple reflections, for slow devices: chosen in the options, or by the game
// when nothing else helps.
fn bp_simple(m: MaterialData) -> bool { return bp_w(m, BP_MODE).x > 0.5; }

// ── Noise ──────────────────────────────────────────────────────────────────

fn bp_hash1(n: f32) -> f32 { return fract(sin(n * 127.1) * 43758.5453); }
fn bp_hash2(p: vec2<f32>) -> f32 {
    var q = fract(vec3<f32>(p.xyx) * 0.1031);
    q += dot(q, q.yzx + 33.33);
    return fract((q.x + q.y) * q.z);
}
fn bp_hash22(p: vec2<f32>) -> vec2<f32> {
    var q = fract(vec3<f32>(p.xyx) * vec3<f32>(0.1031, 0.1030, 0.0973));
    q += dot(q, q.yzx + 33.33);
    return fract((q.xx + q.yz) * q.zy);
}
fn bp_hash3(p: vec3<f32>) -> f32 {
    var q = fract(p * 0.1031);
    q += dot(q, q.zyx + 31.32);
    return fract((q.x + q.y) * q.z);
}
fn bp_noise3(p: vec3<f32>) -> f32 {
    let i = floor(p);
    let f = fract(p);
    let u = f * f * (3.0 - 2.0 * f);
    let a = mix(bp_hash3(i), bp_hash3(i + vec3<f32>(1.0, 0.0, 0.0)), u.x);
    let b = mix(bp_hash3(i + vec3<f32>(0.0, 1.0, 0.0)), bp_hash3(i + vec3<f32>(1.0, 1.0, 0.0)), u.x);
    let c = mix(bp_hash3(i + vec3<f32>(0.0, 0.0, 1.0)), bp_hash3(i + vec3<f32>(1.0, 0.0, 1.0)), u.x);
    let d = mix(bp_hash3(i + vec3<f32>(0.0, 1.0, 1.0)), bp_hash3(i + vec3<f32>(1.0, 1.0, 1.0)), u.x);
    return mix(mix(a, b, u.y), mix(c, d, u.y), u.z);
}
fn bp_fbm3(p: vec3<f32>) -> f32 {
    return bp_noise3(p) * 0.57 + bp_noise3(p * 2.03 + 7.1) * 0.28 + bp_noise3(p * 4.1 + 3.7) * 0.15;
}
// Distance to the border between two cells, and the cell's number.
fn bp_cells(p: vec2<f32>) -> vec2<f32> {
    let i = floor(p);
    let f = fract(p);
    var best = 8.0;
    var second = 8.0;
    var id = 0.0;
    for (var y = -1; y <= 1; y++) {
        for (var x = -1; x <= 1; x++) {
            let g = vec2<f32>(f32(x), f32(y));
            let o = bp_hash22(i + g);
            let r = g + o - f;
            let d = dot(r, r);
            if (d < best) { second = best; best = d; id = o.x; } else if (d < second) { second = d; }
        }
    }
    return vec2<f32>(sqrt(second) - sqrt(best), id);
}

// WGSL's pow() has no answer for a base below 0: some graphics cards give NaN,
// which then spreads as black. Use these two instead, always.
fn bp_pow(x: f32, y: f32) -> f32 { return pow(max(x, 1e-5), y); }
fn bp_sq(x: f32) -> f32 { return x * x; }

// ── Small tools ────────────────────────────────────────────────────────────

// A line `width` wide each way, `px`: how wide a pixel is here.
fn bp_line(off: f32, width: f32, px: f32) -> f32 {
    let w = max(width, px * 0.9);
    return (1.0 - smoothstep(w - px * 0.9, w + px * 0.9, abs(off))) * width / w;
}
fn bp_ring(r: f32, at: f32, width: f32, px: f32) -> f32 { return bp_line(r - at, width, px); }
// `soft`: how much of a dash one pixel covers.
fn bp_dash(a: f32, fill: f32, soft: f32) -> f32 {
    let f = abs(fract(a) - 0.5) * 2.0;
    let s = clamp(soft, 0.03, 1.0);
    return mix(1.0 - smoothstep(fill - s, fill + s, f), fill, smoothstep(0.5, 1.0, soft));
}
fn bp_unrotate(q: vec4<f32>, v: vec3<f32>) -> vec3<f32> {
    let u = -q.xyz;
    return v + 2.0 * cross(u, cross(u, v) + q.w * v);
}
// What a kind of ball glows in.
fn bp_kind_color(m: MaterialData, kind: f32) -> vec3<f32> {
    if (kind < 0.5) { return mix(bp_main(m), bp_accent(m), 0.6) + vec3<f32>(0.02, 0.12, 0.15); }
    if (kind < 1.5) { return vec3<f32>(1.0, 0.27, 0.01); }
    if (kind < 2.5) { return vec3<f32>(0.03, 1.0, 0.05); }
    if (kind < 3.5) { return vec3<f32>(1.0, 0.12, 0.62); }
    if (kind < 4.5) { return vec3<f32>(1.0, 0.04, 0.10); }
    return vec3<f32>(0.4, 0.75, 1.0);
}

// ── The neon frame, seen along a ray ───────────────────────────────────────

// One edge of the box. The ray is split into the plane across the edge (o, d)
// and the direction along it (ao, ad). Returns how much of the tube and of its
// halo the ray sees.
fn bp_edge(o: vec2<f32>, d: vec2<f32>, at: vec2<f32>, ao: f32, ad: f32, lo: f32, hi: f32, tmax: f32, blur: f32) -> vec2<f32> {
    let t = dot(at - o, d) / max(dot(d, d), 1e-4);
    let tc = clamp(t, 0.0, tmax);
    let along = ao + ad * tc;
    let past = max(max(lo - along, along - hi), 0.0);
    let q = o + d * tc - at;
    let dist2 = dot(q, q) + past * past;
    let w = 0.045 + blur * tc;
    let ahead = mix(0.15, 1.0, smoothstep(-0.6, 0.6, t)) * mix(0.35, 1.0, step(t, tmax));
    let tube = (0.045 / w) * (1.0 - smoothstep(w * 0.5, w * 1.5, sqrt(dist2)));
    let halo = 0.007 / (dist2 * 1.6 + dist2 * dist2 * 0.5 + 0.03 + w * w * 0.5);
    return vec2<f32>(tube, halo) * ahead;
}
fn bp_frame(m: MaterialData, ro: vec3<f32>, rd: vec3<f32>, tmax: f32, blur: f32) -> vec3<f32> {
    let h = bp_half(m);
    let main = bp_main(m);
    let accent = bp_accent(m);
    var top = vec2<f32>(0.0);
    var low = vec2<f32>(0.0);
    var up = vec2<f32>(0.0);
    // One loop over the twelve edges, four along each axis, and one call: calls
    // are copies to the compiler, and this is in most of the materials.
    for (var i = 0u; i < 12u; i++) {
        let s = f32(i & 1u) * 2.0 - 1.0;
        let first = (i & 2u) == 0u;
        var o = ro.yz;
        var d = rd.yz;
        var at = vec2<f32>(select(0.0, h.y, first), s * h.z);
        var along = vec4<f32>(ro.x, rd.x, -h.x, h.x);
        if (i >= 8u) {
            o = ro.xz;
            d = rd.xz;
            at = vec2<f32>(s * h.x, select(-h.z, h.z, first));
            along = vec4<f32>(ro.y, rd.y, 0.0, h.y);
        } else if (i >= 4u) {
            o = ro.xy;
            d = rd.xy;
            at = vec2<f32>(s * h.x, select(0.0, h.y, first));
            along = vec4<f32>(ro.z, rd.z, -h.z, h.z);
        }
        let light = bp_edge(o, d, at, along.x, along.y, along.z, along.w, tmax, blur);
        if (i >= 8u) { up += light; } else if (first) { top += light; } else { low += light; }
    }
    let cyan = vec3<f32>(0.03, 0.45, 1.0);
    var col = main * (top.x * 3.6 + top.y * 0.34);
    col += mix(main, cyan, 0.45) * (low.x * 1.7 + low.y * 0.22);
    col += mix(accent, main, 0.4) * (up.x * 3.6 + up.y * 0.26);
    return (col + vec3<f32>(0.35, 0.45, 1.2) * (top.x + up.x)) * bp_power(m);
}

// The pole's colour: green for as long as overdrive lasts.
fn bp_pole_color(m: MaterialData) -> vec3<f32> {
    return mix(bp_hot(m), vec3<f32>(0.1, 1.0, 0.25), bp_overdrive(m) * 0.75);
}

// The carriage in a mirror: a short, bright bar.
fn bp_carriage_light(m: MaterialData, ro: vec3<f32>, rd: vec3<f32>, tmax: f32, blur: f32) -> vec3<f32> {
    let foot = bp_pole(m);
    let head = bp_beam(m).x;
    let bar = bp_edge(ro.xz, rd.xz, foot.xz, ro.y, rd.y, head + 0.25, head + 1.0, tmax, blur + 0.03);
    return vec3<f32>(0.25, 0.85, 1.1) * bar.x * 3.0;
}
// The pole, as a vertical line of light, and the carriage on it.
fn bp_pole_light(m: MaterialData, ro: vec3<f32>, rd: vec3<f32>, tmax: f32, blur: f32) -> vec3<f32> {
    let foot = bp_pole(m);
    let beam = bp_beam(m);
    let line = bp_edge(ro.xz, rd.xz, foot.xz, ro.y, rd.y, 0.2, bp_half(m).y, tmax, blur + 0.01);
    let hot = bp_pole_color(m);
    return (hot * (line.x * 3.0 + line.y * 0.12) + vec3<f32>(0.6) * line.x) * beam.z
        + bp_carriage_light(m, ro, rd, tmax, blur);
}

// ── Impact rings ───────────────────────────────────────────────────────────

// The rings a ball leaves in the glass or on the floor. `a`: age 0..1.
fn bp_rings(q: vec2<f32>, size: f32, a: f32, seed: f32, px: f32) -> f32 {
    let r = length(q);
    let reach = size * 4.2 + 0.2;
    if (r > reach || a >= 1.0) { return 0.0; }
    let turn = atan2(q.y, q.x) / BP_TAU + 0.5;
    let grow = 1.0 - bp_pow(1.0 - a, 3.0);
    let fade = (1.0 - a) * (1.0 - a);
    let round = px / max(r * BP_TAU, 0.05) * 2.0;    // a pixel, in turns
    var v = bp_ring(r, size * (0.45 + 0.55 * grow), 0.034, px) * 1.5;
    v += bp_ring(r, size * (0.62 + 0.75 * grow), 0.012, px) * 0.9;
    v += bp_ring(r, size * (0.8 + 1.3 * grow), 0.017, px) * bp_dash(turn * 32.0 + seed, 0.45, round * 32.0) * 0.8;
    v += bp_ring(r, size * (1.0 + 1.9 * grow), 0.011, px) * bp_dash(turn * 5.0 + seed + a * 0.6, 0.6, round * 5.0) * 0.8;
    v += exp(-r * r / (size * size * 0.30)) * bp_pow(1.0 - a, 7.0) * 0.8;
    return v * fade;
}
// Which side of the box: 0 -x, 1 +x, 2 floor, 3 top, 4 -z, 5 +z.
fn bp_plane_uv(plane: f32, p: vec3<f32>) -> vec2<f32> {
    if (plane < 1.5) { return p.zy; }
    if (plane < 3.5) { return p.xz; }
    return p.xy;
}
fn bp_impacts(m: MaterialData, plane: f32, p: vec3<f32>, px: f32) -> vec3<f32> {
    var col = vec3<f32>(0.0);
    let uv = bp_plane_uv(plane, p);
    for (var i = 0u; i < BP_RIPPLE_MAX; i++) {
        let a = bp_w(m, BP_RIPPLES + i);
        if (a.w >= 1.0) { continue; }
        let b = bp_w(m, BP_RIPPLES_B + i);
        if (abs(b.x - plane) > 0.5) { continue; }
        let v = bp_rings(uv - bp_plane_uv(plane, a.xyz), b.y, a.w, b.w, px);
        if (v > 0.0) { col += bp_kind_color(m, b.z) * v; }
    }
    return col;
}

// ── The room around the arena ──────────────────────────────────────────────

// `studio`: 1 with the lights and the city, 0 for the floor, which would only
// get blotches from them. `blur`: how much of it one pixel sees.
fn bp_sky(m: MaterialData, rd: vec3<f32>, blur: f32, studio: f32) -> vec3<f32> {
    let main = bp_main(m);
    let accent = bp_accent(m);
    var col = main * mix(0.008, 0.030, studio) * exp(-abs(rd.y) * 3.0) + accent * 0.012 * studio * smoothstep(-0.2, 1.0, rd.y);
    // The seams of the hall's pillars (stage/mod.rs: PILLARS).
    let pillar = (atan2(rd.z, rd.x) / BP_TAU + 1.0) * 14.0;
    let off = (fract(pillar) - 0.5) * BP_TAU / 14.0;
    let wide = 0.0035 + blur * 0.7;
    let seam = exp(-off * off / (wide * wide)) * 0.0035 / wide * smoothstep(-0.02, 0.02, rd.y) * exp(-max(rd.y - 0.14, 0.0) * 5.0);
    col += mix(main, accent, 0.35) * seam * (1.0 + bp_sweep(m).w * exp(-bp_sq((44.0 - bp_sweep(m).z) * 0.14)) * 5.0) * 1.6;
    if (studio < 0.5) { return col; }
    // Studio lights nobody sees directly. They give glossy things their shape.
    let key = max(dot(rd, normalize(vec3<f32>(-0.52, 0.74, 0.42))), 0.0);
    let fill = max(dot(rd, normalize(vec3<f32>(0.80, 0.42, 0.35))), 0.0);
    let kick = max(dot(rd, normalize(vec3<f32>(0.30, 0.35, -0.88))), 0.0);
    // The key is a window: two panes, brighter at the top.
    let kd = normalize(vec3<f32>(-0.52, 0.74, 0.42));
    let kr = normalize(cross(vec3<f32>(0.0, 1.0, 0.0), kd));
    let kq = vec2<f32>(dot(rd, kr), dot(rd, cross(kd, kr))) * step(0.5, key) + step(key, 0.5) * 9.0;
    let pane = (1.0 - smoothstep(0.24, 0.33 + blur, abs(kq.x))) * (1.0 - smoothstep(0.15, 0.24 + blur, abs(kq.y)));
    col += vec3<f32>(0.62, 0.75, 1.25) * pane * (0.55 + kq.y * 2.4) * 1.3;
    col += mix(accent, vec3<f32>(0.25, 0.4, 1.2), 0.45) * smoothstep(0.72, 1.0, fill) * 0.55;
    col += bp_hot(m) * smoothstep(0.80, 0.99, kick) * 0.55;
    // A band of haze at eye height: the bright line in all chrome.
    col += mix(main, accent, 0.5 + 0.5 * sin(atan2(rd.z, rd.x) * 2.0)) * exp(-bp_sq((rd.y - 0.10) * 7.0)) * 0.30;
    // A far city of lights: the specks in the chrome.
    let g = vec2<f32>(atan2(rd.z, rd.x) * 3.2, rd.y * 5.5);
    let cell = floor(g);
    let rnd = bp_hash22(cell);
    let at = fract(g) - (0.2 + 0.6 * rnd);
    let fuzz = 0.055 + blur * 5.0;
    let speck = (1.0 - smoothstep(fuzz * 0.6, fuzz * 1.6, length(at))) * min(1.0, 0.0035 / (fuzz * fuzz)) * step(0.60, bp_hash2(cell + 9.7)) * (1.0 - smoothstep(0.3, 0.9, abs(rd.y)));
    col += mix(accent, vec3<f32>(0.4, 0.7, 1.4), rnd.x) * speck * 1.5;
    return col;
}

// ── Balls, seen along a ray ────────────────────────────────────────────────

// The nearest ball: distance and number, or -1.
fn bp_hit_ball(m: MaterialData, ro: vec3<f32>, rd: vec3<f32>, skip: i32) -> vec2<f32> {
    var best = 1e6;
    var which = -1.0;
    let count = i32(bp_half(m).w);
    for (var i = 0; i < count; i++) {
        if (i == skip) { continue; }
        let b = bp_w(m, BP_BALLS + u32(i));
        let oc = ro - b.xyz;
        let half_b = dot(oc, rd);
        let disc = half_b * half_b - (dot(oc, oc) - b.w * b.w);
        if (disc <= 0.0) { continue; }
        let t = -half_b - sqrt(disc);
        if (t > 0.001 && t < best) { best = t; which = f32(i); }
    }
    return vec2<f32>(best, which);
}
// The ball this surface belongs to.
fn bp_self(m: MaterialData, p: vec3<f32>) -> i32 {
    var best = 1e6;
    var which = -1;
    let count = i32(bp_half(m).w);
    for (var i = 0; i < count; i++) {
        let b = bp_w(m, BP_BALLS + u32(i));
        let off = abs(distance(p, b.xyz) - b.w);
        if (off < best) { best = off; which = i; }
    }
    return which;
}
// A ball as another surface mirrors it: right in colour and light, not in detail.
// Its own light, how much of the frame it mirrors, and how much of the sky.
struct BpFar { col: vec3<f32>, frame: f32, sky: f32 }
fn bp_ball_far(m: MaterialData, i: u32, n: vec3<f32>, rd: vec3<f32>) -> BpFar {
    let look = bp_w(m, BP_LOOKS + i);
    let rim = bp_pow(1.0 - max(dot(-rd, n), 0.0), 3.0);
    let there = smoothstep(0.0, 0.7, look.z);
    if (look.x < 0.5 || look.x > 3.5) {
        let core = vec3<f32>(1.0, 0.05, 0.1) * (0.4 + look.y) * step(3.5, look.x);
        return BpFar((vec3<f32>(0.35, 0.55, 1.1) * rim * 0.9 + core) * there, 0.8 * there, 0.8 * there);
    }
    if (look.x > 2.5) {
        return BpFar(vec3<f32>(1.0, 0.2, 0.7) * (0.12 + rim * 1.4) * there, 0.0, 0.0);
    }
    let light = 0.35 + 0.65 * max(dot(n, normalize(vec3<f32>(-0.4, 0.8, 0.4))) * 0.5 + 0.5, 0.0);
    return BpFar(bp_kind_color(m, look.x) * light * (1.0 + look.y * 2.0) * there, 0.0, 0.12 * there);
}

// ── The floor's own light, without what it mirrors ─────────────────────────

fn bp_floor_light(m: MaterialData, p: vec3<f32>, px: f32) -> vec3<f32> {
    var col = vec3<f32>(0.0);
    let count = u32(bp_half(m).w);
    for (var i = 0u; i < count; i++) {
        let b = bp_w(m, BP_BALLS + i);
        let q = p.xz - b.xz;
        let d2 = dot(q, q);
        if (d2 > 16.0) { continue; }
        let look = bp_w(m, BP_LOOKS + i);
        let c = bp_kind_color(m, look.x);
        let gap = max(b.y - b.w, 0.0);
        let near = 1.0 / (1.0 + gap * 0.9);
        // Coloured balls light the floor; chrome ones don't.
        let shine = select(0.0, 0.10, look.x > 0.5) * (1.0 + look.y * 3.0);
        let fall = 1.0 - d2 / 16.0;
        col += c * shine * fall * fall * 0.55 / (0.25 + d2 + gap * gap);
        // Where it will land: the ring closes as the ball comes down.
        let r = sqrt(d2);
        let turn = atan2(q.y, q.x) / BP_TAU + 0.5;
        let at = b.w * (0.62 + 0.16 * gap);
        let round = px / max(r * BP_TAU, 0.05) * 2.0;
        var mark = bp_ring(r, at, 0.026, px) * bp_dash(turn * 20.0 + bp_time(m) * 0.6, 0.62, round * 20.0) * 1.2;
        mark += bp_ring(r, b.w * 0.42, 0.020, px);
        mark += 1.0 - smoothstep(0.045 - px, 0.045 + px, r);
        col += (c + vec3<f32>(0.06, 0.16, 0.22) * step(look.x, 0.5)) * mark * (0.35 + near * 0.95) * look.z;
    }
    return col * bp_power(m);
}

// ── Everything ─────────────────────────────────────────────────────────────

// What a ray sees. `skip`: the ball it starts on; -2: leave out all
// balls, for parts so thin that they would only be specks. `blur`: how rough the mirror
// is, as the angle it scatters over. `pole`: 0 for the pole's own parts.
// `studio`: see bp_sky.
fn bp_trace(m: MaterialData, ro: vec3<f32>, rd: vec3<f32>, skip: i32, blur: f32, pole: f32, studio: f32) -> vec3<f32> {
    let simple = bp_simple(m);
    var hit = vec2<f32>(1e6, -1.0);
    if (skip > -2) { hit = bp_hit_ball(m, ro, rd, skip); }
    let far = select(80.0, hit.x, hit.y >= 0.0);
    var ground = 1e6;
    if (rd.y < -0.001) { ground = -ro.y / rd.y; }
    let tmax = min(far, ground);
    var col = bp_pole_light(m, ro, rd, tmax, blur) * pole;
    // The ray, and what becomes of it where it lands: it goes on to the frame
    // (`gain`), to the sky (`sky`), or it ends.
    var start = ro;
    var dir = rd;
    var reach = tmax;
    var soft = blur;
    var gain = 0.0;
    var sky = vec3<f32>(blur, studio, 1.0); // how blurred, the studio, how much
    if (hit.y >= 0.0 && hit.x < ground) {
        let b = bp_w(m, BP_BALLS + u32(hit.y));
        start = ro + rd * hit.x;
        let n = (start - b.xyz) / b.w;
        let far_ball = bp_ball_far(m, u32(hit.y), n, rd);
        col += far_ball.col;
        dir = reflect(rd, n);
        reach = 60.0;
        soft = 0.06 + blur;
        gain = far_ball.frame;
        sky = vec3<f32>(0.1 + blur, 1.0, far_ball.sky);
    } else if (!simple) {
        // Leaving the box through a wall: its rings.
        let h = bp_half(m);
        if (all(abs(ro.xz) < h.xz + 0.01) && ro.y < h.y) {
            let tx = (sign(rd.x) * h.x - ro.x) / (rd.x + select(1e-5, -1e-5, rd.x < 0.0));
            let tz = (sign(rd.z) * h.z - ro.z) / (rd.z + select(1e-5, -1e-5, rd.z < 0.0));
            let t = min(tx, tz);
            let p = ro + rd * t;
            if (t < tmax && p.y < h.y && p.y > 0.0) {
                let plane = select(select(4.0, 5.0, rd.z > 0.0), select(0.0, 1.0, rd.x > 0.0), tx < tz);
                col += bp_impacts(m, plane, p, t * blur + 0.01) * 1.2;
            }
        }
        if (ground < 60.0) {
            start = ro + rd * ground;
            let past = length(max(abs(start.xz) - h.xz, vec2<f32>(0.0)));
            col += bp_floor_light(m, start, ground * blur + 0.01) * exp(-past * 0.4) * 0.8;
            // The wet floor under a mirror mirrors the frame once more.
            dir = vec3<f32>(rd.x, -rd.y, rd.z);
            reach = 80.0;
            soft = 0.05 + blur;
            gain = 0.12 + 0.5 * bp_pow(1.0 + rd.y, 3.0);
            sky.z = 0.0;
        }
    }
    // Once for the ray and once for what is left of it, with one call.
    for (var i = 0u; i < 2u; i++) {
        let again = i == 1u;
        if (again && (simple || gain <= 0.0)) { break; }
        col += bp_frame(m, select(ro, start, again), select(rd, dir, again), select(tmax, reach, again), select(blur, soft, again)) * select(1.0, gain, again);
    }
    if (sky.z > 0.0) { col += bp_sky(m, dir, sky.x, sky.y) * sky.z; }
    return col;
}
