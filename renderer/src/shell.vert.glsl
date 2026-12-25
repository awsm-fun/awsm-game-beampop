// From the corners of a mesh to the screen: the same for every material.
// draw.rs puts `#version` and the `#define`s of the material in front.
//
//   INSTANCED  one mesh, many places

precision highp float;

layout(std140) uniform View { mat4 bp_view; };
layout(std140) uniform Draw {
    mat4 model;
    vec3 ink;
    float kind;
    float age;
    float seed;
    float formed;
} bp_draw;

layout(location = 0) in vec3 position;
layout(location = 1) in vec3 normal;
layout(location = 2) in vec2 metres;
layout(location = 3) in vec2 part;
layout(location = 4) in vec4 color;
#ifdef INSTANCED
// Splinters: each has its place, as the rows of a matrix, and its colour.
layout(location = 5) in vec4 row_x;
layout(location = 6) in vec4 row_y;
layout(location = 7) in vec4 row_z;
layout(location = 8) in vec4 its_ink;
#endif

out vec3 v_world;
out vec3 v_normal;
out vec2 v_metres;
out vec2 v_part;
out vec4 v_color;

void main() {
#ifdef INSTANCED
    mat4 model = transpose(mat4(row_x, row_y, row_z, vec4(0.0, 0.0, 0.0, 1.0)));
    v_color = its_ink;
#else
    mat4 model = bp_draw.model;
    v_color = color;
#endif
    vec4 world = model * vec4(position, 1.0);
    // Undoes a scale that isn't the same each way.
    v_normal = normalize(model[0].xyz * (normal.x / dot(model[0].xyz, model[0].xyz))
        + model[1].xyz * (normal.y / dot(model[1].xyz, model[1].xyz))
        + model[2].xyz * (normal.z / dot(model[2].xyz, model[2].xyz)));
    v_world = world.xyz;
    v_metres = metres;
    v_part = part;
    gl_Position = bp_view * world;
}
