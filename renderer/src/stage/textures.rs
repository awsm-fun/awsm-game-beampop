//! The stage's textures (`media/live/bundle/assets/textures/`, made by
//! `tools/textures.py`). Masks and heights, never colours, so none is sRGB.

use std::collections::HashMap;

use awsm_renderer::core::image::{
    bitmap, ColorSpaceConversion, ImageBitmapOptions, ImageData, PremultiplyAlpha,
};
use awsm_renderer::core::sampler::{AddressMode, FilterMode, MipmapFilterMode};
use awsm_renderer::core::texture::mipmap::MipmapTextureKind;
use awsm_renderer::core::texture::texture_pool::TextureColorInfo;
use awsm_renderer::textures::SamplerCacheKey;
use awsm_renderer::AwsmRenderer;
use awsm_renderer_materials::dynamic::DynamicTextureBinding;

pub type Textures = HashMap<&'static str, DynamicTextureBinding>;

/// How the smaller sizes of every texture are made: plain averages.
pub const MIPS: MipmapTextureKind = MipmapTextureKind::Occlusion;

const NAMES: [&str; 6] = [
    "floor-shape",
    "floor-wear",
    "metal",
    "skin",
    "glass",
    "signs",
];

/// Downloaded and decoded, not yet given to the renderer.
pub struct Images(Vec<(&'static str, Result<web_sys::ImageBitmap, String>)>);

fn options() -> ImageBitmapOptions {
    ImageBitmapOptions::new()
        .with_premultiply_alpha(PremultiplyAlpha::None)
        .with_color_space_conversion(ColorSpaceConversion::None)
}

/// Fetches and decodes all of them side by side. `base_url` ends in `/`.
pub async fn fetch(base_url: &str) -> Images {
    let images = futures::future::join_all(NAMES.map(|name| {
        let url = format!("{base_url}bundle/assets/textures/{name}.webp");
        async move {
            let image = bitmap::load(url, Some(options())).await;
            (name, image.map_err(|err| err.to_string()))
        }
    }));
    Images(images.await)
}

pub fn add(renderer: &mut AwsmRenderer, images: Images) -> Result<Textures, String> {
    let sampler = SamplerCacheKey {
        address_mode_u: Some(AddressMode::Repeat),
        address_mode_v: Some(AddressMode::Repeat),
        address_mode_w: Some(AddressMode::Repeat),
        mag_filter: Some(FilterMode::Linear),
        min_filter: Some(FilterMode::Linear),
        mipmap_filter: Some(MipmapFilterMode::Linear),
        max_anisotropy: Some(8),
        ..Default::default()
    };
    let sampler = renderer
        .textures
        .get_sampler_key(&renderer.gpu, sampler)
        .map_err(|err| format!("could not make a sampler: {err}"))?;
    renderer.textures.ensure_sampler_in_pool(sampler);

    let mut textures = Textures::new();
    for (name, image) in images.0 {
        let image = image.map_err(|err| format!("could not load the texture {name}: {err}"))?;
        let data = ImageData::Bitmap {
            image,
            options: Some(options()),
        };
        let format = data.format();
        let color = TextureColorInfo {
            mipmap_kind: MIPS,
            srgb_to_linear: false,
            premultiplied_alpha: None,
        };
        let texture = renderer
            .textures
            .add_image(data, format, sampler, color)
            .map_err(|err| format!("could not use the texture {name}: {err}"))?;
        textures.insert(name, DynamicTextureBinding::Pooled { texture, sampler });
    }
    Ok(textures)
}
