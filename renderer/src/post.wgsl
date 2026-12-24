// After the scene: the glow around what is brighter than white (bloom), and
// the way from light to the colours of a screen.

struct Post {
    threshold: f32,
    knee: f32,
    intensity: f32, // over the sum of all levels' weights; 0: no bloom
    exposure: f32,
}
@group(0) @binding(0) var source: texture_2d<f32>;
@group(0) @binding(1) var smooth_sampler: sampler;
@group(0) @binding(2) var<uniform> post: Post;
@group(0) @binding(3) var glow: texture_2d<f32>;

@vertex
fn everywhere(@builtin(vertex_index) i: u32) -> @builtin(position) vec4<f32> {
    return vec4<f32>(f32((i << 1u) & 2u) * 2.0 - 1.0, f32(i & 2u) * 2.0 - 1.0, 0.0, 1.0);
}

fn tap(uv: vec2<f32>) -> vec3<f32> {
    return textureSampleLevel(source, smooth_sampler, uv, 0.0).rgb;
}

// Thirteen taps for half the size (Jimenez, "Next Generation Post Processing
// in Call of Duty: Advanced Warfare"). `at`: the pixel written.
fn smaller(at: vec2<f32>) -> vec3<f32> {
    let texel = 1.0 / vec2<f32>(textureDimensions(source));
    let uv = at / max(ceil(vec2<f32>(textureDimensions(source)) * 0.5), vec2<f32>(1.0));
    var c = tap(uv) * 0.125;
    for (var i = 0; i < 4; i++) {
        let s = vec2<f32>(f32(i & 1), f32(i >> 1)) * 2.0 - 1.0;
        c += tap(uv + texel * s * 2.0) * 0.03125;
        c += tap(uv + texel * s) * 0.125;
        let side = select(vec2<f32>(0.0, s.x), vec2<f32>(s.x, 0.0), i > 1);
        c += tap(uv + texel * side * 2.0) * 0.0625;
    }
    return c;
}

@fragment
fn bright(@builtin(position) at: vec4<f32>) -> @location(0) vec4<f32> {
    let c = clamp(smaller(at.xy), vec3<f32>(0.0), vec3<f32>(65504.0));
    let most = max(c.r, max(c.g, c.b));
    var soft = clamp(most - post.threshold + post.knee, 0.0, 2.0 * post.knee);
    soft = soft * soft / (4.0 * post.knee + 1e-5);
    return vec4<f32>(c * max(soft, most - post.threshold) / max(most, 1e-5), 1.0);
}
@fragment
fn down(@builtin(position) at: vec4<f32>) -> @location(0) vec4<f32> {
    return vec4<f32>(smaller(at.xy), 1.0);
}

// Nine taps for twice the size.
fn tent(image: texture_2d<f32>, uv: vec2<f32>) -> vec3<f32> {
    let texel = 1.0 / vec2<f32>(textureDimensions(image));
    var c = vec3<f32>(0.0);
    for (var y = -1; y <= 1; y++) {
        for (var x = -1; x <= 1; x++) {
            let weight = f32((2 - abs(x)) * (2 - abs(y)));
            c += textureSampleLevel(image, smooth_sampler, uv + texel * vec2<f32>(f32(x), f32(y)), 0.0).rgb * weight;
        }
    }
    return c / 16.0;
}
// Added to the level above, times the scatter (the blend constant).
@fragment
fn up(@builtin(position) at: vec4<f32>) -> @location(0) vec4<f32> {
    // `glow` is the picture this level was made from, twice its size.
    let size = ceil(vec2<f32>(textureDimensions(glow)) * 0.5);
    return vec4<f32>(tent(source, at.xy / size), 1.0);
}

// Khronos PBR Neutral: colours stay what they are until they are too bright.
fn neutral(light: vec3<f32>) -> vec3<f32> {
    let start = 0.8 - 0.04;
    let least = min(light.r, min(light.g, light.b));
    var c = light - select(0.04, least - 6.25 * least * least, least < 0.08);
    let peak = max(c.r, max(c.g, c.b));
    if (peak < start) { return c; }
    let d = 1.0 - start;
    let new_peak = 1.0 - d * d / (peak + d - start);
    c *= new_peak / peak;
    return mix(c, vec3<f32>(new_peak), 1.0 - 1.0 / (0.15 * (peak - new_peak) + 1.0));
}

@fragment
fn display(@builtin(position) at: vec4<f32>) -> @location(0) vec4<f32> {
    var c = textureLoad(source, vec2<i32>(at.xy), 0).rgb;
    if (post.intensity > 0.0) {
        c += tent(glow, at.xy / vec2<f32>(textureDimensions(source))) * post.intensity;
    }
    c = neutral(clamp(c * post.exposure, vec3<f32>(0.0), vec3<f32>(65504.0)));
    c = max(c, vec3<f32>(0.0));
    let bright_part = 1.055 * pow(c, vec3<f32>(1.0 / 2.4)) - 0.055;
    return vec4<f32>(select(bright_part, c * 12.92, c <= vec3<f32>(0.0031308)), 1.0);
}

// The next smaller size of a texture.
@fragment
fn half_size(@builtin(position) at: vec4<f32>) -> @location(0) vec4<f32> {
    let size = max(floor(vec2<f32>(textureDimensions(source)) * 0.5), vec2<f32>(1.0));
    return textureSampleLevel(source, smooth_sampler, at.xy / size, 0.0);
}
