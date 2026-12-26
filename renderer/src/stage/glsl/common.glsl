// Shared by every material of the stage: the world block (what the CPU says
// about this frame), noise, and a small ray tracer.
//
// The arena is a box, some spheres and a pole, so a ray can be tested against
// all of it exactly. That is what makes the balls real mirrors and the floor
// wet: no screen-space tricks, nothing missing at the edge of the picture.
//
// The layout of the world block is written by stage/world.rs. Change them together.

const float BP_TAU = 6.28318530718;
const int BP_BALLS = 8;       // xyz centre, w radius
const int BP_LOOKS = 40;      // kind, heat, formed, seed
const int BP_SPINS = 72;      // quaternion
const int BP_RIPPLES = 104;   // xyz centre, w age 0..1
const int BP_RIPPLES_B = 128; // plane, size, kind, seed
const int BP_RIPPLE_MAX = 24;
const int BP_MODE = 152;      // simple

float bp_time() { return bp_world[0].x; }
float bp_danger() { return bp_world[0].y; }
float bp_overdrive() { return bp_world[0].z; }
float bp_power() { return bp_world[0].w; }
vec4 bp_pole() { return bp_world[1]; }  // xyz foot, w hurt
vec4 bp_beam() { return bp_world[2]; }  // head height, state, glow, angle of a pixel
vec3 bp_eye() { return vec3(bp_world[5].w, bp_world[6].w, bp_world[7].w); }
// How wide a pixel is at `p`, in metres. Nothing is drawn thinner than that:
// it gets fainter instead, which is what keeps lines from crawling.
float bp_pixel(vec3 p) { return distance(bp_eye(), p) * bp_beam().w; }
vec4 bp_half() { return bp_world[3]; }  // half x, height, half z, balls
vec4 bp_sweep() { return bp_world[4]; } // xz centre, radius, strength
vec3 bp_main() { return bp_world[5].rgb; }
vec3 bp_accent() { return bp_world[6].rgb; }
vec3 bp_hot() { return bp_world[7].rgb; }

// Simple reflections, for slow devices: chosen in the options, or by the game
// when nothing else helps.
bool bp_simple() { return bp_world[BP_MODE].x > 0.5; }

// ── Noise ──────────────────────────────────────────────────────────────────

float bp_hash1(float n) { return fract(sin(n * 127.1) * 43758.5453); }
float bp_hash2(vec2 p) {
    vec3 q = fract(vec3(p.xyx) * 0.1031);
    q += dot(q, q.yzx + 33.33);
    return fract((q.x + q.y) * q.z);
}
vec2 bp_hash22(vec2 p) {
    vec3 q = fract(vec3(p.xyx) * vec3(0.1031, 0.1030, 0.0973));
    q += dot(q, q.yzx + 33.33);
    return fract((q.xx + q.yz) * q.zy);
}
float bp_hash3(vec3 p) {
    vec3 q = fract(p * 0.1031);
    q += dot(q, q.zyx + 31.32);
    return fract((q.x + q.y) * q.z);
}
float bp_noise3(vec3 p) {
    vec3 i = floor(p);
    vec3 f = fract(p);
    vec3 u = f * f * (3.0 - 2.0 * f);
    float a = mix(bp_hash3(i), bp_hash3(i + vec3(1.0, 0.0, 0.0)), u.x);
    float b = mix(bp_hash3(i + vec3(0.0, 1.0, 0.0)), bp_hash3(i + vec3(1.0, 1.0, 0.0)), u.x);
    float c = mix(bp_hash3(i + vec3(0.0, 0.0, 1.0)), bp_hash3(i + vec3(1.0, 0.0, 1.0)), u.x);
    float d = mix(bp_hash3(i + vec3(0.0, 1.0, 1.0)), bp_hash3(i + vec3(1.0, 1.0, 1.0)), u.x);
    return mix(mix(a, b, u.y), mix(c, d, u.y), u.z);
}
float bp_fbm3(vec3 p) {
    return bp_noise3(p) * 0.57 + bp_noise3(p * 2.03 + 7.1) * 0.28 + bp_noise3(p * 4.1 + 3.7) * 0.15;
}
// Distance to the border between two cells, and the cell's number.
vec2 bp_cells(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    float best = 8.0;
    float second = 8.0;
    float id = 0.0;
    for (int y = -1; y <= 1; y++) {
        for (int x = -1; x <= 1; x++) {
            vec2 g = vec2(float(x), float(y));
            vec2 o = bp_hash22(i + g);
            vec2 r = g + o - f;
            float d = dot(r, r);
            if (d < best) { second = best; best = d; id = o.x; } else if (d < second) { second = d; }
        }
    }
    return vec2(sqrt(second) - sqrt(best), id);
}

// pow() has no answer for a base below 0: some graphics cards give NaN,
// which then spreads as black. Use these two instead, always.
float bp_pow(float x, float y) { return pow(max(x, 1e-5), y); }
float bp_sq(float x) { return x * x; }

// ── Small tools ────────────────────────────────────────────────────────────

// A line `width` wide each way, `px`: how wide a pixel is here.
float bp_line(float off, float width, float px) {
    float w = max(width, px * 0.9);
    return (1.0 - smoothstep(w - px * 0.9, w + px * 0.9, abs(off))) * width / w;
}
float bp_ring(float r, float at, float width, float px) { return bp_line(r - at, width, px); }
// `soft`: how much of a dash one pixel covers.
float bp_dash(float a, float fill, float soft) {
    float f = abs(fract(a) - 0.5) * 2.0;
    float s = clamp(soft, 0.03, 1.0);
    return mix(1.0 - smoothstep(fill - s, fill + s, f), fill, smoothstep(0.5, 1.0, soft));
}
vec3 bp_unrotate(vec4 q, vec3 v) {
    vec3 u = -q.xyz;
    return v + 2.0 * cross(u, cross(u, v) + q.w * v);
}
// What a kind of ball glows in.
vec3 bp_kind_color(float kind) {
    if (kind < 0.5) { return mix(bp_main(), bp_accent(), 0.6) + vec3(0.02, 0.12, 0.15); }
    if (kind < 1.5) { return vec3(1.0, 0.27, 0.01); }
    if (kind < 2.5) { return vec3(0.03, 1.0, 0.05); }
    if (kind < 3.5) { return vec3(1.0, 0.12, 0.62); }
    if (kind < 4.5) { return vec3(1.0, 0.04, 0.10); }
    if (kind < 5.5) { return vec3(1.0, 0.72, 0.04); }
    if (kind < 6.5) { return vec3(0.22, 0.50, 1.0); }
    return vec3(0.4, 0.75, 1.0);
}
// Soap bubbles: they are seen through, and never hurt.
bool bp_is_bubble(float kind) { return (kind > 2.5 && kind < 3.5) || kind > 4.5; }

// ── The neon frame, seen along a ray ───────────────────────────────────────

// One edge of the box. The ray is split into the plane across the edge (o, d)
// and the direction along it (ao, ad). Returns how much of the tube and of its
// halo the ray sees.
vec2 bp_edge(vec2 o, vec2 d, vec2 at, float ao, float ad, float lo, float hi, float tmax, float blur) {
    float t = dot(at - o, d) / max(dot(d, d), 1e-4);
    float tc = clamp(t, 0.0, tmax);
    float along = ao + ad * tc;
    float past = max(max(lo - along, along - hi), 0.0);
    vec2 q = o + d * tc - at;
    float dist2 = dot(q, q) + past * past;
    float w = 0.045 + blur * tc;
    float ahead = mix(0.15, 1.0, smoothstep(-0.6, 0.6, t)) * mix(0.35, 1.0, step(t, tmax));
    float tube = (0.045 / w) * (1.0 - smoothstep(w * 0.5, w * 1.5, sqrt(dist2)));
    float halo = 0.007 / (dist2 * 1.6 + dist2 * dist2 * 0.5 + 0.03 + w * w * 0.5);
    return vec2(tube, halo) * ahead;
}
vec3 bp_frame(vec3 ro, vec3 rd, float tmax, float blur) {
    vec4 h = bp_half();
    vec3 main = bp_main();
    vec3 accent = bp_accent();
    vec2 top = vec2(0.0);
    vec2 low = vec2(0.0);
    vec2 up = vec2(0.0);
    // One loop over the twelve edges, four along each axis, and one call: calls
    // are copies to the compiler, and this is in most of the materials.
    for (int i = 0; i < 12; i++) {
        float s = float(i & 1) * 2.0 - 1.0;
        bool first = (i & 2) == 0;
        vec2 o = ro.yz;
        vec2 d = rd.yz;
        vec2 at = vec2(first ? h.y : 0.0, s * h.z);
        vec4 along = vec4(ro.x, rd.x, -h.x, h.x);
        if (i >= 8) {
            o = ro.xz;
            d = rd.xz;
            at = vec2(s * h.x, first ? h.z : -h.z);
            along = vec4(ro.y, rd.y, 0.0, h.y);
        } else if (i >= 4) {
            o = ro.xy;
            d = rd.xy;
            at = vec2(s * h.x, first ? h.y : 0.0);
            along = vec4(ro.z, rd.z, -h.z, h.z);
        }
        vec2 light = bp_edge(o, d, at, along.x, along.y, along.z, along.w, tmax, blur);
        if (i >= 8) { up += light; } else if (first) { top += light; } else { low += light; }
    }
    vec3 cyan = vec3(0.03, 0.45, 1.0);
    vec3 col = main * (top.x * 3.6 + top.y * 0.34);
    col += mix(main, cyan, 0.45) * (low.x * 1.7 + low.y * 0.22);
    col += mix(accent, main, 0.4) * (up.x * 3.6 + up.y * 0.26);
    return (col + vec3(0.35, 0.45, 1.2) * (top.x + up.x)) * bp_power();
}

// The pole's colour: green for as long as overdrive lasts.
vec3 bp_pole_color() {
    return mix(bp_hot(), vec3(0.1, 1.0, 0.25), bp_overdrive() * 0.75);
}

// The carriage in a mirror: a short, bright bar.
vec3 bp_carriage_light(vec3 ro, vec3 rd, float tmax, float blur) {
    vec4 foot = bp_pole();
    float head = bp_beam().x;
    vec2 bar = bp_edge(ro.xz, rd.xz, foot.xz, ro.y, rd.y, head + 0.25, head + 1.0, tmax, blur + 0.03);
    return vec3(0.25, 0.85, 1.1) * bar.x * 3.0;
}
// The pole, as a vertical line of light, and the carriage on it.
vec3 bp_pole_light(vec3 ro, vec3 rd, float tmax, float blur) {
    vec4 foot = bp_pole();
    vec4 beam = bp_beam();
    vec2 line = bp_edge(ro.xz, rd.xz, foot.xz, ro.y, rd.y, 0.2, bp_half().y, tmax, blur + 0.01);
    vec3 hot = bp_pole_color();
    return (hot * (line.x * 3.0 + line.y * 0.12) + vec3(0.6) * line.x) * beam.z
        + bp_carriage_light(ro, rd, tmax, blur);
}

// ── Impact rings ───────────────────────────────────────────────────────────

// The rings a ball leaves in the glass or on the floor. `a`: age 0..1.
float bp_rings(vec2 q, float size, float a, float seed, float px) {
    float r = length(q);
    float reach = size * 4.2 + 0.2;
    if (r > reach || a >= 1.0) { return 0.0; }
    float turn = atan(q.y, q.x) / BP_TAU + 0.5;
    float grow = 1.0 - bp_pow(1.0 - a, 3.0);
    float fade = (1.0 - a) * (1.0 - a);
    float soft = px / max(r * BP_TAU, 0.05) * 2.0;    // a pixel, in turns
    float v = bp_ring(r, size * (0.45 + 0.55 * grow), 0.034, px) * 1.5;
    v += bp_ring(r, size * (0.62 + 0.75 * grow), 0.012, px) * 0.9;
    v += bp_ring(r, size * (0.8 + 1.3 * grow), 0.017, px) * bp_dash(turn * 32.0 + seed, 0.45, soft * 32.0) * 0.8;
    v += bp_ring(r, size * (1.0 + 1.9 * grow), 0.011, px) * bp_dash(turn * 5.0 + seed + a * 0.6, 0.6, soft * 5.0) * 0.8;
    v += exp(-r * r / (size * size * 0.30)) * bp_pow(1.0 - a, 7.0) * 0.8;
    return v * fade;
}
// Which side of the box: 0 -x, 1 +x, 2 floor, 3 top, 4 -z, 5 +z.
vec2 bp_plane_uv(float plane, vec3 p) {
    if (plane < 1.5) { return p.zy; }
    if (plane < 3.5) { return p.xz; }
    return p.xy;
}
vec3 bp_impacts(float plane, vec3 p, float px) {
    vec3 col = vec3(0.0);
    vec2 uv = bp_plane_uv(plane, p);
    for (int i = 0; i < BP_RIPPLE_MAX; i++) {
        vec4 a = bp_world[BP_RIPPLES + i];
        if (a.w >= 1.0) { continue; }
        vec4 b = bp_world[BP_RIPPLES_B + i];
        if (abs(b.x - plane) > 0.5) { continue; }
        float v = bp_rings(uv - bp_plane_uv(plane, a.xyz), b.y, a.w, b.w, px);
        if (v > 0.0) { col += bp_kind_color(b.z) * v; }
    }
    return col;
}

// ── The room around the arena ──────────────────────────────────────────────

// `studio`: 1 with the lights and the city, 0 for the floor, which would only
// get blotches from them. `blur`: how much of it one pixel sees.
vec3 bp_sky(vec3 rd, float blur, float studio) {
    vec3 main = bp_main();
    vec3 accent = bp_accent();
    vec3 col = main * mix(0.008, 0.030, studio) * exp(-abs(rd.y) * 3.0) + accent * 0.012 * studio * smoothstep(-0.2, 1.0, rd.y);
    // The seams of the hall's pillars (stage/mod.rs: PILLARS).
    float pillar = (atan(rd.z, rd.x) / BP_TAU + 1.0) * 14.0;
    float off = (fract(pillar) - 0.5) * BP_TAU / 14.0;
    float wide = 0.0035 + blur * 0.7;
    float seam = exp(-off * off / (wide * wide)) * 0.0035 / wide * smoothstep(-0.02, 0.02, rd.y) * exp(-max(rd.y - 0.14, 0.0) * 5.0);
    col += mix(main, accent, 0.35) * seam * (1.0 + bp_sweep().w * exp(-bp_sq((44.0 - bp_sweep().z) * 0.14)) * 5.0) * 1.6;
    if (studio < 0.5) { return col; }
    // Studio lights nobody sees directly. They give glossy things their shape.
    float key = max(dot(rd, normalize(vec3(-0.52, 0.74, 0.42))), 0.0);
    float fill = max(dot(rd, normalize(vec3(0.80, 0.42, 0.35))), 0.0);
    float kick = max(dot(rd, normalize(vec3(0.30, 0.35, -0.88))), 0.0);
    // The key is a window: two panes, brighter at the top.
    vec3 kd = normalize(vec3(-0.52, 0.74, 0.42));
    vec3 kr = normalize(cross(vec3(0.0, 1.0, 0.0), kd));
    vec2 kq = vec2(dot(rd, kr), dot(rd, cross(kd, kr))) * step(0.5, key) + step(key, 0.5) * 9.0;
    float pane = (1.0 - smoothstep(0.24, 0.33 + blur, abs(kq.x))) * (1.0 - smoothstep(0.15, 0.24 + blur, abs(kq.y)));
    col += vec3(0.62, 0.75, 1.25) * pane * (0.55 + kq.y * 2.4) * 1.3;
    col += mix(accent, vec3(0.25, 0.4, 1.2), 0.45) * smoothstep(0.72, 1.0, fill) * 0.55;
    col += bp_hot() * smoothstep(0.80, 0.99, kick) * 0.55;
    // A band of haze at eye height: the bright line in all chrome.
    col += mix(main, accent, 0.5 + 0.5 * sin(atan(rd.z, rd.x) * 2.0)) * exp(-bp_sq((rd.y - 0.10) * 7.0)) * 0.30;
    // A far city of lights: the specks in the chrome.
    vec2 g = vec2(atan(rd.z, rd.x) * 3.2, rd.y * 5.5);
    vec2 cell = floor(g);
    vec2 rnd = bp_hash22(cell);
    vec2 at = fract(g) - (0.2 + 0.6 * rnd);
    float fuzz = 0.055 + blur * 5.0;
    float speck = (1.0 - smoothstep(fuzz * 0.6, fuzz * 1.6, length(at))) * min(1.0, 0.0035 / (fuzz * fuzz)) * step(0.60, bp_hash2(cell + 9.7)) * (1.0 - smoothstep(0.3, 0.9, abs(rd.y)));
    col += mix(accent, vec3(0.4, 0.7, 1.4), rnd.x) * speck * 1.5;
    return col;
}

// ── Balls, seen along a ray ────────────────────────────────────────────────

// The nearest ball: distance and number, or -1.
vec2 bp_hit_ball(vec3 ro, vec3 rd, int skip) {
    float best = 1e6;
    float which = -1.0;
    int count = int(bp_half().w);
    for (int i = 0; i < count; i++) {
        if (i == skip) { continue; }
        vec4 b = bp_world[BP_BALLS + i];
        vec3 oc = ro - b.xyz;
        float half_b = dot(oc, rd);
        float disc = half_b * half_b - (dot(oc, oc) - b.w * b.w);
        if (disc <= 0.0) { continue; }
        float t = -half_b - sqrt(disc);
        if (t > 0.001 && t < best) { best = t; which = float(i); }
    }
    return vec2(best, which);
}
// The ball this surface belongs to.
int bp_self(vec3 p) {
    float best = 1e6;
    int which = -1;
    int count = int(bp_half().w);
    for (int i = 0; i < count; i++) {
        vec4 b = bp_world[BP_BALLS + i];
        float off = abs(distance(p, b.xyz) - b.w);
        if (off < best) { best = off; which = i; }
    }
    return which;
}
// A ball as another surface mirrors it: right in colour and light, not in detail.
// Its own light, how much of the frame it mirrors, and how much of the sky.
struct BpFar { vec3 col; float frame; float sky; };
BpFar bp_ball_far(int i, vec3 n, vec3 rd) {
    vec4 look = bp_world[BP_LOOKS + i];
    float rim = bp_pow(1.0 - max(dot(-rd, n), 0.0), 3.0);
    float there = smoothstep(0.0, 0.7, look.z);
    if (bp_is_bubble(look.x)) {
        return BpFar(bp_kind_color(look.x) * (0.12 + rim * 1.4) * there, 0.0, 0.0);
    }
    if (look.x < 0.5 || look.x > 3.5) {
        vec3 core = vec3(1.0, 0.05, 0.1) * (0.4 + look.y) * step(3.5, look.x);
        return BpFar((vec3(0.35, 0.55, 1.1) * rim * 0.9 + core) * there, 0.8 * there, 0.8 * there);
    }
    float light = 0.35 + 0.65 * max(dot(n, normalize(vec3(-0.4, 0.8, 0.4))) * 0.5 + 0.5, 0.0);
    return BpFar(bp_kind_color(look.x) * light * (1.0 + look.y * 2.0) * there, 0.0, 0.12 * there);
}

// ── The floor's own light, without what it mirrors ─────────────────────────

vec3 bp_floor_light(vec3 p, float px) {
    vec3 col = vec3(0.0);
    int count = int(bp_half().w);
    for (int i = 0; i < count; i++) {
        vec4 b = bp_world[BP_BALLS + i];
        vec2 q = p.xz - b.xz;
        float d2 = dot(q, q);
        if (d2 > 16.0) { continue; }
        vec4 look = bp_world[BP_LOOKS + i];
        vec3 c = bp_kind_color(look.x);
        float gap = max(b.y - b.w, 0.0);
        float near = 1.0 / (1.0 + gap * 0.9);
        // Coloured balls light the floor; chrome ones don't.
        float shine = (look.x > 0.5 ? 0.10 : 0.0) * (1.0 + look.y * 3.0);
        float fall = 1.0 - d2 / 16.0;
        col += c * shine * fall * fall * 0.55 / (0.25 + d2 + gap * gap);
        // Where it will land: the ring closes as the ball comes down.
        float r = sqrt(d2);
        float turn = atan(q.y, q.x) / BP_TAU + 0.5;
        float at = b.w * (0.62 + 0.16 * gap);
        float soft = px / max(r * BP_TAU, 0.05) * 2.0;
        float mark = bp_ring(r, at, 0.026, px) * bp_dash(turn * 20.0 + bp_time() * 0.6, 0.62, soft * 20.0) * 1.2;
        mark += bp_ring(r, b.w * 0.42, 0.020, px);
        mark += 1.0 - smoothstep(0.045 - px, 0.045 + px, r);
        col += (c + vec3(0.06, 0.16, 0.22) * step(look.x, 0.5)) * mark * (0.35 + near * 0.95) * look.z;
    }
    return col * bp_power();
}

// ── Everything ─────────────────────────────────────────────────────────────

// What a ray sees. `skip`: the ball it starts on; -2: leave out all
// balls, for parts so thin that they would only be specks. `blur`: how rough the mirror
// is, as the angle it scatters over. `pole`: 0 for the pole's own parts.
// `studio`: see bp_sky.
vec3 bp_trace(vec3 ro, vec3 rd, int skip, float blur, float pole, float studio) {
    bool simple = bp_simple();
    vec2 hit = vec2(1e6, -1.0);
    if (skip > -2) { hit = bp_hit_ball(ro, rd, skip); }
    float far = hit.y >= 0.0 ? hit.x : 80.0;
    float ground = 1e6;
    if (rd.y < -0.001) { ground = -ro.y / rd.y; }
    float tmax = min(far, ground);
    vec3 col = bp_pole_light(ro, rd, tmax, blur) * pole;
    // The ray, and what becomes of it where it lands: it goes on to the frame
    // (`gain`), to the sky (`sky`), or it ends.
    vec3 start = ro;
    vec3 dir = rd;
    float reach = tmax;
    float soft = blur;
    float gain = 0.0;
    vec3 sky = vec3(blur, studio, 1.0); // how blurred, the studio, how much
    if (hit.y >= 0.0 && hit.x < ground) {
        vec4 b = bp_world[BP_BALLS + int(hit.y)];
        start = ro + rd * hit.x;
        vec3 n = (start - b.xyz) / b.w;
        BpFar far_ball = bp_ball_far(int(hit.y), n, rd);
        col += far_ball.col;
        dir = reflect(rd, n);
        reach = 60.0;
        soft = 0.06 + blur;
        gain = far_ball.frame;
        sky = vec3(0.1 + blur, 1.0, far_ball.sky);
    } else if (!simple) {
        // Leaving the box through a wall: its rings.
        vec4 h = bp_half();
        if (all(lessThan(abs(ro.xz), h.xz + 0.01)) && ro.y < h.y) {
            float tx = (sign(rd.x) * h.x - ro.x) / (rd.x + (rd.x < 0.0 ? -1e-5 : 1e-5));
            float tz = (sign(rd.z) * h.z - ro.z) / (rd.z + (rd.z < 0.0 ? -1e-5 : 1e-5));
            float t = min(tx, tz);
            vec3 p = ro + rd * t;
            if (t < tmax && p.y < h.y && p.y > 0.0) {
                float plane = (tx < tz ? (rd.x > 0.0 ? 1.0 : 0.0) : (rd.z > 0.0 ? 5.0 : 4.0));
                col += bp_impacts(plane, p, t * blur + 0.01) * 1.2;
            }
        }
        if (ground < 60.0) {
            start = ro + rd * ground;
            float past = length(max(abs(start.xz) - h.xz, vec2(0.0)));
            col += bp_floor_light(start, ground * blur + 0.01) * exp(-past * 0.4) * 0.8;
            // The wet floor under a mirror mirrors the frame once more.
            dir = vec3(rd.x, -rd.y, rd.z);
            reach = 80.0;
            soft = 0.05 + blur;
            gain = 0.12 + 0.5 * bp_pow(1.0 + rd.y, 3.0);
            sky.z = 0.0;
        }
    }
    // Once for the ray and once for what is left of it, with one call.
    for (int i = 0; i < 2; i++) {
        bool again = i == 1;
        if (again && (simple || gain <= 0.0)) { break; }
        col += bp_frame(again ? start : ro, again ? dir : rd, again ? reach : tmax, again ? soft : blur) * (again ? gain : 1.0);
    }
    if (sky.z > 0.0) { col += bp_sky(dir, sky.x, sky.y) * sky.z; }
    return col;
}
