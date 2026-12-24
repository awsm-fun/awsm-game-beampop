//! Draws the stage: one pass for all of it, then bloom, then the screen.
//!
//! There is nothing between the materials and the GPU. Every object is one draw
//! call into one HDR picture, nearest things first, so that what is hidden is
//! never shaded; then the ones you can see through, furthest first. With
//! anti-aliasing the samples live only while the pass runs, which is what makes
//! it cheap on a phone.

use std::collections::HashMap;

use awsm_renderer_settings::AaMode;
use glam::{Mat4, Vec3, Vec4};
use wasm_bindgen::{JsCast, JsValue};
use web_sys::{
    GpuBindGroup, GpuBindGroupLayout, GpuBuffer, GpuRenderPassEncoder, GpuRenderPipeline,
    GpuShaderModule, GpuTexture, GpuTextureView, ImageBitmap,
};

use crate::gpu::{attachment, call, level, list, object, say, usage, Gpu};
use crate::scene::Post;
use crate::timing::{self, Timer};

/// Brighter than white has to fit.
const LIGHT: &str = "rgba16float";
/// Reversed: 1 at the eye and 0 far away, where floats are finest.
const DEPTH: &str = "depth32float";
const CORNER_BYTES: u32 = 14 * 4;
const INSTANCE_BYTES: u32 = 16 * 4;
/// Every object's numbers start at a multiple of this.
const DRAW_BYTES: usize = 256;
const DRAW_FLOATS: usize = DRAW_BYTES / 4;
const BLOOM_LEVELS: u32 = 6;

const SHELL: &str = include_str!("shell.wgsl");
const COMMON: &str = include_str!("stage/wgsl/common.wgsl");
const POST: &str = include_str!("post.wgsl");

/// A material: what it is made of. `wgsl` is the body of a function.
pub struct Look {
    pub name: &'static str,
    pub wgsl: &'static str,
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
    corners: GpuBuffer,
    indices: GpuBuffer,
    count: u32,
    middle: Vec3,
}

struct Object {
    mesh: MeshId,
    look: usize,
    shown: bool,
    model: Mat4,
}

struct Paint {
    shader: GpuShaderModule,
    textures: GpuBindGroup,
    blend: bool,
    double_sided: bool,
    instanced: bool,
    /// By samples per pixel: 1 and 4.
    pipelines: [Option<GpuRenderPipeline>; 2],
}

/// What depends on the size of the canvas and the anti-aliasing.
struct Targets {
    size: (u32, u32),
    samples: u32,
    textures: Vec<GpuTexture>,
    light: GpuTextureView,
    multisampled: Option<GpuTextureView>,
    depth: GpuTextureView,
    levels: Vec<GpuTextureView>,
    /// What each step down reads, and each step up.
    down: Vec<GpuBindGroup>,
    up: Vec<GpuBindGroup>,
    display: GpuBindGroup,
}

struct PostPipelines {
    bright: GpuRenderPipeline,
    down: GpuRenderPipeline,
    up: GpuRenderPipeline,
    display: GpuRenderPipeline,
}

pub struct Renderer {
    pub gpu: Gpu,
    paints: Vec<Paint>,
    /// Looks in the order they are drawn.
    order: Vec<usize>,
    meshes: Vec<Mesh>,
    objects: Vec<Object>,
    layout: JsValue,
    globals: GpuBindGroup,
    world: GpuBuffer,
    view: GpuBuffer,
    draw_layout: GpuBindGroupLayout,
    draws: GpuBuffer,
    draw_group: Option<GpuBindGroup>,
    draw_data: Vec<f32>,
    instances: GpuBuffer,
    instance_room: usize,
    instance_count: u32,
    post_layout: GpuBindGroupLayout,
    post_numbers: GpuBuffer,
    post: PostPipelines,
    settings: Post,
    smooth: JsValue,
    targets: Option<Targets>,
    samples: u32,
    bloom: bool,
    timer: Option<Timer>,
}

/// The modes this renderer has, as samples per pixel.
pub fn samples(mode: AaMode) -> u32 {
    if mode == AaMode::Msaa {
        4
    } else {
        1
    }
}

impl Renderer {
    /// Makes everything that `looks` need. `order`: the looks one cannot see
    /// through, in the order to draw them.
    pub async fn new(
        gpu: Gpu,
        looks: &[Look],
        order: &[usize],
        images: HashMap<&'static str, ImageBitmap>,
        settings: Post,
        world_words: usize,
        aa: AaMode,
    ) -> Result<Self, String> {
        let uniform = |binding: u32, visibility: u32, dynamic: bool| {
            let buffer = object(&[
                ("type", "uniform".into()),
                ("hasDynamicOffset", dynamic.into()),
            ]);
            object(&[
                ("binding", binding.into()),
                ("visibility", visibility.into()),
                ("buffer", buffer),
            ])
        };
        let texture = |binding: u32| {
            object(&[
                ("binding", binding.into()),
                ("visibility", usage::IN_FRAGMENT.into()),
                ("texture", object(&[])),
            ])
        };
        let sampler = |binding: u32| {
            object(&[
                ("binding", binding.into()),
                ("visibility", usage::IN_FRAGMENT.into()),
                ("sampler", object(&[])),
            ])
        };
        let both = usage::IN_VERTEX | usage::IN_FRAGMENT;
        let global_layout = gpu.group_layout(vec![
            uniform(0, usage::IN_FRAGMENT, false),
            uniform(1, usage::IN_VERTEX, false),
            sampler(2),
        ])?;
        let texture_layout = gpu.group_layout(vec![texture(0), texture(1)])?;
        let draw_layout = gpu.group_layout(vec![uniform(0, both, true)])?;
        let post_layout = gpu.group_layout(vec![
            texture(0),
            sampler(1),
            uniform(2, usage::IN_FRAGMENT, false),
            texture(3),
        ])?;
        let layout = gpu.pipeline_layout(&[&global_layout, &texture_layout, &draw_layout]);
        let post_pipelines = gpu.pipeline_layout(&[&post_layout]);

        let make_sampler = |fields: &[(&str, JsValue)]| -> JsValue {
            gpu.device
                .create_sampler_with_descriptor(object(fields).unchecked_ref())
                .into()
        };
        let linear = JsValue::from("linear");
        let repeat = make_sampler(&[
            ("addressModeU", "repeat".into()),
            ("addressModeV", "repeat".into()),
            ("magFilter", linear.clone()),
            ("minFilter", linear.clone()),
            ("mipmapFilter", linear.clone()),
            ("maxAnisotropy", 8.into()),
        ]);
        let smooth = make_sampler(&[("magFilter", linear.clone()), ("minFilter", linear)]);

        let world = gpu.buffer(world_words * 4, usage::UNIFORM | usage::COPY_DST)?;
        let view = gpu.buffer(64, usage::UNIFORM | usage::COPY_DST)?;
        let globals = gpu.group(
            &global_layout,
            vec![whole(&world), whole(&view), repeat.clone()],
        );
        let post_numbers = gpu.buffer(16, usage::UNIFORM | usage::COPY_DST)?;

        // The post passes and the materials compile side by side.
        let post_shader = gpu.shader("post", POST);
        let step = |entry: &'static str, format: JsValue, blend: Option<JsValue>| {
            fullscreen(&post_pipelines, &post_shader, entry, format, blend)
        };
        let add = {
            let part = object(&[
                ("srcFactor", "constant".into()),
                ("dstFactor", "one".into()),
            ]);
            object(&[("color", part.clone()), ("alpha", part)])
        };
        let shaders: Vec<GpuShaderModule> = looks
            .iter()
            .map(|look| gpu.shader(look.name, &source(look)))
            .collect();
        let compile =
            futures::future::try_join_all(looks.iter().zip(&shaders).map(|(look, shader)| {
                gpu.pipeline(
                    look.name,
                    pipeline(
                        look.blend,
                        look.double_sided,
                        look.instanced,
                        shader,
                        &layout,
                        samples(aa),
                    ),
                )
            }));
        let (pipelines, bright, down, up, display, half) = futures::try_join!(
            compile,
            gpu.pipeline("bright", step("bright", LIGHT.into(), None)),
            gpu.pipeline("down", step("down", LIGHT.into(), None)),
            gpu.pipeline("up", step("up", LIGHT.into(), Some(add))),
            gpu.pipeline("display", step("display", gpu.format.clone(), None)),
            gpu.pipeline("half", step("half_size", "rgba8unorm".into(), None)),
        )?;

        let mut textures = HashMap::new();
        for (name, image) in &images {
            let half = Halver {
                pipeline: &half,
                layout: &post_layout,
                sampler: &smooth,
                numbers: &post_numbers,
            };
            textures.insert(*name, upload(&gpu, image, &half)?);
        }
        let blank = gpu
            .texture(&[
                ("size", list([1, 1])),
                ("format", "rgba8unorm".into()),
                ("usage", usage::TEXTURE_BINDING.into()),
            ])?
            .create_view()
            .map_err(|err| say(&err))?;
        let mut paints = Vec::new();
        for ((look, shader), pipeline) in looks.iter().zip(shaders).zip(pipelines) {
            let mut views = Vec::new();
            for slot in 0..2 {
                let view = match look.textures.get(slot) {
                    Some((_, name)) => textures
                        .get(name)
                        .ok_or_else(|| format!("there is no texture {name}"))?,
                    None => &blank,
                };
                views.push(view.into());
            }
            let mut pipelines = [None, None];
            pipelines[usize::from(samples(aa) > 1)] = Some(pipeline);
            paints.push(Paint {
                shader,
                textures: gpu.group(&texture_layout, views),
                blend: look.blend,
                double_sided: look.double_sided,
                instanced: look.instanced,
                pipelines,
            });
        }
        let draws = gpu.buffer(DRAW_BYTES, usage::UNIFORM | usage::COPY_DST)?;
        let instances = gpu.buffer(INSTANCE_BYTES as usize, usage::VERTEX | usage::COPY_DST)?;
        let timer = Timer::new(&gpu)?;
        Ok(Self {
            gpu,
            paints,
            order: order.to_vec(),
            meshes: Vec::new(),
            objects: Vec::new(),
            layout,
            globals,
            world,
            view,
            draw_layout,
            draws,
            draw_group: None,
            draw_data: Vec::new(),
            instances,
            instance_room: 1,
            instance_count: 0,
            post_layout,
            post_numbers,
            post: PostPipelines {
                bright,
                down,
                up,
                display,
            },
            settings,
            smooth,
            targets: None,
            samples: samples(aa),
            bloom: true,
            timer,
        })
    }

    // ── What there is ──

    pub fn mesh(&mut self, data: &MeshData) -> Result<MeshId, String> {
        let (mut low, mut high) = (Vec3::INFINITY, Vec3::NEG_INFINITY);
        for corner in &data.corners {
            let at = Vec3::new(corner[0], corner[1], corner[2]);
            low = low.min(at);
            high = high.max(at);
        }
        self.meshes.push(Mesh {
            corners: self.gpu.filled(&data.corners, usage::VERTEX)?,
            indices: self.gpu.filled(&data.indices, usage::INDEX)?,
            count: data.indices.len() as u32,
            middle: (low + high) * 0.5,
        });
        Ok(self.meshes.len() - 1)
    }

    pub fn object(&mut self, mesh: MeshId, look: usize, shown: bool) -> ObjectId {
        self.objects.push(Object {
            mesh,
            look,
            shown,
            model: Mat4::IDENTITY,
        });
        self.draw_data.resize(self.objects.len() * DRAW_FLOATS, 0.0);
        let id = self.objects.len() - 1;
        self.place(id, Mat4::IDENTITY);
        self.draw_group = None; // its buffer has to grow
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
    pub fn set_world(&self, words: &[u32]) {
        self.gpu.write(&self.world, words);
    }

    pub fn set_instances(&mut self, instances: &[Instance]) -> Result<(), String> {
        if instances.len() > self.instance_room {
            self.instance_room = instances.len().next_power_of_two();
            self.instances = self.gpu.buffer(
                self.instance_room * INSTANCE_BYTES as usize,
                usage::VERTEX | usage::COPY_DST,
            )?;
        }
        self.instance_count = instances.len() as u32;
        if !instances.is_empty() {
            self.gpu.write(&self.instances, instances);
        }
        Ok(())
    }

    pub fn set_bloom(&mut self, on: bool) {
        self.bloom = on;
        self.write_post();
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
        let slot = usize::from(samples(mode) > 1);
        self.paints
            .iter()
            .any(|paint| paint.pipelines[slot].is_none())
    }

    pub async fn set_anti_aliasing(&mut self, mode: AaMode) -> Result<(), String> {
        let count = samples(mode);
        let slot = usize::from(count > 1);
        if self.compiles(mode) {
            let compile = self.paints.iter().map(|p| {
                let descriptor = pipeline(
                    p.blend,
                    p.double_sided,
                    p.instanced,
                    &p.shader,
                    &self.layout,
                    count,
                );
                self.gpu.pipeline("of a material", descriptor)
            });
            let pipelines = futures::future::try_join_all(compile).await?;
            for (paint, pipeline) in self.paints.iter_mut().zip(pipelines) {
                paint.pipelines[slot] = Some(pipeline);
            }
        }
        self.samples = count;
        Ok(())
    }

    // ── A frame ──

    /// `view`: from the world to the screen. `eye`: where it is seen from.
    pub fn draw(&mut self, view: Mat4, eye: Vec3) -> Result<(), String> {
        self.fit()?;
        self.gpu.write(&self.view, &view.to_cols_array());
        if self.draw_group.is_none() {
            self.draws = self
                .gpu
                .buffer(self.draw_data.len() * 4, usage::UNIFORM | usage::COPY_DST)?;
            let one = object(&[
                ("buffer", (&self.draws).into()),
                ("size", (DRAW_BYTES as u32).into()),
            ]);
            self.draw_group = Some(self.gpu.group(&self.draw_layout, vec![one]));
        }
        self.gpu.write(&self.draws, &self.draw_data);

        let screen = self.gpu.screen()?;
        let encoder = self.gpu.device.create_command_encoder();
        if let Some(timer) = &mut self.timer {
            timer.begin();
        }
        let Some(targets) = &self.targets else {
            return Err("there is nothing to draw to".into());
        };
        let begin = |color: JsValue, depth: Option<JsValue>, times: Option<JsValue>| {
            let mut fields = vec![("colorAttachments", list([color]))];
            fields.extend(depth.map(|depth| ("depthStencilAttachment", depth)));
            fields.extend(times.map(|times| ("timestampWrites", times)));
            encoder
                .begin_render_pass(object(&fields).unchecked_ref())
                .map_err(|err| say(&err))
        };
        let times = |pass: usize, starts: bool, ends: bool| {
            self.timer
                .as_ref()
                .and_then(|timer| timer.writes(pass, starts, ends))
        };

        // The scene.
        let depth = object(&[
            ("view", (&targets.depth).into()),
            ("depthClearValue", 0.into()),
            ("depthLoadOp", "clear".into()),
            ("depthStoreOp", "discard".into()),
        ]);
        let color = match &targets.multisampled {
            Some(samples) => attachment(samples, Some(&targets.light), true),
            None => attachment(&targets.light, None, true),
        };
        let pass = begin(color, Some(depth), times(timing::SCENE, true, true))?;
        let scene = self.draw_scene(&pass, eye)?;
        pass.end();

        // Bloom: down the levels and up again.
        let mut bloom = (0, 0, 0);
        if self.bloom {
            let steps = targets.levels.len() * 2 - 1;
            let mut step = |pipeline: &GpuRenderPipeline, group, to, clear| {
                let i = bloom.0 as usize;
                let times = times(timing::BLOOM, i == 0, i + 1 == steps);
                let times = times.filter(|_| i == 0 || i + 1 == steps);
                let pass = begin(attachment(to, None, clear), None, times)?;
                pass.set_pipeline(pipeline);
                pass.set_bind_group(0, Some(group));
                let scatter = f64::from(self.settings.scatter);
                call(
                    &pass,
                    "setBlendConstant",
                    &[list([scatter, scatter, scatter, 1.0])],
                )?;
                pass.draw(3);
                pass.end();
                bloom = (bloom.0 + 1, bloom.1 + 1, bloom.2 + 1);
                Ok::<_, String>(())
            };
            for (i, level) in targets.levels.iter().enumerate() {
                let pipeline = if i == 0 {
                    &self.post.bright
                } else {
                    &self.post.down
                };
                step(pipeline, &targets.down[i], level, true)?;
            }
            for i in (0..targets.levels.len() - 1).rev() {
                step(&self.post.up, &targets.up[i], &targets.levels[i], false)?;
            }
        }

        let times = times(timing::DISPLAY, true, true);
        let pass = begin(attachment(&screen, None, true), None, times)?;
        pass.set_pipeline(&self.post.display);
        pass.set_bind_group(0, Some(&targets.display));
        pass.draw(3);
        pass.end();

        if let Some(timer) = &self.timer {
            timer.resolve(&encoder);
        }
        self.gpu.queue.submit(&[encoder.finish()]);
        timing::count([scene, bloom, (1, 1, 1)]);
        if let Some(timer) = &mut self.timer {
            timer.read(self.bloom);
        }
        Ok(())
    }

    fn draw_scene(
        &self,
        pass: &GpuRenderPassEncoder,
        eye: Vec3,
    ) -> Result<(u64, u64, u64), String> {
        let slot = usize::from(self.samples > 1);
        let away = |object: &Object| {
            let middle = self.meshes[object.mesh].middle;
            object.model.transform_point3(middle).distance_squared(eye)
        };
        let shown = |look: usize| {
            self.objects
                .iter()
                .enumerate()
                .filter(move |(_, object)| object.shown && object.look == look)
        };
        let mut list: Vec<(usize, &Object)> = Vec::new();
        for look in &self.order {
            let from = list.len();
            list.extend(shown(*look));
            list[from..].sort_by(|a, b| away(a.1).total_cmp(&away(b.1)));
        }
        let from = list.len();
        for (look, _) in self.paints.iter().enumerate().filter(|(_, p)| p.blend) {
            list.extend(shown(look));
        }
        list[from..].sort_by(|a, b| away(b.1).total_cmp(&away(a.1)));

        let Some(draws_of_all) = &self.draw_group else {
            return Ok((1, 0, 0)); // draw() has just made it
        };
        pass.set_bind_group(0, Some(&self.globals));
        let (mut look, mut mesh) = (usize::MAX, usize::MAX);
        let (mut draws, mut instances) = (0, 0);
        for (id, object) in list {
            let paint = &self.paints[object.look];
            if object.look != look {
                look = object.look;
                let Some(pipeline) = &paint.pipelines[slot] else {
                    continue;
                };
                pass.set_pipeline(pipeline);
                pass.set_bind_group(1, Some(&paint.textures));
                if paint.instanced {
                    pass.set_vertex_buffer(1, Some(&self.instances));
                }
            }
            let shape = &self.meshes[object.mesh];
            if object.mesh != mesh {
                mesh = object.mesh;
                pass.set_vertex_buffer(0, Some(&shape.corners));
                pass.set_index_buffer(&shape.indices, web_sys::GpuIndexFormat::Uint32);
            }
            let offset = list_of_one((id * DRAW_BYTES) as u32);
            call(
                pass,
                "setBindGroup",
                &[2.into(), draws_of_all.into(), offset],
            )?;
            let count = if paint.instanced {
                self.instance_count
            } else {
                1
            };
            if count > 0 {
                pass.draw_indexed_with_instance_count(shape.count, count);
                draws += 1;
                instances += u64::from(count);
            }
        }
        Ok((1, draws, instances))
    }

    /// Makes the pictures it draws to, when the canvas or the anti-aliasing is
    /// not what they were made for.
    fn fit(&mut self) -> Result<(), String> {
        let size = (self.gpu.canvas.width(), self.gpu.canvas.height());
        if let Some(targets) = &self.targets {
            if targets.size == size && targets.samples == self.samples {
                return Ok(());
            }
        }
        if let Some(old) = self.targets.take() {
            for texture in old.textures {
                texture.destroy();
            }
        }
        let gpu = &self.gpu;
        let mut textures = Vec::new();
        let mut make = |(w, h): (u32, u32), format: &str, samples: u32, levels: u32, read: bool| {
            let read = if read { usage::TEXTURE_BINDING } else { 0 };
            let texture = gpu.texture(&[
                ("size", list([w, h])),
                ("format", format.into()),
                ("sampleCount", samples.into()),
                ("mipLevelCount", levels.into()),
                ("usage", (usage::RENDER_ATTACHMENT | read).into()),
            ])?;
            textures.push(texture.clone());
            Ok::<_, String>(texture)
        };
        let whole_view = |texture: GpuTexture| texture.create_view().map_err(|err| say(&err));
        let light = whole_view(make(size, LIGHT, 1, 1, true)?)?;
        let multisampled = match self.samples {
            1 => None,
            samples => Some(whole_view(make(size, LIGHT, samples, 1, false)?)?),
        };
        let depth = whole_view(make(size, DEPTH, self.samples, 1, false)?)?;

        // Every level is its own texture: one can't be read and drawn to at once.
        let mut levels = Vec::new();
        let (mut w, mut h) = (size.0.div_ceil(2).max(1), size.1.div_ceil(2).max(1));
        let count = (32 - w.max(h).leading_zeros()).clamp(1, BLOOM_LEVELS);
        for _ in 0..count {
            levels.push(whole_view(make((w, h), LIGHT, 1, 1, true)?)?);
            (w, h) = (w.div_ceil(2).max(1), h.div_ceil(2).max(1));
        }
        let group = |source: &GpuTextureView, other: &GpuTextureView| {
            gpu.group(
                &self.post_layout,
                vec![
                    source.into(),
                    self.smooth.clone(),
                    whole(&self.post_numbers),
                    other.into(),
                ],
            )
        };
        // The second texture of `up` only says a size: what the level it draws
        // to was made from.
        let down = (0..levels.len())
            .map(|i| {
                let source = if i == 0 { &light } else { &levels[i - 1] };
                group(source, source)
            })
            .collect();
        let up = (0..levels.len() - 1)
            .map(|i| {
                let made_from = if i == 0 { &light } else { &levels[i - 1] };
                group(&levels[i + 1], made_from)
            })
            .collect();
        let display = group(&light, &levels[0]);
        self.targets = Some(Targets {
            size,
            samples: self.samples,
            textures,
            light,
            multisampled,
            depth,
            levels,
            down,
            up,
            display,
        });
        self.write_post();
        Ok(())
    }

    fn write_post(&self) {
        let levels = self.targets.as_ref().map_or(1, |t| t.levels.len());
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
        self.gpu.write(&self.post_numbers, &numbers);
    }
}

fn list_of_one(value: u32) -> JsValue {
    list([value])
}

fn whole(buffer: &GpuBuffer) -> JsValue {
    object(&[("buffer", buffer.into())])
}

/// A material's whole shader.
fn source(look: &Look) -> String {
    let mut code = String::from(SHELL);
    code.push_str(COMMON);
    for (slot, (name, _)) in look.textures.iter().enumerate() {
        // The see-through ones are flat: the browser's own filtering is right.
        let sample = if look.blend {
            format!("textureSample(bp_texture_{slot}, bp_sampler, uv)")
        } else {
            format!("textureSampleGrad(bp_texture_{slot}, bp_sampler, uv, bp_dx, bp_dy)")
        };
        code.push_str(&format!(
            "\nfn material_sample_{name}(m: MaterialData, uv: vec2<f32>) -> vec4<f32> {{\n    \
             return {sample};\n}}\n"
        ));
    }
    let output = if look.blend {
        "TransparentShadingOutput"
    } else {
        "OpaqueShadingOutput"
    };
    let light = match (look.blend, look.instanced) {
        (true, _) => "light.color",
        (false, true) => "vec4<f32>(light.color * pixel.color.rgb, 1.0)",
        (false, false) => "vec4<f32>(light.color, 1.0)",
    };
    code.push_str(&format!(
        "\nfn bp_shade(input: ShadingInput) -> {output} {{\n{}\n}}\n\
         @fragment\n\
         fn pixel(pixel: Pixel, @builtin(front_facing) front: bool) -> @location(0) vec4<f32> {{\n    \
         let light = bp_shade(bp_input(pixel, front));\n    return {light};\n}}\n",
        look.wgsl
    ));
    code
}

fn pipeline(
    blend: bool,
    double_sided: bool,
    instanced: bool,
    shader: &GpuShaderModule,
    layout: &JsValue,
    samples: u32,
) -> JsValue {
    let attributes = |first: u32, sizes: &[u32]| {
        let mut offset = 0;
        let made = sizes.iter().enumerate().map(|(i, size)| {
            let attribute = object(&[
                ("shaderLocation", (first + i as u32).into()),
                ("offset", offset.into()),
                ("format", format!("float32x{size}").into()),
            ]);
            offset += size * 4;
            attribute
        });
        list(made.collect::<Vec<_>>())
    };
    let mut buffers = vec![object(&[
        ("arrayStride", CORNER_BYTES.into()),
        ("attributes", attributes(0, &[3, 3, 2, 2, 4])),
    ])];
    if instanced {
        buffers.push(object(&[
            ("arrayStride", INSTANCE_BYTES.into()),
            ("stepMode", "instance".into()),
            ("attributes", attributes(5, &[4, 4, 4, 4])),
        ]));
    }
    let mut target = vec![("format", JsValue::from(LIGHT))];
    if blend {
        let over = object(&[
            ("srcFactor", "one".into()),
            ("dstFactor", "one-minus-src-alpha".into()),
        ]);
        target.push(("blend", object(&[("color", over.clone()), ("alpha", over)])));
    }
    object(&[
        ("layout", layout.clone()),
        (
            "vertex",
            object(&[
                ("module", shader.into()),
                (
                    "entryPoint",
                    if instanced {
                        "corner_of_many"
                    } else {
                        "corner"
                    }
                    .into(),
                ),
                ("buffers", list(buffers)),
            ]),
        ),
        (
            "fragment",
            object(&[
                ("module", shader.into()),
                ("entryPoint", "pixel".into()),
                ("targets", list([object(&target)])),
            ]),
        ),
        (
            "primitive",
            object(&[
                ("topology", "triangle-list".into()),
                (
                    "cullMode",
                    if double_sided { "none" } else { "back" }.into(),
                ),
            ]),
        ),
        (
            "depthStencil",
            object(&[
                ("format", DEPTH.into()),
                ("depthWriteEnabled", (!blend).into()),
                ("depthCompare", "greater".into()),
            ]),
        ),
        ("multisample", object(&[("count", samples.into())])),
    ])
}

/// A pipeline that fills its target.
fn fullscreen(
    layout: &JsValue,
    shader: &GpuShaderModule,
    entry: &str,
    format: JsValue,
    blend: Option<JsValue>,
) -> JsValue {
    let mut target = vec![("format", format)];
    target.extend(blend.map(|blend| ("blend", blend)));
    object(&[
        ("layout", layout.clone()),
        (
            "vertex",
            object(&[
                ("module", shader.into()),
                ("entryPoint", "everywhere".into()),
            ]),
        ),
        (
            "fragment",
            object(&[
                ("module", shader.into()),
                ("entryPoint", entry.into()),
                ("targets", list([object(&target)])),
            ]),
        ),
    ])
}

/// What it takes to make a texture's smaller sizes.
struct Halver<'a> {
    pipeline: &'a GpuRenderPipeline,
    layout: &'a GpuBindGroupLayout,
    sampler: &'a JsValue,
    numbers: &'a GpuBuffer,
}

fn upload(gpu: &Gpu, image: &ImageBitmap, half: &Halver<'_>) -> Result<GpuTextureView, String> {
    let (w, h) = (image.width(), image.height());
    let levels = 32 - w.max(h).leading_zeros();
    let texture = gpu.texture(&[
        ("size", list([w, h])),
        ("format", "rgba8unorm".into()),
        ("mipLevelCount", levels.into()),
        (
            "usage",
            (usage::TEXTURE_BINDING | usage::TEXTURE_COPY_DST | usage::RENDER_ATTACHMENT).into(),
        ),
    ])?;
    call(
        &gpu.queue,
        "copyExternalImageToTexture",
        &[
            object(&[("source", image.into())]),
            object(&[("texture", (&texture).into())]),
            list([w, h]),
        ],
    )?;
    let encoder = gpu.device.create_command_encoder();
    for mip in 1..levels {
        let source = level(&texture, mip - 1)?;
        let group = gpu.group(
            half.layout,
            vec![
                (&source).into(),
                half.sampler.clone(),
                whole(half.numbers),
                (&source).into(),
            ],
        );
        let target = level(&texture, mip)?;
        let descriptor = object(&[("colorAttachments", list([attachment(&target, None, true)]))]);
        let pass = encoder
            .begin_render_pass(descriptor.unchecked_ref())
            .map_err(|err| say(&err))?;
        pass.set_pipeline(half.pipeline);
        pass.set_bind_group(0, Some(&group));
        pass.draw(3);
        pass.end();
    }
    gpu.queue.submit(&[encoder.finish()]);
    texture.create_view().map_err(|err| say(&err))
}
