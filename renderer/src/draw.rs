//! Draws the stage: one pass for all of it, then bloom, then the screen.
//!
//! There is nothing between the materials and the GPU. Every object is one draw
//! call into one HDR picture, nearest things first, so that what is hidden is
//! never shaded; then the ones you can see through, furthest first. With
//! anti-aliasing the samples live only until they are resolved, which is what
//! makes it cheap on a phone.

use std::collections::HashMap;

use awsm_renderer_settings::AaMode;
use glam::{Mat4, Vec3, Vec4};
use web_sys::{
    ImageBitmap, WebGl2RenderingContext as Gl, WebGlBuffer, WebGlFramebuffer, WebGlProgram,
    WebGlRenderbuffer, WebGlTexture, WebGlVertexArrayObject,
};

use crate::gpu::{self, list, say, Gpu};
use crate::scene::Post;
use crate::timing::{self, Timer};

/// Brighter than white has to fit.
const LIGHT: u32 = Gl::RGBA16F;
/// Reversed: 1 at the eye and 0 far away, where floats are finest.
const DEPTH: u32 = Gl::DEPTH_COMPONENT32F;
const SAMPLES: i32 = 4;
const CORNER_FLOATS: &[i32] = &[3, 3, 2, 2, 4];
const INSTANCE_FLOATS: &[i32] = &[4, 4, 4, 4];
/// Every object's numbers start at a multiple of this: no GPU asks for more.
const DRAW_BYTES: usize = 256;
const DRAW_FLOATS: usize = DRAW_BYTES / 4;
/// How much of that `Draw` in the shell takes.
const DRAW_USED: i32 = 96;
const BLOOM_LEVELS: u32 = 6;

const VERSION: &str = "#version 300 es\n";
const SHELL_VERTEX: &str = include_str!("shell.vert.glsl");
const SHELL: &str = include_str!("shell.frag.glsl");
const SHELL_END: &str = include_str!("shell.end.glsl");
const COMMON: &str = include_str!("stage/glsl/common.glsl");
const POST: &str = include_str!("post.glsl");
/// One triangle over all of the target.
const EVERYWHERE: &str = "
void main() {
    vec2 corner = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));
    gl_Position = vec4(corner * 2.0 - 1.0, 0.0, 1.0);
}
";

/// A material: what it is made of. `glsl` is the body of a function.
pub struct Look {
    pub name: &'static str,
    pub glsl: &'static str,
    /// You can see through it.
    pub blend: bool,
    pub double_sided: bool,
    /// One mesh, many places.
    pub instanced: bool,
    /// What the material calls its textures, and which they are.
    pub textures: &'static [(&'static str, &'static str)],
}

/// One corner: position, normal, metres, part, colour.
pub struct MeshData {
    pub corners: Vec<[f32; 14]>,
    pub indices: Vec<u32>,
}

/// One splinter: the first three rows of its matrix, and its colour.
#[repr(C)]
#[derive(Clone, Copy, bytemuck::Pod, bytemuck::Zeroable)]
pub struct Instance {
    pub rows: [Vec4; 3],
    pub ink: Vec4,
}

/// The numbers an object can have beside its place.
#[derive(Clone, Copy, Default)]
pub struct Numbers {
    pub ink: Vec3,
    pub kind: f32,
    pub age: f32,
    pub seed: f32,
    pub formed: f32,
}

pub type MeshId = usize;
pub type ObjectId = usize;

struct Mesh {
    shape: WebGlVertexArrayObject,
    count: i32,
    middle: Vec3,
}

struct Object {
    mesh: MeshId,
    look: usize,
    shown: bool,
    model: Mat4,
}

struct Paint {
    program: WebGlProgram,
    textures: Vec<WebGlTexture>,
    blend: bool,
    double_sided: bool,
    instanced: bool,
}

/// A picture that can be drawn to and read.
struct Picture {
    texture: WebGlTexture,
    target: WebGlFramebuffer,
    size: (i32, i32),
}

/// What depends on the size of the canvas and the anti-aliasing.
struct Targets {
    size: (i32, i32),
    samples: i32,
    light: Picture,
    /// Where the scene is drawn: `light` itself, or the samples it is made of.
    scene: WebGlFramebuffer,
    renderbuffers: Vec<WebGlRenderbuffer>,
    levels: Vec<Picture>,
}

struct PostPrograms {
    bright: WebGlProgram,
    down: WebGlProgram,
    up: WebGlProgram,
    display: WebGlProgram,
}

pub struct Renderer {
    pub gpu: Gpu,
    paints: Vec<Paint>,
    /// Looks in the order they are drawn.
    order: Vec<usize>,
    meshes: Vec<Mesh>,
    objects: Vec<Object>,
    world: WebGlBuffer,
    view: WebGlBuffer,
    draws: WebGlBuffer,
    draw_data: Vec<f32>,
    instances: WebGlBuffer,
    instance_count: i32,
    post_numbers: WebGlBuffer,
    post: PostPrograms,
    settings: Post,
    /// For drawing without a mesh.
    nothing: WebGlVertexArrayObject,
    targets: Option<Targets>,
    samples: i32,
    /// Whether everything was drawn once with one sample a pixel, and with more.
    warm: [bool; 2],
    bloom: bool,
    timer: Option<Timer>,
}

type Counts = (u64, u64, u64);

impl Renderer {
    /// Makes everything that `looks` need. `order`: the looks one cannot see
    /// through, in the order to draw them.
    pub async fn new(
        gpu: Gpu,
        looks: &[Look],
        order: &[usize],
        images: HashMap<&'static str, ImageBitmap>,
        settings: Post,
        aa: AaMode,
    ) -> Result<Self, String> {
        let gl = &gpu.gl;
        // Everything is on its way before the first is waited for: the driver
        // compiles them side by side, if it can.
        let mut compiling = Vec::new();
        for look in looks {
            let (vertex, fragment) = source(look);
            let samplers = look.textures.iter().map(|(name, _)| format!("tex_{name}"));
            compiling.push(gpu.compile(look.name, &vertex, &fragment, samplers.collect())?);
        }
        let step = |name: &'static str| {
            let vertex = format!("{VERSION}{EVERYWHERE}");
            let fragment = format!(
                "{VERSION}{POST}\nvoid main() {{ bp_pixel_color = {name}(gl_FragCoord.xy); }}\n"
            );
            gpu.compile(
                name,
                &vertex,
                &fragment,
                vec!["source".into(), "glow".into()],
            )
        };
        let (bright, down, up, display) = (
            step("bright")?,
            step("down")?,
            step("up")?,
            step("display")?,
        );

        let mut textures = HashMap::new();
        for (name, image) in &images {
            textures.insert(*name, upload(&gpu, image)?);
        }
        let mut paints = Vec::new();
        for (look, compiling) in looks.iter().zip(compiling) {
            let mut its = Vec::new();
            for (_, name) in look.textures {
                let texture: Option<&WebGlTexture> = textures.get(name);
                its.push(
                    texture
                        .ok_or_else(|| format!("there is no texture {name}"))?
                        .clone(),
                );
            }
            paints.push(Paint {
                program: gpu.finish(compiling).await?,
                textures: its,
                blend: look.blend,
                double_sided: look.double_sided,
                instanced: look.instanced,
            });
        }
        let post = PostPrograms {
            bright: gpu.finish(bright).await?,
            down: gpu.finish(down).await?,
            up: gpu.finish(up).await?,
            display: gpu.finish(display).await?,
        };

        // What never changes. Everything else is set where it is needed.
        gl.clear_color(0.0, 0.0, 0.0, 1.0);
        gl.clear_depth(0.0);
        gl.depth_func(Gl::GREATER);
        gl.cull_face(Gl::BACK);

        let nothing = gl
            .create_vertex_array()
            .ok_or_else(|| gpu.failed("a vertex array"))?;
        let made = Self {
            paints,
            order: order.to_vec(),
            meshes: Vec::new(),
            objects: Vec::new(),
            world: gpu.buffer()?,
            view: gpu.buffer()?,
            draws: gpu.buffer()?,
            draw_data: Vec::new(),
            instances: gpu.buffer()?,
            instance_count: 0,
            post_numbers: gpu.buffer()?,
            post,
            settings,
            nothing,
            targets: None,
            samples: samples(&gpu, aa),
            warm: [false; 2],
            bloom: true,
            timer: Timer::new(&gpu),
            gpu,
        };
        Ok(made)
    }

    // ── What there is ──

    pub fn mesh(&mut self, data: &MeshData) -> Result<MeshId, String> {
        let (mut low, mut high) = (Vec3::INFINITY, Vec3::NEG_INFINITY);
        for corner in &data.corners {
            let at = Vec3::new(corner[0], corner[1], corner[2]);
            low = low.min(at);
            high = high.max(at);
        }
        let gl = &self.gpu.gl;
        let shape = gl
            .create_vertex_array()
            .ok_or_else(|| self.gpu.failed("a mesh"))?;
        gl.bind_vertex_array(Some(&shape));
        self.gpu.filled(Gl::ARRAY_BUFFER, &data.corners)?;
        self.attributes(0, CORNER_FLOATS, 0);
        self.gpu.filled(Gl::ELEMENT_ARRAY_BUFFER, &data.indices)?;
        gl.bind_vertex_array(None);
        self.meshes.push(Mesh {
            shape,
            count: data.indices.len() as i32,
            middle: (low + high) * 0.5,
        });
        Ok(self.meshes.len() - 1)
    }

    /// The bound buffer's floats, one attribute after the other. `every`: 1 for
    /// one step an instance.
    fn attributes(&self, first: u32, floats: &[i32], every: u32) {
        let gl = &self.gpu.gl;
        let stride = floats.iter().sum::<i32>() * 4;
        let mut offset = 0;
        for (place, count) in (first..).zip(floats) {
            gl.enable_vertex_attrib_array(place);
            gl.vertex_attrib_pointer_with_i32(place, *count, Gl::FLOAT, false, stride, offset);
            gl.vertex_attrib_divisor(place, every);
            offset += count * 4;
        }
    }

    pub fn object(&mut self, mesh: MeshId, look: usize, shown: bool) -> ObjectId {
        self.objects.push(Object {
            mesh,
            look,
            shown,
            model: Mat4::IDENTITY,
        });
        self.draw_data.resize(self.objects.len() * DRAW_FLOATS, 0.0);
        if self.paints[look].instanced {
            let gl = &self.gpu.gl;
            gl.bind_vertex_array(Some(&self.meshes[mesh].shape));
            gl.bind_buffer(Gl::ARRAY_BUFFER, Some(&self.instances));
            self.attributes(CORNER_FLOATS.len() as u32, INSTANCE_FLOATS, 1);
            gl.bind_vertex_array(None);
        }
        let id = self.objects.len() - 1;
        self.place(id, Mat4::IDENTITY);
        id
    }

    pub fn show(&mut self, id: ObjectId, shown: bool) {
        self.objects[id].shown = shown;
    }

    pub fn place(&mut self, id: ObjectId, model: Mat4) {
        self.objects[id].model = model;
        self.draw_data[id * DRAW_FLOATS..][..16].copy_from_slice(&model.to_cols_array());
    }

    pub fn numbers(&mut self, id: ObjectId, n: &Numbers) {
        let numbers = [n.ink.x, n.ink.y, n.ink.z, n.kind, n.age, n.seed, n.formed];
        self.draw_data[id * DRAW_FLOATS + 16..][..7].copy_from_slice(&numbers);
    }

    /// This frame's world block (stage/world.rs).
    pub fn set_world(&self, rows: &[Vec4]) {
        self.gpu.write(Gl::UNIFORM_BUFFER, &self.world, rows);
    }

    pub fn set_instances(&mut self, instances: &[Instance]) {
        self.instance_count = instances.len() as i32;
        if !instances.is_empty() {
            self.gpu.write(Gl::ARRAY_BUFFER, &self.instances, instances);
        }
    }

    pub fn set_bloom(&mut self, on: bool) {
        self.bloom = on;
        // Only its numbers change: they are written for the pictures there are.
        if let Some(targets) = &self.targets {
            self.write_post(targets.levels.len());
        }
    }

    pub fn anti_aliasing(&self) -> AaMode {
        if self.samples > 1 {
            AaMode::Msaa
        } else {
            AaMode::Off
        }
    }

    /// Whether changing to `mode` has to compile first.
    pub fn compiles(&self, mode: AaMode) -> bool {
        !self.warm[usize::from(samples(&self.gpu, mode) > 1)]
    }

    pub async fn set_anti_aliasing(&mut self, mode: AaMode) -> Result<(), String> {
        let before = self.samples;
        self.samples = samples(&self.gpu, mode);
        let done = self.warm_up().await;
        if done.is_err() {
            self.samples = before;
        }
        done
    }

    /// Draws one object of every look into a tiny picture, and the bloom, and
    /// waits for that. A driver may do the last part of its compiling only when
    /// a program is first used with what it draws to: without this the first
    /// ball that bursts would stop the game for a moment.
    pub async fn warm_up(&mut self) -> Result<(), String> {
        let slot = usize::from(self.samples > 1);
        if self.warm[slot] {
            return Ok(());
        }
        let tiny = Targets::new(&self.gpu, (8, 8), self.samples)?;
        self.gpu.write(
            Gl::UNIFORM_BUFFER,
            &self.view,
            &Mat4::IDENTITY.to_cols_array(),
        );
        self.gpu
            .write(Gl::UNIFORM_BUFFER, &self.draws, &self.draw_data);
        self.write_post(tiny.levels.len());
        let looks = 0..self.paints.len();
        let one = looks.filter_map(|look| self.objects.iter().position(|o| o.look == look));
        let one: Vec<ObjectId> = one.collect();
        if self.instance_count == 0 {
            self.set_instances(&[bytemuck::Zeroable::zeroed()]);
        }
        self.scene(&tiny, &one);
        self.glow(&tiny);
        self.display(&tiny);
        self.gpu.settle().await;
        self.gpu.complain("while warming up");
        tiny.delete(&self.gpu);
        self.targets = None; // the bloom's numbers were for the tiny picture
        self.warm[slot] = true;
        Ok(())
    }

    // ── A frame ──

    /// `view`: from the world to the screen. `eye`: where it is seen from.
    pub fn draw(&mut self, view: Mat4, eye: Vec3) -> Result<(), String> {
        if self.gpu.lost() {
            return Ok(()); // the page hears of it from render.rs
        }
        let targets = self.fit()?;
        self.gpu
            .write(Gl::UNIFORM_BUFFER, &self.view, &view.to_cols_array());
        self.gpu
            .write(Gl::UNIFORM_BUFFER, &self.draws, &self.draw_data);
        let list = self.in_order(eye);

        let mut timer = self.timer.take();
        if let Some(timer) = &mut timer {
            timer.begin_frame(&self.gpu.gl);
        }
        let mut timed = |pass: usize, draw: &dyn Fn() -> Counts| {
            if let Some(timer) = &mut timer {
                timer.begin(&self.gpu.gl, pass);
            }
            let counts = draw();
            if let Some(timer) = &mut timer {
                timer.end(&self.gpu.gl, pass);
            }
            counts
        };
        let scene = timed(timing::SCENE, &|| self.scene(&targets, &list));
        let bloom = if self.bloom {
            timed(timing::BLOOM, &|| self.glow(&targets))
        } else {
            (0, 0, 0)
        };
        let display = timed(timing::DISPLAY, &|| self.display(&targets));
        if let Some(timer) = &mut timer {
            timer.end_frame();
        }
        self.timer = timer;
        self.targets = Some(targets);
        timing::count([scene, bloom, display]);
        if cfg!(debug_assertions) {
            self.gpu.complain("while drawing a frame");
        }
        Ok(())
    }

    /// What is shown, in the order to draw it.
    fn in_order(&self, eye: Vec3) -> Vec<ObjectId> {
        let away = |id: &ObjectId| {
            let object = &self.objects[*id];
            let middle = self.meshes[object.mesh].middle;
            object.model.transform_point3(middle).distance_squared(eye)
        };
        let shown = |look: usize| {
            let objects = self.objects.iter().enumerate();
            let its = objects.filter(move |(_, object)| object.shown && object.look == look);
            its.map(|(id, _)| id)
        };
        let mut list: Vec<ObjectId> = Vec::new();
        for look in &self.order {
            let from = list.len();
            list.extend(shown(*look));
            list[from..].sort_by(|a, b| away(a).total_cmp(&away(b)));
        }
        let from = list.len();
        for (look, _) in self.paints.iter().enumerate().filter(|(_, p)| p.blend) {
            list.extend(shown(look));
        }
        list[from..].sort_by(|a, b| away(b).total_cmp(&away(a)));
        list
    }

    /// Draws the objects of `list` into `targets.light`.
    fn scene(&self, targets: &Targets, list: &[ObjectId]) -> Counts {
        let gl = &self.gpu.gl;
        gl.bind_framebuffer(Gl::FRAMEBUFFER, Some(&targets.scene));
        gl.viewport(0, 0, targets.size.0, targets.size.1);
        gl.enable(Gl::DEPTH_TEST);
        gl.depth_mask(true);
        gl.clear(Gl::COLOR_BUFFER_BIT | Gl::DEPTH_BUFFER_BIT);
        // Light over what is behind it.
        gl.blend_func(Gl::ONE, Gl::ONE_MINUS_SRC_ALPHA);
        gl.bind_buffer_base(Gl::UNIFORM_BUFFER, gpu::WORLD, Some(&self.world));
        gl.bind_buffer_base(Gl::UNIFORM_BUFFER, gpu::VIEW, Some(&self.view));

        let (mut look, mut mesh) = (usize::MAX, usize::MAX);
        let (mut draws, mut instances) = (0, 0);
        for id in list {
            let object = &self.objects[*id];
            let paint = &self.paints[object.look];
            if object.look != look {
                look = object.look;
                gl.use_program(Some(&paint.program));
                for (unit, texture) in (Gl::TEXTURE0..).zip(&paint.textures) {
                    gl.active_texture(unit);
                    gl.bind_texture(Gl::TEXTURE_2D, Some(texture));
                }
                set(gl, Gl::BLEND, paint.blend);
                gl.depth_mask(!paint.blend);
                set(gl, Gl::CULL_FACE, !paint.double_sided);
            }
            let shape = &self.meshes[object.mesh];
            if object.mesh != mesh {
                mesh = object.mesh;
                gl.bind_vertex_array(Some(&shape.shape));
            }
            gl.bind_buffer_range_with_i32_and_i32(
                Gl::UNIFORM_BUFFER,
                gpu::DRAW,
                Some(&self.draws),
                (id * DRAW_BYTES) as i32,
                DRAW_USED,
            );
            let count = if paint.instanced {
                self.instance_count
            } else {
                1
            };
            if count > 0 {
                let (triangles, int) = (Gl::TRIANGLES, Gl::UNSIGNED_INT);
                if paint.instanced {
                    gl.draw_elements_instanced_with_i32(triangles, shape.count, int, 0, count);
                } else {
                    gl.draw_elements_with_i32(triangles, shape.count, int, 0);
                }
                draws += 1;
                instances += count as u64;
            }
        }
        gl.bind_vertex_array(None);
        // Only the picture is needed: a phone never has to write the depth and
        // the samples to memory.
        forget(gl, Gl::FRAMEBUFFER, &[Gl::DEPTH_ATTACHMENT]);
        if targets.samples > 1 {
            let (w, h) = targets.size;
            gl.bind_framebuffer(Gl::DRAW_FRAMEBUFFER, Some(&targets.light.target));
            let (color, nearest) = (Gl::COLOR_BUFFER_BIT, Gl::NEAREST);
            gl.blit_framebuffer(0, 0, w, h, 0, 0, w, h, color, nearest);
            forget(gl, Gl::READ_FRAMEBUFFER, &[Gl::COLOR_ATTACHMENT0]);
        }
        (1, draws, instances)
    }

    /// Bloom: down the levels and up again.
    fn glow(&self, targets: &Targets) -> Counts {
        let gl = &self.gpu.gl;
        self.start_post();
        let mut steps = 0;
        let mut step = |program, source: &Picture, other: &Picture, to: &Picture| {
            self.fill(program, [source, other], Some(&to.target), to.size);
            steps += 1;
        };
        let levels = &targets.levels;
        // What a level is made from.
        let above = |i: usize| match i {
            0 => &targets.light,
            _ => &levels[i - 1],
        };
        for (i, level) in levels.iter().enumerate() {
            let program = match i {
                0 => &self.post.bright,
                _ => &self.post.down,
            };
            step(program, above(i), above(i), level);
        }
        let scatter = self.settings.scatter;
        gl.enable(Gl::BLEND);
        gl.blend_color(scatter, scatter, scatter, 1.0);
        gl.blend_func(Gl::CONSTANT_COLOR, Gl::ONE);
        for i in (0..levels.len() - 1).rev() {
            step(&self.post.up, &levels[i + 1], above(i), &levels[i]);
        }
        gl.disable(Gl::BLEND);
        (steps, steps, steps)
    }

    /// To the canvas.
    fn display(&self, targets: &Targets) -> Counts {
        self.start_post();
        let pictures = [&targets.light, &targets.levels[0]];
        self.fill(&self.post.display, pictures, None, targets.size);
        (1, 1, 1)
    }

    fn start_post(&self) {
        let gl = &self.gpu.gl;
        gl.disable(Gl::DEPTH_TEST);
        gl.disable(Gl::CULL_FACE);
        gl.disable(Gl::BLEND);
        gl.bind_vertex_array(Some(&self.nothing));
        gl.bind_buffer_base(Gl::UNIFORM_BUFFER, gpu::POST, Some(&self.post_numbers));
    }

    /// Every pixel of `target`, from two pictures.
    fn fill(
        &self,
        program: &WebGlProgram,
        pictures: [&Picture; 2],
        target: Option<&WebGlFramebuffer>,
        size: (i32, i32),
    ) {
        let gl = &self.gpu.gl;
        gl.bind_framebuffer(Gl::FRAMEBUFFER, target);
        gl.viewport(0, 0, size.0, size.1);
        gl.use_program(Some(program));
        for (unit, picture) in (Gl::TEXTURE0..).zip(pictures) {
            gl.active_texture(unit);
            gl.bind_texture(Gl::TEXTURE_2D, Some(&picture.texture));
        }
        gl.draw_arrays(Gl::TRIANGLES, 0, 3);
    }

    /// The pictures to draw to: new ones when the canvas or the anti-aliasing is
    /// not what they were made for.
    fn fit(&mut self) -> Result<Targets, String> {
        let gl = &self.gpu.gl;
        let size = (gl.drawing_buffer_width(), gl.drawing_buffer_height());
        if let Some(targets) = self.targets.take() {
            if targets.size == size && targets.samples == self.samples {
                return Ok(targets);
            }
            targets.delete(&self.gpu);
        }
        let targets = Targets::new(&self.gpu, size, self.samples)?;
        self.write_post(targets.levels.len());
        Ok(targets)
    }

    fn write_post(&self, levels: usize) {
        let weights: f32 = (0..levels)
            .map(|i| self.settings.scatter.powi(i as i32))
            .sum();
        let intensity = if self.bloom {
            self.settings.intensity / weights
        } else {
            0.0
        };
        let numbers = [
            self.settings.threshold,
            self.settings.knee.max(1e-4),
            intensity,
            self.settings.exposure.exp2(),
        ];
        self.gpu
            .write(Gl::UNIFORM_BUFFER, &self.post_numbers, &numbers);
    }
}

/// The modes this renderer has, as samples per pixel.
fn samples(gpu: &Gpu, mode: AaMode) -> i32 {
    if mode == AaMode::Msaa && gpu.multisamples {
        SAMPLES
    } else {
        1
    }
}

fn set(gl: &Gl, what: u32, on: bool) {
    if on {
        gl.enable(what);
    } else {
        gl.disable(what);
    }
}

/// Nobody reads these any more.
fn forget(gl: &Gl, target: u32, attachments: &[u32]) {
    // It is only a hint, and fails for nothing but a wrong list.
    let _ = gl.invalidate_framebuffer(target, &list(attachments.iter().copied()));
}

impl Picture {
    fn new(gpu: &Gpu, size: (i32, i32)) -> Result<Self, String> {
        let gl = &gpu.gl;
        let texture = gl.create_texture().ok_or_else(|| gpu.failed("a picture"))?;
        gl.bind_texture(Gl::TEXTURE_2D, Some(&texture));
        gl.tex_storage_2d(Gl::TEXTURE_2D, 1, LIGHT, size.0, size.1);
        for (name, value) in [
            (Gl::TEXTURE_MIN_FILTER, Gl::LINEAR),
            (Gl::TEXTURE_MAG_FILTER, Gl::LINEAR),
            (Gl::TEXTURE_WRAP_S, Gl::CLAMP_TO_EDGE),
            (Gl::TEXTURE_WRAP_T, Gl::CLAMP_TO_EDGE),
        ] {
            gl.tex_parameteri(Gl::TEXTURE_2D, name, value as i32);
        }
        let target = gl
            .create_framebuffer()
            .ok_or_else(|| gpu.failed("a framebuffer"))?;
        gl.bind_framebuffer(Gl::FRAMEBUFFER, Some(&target));
        gl.framebuffer_texture_2d(
            Gl::FRAMEBUFFER,
            Gl::COLOR_ATTACHMENT0,
            Gl::TEXTURE_2D,
            Some(&texture),
            0,
        );
        Ok(Self {
            texture,
            target,
            size,
        })
    }

    fn delete(&self, gl: &Gl) {
        gl.delete_framebuffer(Some(&self.target));
        gl.delete_texture(Some(&self.texture));
    }
}

impl Targets {
    fn new(gpu: &Gpu, size: (i32, i32), samples: i32) -> Result<Self, String> {
        let gl = &gpu.gl;
        gl.active_texture(Gl::TEXTURE0);
        let light = Picture::new(gpu, size)?;
        let mut renderbuffers = Vec::new();
        let mut attach = |place: u32, format: u32| {
            let buffer = gl
                .create_renderbuffer()
                .ok_or_else(|| gpu.failed("a renderbuffer"))?;
            let kind = Gl::RENDERBUFFER;
            gl.bind_renderbuffer(kind, Some(&buffer));
            // No samples at all is what WebGL calls one a pixel.
            let count = if samples > 1 { samples } else { 0 };
            gl.renderbuffer_storage_multisample(kind, count, format, size.0, size.1);
            gl.framebuffer_renderbuffer(Gl::FRAMEBUFFER, place, kind, Some(&buffer));
            renderbuffers.push(buffer);
            Ok::<_, String>(())
        };
        let scene = if samples > 1 {
            let scene = gl
                .create_framebuffer()
                .ok_or_else(|| gpu.failed("a framebuffer"))?;
            gl.bind_framebuffer(Gl::FRAMEBUFFER, Some(&scene));
            attach(Gl::COLOR_ATTACHMENT0, LIGHT)?;
            scene
        } else {
            light.target.clone()
        };
        attach(Gl::DEPTH_ATTACHMENT, DEPTH)?;
        let status = gl.check_framebuffer_status(Gl::FRAMEBUFFER);
        if status != Gl::FRAMEBUFFER_COMPLETE && !gpu.lost() {
            return Err(format!(
                "this GPU can't draw to a picture of {} x {} with {samples} samples ({status:#06x})",
                size.0, size.1
            ));
        }

        // Every level is its own texture: one can't be read and drawn to at once.
        let mut levels = Vec::new();
        let half = |side: i32| ((side + 1) / 2).max(1);
        let (mut w, mut h) = (half(size.0), half(size.1));
        let count = (32 - (w.max(h) as u32).leading_zeros()).clamp(1, BLOOM_LEVELS);
        for _ in 0..count {
            levels.push(Picture::new(gpu, (w, h))?);
            (w, h) = (half(w), half(h));
        }
        Ok(Self {
            size,
            samples,
            light,
            scene,
            renderbuffers,
            levels,
        })
    }

    fn delete(&self, gpu: &Gpu) {
        let gl = &gpu.gl;
        if self.samples > 1 {
            gl.delete_framebuffer(Some(&self.scene));
        }
        for buffer in &self.renderbuffers {
            gl.delete_renderbuffer(Some(buffer));
        }
        self.light.delete(gl);
        for level in &self.levels {
            level.delete(gl);
        }
    }
}

/// A material's two shaders.
fn source(look: &Look) -> (String, String) {
    let mut start = String::from(VERSION);
    if look.blend {
        start += "#define SEE_THROUGH\n";
    }
    if look.instanced {
        start += "#define INSTANCED\n";
    }
    let textures = look.textures.iter();
    let textures: String = textures
        .map(|(name, _)| format!("uniform sampler2D tex_{name};\n"))
        .collect();
    let material = look.glsl;
    (
        format!("{start}{SHELL_VERTEX}"),
        format!(
            "{start}{SHELL}{COMMON}{textures}\n\
             vec4 bp_shade(Surface surface) {{\n{material}\n}}\n{SHELL_END}"
        ),
    )
}

/// A texture that repeats, with its smaller sizes.
fn upload(gpu: &Gpu, image: &ImageBitmap) -> Result<WebGlTexture, String> {
    let gl = &gpu.gl;
    let (w, h) = (image.width(), image.height());
    let levels = 32 - w.max(h).leading_zeros();
    let texture = gl.create_texture().ok_or_else(|| gpu.failed("a texture"))?;
    let kind = Gl::TEXTURE_2D;
    gl.bind_texture(kind, Some(&texture));
    gl.tex_storage_2d(kind, levels as i32, Gl::RGBA8, w as i32, h as i32);
    let (rgba, byte) = (Gl::RGBA, Gl::UNSIGNED_BYTE);
    gl.tex_sub_image_2d_with_u32_and_u32_and_image_bitmap(kind, 0, 0, 0, rgba, byte, image)
        .map_err(|err| say(&err))?;
    // Their sides are powers of two, so each smaller pixel is the mean of four.
    gl.generate_mipmap(kind);
    let smooth = Gl::LINEAR_MIPMAP_LINEAR as i32;
    gl.tex_parameteri(kind, Gl::TEXTURE_MIN_FILTER, smooth);
    gpu.filter_slants();
    Ok(texture)
}
