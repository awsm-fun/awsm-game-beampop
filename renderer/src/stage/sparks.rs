//! Splinters that fly and fall. One mesh, many instances, moved here on the
//! CPU: a few hundred are cheap.

use awsm_renderer::instances::InstanceAttr;
use awsm_renderer::materials::MaterialKey;
use awsm_renderer::meshes::MeshKey;
use awsm_renderer::shadows::MeshShadowFlags;
use awsm_renderer::transforms::{Transform, TransformKey};
use awsm_renderer::AwsmRenderer;
use glam::{Quat, Vec3};

use super::shapes;

const SPLINTERS: usize = 360;
const GRAVITY: f32 = 9.0;

/// A handful of splinters.
pub struct Burst {
    pub at: Vec3,
    /// Added to every direction: where the lot is going.
    pub along: Vec3,
    pub count: usize,
    pub speed: f32,
    pub size: f32,
    pub ink: Vec3,
    pub life: f32,
}

#[derive(Clone, Copy)]
struct Splinter {
    at: Vec3,
    speed: Vec3,
    axis: Vec3,
    spin: f32,
    size: f32,
    ink: Vec3,
    age: f32,
    life: f32,
}

pub struct Sparks {
    mesh: MeshKey,
    transform: TransformKey,
    half: Vec3,
    splinters: Vec<Splinter>,
    next: usize,
    random: u32,
    transforms: Vec<Transform>,
    attrs: Vec<InstanceAttr>,
}

impl Sparks {
    pub fn build(
        renderer: &mut AwsmRenderer,
        paint: MaterialKey,
        half: Vec3,
    ) -> Result<Self, String> {
        let wrong = |err| format!("could not make the splinters: {err}");
        let transform = renderer.transforms.insert(Transform::IDENTITY, None);
        let mesh = renderer
            .add_raw_mesh(shapes::splinter(), transform, paint)
            .map_err(wrong)?;
        let _ = renderer.set_mesh_shadow_flags(
            mesh,
            MeshShadowFlags {
                cast: false,
                receive: false,
            },
        );
        let transforms = vec![nothing(); SPLINTERS];
        let attrs = vec![InstanceAttr::from_rgba_alpha_size([0.0; 4], 1.0, 1.0); SPLINTERS];
        renderer
            .enable_mesh_instancing_opaque(mesh, &transforms)
            .map_err(wrong)?;
        renderer
            .set_mesh_instance_attrs(transform, &attrs)
            .map_err(wrong)?;
        Ok(Self {
            mesh,
            transform,
            half,
            splinters: Vec::with_capacity(SPLINTERS),
            next: 0,
            random: 0x9e37_79b9,
            transforms,
            attrs,
        })
    }

    fn unit(&mut self) -> f32 {
        self.random ^= self.random << 13;
        self.random ^= self.random >> 17;
        self.random ^= self.random << 5;
        (self.random >> 8) as f32 / (1u32 << 24) as f32
    }
    fn signed(&mut self) -> f32 {
        self.unit() * 2.0 - 1.0
    }
    fn direction(&mut self) -> Vec3 {
        let y = self.signed();
        let turn = self.unit() * std::f32::consts::TAU;
        let ring = (1.0 - y * y).max(0.0).sqrt();
        Vec3::new(turn.cos() * ring, y, turn.sin() * ring)
    }

    pub fn burst(&mut self, burst: &Burst) {
        for _ in 0..burst.count {
            let way = self.direction();
            let splinter = Splinter {
                at: burst.at + way * 0.12,
                speed: (way + burst.along * 0.6) * burst.speed * (0.35 + 0.65 * self.unit()),
                axis: self.direction(),
                spin: self.signed() * 16.0,
                size: burst.size * (0.5 + self.unit()),
                ink: burst.ink,
                age: 0.0,
                life: burst.life * (0.5 + 0.5 * self.unit()),
            };
            if self.splinters.len() < SPLINTERS {
                self.splinters.push(splinter);
            } else {
                self.splinters[self.next] = splinter;
                self.next = (self.next + 1) % SPLINTERS;
            }
        }
    }

    pub fn update(&mut self, renderer: &mut AwsmRenderer, dt: f32) {
        for (i, s) in self.splinters.iter_mut().enumerate() {
            if s.age >= s.life {
                self.transforms[i] = nothing();
                continue;
            }
            s.age += dt;
            s.speed.y -= GRAVITY * dt;
            s.speed *= 1.0 - (1.4 * dt).min(0.5);
            s.at += s.speed * dt;
            // They stay in the box, and bounce on its floor.
            if s.at.y < 0.03 && s.speed.y < 0.0 {
                s.at.y = 0.03;
                s.speed *= Vec3::new(0.7, -0.45, 0.7);
                s.spin *= 0.5;
            }
            for a in [0, 2] {
                if s.at[a].abs() > self.half[a] {
                    s.at[a] = s.at[a].clamp(-self.half[a], self.half[a]);
                    s.speed[a] *= -0.5;
                }
            }
            let left = (1.0 - s.age / s.life).max(0.0);
            // Fast ones are drawn long, along their way.
            let pace = s.speed.length();
            let along = s.speed.normalize_or(Vec3::Y);
            let streak = (pace * 0.35).min(3.0);
            let turn = Quat::from_rotation_arc(Vec3::Y, along)
                * Quat::from_axis_angle(s.axis, s.spin * s.age * (1.0 - (pace / 6.0).min(1.0)));
            let size = s.size * left.sqrt();
            self.transforms[i] = Transform {
                translation: s.at,
                rotation: turn,
                scale: Vec3::new(size, size * (1.0 + streak), size).max(Vec3::splat(1e-4)),
            };
            let ink = s.ink.lerp(Vec3::ONE, (left - 0.8).max(0.0) * 2.0);
            self.attrs[i] = tint(ink * (0.35 + 0.65 * left));
        }
        // The counts never change, so neither can fail.
        let _ = renderer.set_mesh_instances(self.mesh, &self.transforms);
        let _ = renderer.set_mesh_instance_attrs(self.transform, &self.attrs);
    }
}

fn tint(ink: Vec3) -> InstanceAttr {
    InstanceAttr::from_rgba_alpha_size([ink.x, ink.y, ink.z, 1.0], 1.0, 1.0)
}

fn nothing() -> Transform {
    Transform {
        translation: Vec3::new(0.0, -50.0, 0.0),
        rotation: Quat::IDENTITY,
        scale: Vec3::splat(1e-4),
    }
}
