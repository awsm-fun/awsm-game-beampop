//! The stage's materials: WGSL that ships in this module.
//!
//! They are registered from code, not from the scene, because they share a
//! library of functions (`wgsl/common.wgsl`), which the scene format can't
//! carry.

use std::hash::{Hash, Hasher};

use awsm_renderer::dynamic_materials::MaterialRegistration;
use awsm_renderer::materials::{Material, MaterialKey, MaterialTemporal};
use awsm_renderer::AwsmRenderer;
use awsm_renderer_materials::dynamic::{
    DynamicBufferBinding, DynamicMaterial, DynamicTextureBinding,
};
use awsm_renderer_materials::dynamic_layout::{
    BufferSlotRuntime, FieldType, MaterialLayout, TextureSlotRuntime, UniformFieldRuntime,
    UniformValue,
};
use awsm_renderer_materials::{
    FragmentInputs, MaterialAlphaMode, MaterialShaderId, ShaderIncludes,
};

use super::textures::{Textures, MIPS};

const COMMON: &str = include_str!("wgsl/common.wgsl");

/// A material to register: its name, its WGSL and what it needs.
pub struct Look {
    pub name: &'static str,
    pub wgsl: &'static str,
    pub blend: bool,
    pub double_sided: bool,
    pub uniforms: &'static [(&'static str, FieldType)],
    /// The name in the WGSL, and the file.
    pub textures: &'static [(&'static str, &'static str)],
}

/// A registered material.
pub struct Paint {
    shader: MaterialShaderId,
    alpha: MaterialAlphaMode,
    double_sided: bool,
    uniforms: Vec<UniformValue>,
    textures: Vec<Option<DynamicTextureBinding>>,
}

impl Paint {
    pub fn register(
        renderer: &mut AwsmRenderer,
        look: &Look,
        textures: &Textures,
        world: &[u32],
    ) -> Result<Self, String> {
        let alpha = if look.blend {
            MaterialAlphaMode::Blend
        } else {
            MaterialAlphaMode::Opaque
        };
        let layout = MaterialLayout {
            uniforms: look
                .uniforms
                .iter()
                .map(|(name, ty)| UniformFieldRuntime {
                    name: (*name).to_owned(),
                    ty: *ty,
                })
                .collect(),
            textures: look
                .textures
                .iter()
                .map(|(name, _)| TextureSlotRuntime {
                    name: (*name).to_owned(),
                    srgb: false,
                    mipmap_kind: MIPS,
                })
                .collect(),
            buffers: vec![BufferSlotRuntime {
                name: "world".to_owned(),
            }],
        };
        let uniforms: Vec<UniformValue> = look.uniforms.iter().map(|(_, ty)| zero(*ty)).collect();
        let shader = renderer
            .register_material(MaterialRegistration {
                name: format!("stage-{}", look.name),
                alpha_mode: alpha,
                double_sided: look.double_sided,
                layout_hash: hash(&format!("{layout:?}")),
                layout,
                wgsl_hash: hash(&(look.wgsl, COMMON, look.blend, look.double_sided)),
                wgsl_fragment: look.wgsl.to_owned(),
                buffer_defaults: vec![world.to_vec()],
                uniform_defaults: uniforms.clone(),
                shader_includes: ShaderIncludes::MATH
                    .union(ShaderIncludes::TEXTURES)
                    .union(ShaderIncludes::VERTEX_COLOR)
                    .union(ShaderIncludes::EXTRAS),
                fragment_inputs: FragmentInputs::NORMALS
                    .union(FragmentInputs::VIEW_DIR)
                    .union(FragmentInputs::UV)
                    .union(FragmentInputs::VERTEX_COLOR),
                alpha_wgsl: None,
                wgsl_vertex: None,
                wgsl_helpers: Some(COMMON.to_owned()),
            })
            .map_err(|err| format!("the material {} did not register: {err}", look.name))?;
        // Everything on the stage changes from frame to frame. Without this,
        // temporal anti-aliasing drags old reflections along.
        renderer
            .set_custom_material_temporal(shader, MaterialTemporal::Reactive)
            .map_err(|err| format!("the material {}: {err}", look.name))?;
        Ok(Self {
            shader,
            alpha,
            double_sided: look.double_sided,
            uniforms,
            textures: look
                .textures
                .iter()
                .map(|(_, file)| textures.get(file).cloned())
                .collect(),
        })
    }

    fn material(&self, values: Vec<UniformValue>, world: Option<&[u32]>) -> Material {
        Material::Custom(Box::new(DynamicMaterial {
            shader_id: self.shader,
            alpha_mode: self.alpha,
            double_sided: self.double_sided,
            uniform_overridden: vec![true; values.len()],
            values,
            textures: self.textures.clone(),
            buffers: vec![world.map(|words| DynamicBufferBinding::Words(words.to_vec()))],
        }))
    }

    /// A new instance, with its own uniforms.
    pub fn instance(&self, renderer: &mut AwsmRenderer) -> MaterialKey {
        let material = self.material(self.uniforms.clone(), None);
        renderer.materials.insert(
            material,
            &renderer.textures,
            &renderer.dynamic_materials,
            &renderer.extras_pool,
        )
    }

    /// Gives this frame's world block to every instance.
    pub fn set_world(&self, renderer: &mut AwsmRenderer, world: &[u32]) {
        renderer.upload_dynamic_material_buffers(&self.material(Vec::new(), Some(world)));
    }
}

/// Writes an instance's uniforms, in the order they were declared.
pub fn set_uniforms(renderer: &mut AwsmRenderer, key: MaterialKey, values: &[UniformValue]) {
    renderer.update_material(key, |material| {
        if let Material::Custom(custom) = material {
            custom.values.clear();
            custom.values.extend_from_slice(values);
        }
    });
}

fn zero(ty: FieldType) -> UniformValue {
    match ty {
        FieldType::Vec3 => UniformValue::Vec3([0.0; 3]),
        _ => UniformValue::F32(0.0),
    }
}

fn hash(value: &impl Hash) -> u64 {
    let mut hasher = std::collections::hash_map::DefaultHasher::new();
    value.hash(&mut hasher);
    hasher.finish()
}
