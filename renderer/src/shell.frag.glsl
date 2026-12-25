// Around every material (stage/glsl/): what it gets, and what becomes of the
// light it returns. draw.rs puts `#version` and the `#define`s in front, and
// after this common.glsl, the material's textures, the material as the body of
// `vec4 bp_shade(Surface surface)`, and shell.end.glsl.
//
//   SEE_THROUGH  the material is drawn over what is behind it
//   INSTANCED    each instance has its own colour

precision highp float;
precision highp int;
precision highp sampler2D;

layout(std140) uniform World { vec4 bp_world[153]; };
layout(std140) uniform Draw {
    mat4 model;
    vec3 ink;
    float kind;
    float age;
    float seed;
    float formed;
} bp_draw;

in vec3 v_world;
in vec3 v_normal;
in vec2 v_metres;
in vec2 v_part;
in vec4 v_color;
out vec4 bp_pixel_color;

struct Surface {
    // The object's own numbers.
    vec3 ink;
    float kind;
    float age;
    float seed;
    float formed;
    // This pixel of it.
    vec3 world_position;
    vec3 world_normal;
    vec3 surface_to_camera;
    vec4 color;
    vec2 metres;
    vec2 part;
};

// How fast the metres change from pixel to pixel: the textures of what is solid
// take their filtering from that. (Around a ball, the texture's own place jumps
// where it closes.) The see-through ones are flat: there the GPU's own is right.
vec2 bp_dx;
vec2 bp_dy;
vec4 bp_sample(sampler2D image, vec2 uv) {
#ifdef SEE_THROUGH
    return texture(image, uv);
#else
    return textureGrad(image, uv, bp_dx, bp_dy);
#endif
}
