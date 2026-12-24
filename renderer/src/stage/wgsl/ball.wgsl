// The solid balls: chrome, nova, volt and the core. One material; the world
// block says which kind a ball is.
let m = input.material;
let p = input.world_position;
let me = bp_self(m, p);
if (me < 0) { return OpaqueShadingOutput(vec3<f32>(0.0), 1.0); }
let ball = bp_w(m, BP_BALLS + u32(me));
let look = bp_w(m, BP_LOOKS + u32(me));
let kind = look.x;
let heat = look.y;
let seed = look.w;
let time = bp_time(m);
// The mesh has corners, the ball doesn't: take the normal from the centre.
let n = normalize(p - ball.xyz);
let v = input.surface_to_camera;
let ndv = clamp(dot(n, v), 0.0, 1.0);
let r = reflect(-v, n);
let o = bp_unrotate(bp_w(m, BP_SPINS + u32(me)), n);
let rim = bp_pow(1.0 - ndv, 4.0);
// What one pixel covers in the mirror: curved glass shrinks the room, and the
// more so at the rim.
let px = bp_pixel(m, p);
let blur = 2.0 * px / (ball.w * max(ndv, 0.12));
// A clean outline, so that it stands out against anything.
// The smaller the ball, the stronger: the small ones are the fast ones.
let small = 1.0 - smoothstep(0.35, 0.90, ball.w);
let line = smoothstep(mix(0.50, 0.24, small), 0.88, 1.0 - ndv) * (1.0 + small * 0.55);
let key = normalize(vec3<f32>(-0.52, 0.74, 0.42));
var col: vec3<f32>;
// The skin turns with the ball. It is pinched at the two poles, so it fades there.
let calm = 1.0 - smoothstep(0.80, 0.95, abs(o.y));
let skin = material_sample_skin(m, vec2<f32>(atan2(o.z, o.x) / BP_TAU * 2.0, acos(clamp(o.y, -1.0, 1.0)) / BP_TAU * 2.0)).rgb * calm;

// What it mirrors, once for every kind: the tracing is by far the longest part
// to compile, and each call is one more copy of it.
let polish = select(select(0.02, 0.03, kind > 2.5), skin.g * 0.035, kind < 0.5);
let seen = bp_trace(m, p + n * 0.01, r, me, blur + polish, 1.0, 1.0);

if (kind < 0.5) {
    // Chrome, with a breath of oil on it.
    let film = 0.5 + 0.5 * cos(BP_TAU * (ndv * 1.1 + 0.15 * bp_noise3(o * 2.0 + seed) + vec3<f32>(0.0, 0.33, 0.62)));
    let tint = mix(vec3<f32>(0.80, 0.82, 0.98), film * 1.1, 0.16);
    col = seen * tint * mix(0.92, 1.25, rim);
    col += mix(vec3<f32>(0.42, 0.20, 1.0), vec3<f32>(0.45, 0.80, 1.15), smoothstep(-0.5, 0.7, n.y)) * line * 0.95 + vec3<f32>(0.014, 0.022, 0.055) * (1.0 + small * 2.0);
    // Fingerprints and scratches catch the light. The big ones are engraved, and
    // a pulse runs through the lines.
    col = col * (1.0 - skin.g * 0.22) + vec3<f32>(0.05, 0.06, 0.12) * skin.g;
    let big = smoothstep(0.45, 0.75, ball.w);
    let run = bp_pow(0.5 + 0.5 * sin(o.y * 5.0 + o.x * 2.0 - time * 2.2 + seed), 5.0);
    col = mix(col, vec3<f32>(0.02, 0.025, 0.06), skin.r * big * 0.55);
    col += mix(bp_accent(m), vec3<f32>(0.15, 0.75, 1.1), 0.6) * skin.r * big * (0.10 + run * 0.95);
    col += vec3<f32>(1.2, 1.4, 2.0) * heat * (0.25 + rim * 2.0);
} else if (kind < 1.5) {
    // Nova: a glossy shell over something that burns, hotter near the pole.
    let wrap = clamp(dot(n, key) * 0.55 + 0.45, 0.0, 1.0);
    let flow = bp_fbm3(o * 2.3 + vec3<f32>(0.0, -time * 0.35, seed));
    // Cracks in the glaze, and what is under it shining through.
    let vein = skin.b * smoothstep(0.30, 0.62, flow + heat * 0.35);
    let beat = 0.5 + 0.5 * sin(time * (3.0 + heat * 16.0) + seed);
    let shell = mix(vec3<f32>(0.62, 0.045, 0.0), vec3<f32>(0.95, 0.24, 0.004), wrap);
    col = shell * (0.25 + 0.72 * wrap) * (1.0 - skin.b * 0.35 * (1.0 - heat)) + vec3<f32>(1.0, 0.30, 0.02) * line * 0.30;
    col += vec3<f32>(1.0, 0.55, 0.12) * vein * (0.75 + 2.2 * heat);
    col += vec3<f32>(1.0, 0.24, 0.01) * (0.03 + heat * 1.3 * beat);
    let coat = 0.045 + 0.75 * bp_pow(1.0 - ndv, 5.0);
    col += seen * coat;
    col += vec3<f32>(1.0, 0.9, 0.75) * smoothstep(0.93, 0.99, dot(r, key)) * 0.55;
} else if (kind < 2.5) {
    // Volt: green glass marble with a current in it.
    let wrap = clamp(dot(n, key) * 0.55 + 0.45, 0.0, 1.0);
    let warp = vec3<f32>(bp_noise3(o * 2.0 + seed), bp_noise3(o * 2.0 + 5.2), bp_noise3(o * 2.0 - 3.1));
    let swirl = sin((o.y * 3.0 + warp.x * 4.0 + time * 0.5) * 2.2) * 0.5 + 0.5;
    let arc_a = abs(bp_noise3(o * 3.2 + vec3<f32>(time * 0.9, 0.0, seed)) - 0.5);
    let arc_b = abs(bp_noise3(o * 5.5 - vec3<f32>(0.0, time * 1.4, seed)) - 0.5);
    let arcs = max((1.0 - smoothstep(0.0, 0.03 + blur, min(arc_a, arc_b * 1.4))) * 0.5, skin.r * (0.4 + 0.9 * bp_pow(0.5 + 0.5 * sin(o.y * 6.0 - time * 5.0), 4.0)));
    col = mix(vec3<f32>(0.0, 0.34, 0.015), vec3<f32>(0.04, 0.95, 0.03), swirl) * (0.16 + 0.80 * wrap * wrap) + vec3<f32>(0.10, 1.0, 0.12) * line * 0.45;
    col += vec3<f32>(0.45, 1.0, 0.35) * arcs * (0.4 + 0.35 * sin(time * 11.0 + o.x * 6.0));
    let coat = 0.045 + 0.75 * bp_pow(1.0 - ndv, 5.0);
    col += seen * coat;
    col += vec3<f32>(0.85, 1.0, 0.85) * smoothstep(0.93, 0.99, dot(r, key)) * 0.35;
} else {
    // The core: armour plates that come off as it takes damage.
    var near = 9.0;
    var next = 9.0;
    var plate = 0.0;
    for (var i = 0; i < 26; i++) {
        let f = f32(i);
        let y = 1.0 - (f + 0.5) / 13.0;
        let ring = sqrt(max(1.0 - y * y, 0.0));
        let a = f * 2.399963;
        let d = distance(o, vec3<f32>(cos(a) * ring, y, sin(a) * ring));
        if (d < near) { next = near; near = d; plate = f; } else if (d < next) { next = d; }
    }
    let seam = 1.0 - smoothstep(0.015, 0.075 + blur, next - near);
    let bolt = bp_ring(near, 0.13, 0.02, px / ball.w) * 0.5;
    let beat = 0.55 + 0.45 * sin(time * (2.5 + heat * 6.0));
    let fire = bp_fbm3(o * 3.0 + vec3<f32>(time * 0.5, -time * 0.7, 0.0));
    let lava = mix(vec3<f32>(0.8, 0.0, 0.10), vec3<f32>(1.0, 0.45, 0.25), smoothstep(0.35, 0.75, fire));
    let gone = step(bp_hash1(plate + 3.0), heat * 0.85);
    let shade = 0.55 + 0.45 * bp_hash1(plate + 11.0);
    let armour = seen * vec3<f32>(0.75, 0.68, 0.85) * shade * (1.0 - skin.g * 0.4) + bp_accent(m) * rim * 0.6;
    let open = lava * (0.5 + 1.9 * fire * fire) * (0.8 + 0.5 * beat);
    col = mix(armour, open, gone);
    col += lava * (seam * (1.2 + 2.0 * beat * (0.4 + heat)) + bolt * 0.6 + skin.r * (1.0 - gone) * (0.25 + beat * 0.5));
}

// It forms out of light.
let formed = clamp(look.z, 0.0, 1.0);
if (formed < 1.0) {
    let scan = bp_dash(p.y * 7.0 - time * 5.0, 0.55, px * 14.0);
    let ghost = bp_kind_color(m, kind) * (0.25 + rim * 2.5 + scan * 0.8);
    col = mix(ghost, col, smoothstep(0.45, 1.0, formed)) + bp_kind_color(m, kind) * (1.0 - formed) * 1.2;
}
return OpaqueShadingOutput(max(col, vec3<f32>(0.0)), 1.0);
