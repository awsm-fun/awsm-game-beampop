//! The stage: everything one sees of the game, except the page over it.
//!
//! The game (app/src/game/) says where things are, in pose slots, and sends an
//! effect when something happens. docs/design.md has both tables. The stage
//! makes the meshes when the scene has loaded, and every frame
//! turns those numbers into light:
//!
//! * [`world`]: this frame's state as one block of numbers, which every
//!   material reads;
//! * [`LOOKS`] and `glsl/`: the materials;
//! * [`shapes`]: the meshes;
//! * [`textures`]: the masks the materials read;
//! * [`sparks`]: the splinters.
//!
//! What lives only for a moment (rings in the glass, shells, splinters) lives
//! here and never goes back to the game.

mod shapes;
mod sparks;
pub mod textures;
mod world;

use glam::{Mat4, Quat, Vec3, Vec4};

use self::sparks::{Burst, Sparks};
use self::world::{World, BALLS, RIPPLES};
use crate::bridge::{bridge_hash, Fx};
use crate::draw::{Look, MeshData, Numbers, ObjectId, Renderer};
use crate::scene::Scene;
use crate::slots::Slots;

/// The pose slots, as docs/design.md has them. Balls are 0 to 31.
const SLOT_POLE: usize = 32;
const SLOT_STAGE: usize = 33;
/// How far the floor goes, each way from the middle.
const GROUND: f32 = 48.0;
const SLOT_CAMERA: usize = 34;

/// The camera's field of view, as scene.toml has it. Only used to know how
/// wide a pixel is.
const FOV_Y: f32 = 0.70;

/// The kinds of balls that are soap bubbles: Heart, Rush and Drag.
const BUBBLES: [u32; 3] = [3, 5, 6];
/// The colour of rings that belong to no ball (`bp_kind_color`).
const PLAIN: f32 = 9.0;

/// `GAME_FX_*` in app/src/game/game.h.
mod fx {
    pub const BOUNCE: u32 = 1;
    pub const POP: u32 = 2;
    pub const BLAST: u32 = 3;
    pub const HOLD: u32 = 4;
    pub const TURN: u32 = 5;
    pub const HURT: u32 = 6;
    pub const WAVE_START: u32 = 7;
    pub const WAVE_CLEAR: u32 = 8;
    pub const GAME_OVER: u32 = 9;
    pub const SPAWN: u32 = 10;
    pub const OVERDRIVE: u32 = 11;
    pub const HEAL: u32 = 12;
    pub const CLASH: u32 = 13;
}

pub const LOOKS: [Look; 11] = [
    Look {
        name: "ball",
        glsl: include_str!("glsl/ball.glsl"),
        blend: false,
        double_sided: false,
        instanced: false,
        textures: &[("skin", "skin")],
    },
    Look {
        name: "floor",
        glsl: include_str!("glsl/floor.glsl"),
        blend: false,
        double_sided: false,
        instanced: false,
        textures: &[("shape", "floor-shape"), ("wear", "floor-wear")],
    },
    Look {
        name: "solid",
        glsl: include_str!("glsl/solid.glsl"),
        blend: false,
        double_sided: false,
        instanced: false,
        textures: &[("metal", "metal"), ("signs", "signs")],
    },
    Look {
        name: "backdrop",
        glsl: include_str!("glsl/backdrop.glsl"),
        blend: false,
        double_sided: false,
        instanced: false,
        textures: &[],
    },
    Look {
        name: "spark",
        glsl: include_str!("glsl/spark.glsl"),
        blend: false,
        double_sided: false,
        instanced: true,
        textures: &[],
    },
    Look {
        name: "glass",
        glsl: include_str!("glsl/glass.glsl"),
        blend: true,
        double_sided: true,
        instanced: false,
        textures: &[("etch", "glass")],
    },
    Look {
        name: "beam",
        glsl: include_str!("glsl/beam.glsl"),
        blend: true,
        double_sided: false,
        instanced: false,
        textures: &[],
    },
    Look {
        name: "bubble",
        glsl: include_str!("glsl/bubble.glsl"),
        blend: true,
        double_sided: false,
        instanced: false,
        textures: &[],
    },
    Look {
        name: "burst",
        glsl: include_str!("glsl/burst.glsl"),
        blend: true,
        double_sided: false,
        instanced: false,
        textures: &[],
    },
    Look {
        name: "hall",
        glsl: include_str!("glsl/hall.glsl"),
        blend: false,
        double_sided: false,
        instanced: false,
        textures: &[("metal", "metal")],
    },
    Look {
        name: "neon",
        glsl: include_str!("glsl/neon.glsl"),
        blend: true,
        double_sided: false,
        instanced: false,
        textures: &[],
    },
];
const BALL: usize = 0;
const FLOOR: usize = 1;
const SOLID: usize = 2;
const BACKDROP: usize = 3;
const SPARK: usize = 4;
const GLASS: usize = 5;
const BEAM: usize = 6;
const BUBBLE: usize = 7;
const BURST: usize = 8;
const HALL: usize = 9;
const NEON: usize = 10;
/// The ones that hide what is behind them, small and near ones first: what is
/// hidden is never shaded.
pub const ORDER: [usize; 6] = [BALL, SOLID, SPARK, FLOOR, HALL, BACKDROP];

/// The pillars of the hall: how many, and how far from the middle.
const PILLARS: usize = 14;
const HALL_RADIUS: f32 = 44.0;

/// The colours of the frame, wave by wave: the frame itself, its second
/// colour, and the beam. The first is also the title's.
const THEMES: [[Vec3; 3]; 5] = [
    [
        Vec3::new(0.055, 0.060, 1.0),
        Vec3::new(0.42, 0.06, 1.0),
        Vec3::new(1.0, 0.10, 0.85),
    ],
    [
        Vec3::new(0.015, 0.13, 0.85),
        Vec3::new(0.05, 0.50, 1.0),
        Vec3::new(0.95, 0.10, 0.95),
    ],
    [
        Vec3::new(0.24, 0.04, 1.0),
        Vec3::new(0.85, 0.05, 0.90),
        Vec3::new(1.0, 0.12, 0.70),
    ],
    [
        Vec3::new(0.02, 0.36, 0.80),
        Vec3::new(0.35, 0.10, 1.0),
        Vec3::new(1.0, 0.10, 0.80),
    ],
    [
        Vec3::new(0.62, 0.012, 0.15),
        Vec3::new(0.50, 0.04, 1.0),
        Vec3::new(1.0, 0.16, 0.60),
    ],
];

/// Shells that can be seen at once. When all are in use the oldest goes.
const BURSTS: usize = 14;

/// One ball's meshes. A slot can hold any kind, so it has both; at most one
/// is shown.
struct BallView {
    solid: ObjectId,
    bubble: ObjectId,
    shown: Shown,
}

#[derive(Clone, Copy, PartialEq)]
enum Shown {
    Nothing,
    Solid,
    Bubble,
}

/// A shell: what it is and how far along.
struct Shell {
    object: ObjectId,
    live: Option<ShellLife>,
}

#[derive(Clone, Copy)]
struct ShellLife {
    /// Which look in `burst.glsl`.
    kind: f32,
    ink: Vec3,
    at: Vec3,
    from: f32,
    to: f32,
    age: f32,
    life: f32,
    seed: f32,
    /// It moves with the pole.
    on_pole: bool,
}

#[derive(Clone, Copy)]
struct Ripple {
    at: Vec3,
    plane: f32,
    size: f32,
    kind: f32,
    age: f32,
    life: f32,
}

/// A ring of light that crosses the arena.
#[derive(Clone, Copy)]
struct Sweep {
    from: Vec3,
    age: f32,
    speed: f32,
    strength: f32,
}

pub struct Stage {
    ground: ObjectId,
    sky: ObjectId,
    simple: bool,
    world: World,
    half: Vec3,
    time: f32,
    balls: Vec<BallView>,
    shells: Vec<Shell>,
    ripples: [Option<Ripple>; RIPPLES],
    next_ripple: usize,
    sweep: Option<Sweep>,
    sparks: Sparks,
    /// The foot, the rod and the trolley, with how high each sits on the pole.
    pole: [(ObjectId, f32); 3],
    carriage: ObjectId,
    bridge: ObjectId,
    /// Each with the direction it stands in.
    pillars: Vec<(ObjectId, Vec3)>,
    beam: ObjectId,
    pole_at: Vec3,
    /// The colours now. They drift towards the wave's.
    colors: [Vec3; 3],
    /// How brightly the beam burns; follows the game's state smoothly.
    glow: f32,
    /// How brightly the frame burns: it comes on at the start and dims when
    /// the game is over.
    power: f32,
    power_goal: f32,
}

impl Stage {
    /// Makes everything.
    pub fn build(renderer: &mut Renderer, scene: &Scene) -> Result<Self, String> {
        let arena = scene
            .find(bridge_hash("Arena"))
            .map(|i| scene.nodes()[i].place.scale)
            .ok_or("the scene has no node named Arena")?;
        let half = Vec3::new(arena.x * 0.5, arena.y, arena.z * 0.5);
        let mut world = World::new();
        world.arena(half, 0);

        let mut make = |mesh: MeshData, look: usize| {
            let mesh = renderer.mesh(&mesh)?;
            Ok::<_, String>(renderer.object(mesh, look, true))
        };
        // The room.
        let ground = make(shapes::ground(GROUND), FLOOR)?;
        let sky = make(shapes::sphere(48, 24, true), BACKDROP)?;
        // The box.
        make(shapes::corners(arena), SOLID)?;
        make(shapes::sleeves(arena), NEON)?;
        let corners = [(-1.0, -1.0), (1.0, -1.0), (1.0, 1.0), (-1.0, 1.0)]
            .map(|(x, z)| Vec3::new(x * half.x, 0.0, z * half.z));
        for i in 0..4 {
            make(
                shapes::pane(corners[i], corners[(i + 1) % 4], arena.y),
                GLASS,
            )?;
        }
        // The pole, and what it hangs from.
        let pole = [
            (make(shapes::foot(), SOLID)?, 0.0),
            (make(shapes::rod(arena.y), SOLID)?, 0.0),
            (make(shapes::trolley(), SOLID)?, arena.y),
        ];
        make(shapes::tracks(arena), SOLID)?;
        let bridge = make(shapes::bridge(arena), SOLID)?;
        let carriage = make(shapes::carriage(), SOLID)?;
        let beam = make(shapes::beam_space(), BEAM)?;
        make(shapes::splinter(), SPARK)?;

        renderer.place(sky, Mat4::from_scale(Vec3::splat(120.0)));
        let shape = renderer.mesh(&shapes::pillar())?;
        let pillars = (0..PILLARS).map(|i| {
            let turn = (i as f32 + 0.5) / PILLARS as f32 * std::f32::consts::TAU;
            let at = Vec3::new(turn.cos(), 0.0, turn.sin());
            // Their seams look at the arena.
            let facing = Quat::from_rotation_arc(Vec3::Z, -at);
            let pillar = renderer.object(shape, HALL, true);
            let place = Mat4::from_rotation_translation(facing, at * HALL_RADIUS);
            renderer.place(pillar, place);
            (pillar, at)
        });
        let pillars = pillars.collect();

        // The balls, with both looks for every slot, and the shells: hidden
        // until needed.
        let sphere = renderer.mesh(&shapes::sphere(64, 32, false))?;
        let balls = (0..BALLS).map(|_| BallView {
            solid: renderer.object(sphere, BALL, false),
            bubble: renderer.object(sphere, BUBBLE, false),
            shown: Shown::Nothing,
        });
        let balls = balls.collect();
        let shells = (0..BURSTS).map(|_| Shell {
            object: renderer.object(sphere, BURST, false),
            live: None,
        });
        let shells = shells.collect();
        // Something to warm up with.
        renderer.set_world(world.rows());

        Ok(Self {
            ground,
            sky,
            simple: false,
            world,
            half,
            time: 0.0,
            balls,
            shells,
            ripples: [None; RIPPLES],
            next_ripple: 0,
            sweep: None,
            sparks: Sparks::new(half),
            pole,
            carriage,
            bridge,
            pillars,
            beam,
            pole_at: Vec3::ZERO,
            colors: THEMES[0],
            glow: 0.0,
            power: 0.0,
            power_goal: 1.0,
        })
    }

    /// Something happened in the game (`BRIDGE_CMD_FX`).
    pub fn play(&mut self, event: &Fx) {
        let at = Vec3::from_array(event.position);
        let along = Vec3::from_array(event.direction);
        let size = event.size.clamp(0.0, 20.0);
        let ink = self.ink(event.variant);
        match event.kind {
            fx::BOUNCE => {
                // On the floor it stays small: the rings that say where a ball will
                // land are what matters there.
                let floor = along.y > 0.5;
                let (size, life) = if floor {
                    (size * 0.55, 0.7)
                } else {
                    (size, 1.4)
                };
                self.ripple(at, along, size, event.variant as f32, life);
                self.sparks.burst(&Burst {
                    at,
                    along: along * 1.2,
                    count: 4,
                    speed: 1.6,
                    size: 0.03,
                    ink: ink * 0.7,
                    life: 0.45,
                });
            }
            fx::POP => {
                self.shell(0.0, ink, at, size, size * 1.55, 0.55);
                self.sparks.burst(&Burst {
                    at,
                    along: along * 0.35 + Vec3::Y * 0.8,
                    count: 16 + (size * 26.0) as usize,
                    speed: 5.5,
                    size: 0.05 + size * 0.05,
                    ink,
                    life: 0.9,
                });
                self.sparks.burst(&Burst {
                    at,
                    along: Vec3::Y * 0.5,
                    count: 8,
                    speed: 9.0,
                    size: 0.035,
                    ink: Vec3::ONE,
                    life: 0.35,
                });
                self.ripple(
                    Vec3::new(at.x, 0.0, at.z),
                    Vec3::Y,
                    size * 1.3,
                    event.variant as f32,
                    1.1,
                );
            }
            fx::BLAST => {
                let fire = Vec3::new(1.0, 0.30, 0.03);
                self.shell(1.0, fire, at, 0.3, size, 0.62);
                self.shell(1.0, fire, at, 0.1, size * 0.6, 0.38);
                self.ripple(Vec3::new(at.x, 0.0, at.z), Vec3::Y, size * 0.62, 1.0, 1.3);
                self.start_sweep(at, 26.0, 1.0);
                self.sparks.burst(&Burst {
                    at,
                    along: Vec3::Y * 1.5,
                    count: 90,
                    speed: 11.0,
                    size: 0.09,
                    ink: fire,
                    life: 1.1,
                });
            }
            fx::HOLD => {
                // Taken: a ring on the floor and a flash. Let go: nothing to see but it going.
                if event.variant == 1 {
                    self.ripple(self.pole_at, Vec3::Y, 0.42, PLAIN, 0.55);
                    let ink = Vec3::new(0.4, 0.9, 1.0);
                    self.shell_on(true, 3.0, ink, Vec3::Y * at.y, 0.7, 1.15, 0.3);
                }
            }
            fx::TURN => self.sparks.burst(&Burst {
                at,
                along: along * 1.5,
                count: 6,
                speed: 3.0,
                size: 0.035,
                ink: self.colors[2],
                life: 0.4,
            }),
            fx::HURT => {
                let red = Vec3::new(1.0, 0.05, 0.12);
                self.shell(3.0, red, self.pole_at + Vec3::Y * at.y, 0.7, 2.4, 0.7);
                self.ripple(self.pole_at, Vec3::Y, 1.5, 4.0, 1.0);
                self.sparks.burst(&Burst {
                    at,
                    along,
                    count: 40,
                    speed: 7.0,
                    size: 0.06,
                    ink: red,
                    life: 0.8,
                });
            }
            fx::WAVE_START => {
                self.power_goal = 1.0;
                self.start_sweep(Vec3::ZERO, 24.0, 1.5);
            }
            fx::WAVE_CLEAR => {
                self.start_sweep(at, 24.0, 1.9);
                for i in 0..6 {
                    let turn = Quat::from_rotation_y(i as f32 * std::f32::consts::TAU / 6.0);
                    let hue = [self.colors[0], self.colors[1], Vec3::new(0.1, 0.8, 1.0)][i % 3];
                    self.sparks.burst(&Burst {
                        at: at + Vec3::Y * (self.half.y - 0.6),
                        along: turn * Vec3::X * 1.2 + Vec3::Y * 0.4,
                        count: 22,
                        speed: 7.0,
                        size: 0.07,
                        ink: hue + Vec3::splat(0.12),
                        life: 1.9,
                    });
                }
            }
            fx::GAME_OVER => {
                self.power_goal = 0.28;
                let red = Vec3::new(1.0, 0.05, 0.12);
                self.shell(1.0, red, at + Vec3::Y * 1.5, 0.3, 4.5, 1.1);
                self.start_sweep(at, 16.0, 1.4);
                self.sparks.burst(&Burst {
                    at: at + Vec3::Y * 2.0,
                    along: Vec3::Y,
                    count: 110,
                    speed: 9.0,
                    size: 0.08,
                    ink: red,
                    life: 1.7,
                });
            }
            fx::SPAWN => {
                self.shell(2.0, ink, at, size * 2.3, size * 1.02, 0.65);
                self.ripple(
                    Vec3::new(at.x, 0.0, at.z),
                    Vec3::Y,
                    size * 0.8,
                    event.variant as f32,
                    1.0,
                );
            }
            fx::OVERDRIVE => self.lift(at, Vec3::new(0.06, 1.0, 0.12)),
            fx::HEAL => self.lift(at, Vec3::new(1.0, 0.12, 0.5)),
            fx::CLASH => self.sparks.burst(&Burst {
                at,
                along: Vec3::ZERO,
                count: 7,
                speed: 3.0,
                size: 0.035,
                ink: Vec3::new(0.5, 0.7, 1.0),
                life: 0.35,
            }),
            other => tracing::warn!("the stage has no effect {other}"),
        }
    }

    /// Good news for the pole: light runs up it.
    fn lift(&mut self, at: Vec3, ink: Vec3) {
        self.ripple(at, Vec3::Y, 1.3, if ink.y > 0.5 { 2.0 } else { 3.0 }, 1.1);
        self.start_sweep(at, 20.0, 0.9);
        // Around the pole, and it stays there when the pole moves.
        self.shell_on(true, 3.0, ink, Vec3::Y * 1.2, 0.6, 2.0, 0.9);
        for i in 0..5 {
            self.sparks.burst(&Burst {
                at: at + Vec3::Y * (0.6 + i as f32 * 1.1),
                along: Vec3::Y * 2.0,
                count: 9,
                speed: 2.6,
                size: 0.05,
                ink,
                life: 1.1,
            });
        }
    }

    /// What a kind of ball bursts into.
    fn ink(&self, kind: u32) -> Vec3 {
        match kind {
            1 => Vec3::new(1.0, 0.30, 0.02),
            2 => Vec3::new(0.05, 1.0, 0.08),
            3 => Vec3::new(1.0, 0.16, 0.62),
            4 => Vec3::new(1.0, 0.06, 0.14),
            5 => Vec3::new(1.0, 0.75, 0.05),
            6 => Vec3::new(0.25, 0.55, 1.0),
            _ => self.colors[0].lerp(self.colors[1], 0.5) + Vec3::new(0.10, 0.25, 0.15),
        }
    }

    fn ripple(&mut self, at: Vec3, normal: Vec3, size: f32, kind: f32, life: f32) {
        let side = |v: f32, low: f32, high: f32| if v < 0.0 { low } else { high };
        let n = normal.abs();
        // Which side of the box: see bp_plane_uv in common.glsl. The normal
        // points into the arena, the side is where it was hit.
        let plane = if n.x > n.y && n.x > n.z {
            side(at.x, 0.0, 1.0)
        } else if n.y >= n.z {
            side(at.y - self.half.y * 0.5, 2.0, 3.0)
        } else {
            side(at.z, 4.0, 5.0)
        };
        self.ripples[self.next_ripple] = Some(Ripple {
            at,
            plane,
            size: size.max(0.1),
            kind,
            age: 0.0,
            life,
        });
        self.next_ripple = (self.next_ripple + 1) % RIPPLES;
    }

    fn shell(&mut self, kind: f32, ink: Vec3, at: Vec3, from: f32, to: f32, life: f32) {
        self.shell_on(false, kind, ink, at, from, to, life);
    }

    #[allow(clippy::too_many_arguments)]
    fn shell_on(
        &mut self,
        on_pole: bool,
        kind: f32,
        ink: Vec3,
        at: Vec3,
        from: f32,
        to: f32,
        life: f32,
    ) {
        // A free one, or the one nearest its end.
        let left = |shell: &Shell| shell.live.map_or(-1.0, |l| l.life - l.age);
        let Some(slot) = self
            .shells
            .iter_mut()
            .min_by(|a, b| left(a).total_cmp(&left(b)))
        else {
            return;
        };
        slot.live = Some(ShellLife {
            kind,
            ink,
            at,
            from,
            to,
            age: 0.0,
            life,
            seed: (self.time * 7.3).fract(),
            on_pole,
        });
    }

    fn start_sweep(&mut self, from: Vec3, speed: f32, strength: f32) {
        self.sweep = Some(Sweep {
            from,
            age: 0.0,
            speed,
            strength,
        });
    }

    /// Simple graphics, for slow devices: no bloom, fewer reflections, and the
    /// hall goes dark, because a pixel with nothing in it costs next to nothing.
    pub fn set_simple(&mut self, renderer: &mut Renderer, simple: bool) {
        self.simple = simple;
        self.world.mode(simple);
        renderer.set_bloom(!simple);
        renderer.show(self.sky, !simple);
        let size = if simple { self.half.x + 5.0 } else { GROUND };
        renderer.place(self.ground, Mat4::from_scale(Vec3::splat(size / GROUND)));
    }

    /// Shows this frame. After [`Slots::apply`].
    pub fn update(&mut self, renderer: &mut Renderer, slots: &Slots, dt: f32, height: f32) {
        // A tab that was hidden comes back with a long frame.
        let dt = dt.clamp(0.0, 0.1);
        self.time = (self.time + dt) % 3600.0;
        let ease = |rate: f32| 1.0 - (-rate * dt).exp();

        let stage = slots.placement(SLOT_STAGE).map_or(Vec3::ZERO, |s| s.params);
        let (danger, overdrive, theme) = (stage.x, stage.y, stage.z.max(0.0) as usize);
        let goal = THEMES[theme % THEMES.len()];
        for (color, goal) in self.colors.iter_mut().zip(goal) {
            *color = color.lerp(goal, ease(2.0));
        }
        self.power += (self.power_goal - self.power) * ease(1.8);
        let beat = 0.5 + 0.5 * (self.time * 7.0).sin();
        let power = self.power * (1.0 - danger * 0.25 * beat);
        let red = Vec3::new(1.0, 0.02, 0.10);
        self.world.frame(self.time, danger * beat, overdrive, power);
        self.world.colors(
            self.colors[0].lerp(red, danger * 0.45 * beat),
            self.colors[1],
            self.colors[2],
        );

        if let Some(camera) = slots.placement(SLOT_CAMERA) {
            let pixel = 2.0 * (FOV_Y * 0.5).tan() / height.max(1.0);
            self.world.view(camera.position, pixel);
            // From far out (a tall, narrow window) the viewer stands outside the
            // hall: what would be in the way isn't there.
            let from = Vec3::new(camera.position.x, 0.0, camera.position.z);
            let outside = from.length() > HALL_RADIUS - 6.0;
            for (pillar, at) in &self.pillars {
                let hidden = self.simple || (outside && at.dot(from.normalize_or_zero()) > 0.0);
                renderer.show(*pillar, !hidden);
            }
        }
        self.update_pole(renderer, slots, ease(26.0));
        self.update_balls(renderer, slots);
        self.update_ripples(dt);
        self.update_shells(renderer, dt);
        self.sparks.update(renderer, dt);
        renderer.set_world(self.world.rows());
    }

    fn update_pole(&mut self, renderer: &mut Renderer, slots: &Slots, quick: f32) {
        let (at, turn, params) = slots.placement(SLOT_POLE).map_or(
            (Vec3::ZERO, Quat::IDENTITY, Vec3::new(0.5, 0.0, 0.0)),
            |p| (p.position, p.rotation, p.params),
        );
        self.pole_at = at;
        let (head, state, hurt) = (params.x, params.y, params.z);
        // Always lit, and at its brightest in overdrive.
        let over = slots
            .placement(SLOT_STAGE)
            .map_or(0.0, |stage| stage.params.y);
        let lit = if over > 0.0 { 1.0 } else { 0.6 } * self.power;
        self.glow += (lit - self.glow) * quick;
        self.world.pole(at, hurt, head, state, self.glow);
        renderer.place(self.bridge, Mat4::from_translation(Vec3::X * at.x));
        let pole = Mat4::from_rotation_translation(turn, at);
        let up = |height: f32| pole * Mat4::from_translation(Vec3::Y * height);
        for (part, height) in self.pole {
            renderer.place(part, up(height));
        }
        renderer.place(self.carriage, up(head));
        let space = Vec3::new(0.95, self.half.y - 0.2, 0.95);
        renderer.place(self.beam, up(0.2) * Mat4::from_scale(space));
    }

    fn update_balls(&mut self, renderer: &mut Renderer, slots: &Slots) {
        let mut count = 0;
        for (i, view) in self.balls.iter_mut().enumerate() {
            let ball = slots.placement(i).filter(|p| p.size > 0.01);
            let shown = match ball {
                None => Shown::Nothing,
                Some(ball) if BUBBLES.contains(&(ball.params.x.round() as u32)) => Shown::Bubble,
                Some(_) => Shown::Solid,
            };
            if shown != view.shown {
                view.shown = shown;
                renderer.show(view.solid, shown == Shown::Solid);
                renderer.show(view.bubble, shown == Shown::Bubble);
            }
            let Some(ball) = ball else { continue };
            let formed = ball.params.z.clamp(0.0, 1.0);
            // It grows out of a point and overshoots a little.
            let grown = formed - 1.0;
            let grown = (1.0 + 2.4 * grown.powi(3) + 1.4 * grown.powi(2)).clamp(0.02, 1.2);
            let radius = Vec3::splat(ball.size * grown);
            let place = Mat4::from_scale_rotation_translation(radius, ball.rotation, ball.position);
            let seed = i as f32 * 1.7;
            let look = Vec4::new(ball.params.x.round(), ball.params.y, formed, seed);
            self.world
                .ball(count, ball.position, ball.size * grown, look, ball.rotation);
            if shown == Shown::Bubble {
                renderer.place(view.bubble, place);
                let numbers = Numbers {
                    kind: look.x,
                    seed,
                    formed,
                    ..Numbers::default()
                };
                renderer.numbers(view.bubble, &numbers);
            } else {
                renderer.place(view.solid, place);
            }
            count += 1;
        }
        self.world.arena(self.half, count);
    }

    fn update_ripples(&mut self, dt: f32) {
        for (i, slot) in self.ripples.iter_mut().enumerate() {
            let Some(ripple) = slot else { continue };
            ripple.age += dt / ripple.life;
            if ripple.age >= 1.0 {
                *slot = None;
                self.world.no_ripple(i);
                continue;
            }
            self.world.ripple(
                i,
                ripple.at,
                ripple.age,
                ripple.plane,
                ripple.size,
                ripple.kind,
            );
        }
        if let Some(sweep) = &mut self.sweep {
            sweep.age += dt;
            let radius = sweep.age * sweep.speed;
            let left = (1.0 - radius / 60.0).max(0.0);
            self.world
                .sweep(sweep.from.x, sweep.from.z, radius, sweep.strength * left);
            if left <= 0.0 {
                self.sweep = None;
            }
        }
    }

    fn update_shells(&mut self, renderer: &mut Renderer, dt: f32) {
        for shell in &mut self.shells {
            let Some(live) = &mut shell.live else {
                continue;
            };
            let first = live.age == 0.0;
            live.age += dt;
            let age = live.age / live.life;
            if age >= 1.0 {
                shell.live = None;
                renderer.show(shell.object, false);
                continue;
            }
            if first {
                renderer.show(shell.object, true);
            }
            let ease = 1.0 - (1.0 - age).powi(3);
            let radius = live.from + (live.to - live.from) * ease;
            let at = if live.on_pole {
                self.pole_at + live.at
            } else {
                live.at
            };
            let turn = Quat::from_rotation_y(live.seed * 6.0 + age);
            let place = Mat4::from_scale_rotation_translation(Vec3::splat(radius), turn, at);
            renderer.place(shell.object, place);
            let numbers = Numbers {
                ink: live.ink,
                kind: live.kind,
                age,
                seed: live.seed,
                formed: 1.0,
            };
            renderer.numbers(shell.object, &numbers);
        }
    }
}
