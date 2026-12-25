//! The stage's textures (`media/live/bundle/assets/textures/`, made by
//! `tools/textures.py`). Masks and heights, never colours, so none is sRGB.

use std::collections::HashMap;

use web_sys::{Blob, ImageBitmap};

use crate::gpu::{call, object, scope, wait};

pub type Images = HashMap<&'static str, ImageBitmap>;

const NAMES: [&str; 6] = [
    "floor-shape",
    "floor-wear",
    "metal",
    "skin",
    "glass",
    "signs",
];

/// Fetches and decodes all of them side by side. `base_url` ends in `/`.
pub async fn fetch(base_url: &str) -> Result<Images, String> {
    let images = NAMES.map(|name| async move {
        let url = format!("{base_url}bundle/assets/textures/{name}.webp");
        load(&url)
            .await
            .map(|image| (name, image))
            .map_err(|err| format!("could not load the texture {name}: {err}"))
    });
    let images = futures::future::try_join_all(images).await?;
    Ok(images.into_iter().collect())
}

async fn load(url: &str) -> Result<ImageBitmap, String> {
    use wasm_bindgen::JsCast;
    let response = gloo_net::http::Request::get(url)
        .send()
        .await
        .map_err(|err| err.to_string())?;
    if !response.ok() {
        return Err(format!("HTTP {}", response.status()));
    }
    let response = web_sys::Response::from(response);
    let blob = response.blob().map_err(|err| crate::gpu::say(&err))?;
    let blob: Blob = wait(blob.unchecked_into()).await?;
    let options = object(&[
        ("premultiplyAlpha", "none".into()),
        ("colorSpaceConversion", "none".into()),
    ]);
    let bitmap = call(&scope(), "createImageBitmap", &[blob.into(), options])?;
    wait(bitmap.unchecked_into()).await
}
