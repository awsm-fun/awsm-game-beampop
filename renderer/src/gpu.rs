//! The little that this renderer needs of WebGPU, without the ceremony.
//!
//! web-sys has a setter for every field of every descriptor. The browser takes
//! plain objects, so that is what this makes: `object(&[("size", …), …])`.

use js_sys::{Array, Object, Reflect};
use wasm_bindgen::prelude::*;
use wasm_bindgen_futures::JsFuture;
use web_sys::{
    DedicatedWorkerGlobalScope, GpuAdapter, GpuBindGroup, GpuBindGroupLayout, GpuBuffer,
    GpuCanvasContext, GpuDevice, GpuQueue, GpuRenderPipeline, GpuShaderModule, GpuTexture,
    GpuTextureView, OffscreenCanvas,
};

pub mod usage {
    pub const MAP_READ: u32 = 0x1;
    pub const COPY_SRC: u32 = 0x4;
    pub const COPY_DST: u32 = 0x8;
    pub const INDEX: u32 = 0x10;
    pub const VERTEX: u32 = 0x20;
    pub const UNIFORM: u32 = 0x40;
    pub const QUERY_RESOLVE: u32 = 0x200;

    pub const TEXTURE_COPY_DST: u32 = 0x2;
    pub const TEXTURE_BINDING: u32 = 0x4;
    pub const RENDER_ATTACHMENT: u32 = 0x10;

    pub const IN_VERTEX: u32 = 0x1;
    pub const IN_FRAGMENT: u32 = 0x2;
}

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

/// What went wrong, as the browser says it. The GPU's errors are not
/// JavaScript `Error`s, but they have a `message` too.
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

pub async fn adapter() -> Option<GpuAdapter> {
    let gpu: JsValue = Reflect::get(&scope().navigator(), &"gpu".into()).ok()?;
    if gpu.is_undefined() {
        return None;
    }
    let options = object(&[("powerPreference", "high-performance".into())]);
    let promise = call(&gpu, "requestAdapter", &[options]).ok()?;
    let adapter: JsValue = wait(promise.unchecked_into()).await.ok()?;
    adapter.dyn_into().ok()
}

/// The device and the canvas it draws to.
pub struct Gpu {
    pub device: GpuDevice,
    pub queue: GpuQueue,
    pub canvas: OffscreenCanvas,
    pub context: GpuCanvasContext,
    /// What the canvas wants its pixels to be.
    pub format: JsValue,
    /// Whether it can time its passes.
    pub timing: bool,
}

impl Gpu {
    pub async fn new(canvas: OffscreenCanvas) -> Result<Self, String> {
        let adapter = adapter()
            .await
            .ok_or("WebGPU is not available in this browser")?;
        let timing = adapter.features().has("timestamp-query");
        let features = if timing {
            vec!["timestamp-query"]
        } else {
            vec![]
        };
        // As large a canvas as there can be; the page asks the adapter how large
        // that is (render.rs). Everything else fits the limits all devices have.
        let limits = object(&[(
            "maxTextureDimension2D",
            adapter.limits().max_texture_dimension_2d().into(),
        )]);
        let descriptor = object(&[
            ("requiredFeatures", list(features)),
            ("requiredLimits", limits),
        ]);
        let promise = call(&adapter, "requestDevice", &[descriptor])?;
        let device: GpuDevice = wait(promise.unchecked_into()).await?;
        let context: GpuCanvasContext = canvas
            .get_context("webgpu")
            .map_err(|err| say(&err))?
            .ok_or("the canvas has no WebGPU context")?
            .unchecked_into();
        let gpu: JsValue =
            Reflect::get(&scope().navigator(), &"gpu".into()).map_err(|err| say(&err))?;
        let format = call(&gpu, "getPreferredCanvasFormat", &[])?;
        call(
            &context,
            "configure",
            &[object(&[
                ("device", device.clone().into()),
                ("format", format.clone()),
                ("alphaMode", "opaque".into()),
            ])],
        )?;
        Ok(Self {
            queue: device.queue(),
            device,
            canvas,
            context,
            format,
            timing,
        })
    }

    pub fn buffer(&self, size: usize, usage: u32) -> Result<GpuBuffer, String> {
        let size = size.next_multiple_of(4);
        let descriptor = object(&[("size", (size as f64).into()), ("usage", usage.into())]);
        self.device
            .create_buffer(descriptor.unchecked_ref())
            .map_err(|err| say(&err))
    }

    /// A buffer with something in it.
    pub fn filled<T: bytemuck::NoUninit>(
        &self,
        data: &[T],
        usage: u32,
    ) -> Result<GpuBuffer, String> {
        let buffer = self.buffer(std::mem::size_of_val(data), usage | usage::COPY_DST)?;
        self.write(&buffer, data);
        Ok(buffer)
    }

    pub fn write<T: bytemuck::NoUninit>(&self, buffer: &GpuBuffer, data: &[T]) {
        // Fails only for a range outside the buffer, and they are all made for
        // what goes into them.
        let _ =
            self.queue
                .write_buffer_with_u32_and_u8_slice(buffer, 0, bytemuck::cast_slice(data));
    }

    pub fn texture(&self, fields: &[(&str, JsValue)]) -> Result<GpuTexture, String> {
        self.device
            .create_texture(object(fields).unchecked_ref())
            .map_err(|err| say(&err))
    }

    pub fn shader(&self, name: &str, code: &str) -> GpuShaderModule {
        let descriptor = object(&[("label", name.into()), ("code", code.into())]);
        self.device.create_shader_module(descriptor.unchecked_ref())
    }

    pub fn group_layout(&self, entries: Vec<JsValue>) -> Result<GpuBindGroupLayout, String> {
        let descriptor = object(&[("entries", list(entries))]);
        self.device
            .create_bind_group_layout(descriptor.unchecked_ref())
            .map_err(|err| say(&err))
    }

    /// `resources` in the order of their bindings, from 0.
    pub fn group(&self, layout: &GpuBindGroupLayout, resources: Vec<JsValue>) -> GpuBindGroup {
        let entries = resources
            .into_iter()
            .enumerate()
            .map(|(i, resource)| object(&[("binding", (i as u32).into()), ("resource", resource)]));
        let descriptor = object(&[
            ("layout", layout.into()),
            ("entries", list(entries.collect::<Vec<_>>())),
        ]);
        self.device.create_bind_group(descriptor.unchecked_ref())
    }

    pub fn pipeline_layout(&self, groups: &[&GpuBindGroupLayout]) -> JsValue {
        let groups = groups.iter().map(|group| JsValue::from(*group));
        let descriptor = object(&[("bindGroupLayouts", list(groups))]);
        self.device
            .create_pipeline_layout(descriptor.unchecked_ref())
            .into()
    }

    /// Compiled beside everything else: the page doesn't stand still.
    pub async fn pipeline(
        &self,
        name: &str,
        descriptor: JsValue,
    ) -> Result<GpuRenderPipeline, String> {
        let promise = call(&self.device, "createRenderPipelineAsync", &[descriptor])?;
        wait(promise.unchecked_into())
            .await
            .map_err(|err| format!("the pipeline {name} did not compile: {err}"))
    }

    /// The picture that the browser shows next.
    pub fn screen(&self) -> Result<GpuTextureView, String> {
        let texture = self
            .context
            .get_current_texture()
            .map_err(|err| say(&err))?;
        texture.create_view().map_err(|err| say(&err))
    }
}

/// A view of one mip level.
pub fn level(texture: &GpuTexture, mip: u32) -> Result<GpuTextureView, String> {
    let descriptor = object(&[("baseMipLevel", mip.into()), ("mipLevelCount", 1.into())]);
    texture
        .create_view_with_descriptor(descriptor.unchecked_ref())
        .map_err(|err| say(&err))
}

/// One color attachment. `clear`: start from black, otherwise from what is there.
pub fn attachment(view: &GpuTextureView, resolve: Option<&GpuTextureView>, clear: bool) -> JsValue {
    let mut fields = vec![
        ("view", view.into()),
        ("loadOp", if clear { "clear" } else { "load" }.into()),
        // Only the resolved picture is needed: a phone never has to write the
        // samples to memory.
        (
            "storeOp",
            if resolve.is_some() {
                "discard"
            } else {
                "store"
            }
            .into(),
        ),
        ("clearValue", list([0.0, 0.0, 0.0, 1.0])),
    ];
    if let Some(resolve) = resolve {
        fields.push(("resolveTarget", resolve.into()));
    }
    object(&fields)
}
