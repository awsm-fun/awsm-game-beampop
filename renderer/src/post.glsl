// After the scene: the glow around what is brighter than white (bloom), and
// the way from light to the colours of a screen. draw.rs makes one program of
// each step: `bright`, `down`, `up` and `display`, called with the place of the
// pixel to write.

precision highp float;
precision highp int;
precision highp sampler2D;

uniform sampler2D source;
uniform sampler2D glow;
layout(std140) uniform Post {
    float threshold;
    float knee;
    float intensity; // over the sum of all levels' weights; 0: no bloom
    float exposure;
} post;
out vec4 bp_pixel_color;

vec3 tap(vec2 uv) {
    return textureLod(source, uv, 0.0).rgb;
}

// Thirteen taps for half the size (Jimenez, "Next Generation Post Processing
// in Call of Duty: Advanced Warfare").
vec3 smaller(vec2 at) {
    vec2 texel = 1.0 / vec2(textureSize(source, 0));
    vec2 uv = at / max(ceil(vec2(textureSize(source, 0)) * 0.5), vec2(1.0));
    vec3 c = tap(uv) * 0.125;
    for (int i = 0; i < 4; i++) {
        vec2 s = vec2(float(i & 1), float(i >> 1)) * 2.0 - 1.0;
        c += tap(uv + texel * s * 2.0) * 0.03125;
        c += tap(uv + texel * s) * 0.125;
        vec2 side = i > 1 ? vec2(s.x, 0.0) : vec2(0.0, s.x);
        c += tap(uv + texel * side * 2.0) * 0.0625;
    }
    return c;
}

vec4 bright(vec2 at) {
    vec3 c = clamp(smaller(at), vec3(0.0), vec3(65504.0));
    float most = max(c.r, max(c.g, c.b));
    float soft = clamp(most - post.threshold + post.knee, 0.0, 2.0 * post.knee);
    soft = soft * soft / (4.0 * post.knee + 1e-5);
    return vec4(c * max(soft, most - post.threshold) / max(most, 1e-5), 1.0);
}
vec4 down(vec2 at) {
    return vec4(smaller(at), 1.0);
}

// Nine taps for twice the size.
vec3 tent(sampler2D image, vec2 uv) {
    vec2 texel = 1.0 / vec2(textureSize(image, 0));
    vec3 c = vec3(0.0);
    for (int y = -1; y <= 1; y++) {
        for (int x = -1; x <= 1; x++) {
            float weight = float((2 - abs(x)) * (2 - abs(y)));
            c += textureLod(image, uv + texel * vec2(float(x), float(y)), 0.0).rgb * weight;
        }
    }
    return c / 16.0;
}
// Added to the level above, times the scatter (the blend colour).
vec4 up(vec2 at) {
    // `glow` is the picture this level was made from, twice its size.
    vec2 size = ceil(vec2(textureSize(glow, 0)) * 0.5);
    return vec4(tent(source, at / size), 1.0);
}

// Khronos PBR Neutral: colours stay what they are until they are too bright.
vec3 neutral(vec3 light) {
    float start = 0.8 - 0.04;
    float least = min(light.r, min(light.g, light.b));
    vec3 c = light - (least < 0.08 ? least - 6.25 * least * least : 0.04);
    float peak = max(c.r, max(c.g, c.b));
    if (peak < start) { return c; }
    float d = 1.0 - start;
    float new_peak = 1.0 - d * d / (peak + d - start);
    c *= new_peak / peak;
    return mix(c, vec3(new_peak), 1.0 - 1.0 / (0.15 * (peak - new_peak) + 1.0));
}

vec4 display(vec2 at) {
    vec3 c = texelFetch(source, ivec2(at), 0).rgb;
    if (post.intensity > 0.0) {
        c += tent(glow, at / vec2(textureSize(source, 0))) * post.intensity;
    }
    c = neutral(clamp(c * post.exposure, vec3(0.0), vec3(65504.0)));
    c = max(c, vec3(0.0));
    vec3 bright_part = 1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055;
    return vec4(mix(bright_part, c * 12.92, vec3(lessThanEqual(c, vec3(0.0031308)))), 1.0);
}
