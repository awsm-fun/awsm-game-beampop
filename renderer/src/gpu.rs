//! The little that this renderer needs of WebGL2 around its drawing: the
//! context and what it can do, buffers, and programs that compile while the
//! page goes on.

use js_sys::{Array, Object, Reflect};
use wasm_bindgen::prelude::*;
use wasm_bindgen_futures::JsFuture;
use web_sys::{
    DedicatedWorkerGlobalScope, OffscreenCanvas, WebGl2RenderingContext as Gl, WebGlBuffer,
    WebGlProgram, WebGlShader,
};

/// `KHR_parallel_shader_compile`: whether a program is ready to be asked about.
const COMPLETION_STATUS: u32 = 0x91B1;
/// `EXT_texture_filter_anisotropic`.
const TEXTURE_MAX_ANISOTROPY: u32 = 0x84FE;
const MAX_TEXTURE_MAX_ANISOTROPY: u32 = 0x84FF;
/// `EXT_clip_control`.
const LOWER_LEFT: u32 = 0x8CA1;
const ZERO_TO_ONE: u32 = 0x935F;
/// `WEBGL_debug_renderer_info`.
const UNMASKED_RENDERER: u32 = 0x9246;

/// Where each uniform block of the shaders is bound.
pub const BLOCKS: [&str; 4] = ["World", "View", "Draw", "Post"];
pub const WORLD: u32 = 0;
pub const VIEW: u32 = 1;
pub const DRAW: u32 = 2;
pub const POST: u32 = 3;

/// A plain object.
pub fn object(fields: &[(&str, JsValue)]) -> JsValue {
    let object = Object::new();
    for (name, value) in fields {
        // Setting a property of a new object can't fail.
        let _ = Reflect::set(&object, &JsValue::from_str(name), value);
    }
    object.into()
}

pub fn list<T: Into<JsValue>>(items: impl IntoIterator<Item = T>) -> JsValue {
    items.into_iter().map(Into::into).collect::<Array>().into()
}

/// What went wrong, as the browser says it.
pub fn say(err: &JsValue) -> String {
    Reflect::get(err, &"message".into())
        .ok()
        .and_then(|message| message.as_string())
        .unwrap_or_else(|| format!("{err:?}"))
}

pub async fn wait<T: JsCast>(promise: js_sys::Promise) -> Result<T, String> {
    let value = JsFuture::from(promise).await.map_err(|err| say(&err))?;
    Ok(value.unchecked_into())
}

/// Calls a method by its name.
pub fn call(on: &JsValue, method: &str, args: &[JsValue]) -> Result<JsValue, String> {
    let function: js_sys::Function = Reflect::get(on, &JsValue::from_str(method))
        .map_err(|err| say(&err))?
        .dyn_into()
        .map_err(|_| format!("there is no {method}()"))?;
    function
        .apply(on, &args.iter().cloned().collect::<Array>())
        .map_err(|err| say(&err))
}

pub fn scope() -> DedicatedWorkerGlobalScope {
    js_sys::global().unchecked_into()
}

/// Lets everything else this thread has to do go first.
async fn pause(ms: i32) {
    let promise = js_sys::Promise::new(&mut |done, _| {
        // Without a timer it goes on at once.
        if scope()
            .set_timeout_with_callback_and_timeout_and_arguments_0(&done, ms)
            .is_err()
        {
            let _ = done.call0(&JsValue::NULL);
        }
    });
    let _ = JsFuture::from(promise).await;
}

fn number(gl: &Gl, name: u32) -> u32 {
    let value = gl.get_parameter(name).ok().and_then(|value| value.as_f64());
    value.unwrap_or(0.0) as u32
}

/// Turns an extension on, if there is one.
pub fn extension(gl: &Gl, name: &str) -> Option<Object> {
    gl.get_extension(name).ok().flatten()
}

/// Whether it can draw light that is brighter than white, in so many samples.
fn draws_light(gl: &Gl) -> bool {
    // Either is enough for 16-bit floats, and some phones have only the second.
    extension(gl, "EXT_color_buffer_float").is_some()
        || extension(gl, "EXT_color_buffer_half_float").is_some()
}
fn multisamples(gl: &Gl) -> bool {
    [Gl::RGBA16F, Gl::DEPTH_COMPONENT32F].iter().all(|format| {
        let counts = gl.get_internalformat_parameter(Gl::RENDERBUFFER, *format, Gl::SAMPLES);
        let counts = counts.ok().and_then(|c| c.dyn_into().ok());
        counts.is_some_and(|counts: js_sys::Int32Array| counts.to_vec().contains(&4))
    })
}

/// What the page wants to know before there is a canvas to draw to.
pub struct Probe {
    pub name: String,
    /// It draws on the processor.
    pub software: bool,
    pub largest: u32,
    /// Whether it has four samples a pixel.
    pub multisamples: bool,
}

/// Asks the small context that `web/worker.js` made, and lets it go. `None`:
/// this browser has no WebGL2.
pub fn probe() -> Option<Probe> {
    let gl: Gl = Reflect::get(&js_sys::global(), &"glProbe".into())
        .ok()?
        .dyn_into()
        .ok()?;
    let _ = Reflect::set(&js_sys::global(), &"glProbe".into(), &JsValue::NULL);
    // Firefox says it without the extension.
    let name = match extension(&gl, "WEBGL_debug_renderer_info") {
        Some(_) => UNMASKED_RENDERER,
        None => Gl::RENDERER,
    };
    let name = gl
        .get_parameter(name)
        .ok()
        .and_then(|name| name.as_string());
    let name = name.unwrap_or_default();
    let low = name.to_lowercase();
    let software = ["swiftshader", "llvmpipe", "software", "basic render"];
    let sides = gl.get_parameter(Gl::MAX_VIEWPORT_DIMS).ok();
    let sides = sides.and_then(|sides| sides.dyn_into::<js_sys::Int32Array>().ok());
    let sides = sides.map_or(0, |sides| sides.to_vec().into_iter().min().unwrap_or(0));
    let probe = Probe {
        software: software.iter().any(|word| low.contains(word)),
        name,
        largest: number(&gl, Gl::MAX_TEXTURE_SIZE)
            .min(number(&gl, Gl::MAX_RENDERBUFFER_SIZE))
            .min(sides as u32),
        multisamples: draws_light(&gl) && multisamples(&gl),
    };
    // Browsers allow only a few contexts at once.
    if let Some(end) = extension(&gl, "WEBGL_lose_context") {
        let _ = call(&end, "loseContext", &[]);
    }
    Some(probe)
}

/// The context and the canvas it draws to.
pub struct Gpu {
    pub gl: Gl,
    pub canvas: OffscreenCanvas,
    /// Whether it can time its passes.
    pub timing: bool,
    /// Whether it has four samples a pixel.
    pub multisamples: bool,
    /// Whether it says when a program is ready.
    parallel: bool,
    /// How finely it filters textures seen at a slant; 0: not at all.
    pub anisotropy: f32,
}

/// A program on its way.
pub struct Compiling {
    name: &'static str,
    program: WebGlProgram,
    shaders: [WebGlShader; 2],
    samplers: Vec<String>,
}

impl Gpu {
    pub fn new(canvas: OffscreenCanvas) -> Result<Self, String> {
        let options = object(&[
            ("alpha", false.into()),
            // The picture is drawn elsewhere, with its own depth and samples.
            ("antialias", false.into()),
            ("depth", false.into()),
            ("stencil", false.into()),
            ("powerPreference", "high-performance".into()),
        ]);
        let gl: Gl = canvas
            .get_context_with_context_options("webgl2", &options)
            .map_err(|err| say(&err))?
            .ok_or("WebGL2 is not available in this browser")?
            .unchecked_into();
        if !draws_light(&gl) {
            return Err(
                "this GPU can't draw to 16-bit float pictures in WebGL2 (EXT_color_buffer_float)"
                    .into(),
            );
        }
        // Depth from 0 to 1, as camera.rs makes it: reversed, it is finest far
        // away. Without this the same numbers only fill the upper half of the
        // depth there is. Nothing else changes, but it is no finer than usual.
        if let Some(clip) = extension(&gl, "EXT_clip_control") {
            call(
                &clip,
                "clipControlEXT",
                &[LOWER_LEFT.into(), ZERO_TO_ONE.into()],
            )?;
        }
        let anisotropy = match extension(&gl, "EXT_texture_filter_anisotropic") {
            Some(_) => number(&gl, MAX_TEXTURE_MAX_ANISOTROPY).min(8) as f32,
            None => 0.0,
        };
        Ok(Self {
            timing: extension(&gl, "EXT_disjoint_timer_query_webgl2").is_some(),
            parallel: extension(&gl, "KHR_parallel_shader_compile").is_some(),
            multisamples: multisamples(&gl),
            anisotropy,
            gl,
            canvas,
        })
    }

    /// Whether the browser took the context away. Nothing it is asked then
    /// means anything.
    pub fn lost(&self) -> bool {
        self.gl.is_context_lost()
    }

    pub fn buffer(&self) -> Result<WebGlBuffer, String> {
        self.gl
            .create_buffer()
            .ok_or_else(|| self.failed("a buffer"))
    }

    /// Replaces all of a buffer. Its old contents may still be in use by the
    /// frame before: the driver then finds it other memory.
    pub fn write<T: bytemuck::NoUninit>(&self, target: u32, buffer: &WebGlBuffer, data: &[T]) {
        self.gl.bind_buffer(target, Some(buffer));
        let bytes = bytemuck::cast_slice(data);
        self.gl
            .buffer_data_with_u8_array(target, bytes, Gl::DYNAMIC_DRAW);
    }

    /// A buffer that stays as it is.
    pub fn filled<T: bytemuck::NoUninit>(
        &self,
        target: u32,
        data: &[T],
    ) -> Result<WebGlBuffer, String> {
        let buffer = self.buffer()?;
        self.gl.bind_buffer(target, Some(&buffer));
        let bytes = bytemuck::cast_slice(data);
        self.gl
            .buffer_data_with_u8_array(target, bytes, Gl::STATIC_DRAW);
        Ok(buffer)
    }

    /// Filters a texture seen at a slant. It has to be bound.
    pub fn filter_slants(&self) {
        if self.anisotropy > 1.0 {
            self.gl
                .tex_parameterf(Gl::TEXTURE_2D, TEXTURE_MAX_ANISOTROPY, self.anisotropy);
        }
    }

    /// Starts to compile a program. Asking anything about it now would wait for
    /// the driver: see [`Gpu::finish`]. `samplers`: the names of its textures,
    /// in the order of their units.
    pub fn compile(
        &self,
        name: &'static str,
        vertex: &str,
        fragment: &str,
        samplers: Vec<String>,
    ) -> Result<Compiling, String> {
        let gl = &self.gl;
        let program = gl
            .create_program()
            .ok_or_else(|| self.failed("a program"))?;
        let shader = |kind: u32, code: &str| {
            let shader = gl
                .create_shader(kind)
                .ok_or_else(|| self.failed("a shader"))?;
            gl.shader_source(&shader, code);
            gl.compile_shader(&shader);
            gl.attach_shader(&program, &shader);
            Ok::<_, String>(shader)
        };
        let shaders = [
            shader(Gl::VERTEX_SHADER, vertex)?,
            shader(Gl::FRAGMENT_SHADER, fragment)?,
        ];
        gl.link_program(&program);
        Ok(Compiling {
            name,
            program,
            shaders,
            samplers,
        })
    }

    /// Waits for a program, and leaves the thread to others meanwhile.
    pub async fn finish(&self, compiling: Compiling) -> Result<WebGlProgram, String> {
        let gl = &self.gl;
        let Compiling {
            name,
            program,
            shaders,
            samplers,
        } = compiling;
        if self.parallel {
            while gl.get_program_parameter(&program, COMPLETION_STATUS) == JsValue::FALSE {
                pause(4).await;
            }
        } else {
            // The next question waits for the driver, whenever it is asked.
            pause(0).await;
        }
        if !gl
            .get_program_parameter(&program, Gl::LINK_STATUS)
            .is_truthy()
        {
            if self.lost() {
                return Err(self.failed("the shaders"));
            }
            let mut log = gl.get_program_info_log(&program).unwrap_or_default();
            for shader in &shaders {
                log += &gl.get_shader_info_log(shader).unwrap_or_default();
            }
            return Err(format!("the shader {name} did not compile: {log}"));
        }
        for shader in &shaders {
            gl.delete_shader(Some(shader));
        }
        for (binding, block) in BLOCKS.iter().enumerate() {
            let index = gl.get_uniform_block_index(&program, block);
            if index != Gl::INVALID_INDEX {
                gl.uniform_block_binding(&program, index, binding as u32);
            }
        }
        gl.use_program(Some(&program));
        for (unit, sampler) in samplers.iter().enumerate() {
            let place = gl.get_uniform_location(&program, sampler);
            gl.uniform1i(place.as_ref(), unit as i32);
        }
        Ok(program)
    }

    /// Waits until the GPU has done all it was asked for.
    pub async fn settle(&self) {
        let gl = &self.gl;
        let Some(fence) = gl.fence_sync(Gl::SYNC_GPU_COMMANDS_COMPLETE, 0) else {
            return;
        };
        gl.flush();
        while !self.lost() && gl.get_sync_parameter(&fence, Gl::SYNC_STATUS) == Gl::UNSIGNALED {
            pause(4).await;
        }
        gl.delete_sync(Some(&fence));
    }

    /// Reports what WebGL found wrong, once. This waits for the GPU's process,
    /// so a release build doesn't ask in every frame.
    pub fn complain(&self, during: &str) {
        thread_local!(static SAID: std::cell::Cell<bool> = const { std::cell::Cell::new(false) });
        let error = self.gl.get_error();
        if error != Gl::NO_ERROR && !self.lost() && !SAID.replace(true) {
            tracing::error!("GPU: WebGL error {error:#06x} {during}");
        }
    }

    pub fn failed(&self, what: &str) -> String {
        if self.lost() {
            "the browser took the WebGL context away".into()
        } else {
            format!("WebGL could not make {what}")
        }
    }
}
