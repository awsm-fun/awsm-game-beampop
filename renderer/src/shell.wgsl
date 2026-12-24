// Around every material (stage/wgsl/): what it gets, and what becomes of the
// light it returns. After this come common.wgsl and the material, as the body
// of `bp_shade`.

struct Draw {
    model: mat4x4<f32>,
    ink: vec3<f32>,
    kind: f32,
    age: f32,
    seed: f32,
    formed: f32,
}
@group(0) @binding(0) var<uniform> bp_world: array<vec4<f32>, 153>;
@group(0) @binding(1) var<uniform> bp_view: mat4x4<f32>;
@group(0) @binding(2) var bp_sampler: sampler;
@group(1) @binding(0) var bp_texture_0: texture_2d<f32>;
@group(1) @binding(1) var bp_texture_1: texture_2d<f32>;
@group(2) @binding(0) var<uniform> bp_draw: Draw;

struct MaterialData { ink: vec3<f32>, kind: f32, age: f32, seed: f32, formed: f32 }
struct ShadingInput {
    material: MaterialData,
    world_position: vec3<f32>,
    world_normal: vec3<f32>,
    surface_to_camera: vec3<f32>,
    color: vec4<f32>,
    metres: vec2<f32>,
    part: vec2<f32>,
}
struct OpaqueShadingOutput { color: vec3<f32>, alpha: f32 }
struct TransparentShadingOutput { color: vec4<f32> }

fn material_vertex_color(input: ShadingInput, i: u32) -> vec4<f32> { return input.color; }
fn material_uv(input: ShadingInput, i: u32) -> vec2<f32> {
    return select(input.metres, input.part, i == 1u);
}

// How fast the metres change from pixel to pixel: the textures of what is solid
// take their filtering from that. (Around a ball, the texture's own place jumps
// where it closes.)
var<private> bp_dx: vec2<f32>;
var<private> bp_dy: vec2<f32>;

struct Corner {
    @location(0) position: vec3<f32>,
    @location(1) normal: vec3<f32>,
    @location(2) metres: vec2<f32>,
    @location(3) part: vec2<f32>,
    @location(4) color: vec4<f32>,
}
struct Pixel {
    @builtin(position) at: vec4<f32>,
    @location(0) world: vec3<f32>,
    @location(1) normal: vec3<f32>,
    @location(2) metres: vec2<f32>,
    @location(3) part: vec2<f32>,
    @location(4) color: vec4<f32>,
}

fn bp_corner(corner: Corner, model: mat4x4<f32>, color: vec4<f32>) -> Pixel {
    let world = model * vec4<f32>(corner.position, 1.0);
    // Undoes a scale that isn't the same each way.
    let n = corner.normal;
    let normal = model[0].xyz * (n.x / dot(model[0].xyz, model[0].xyz))
        + model[1].xyz * (n.y / dot(model[1].xyz, model[1].xyz))
        + model[2].xyz * (n.z / dot(model[2].xyz, model[2].xyz));
    return Pixel(bp_view * world, world.xyz, normalize(normal), corner.metres, corner.part, color);
}
@vertex
fn corner(corner: Corner) -> Pixel { return bp_corner(corner, bp_draw.model, corner.color); }
// Splinters: each instance has its place, as the rows of a matrix, and its colour.
@vertex
fn corner_of_many(
    corner: Corner,
    @location(5) x: vec4<f32>,
    @location(6) y: vec4<f32>,
    @location(7) z: vec4<f32>,
    @location(8) ink: vec4<f32>,
) -> Pixel {
    return bp_corner(corner, transpose(mat4x4<f32>(x, y, z, vec4<f32>(0.0, 0.0, 0.0, 1.0))), ink);
}

fn bp_input(pixel: Pixel, front: bool) -> ShadingInput {
    bp_dx = dpdx(pixel.metres);
    bp_dy = dpdy(pixel.metres);
    let n = normalize(pixel.normal);
    let d = bp_draw;
    return ShadingInput(
        MaterialData(d.ink, d.kind, d.age, d.seed, d.formed),
        pixel.world,
        select(-n, n, front),
        normalize(bp_eye(MaterialData()) - pixel.world),
        pixel.color,
        pixel.metres,
        pixel.part,
    );
}
