//! Messages from the renderer to the page.
//!
//! They are all rare (loading progress, milestones, failures); what happens
//! every frame goes through the bridge block. The Settings messages
//! (`settings-options`, `aa-compile-*`) and the stats report (`stats`, about
//! once a second) are awsm-renderer-kit's, posted with [`post_kit`].

use awsm_renderer_kit_web::message::to_js;
use serde::Serialize;
use wasm_bindgen::prelude::*;

#[wasm_bindgen]
extern "C" {
    /// The page's ear, a global function (dom/runtime/renderer.js). It passes
    /// the message on once this module has returned, never during the call.
    #[wasm_bindgen(js_name = rendererSays)]
    fn says(message: &JsValue);
}

/// `{type: 'progress', message}`: a line for the page's loading overlay.
pub fn post_progress(message: &str) {
    post("progress", &[("message", message.into())]);
}

/// `{type: 'ready'}`: the scene is on screen (after start-up).
pub fn post_ready() {
    post("ready", &[]);
}

/// `{type: 'gpu-lost', reason}`: the WebGL context is gone (`reason` is what the
/// browser says, if anything). The renderer has stopped drawing; only a page reload brings it
/// back.
pub fn post_gpu_lost(reason: &str) {
    post("gpu-lost", &[("reason", reason.into())]);
}

/// `{type: 'error', message}`: something failed. Also logged to the console,
/// so the failure is visible even if the page does not show it.
pub fn post_error(message: &str) {
    web_sys::console::error_1(&JsValue::from_str(message));
    post("error", &[("message", message.into())]);
}

fn post(kind: &str, fields: &[(&str, JsValue)]) {
    let data = js_sys::Object::new();
    // Setting a plain property on a fresh object cannot fail.
    let _ = js_sys::Reflect::set(&data, &JsValue::from_str("type"), &JsValue::from_str(kind));
    for (name, value) in fields {
        let _ = js_sys::Reflect::set(&data, &JsValue::from_str(name), value);
    }
    says(&data);
}

/// One of the kit's messages. (Its own `post_to_page` only works in a worker.)
pub fn post_kit<T: Serialize>(message: &T) {
    match to_js(message) {
        Ok(message) => says(&message),
        Err(err) => post_error(&format!("a message to the page did not serialize: {err}")),
    }
}
