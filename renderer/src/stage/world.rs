//! The world block: this frame's state as the WGSL sees it.
//!
//! Every material reads these vec4s from one uniform buffer (`bp_world`). The
//! readers are the `bp_*` functions in `wgsl/common.wgsl`; the layout is here
//! and there, and nowhere else. Change them together.

use glam::{Quat, Vec3, Vec4};

pub const BALLS: usize = 32;
pub const RIPPLES: usize = 24;

const BALL: usize = 8;
const LOOK: usize = 40;
const SPIN: usize = 72;
const RIPPLE: usize = 104;
const RIPPLE_B: usize = 128;
const MODE: usize = RIPPLE_B + RIPPLES;
pub const VEC4S: usize = MODE + 1;

pub struct World {
    rows: Vec<Vec4>,
    words: Vec<u32>,
}

impl World {
    pub fn new() -> Self {
        let mut world = Self {
            rows: vec![Vec4::ZERO; VEC4S],
            words: vec![0; VEC4S * 4],
        };
        for i in 0..RIPPLES {
            world.no_ripple(i);
        }
        world
    }

    pub fn frame(&mut self, time: f32, danger: f32, overdrive: f32, power: f32) {
        self.rows[0] = Vec4::new(time, danger, overdrive, power);
    }

    /// The camera, and the angle one pixel covers.
    pub fn view(&mut self, eye: Vec3, pixel: f32) {
        self.rows[2].w = pixel;
        self.rows[5].w = eye.x;
        self.rows[6].w = eye.y;
        self.rows[7].w = eye.z;
    }

    pub fn pole(&mut self, foot: Vec3, hurt: f32, head: f32, state: f32, glow: f32) {
        self.rows[1] = foot.extend(hurt);
        self.rows[2] = Vec4::new(head, state, glow, self.rows[2].w);
    }

    /// `half`: half the width, the height and half the depth of the arena.
    pub fn arena(&mut self, half: Vec3, balls: usize) {
        self.rows[3] = half.extend(balls as f32);
    }

    /// `simple`: leave out what costs most and is missed least.
    pub fn mode(&mut self, simple: bool) {
        self.rows[MODE].x = f32::from(u8::from(simple));
    }

    /// A ring of light that runs outward from (`x`, `z`).
    pub fn sweep(&mut self, x: f32, z: f32, radius: f32, strength: f32) {
        self.rows[4] = Vec4::new(x, z, radius, strength);
    }

    pub fn colors(&mut self, main: Vec3, accent: Vec3, hot: Vec3) {
        self.rows[5] = main.extend(self.rows[5].w);
        self.rows[6] = accent.extend(self.rows[6].w);
        self.rows[7] = hot.extend(self.rows[7].w);
    }

    /// The `i`-th ball there is (not its slot: the shaders walk them from 0).
    pub fn ball(&mut self, i: usize, centre: Vec3, radius: f32, look: Vec4, spin: Quat) {
        self.rows[BALL + i] = centre.extend(radius);
        self.rows[LOOK + i] = look;
        self.rows[SPIN + i] = Vec4::from(spin);
    }

    /// `age` runs from 0 to 1. `plane`: see `bp_plane_uv` in common.wgsl.
    pub fn ripple(&mut self, i: usize, at: Vec3, age: f32, plane: f32, size: f32, kind: f32) {
        self.rows[RIPPLE + i] = at.extend(age);
        self.rows[RIPPLE_B + i] = Vec4::new(plane, size, kind, i as f32 * 0.37);
    }

    pub fn no_ripple(&mut self, i: usize) {
        self.rows[RIPPLE + i] = Vec4::new(0.0, 0.0, 0.0, 1.0);
        self.rows[RIPPLE_B + i] = Vec4::new(-9.0, 0.0, 0.0, 0.0);
    }

    pub fn words(&mut self) -> &[u32] {
        let (words, _) = self.words.as_chunks_mut::<4>();
        for (row, words) in self.rows.iter().zip(words) {
            *words = row.to_array().map(f32::to_bits);
        }
        &self.words
    }
}
