//! The stage's meshes, made from numbers when the scene loads: nothing to
//! download, and always exactly the size the game says.

use std::f32::consts::TAU;

use awsm_renderer::raw_mesh::RawMeshData;
use glam::Vec3;

/// Vertex colour of `solid.wgsl`: how much light, which colour, which part,
/// and the metal's finish.
pub type Paint = [f32; 4];

/// Polished, nearly a mirror.
pub const METAL: Paint = [0.0, 0.0, 0.0, 0.0];
/// Heavy plate: brushed, with seams, bolts and worn spots.
pub const PLATE: Paint = [0.0, 0.0, 0.0, 1.0];
/// Plate with painted warning stripes.
pub const STRIPES: Paint = [0.0, 0.0, 0.0, 2.0];
/// Polished, with a printed scale around it.
pub const PRINT: Paint = [0.0, 0.0, 0.0, 3.0];
pub const MAIN: f32 = 0.0;
pub const ACCENT: f32 = 1.0;
pub const HOT: f32 = 2.0;
pub const CYAN: f32 = 3.0;

pub fn tube(light: f32, color: f32) -> Paint {
    [light, color, 2.0, 0.0]
}
pub fn lamp(light: f32, color: f32) -> Paint {
    [light, color, 0.0, 0.0]
}
pub const SCREEN: Paint = [0.0, 0.0, 1.0, 0.0];
pub const CAP_TOP: Paint = [0.0, 3.0, 3.0, 0.0];

#[derive(Default)]
pub struct Shape {
    positions: Vec<[f32; 3]>,
    normals: Vec<[f32; 3]>,
    /// In metres, for textures. (Set 0: the renderer takes its filtering from
    /// how fast this one changes.)
    metres: Vec<[f32; 2]>,
    /// 0 to 1 across the part, for what is drawn on it.
    parts: Vec<[f32; 2]>,
    colors: Vec<[f32; 4]>,
    indices: Vec<u32>,
}

impl Shape {
    fn vertex(
        &mut self,
        position: Vec3,
        normal: Vec3,
        metres: [f32; 2],
        part: [f32; 2],
        paint: Paint,
    ) -> u32 {
        self.positions.push(position.to_array());
        self.normals.push(normal.normalize_or_zero().to_array());
        self.metres.push(metres);
        self.parts.push(part);
        self.colors.push(paint);
        self.positions.len() as u32 - 1
    }

    /// Four corners, counter-clockwise seen from where `normal` points.
    pub fn quad(&mut self, corners: [Vec3; 4], normal: Vec3, paint: Paint) {
        let uvs = [[0.0, 0.0], [1.0, 0.0], [1.0, 1.0], [0.0, 1.0]];
        let mut corners = corners;
        if (corners[1] - corners[0])
            .cross(corners[2] - corners[0])
            .dot(normal)
            < 0.0
        {
            corners.swap(1, 3);
        }
        let v: Vec<u32> = corners
            .iter()
            .zip(uvs)
            .map(|(corner, part)| {
                // Laid on from the side the face looks to.
                let n = normal.abs();
                let metres = if n.x >= n.y && n.x >= n.z {
                    [corner.z, corner.y]
                } else if n.y >= n.z {
                    [corner.x, corner.z]
                } else {
                    [corner.x, corner.y]
                };
                self.vertex(*corner, normal, metres, part, paint)
            })
            .collect();
        self.indices.extend([v[0], v[1], v[2], v[0], v[2], v[3]]);
    }

    /// A box with bevelled edges: the bevels are what catches the light.
    pub fn block(&mut self, centre: Vec3, half: Vec3, bevel: f32, paint: Paint) {
        let axes = [Vec3::X, Vec3::Y, Vec3::Z];
        let inner = half - Vec3::splat(bevel);
        for a in 0..3 {
            let (b, c) = ((a + 1) % 3, (a + 2) % 3);
            for s in [-1.0, 1.0] {
                let n = axes[a] * s;
                let (u, v) = (axes[b] * inner[b], axes[c] * inner[c]);
                let o = centre + axes[a] * half[a] * s;
                self.quad([o - u - v, o + u - v, o + u + v, o - u + v], n, paint);
                if bevel <= 0.0 {
                    continue;
                }
                // The bevel between this face and the next axis' face.
                for t in [-1.0, 1.0] {
                    let face = centre + axes[a] * half[a] * s + axes[b] * inner[b] * t;
                    let side = centre + axes[a] * inner[a] * s + axes[b] * half[b] * t;
                    let w = axes[c] * inner[c];
                    self.quad(
                        [face - w, side - w, side + w, face + w],
                        axes[a] * s + axes[b] * t,
                        paint,
                    );
                }
            }
        }
    }

    /// Turns a profile of (radius, height, paint) around the y axis, bottom
    /// up on the outside. Every segment is flat along the profile, so an edge
    /// is as hard as its angle: give it a small bevel. The paint of a segment
    /// is that of its first point.
    pub fn lathe(&mut self, profile: &[(f32, f32, Paint)], sides: u32) {
        for pair in profile.windows(2) {
            let ((r0, y0, paint), (r1, y1, _)) = (pair[0], pair[1]);
            let (dr, dy) = (r1 - r0, y1 - y0);
            if dr.abs() + dy.abs() < 1e-6 {
                continue;
            }
            let first = self.positions.len() as u32;
            // A whole number of metres around, so that textures close.
            let around = ((r0 + r1) * 0.5 * TAU).ceil();
            let up = |r: f32, y: f32| y + r;
            for i in 0..=sides {
                let u = i as f32 / sides as f32;
                let (sin, cos) = (u * TAU).sin_cos();
                let n = Vec3::new(cos * dy, -dr, sin * dy);
                self.vertex(
                    Vec3::new(cos * r0, y0, sin * r0),
                    n,
                    [u * around, up(r0, y0)],
                    [u, 0.0],
                    paint,
                );
                self.vertex(
                    Vec3::new(cos * r1, y1, sin * r1),
                    n,
                    [u * around, up(r1, y1)],
                    [u, 1.0],
                    paint,
                );
            }
            for i in 0..sides {
                let a = first + i * 2;
                self.indices.extend([a, a + 1, a + 3, a, a + 3, a + 2]);
            }
        }
    }

    pub fn raw(self) -> RawMeshData {
        RawMeshData {
            positions: self.positions,
            normals: Some(self.normals),
            uv_sets: vec![self.metres, self.parts],
            colors: Some(self.colors),
            indices: self.indices,
            ..RawMeshData::default()
        }
    }
}

/// A unit sphere. `inward`: seen from inside.
pub fn sphere(sides: u32, rings: u32, inward: bool) -> RawMeshData {
    let mut shape = Shape::default();
    let sign = if inward { -1.0 } else { 1.0 };
    for j in 0..=rings {
        let v = j as f32 / rings as f32;
        let (ring, y) = (v * TAU * 0.5).sin_cos();
        for i in 0..=sides {
            let u = i as f32 / sides as f32;
            let (sin, cos) = (u * TAU).sin_cos();
            let p = Vec3::new(cos * ring, y, sin * ring);
            shape.vertex(p, p * sign, [u * 2.0, v], [u, v], METAL);
        }
    }
    let row = sides + 1;
    for j in 0..rings {
        for i in 0..sides {
            let (a, b) = (j * row + i, (j + 1) * row + i);
            // The poles are points: no triangle there on that side.
            let mut push = |x, y, z| {
                if inward {
                    shape.indices.extend([x, y, z]);
                } else {
                    shape.indices.extend([x, z, y]);
                }
            };
            if j > 0 {
                push(a, b, a + 1);
            }
            if j + 1 < rings {
                push(a + 1, b, b + 1);
            }
        }
    }
    shape.raw()
}

/// A flat square on the floor, `half` metres each way.
pub fn ground(half: f32) -> RawMeshData {
    let mut shape = Shape::default();
    let (x, z) = (Vec3::X * half, Vec3::Z * half);
    shape.quad([-x - z, -x + z, x + z, x - z], Vec3::Y, METAL);
    shape.raw()
}

/// One pane between two corners of the floor, `height` high.
pub fn pane(from: Vec3, to: Vec3, height: f32) -> RawMeshData {
    let mut shape = Shape::default();
    let up = Vec3::Y * height;
    let outward = Vec3::new((from.x + to.x) * 0.5, 0.0, (from.z + to.z) * 0.5);
    shape.quad([from, to, to + up, from + up], outward, METAL);
    shape.raw()
}

/// A splinter: a long, thin diamond.
pub fn splinter() -> RawMeshData {
    let mut shape = Shape::default();
    let ring = [
        Vec3::new(0.22, 0.0, 0.0),
        Vec3::new(0.0, 0.0, 0.16),
        Vec3::new(-0.22, 0.0, 0.0),
        Vec3::new(0.0, 0.0, -0.16),
    ];
    for tip in [Vec3::Y, -Vec3::Y] {
        for i in 0..4 {
            let (a, b) = (ring[i], ring[(i + 1) % 4]);
            let normal = a + b + tip * 0.15;
            let flip = (b - a).cross(tip - a).dot(normal) < 0.0;
            let (a, b) = if flip { (b, a) } else { (a, b) };
            let v: Vec<u32> = [a, b, tip]
                .iter()
                .map(|p| shape.vertex(*p, normal, [0.0, 0.0], [0.0, 0.0], METAL))
                .collect();
            shape.indices.extend(v);
        }
    }
    shape.raw()
}

/// The space the neon along the twelve edges is drawn in.
pub fn sleeves(size: Vec3) -> RawMeshData {
    let mut shape = Shape::default();
    let half = Vec3::new(size.x * 0.5, size.y, size.z * 0.5);
    let wide = 0.17;
    // They stop short of the corners, so that no two lie in the same place.
    for y in [0.0, size.y] {
        for s in [-1.0, 1.0] {
            shape.block(
                Vec3::new(0.0, y, s * half.z),
                Vec3::new(half.x - wide, wide, wide),
                0.0,
                METAL,
            );
            shape.block(
                Vec3::new(s * half.x, y, 0.0),
                Vec3::new(wide, wide, half.z - wide),
                0.0,
                METAL,
            );
        }
    }
    for x in [-1.0, 1.0] {
        for z in [-1.0, 1.0] {
            shape.block(
                Vec3::new(x * half.x, size.y * 0.5, z * half.z),
                Vec3::new(wide, size.y * 0.5 - wide, wide),
                0.0,
                METAL,
            );
        }
    }
    shape.raw()
}

/// The dark brackets in the eight corners. `size`: width, height, depth.
pub fn corners(size: Vec3) -> RawMeshData {
    let mut shape = Shape::default();
    let half = Vec3::new(size.x * 0.5, size.y, size.z * 0.5);
    for x in [-1.0, 1.0] {
        for z in [-1.0, 1.0] {
            for y in [0.0, size.y] {
                corner(
                    &mut shape,
                    Vec3::new(x * half.x, y, z * half.z),
                    Vec3::new(-x, if y > 0.0 { -1.0 } else { 1.0 }, -z),
                );
            }
        }
    }
    shape.raw()
}

/// A bracket that holds a corner. `inward` points into the arena on each axis.
fn corner(shape: &mut Shape, at: Vec3, inward: Vec3) {
    let long = 0.34;
    let wide = 0.10;
    for a in 0..3 {
        let axis = [Vec3::X, Vec3::Y, Vec3::Z][a];
        let mut half = Vec3::splat(wide);
        half[a] = long * 0.5;
        let centre = at + axis * inward[a] * (long * 0.5 - wide);
        shape.block(centre, half, 0.022, METAL);
        // A hot line along each arm, and a lit end.
        let mut strip = Vec3::splat(wide + 0.006);
        strip[a] = long * 0.40;
        strip[(a + 1) % 3] = 0.016;
        shape.block(centre, strip, 0.004, tube(3.4, HOT));
        let mut end = Vec3::splat(wide * 0.62);
        end[a] = 0.012;
        shape.block(
            at + axis * inward[a] * (long - wide + 0.008),
            end,
            0.004,
            tube(3.6, ACCENT),
        );
    }
}

/// The pole's foot. Everything is around the origin.
pub fn foot() -> RawMeshData {
    let mut shape = Shape::default();
    shape.lathe(
        &[
            (0.50, 0.00, METAL),
            (0.56, 0.04, STRIPES),
            (0.56, 0.10, METAL),
            (0.53, 0.13, lamp(1.5, CYAN)),
            (0.53, 0.165, METAL),
            (0.56, 0.19, PLATE),
            (0.56, 0.25, METAL),
            (0.50, 0.31, METAL),
            (0.42, 0.33, lamp(1.3, ACCENT)),
            (0.39, 0.35, METAL),
            (0.34, 0.37, PLATE),
            (0.34, 0.44, METAL),
            (0.30, 0.48, METAL),
            (0.10, 0.48, METAL),
        ],
        64,
    );
    shape.raw()
}

/// The rod, from the foot to the cap.
pub fn rod(height: f32) -> RawMeshData {
    let mut shape = Shape::default();
    shape.lathe(&[(0.10, 0.3, METAL), (0.10, height - 0.3, METAL)], 32);
    // Two thin lines of light run along it.
    for s in [-1.0, 1.0] {
        shape.block(
            Vec3::new(s * 0.103, height * 0.5, 0.0),
            Vec3::new(0.010, height * 0.5 - 0.35, 0.014),
            0.002,
            tube(1.5, ACCENT),
        );
    }
    shape.raw()
}

/// What the pole hangs from: a clamp under the top of the box, a neck, and a
/// trolley above it that rides on the bridge. 0 is the top of the box.
pub fn trolley() -> RawMeshData {
    let mut shape = Shape::default();
    shape.lathe(
        &[
            (0.10, -0.52, METAL),
            (0.22, -0.50, METAL),
            (0.26, -0.45, lamp(1.7, HOT)),
            (0.26, -0.41, METAL),
            (0.40, -0.37, PLATE),
            (0.44, -0.32, METAL),
            (0.44, -0.24, lamp(1.7, CYAN)),
            (0.44, -0.20, METAL),
            (0.30, -0.14, PLATE),
            (0.24, -0.08, METAL),
            (0.24, 0.12, METAL),
            (0.42, 0.16, METAL),
            (0.58, 0.18, STRIPES),
            (0.58, 0.32, METAL),
            (0.56, 0.35, lamp(1.6, CYAN)),
            (0.56, 0.38, METAL),
            (0.60, 0.40, PLATE),
            (0.60, 0.48, METAL),
            (0.54, 0.54, METAL),
            (0.48, 0.54, CAP_TOP),
            (0.00, 0.54, METAL),
        ],
        64,
    );
    // The arms that hold on to the two girders.
    for x in [-1.0, 1.0] {
        for z in [-1.0, 1.0] {
            shape.block(
                Vec3::new(x * 0.62, 0.29, z * 0.34),
                Vec3::new(0.20, 0.09, 0.11),
                0.02,
                PLATE,
            );
            shape.block(
                Vec3::new(x * 0.62, 0.385, z * 0.34),
                Vec3::new(0.10, 0.008, 0.05),
                0.0,
                tube(2.4, HOT),
            );
        }
    }
    shape.raw()
}

/// The two tracks along the long upper edges. They never move.
pub fn tracks(size: Vec3) -> RawMeshData {
    let mut shape = Shape::default();
    for z in [-1.0, 1.0] {
        let at = z * (size.z * 0.5 + 0.02);
        shape.block(
            Vec3::new(0.0, size.y + 0.13, at),
            Vec3::new(size.x * 0.5 + 0.35, 0.055, 0.10),
            0.015,
            PLATE,
        );
        shape.block(
            Vec3::new(0.0, size.y + 0.205, at),
            Vec3::new(size.x * 0.5 + 0.30, 0.02, 0.03),
            0.006,
            METAL,
        );
        for x in [-1.0, 1.0] {
            // Buffers at the ends.
            shape.block(
                Vec3::new(x * (size.x * 0.5 + 0.30), size.y + 0.22, at),
                Vec3::new(0.09, 0.15, 0.16),
                0.025,
                STRIPES,
            );
        }
    }
    shape.raw()
}

/// The bridge: two girders across the box, on wheels that run on the tracks.
/// It goes where the pole goes along x. Around x = 0, z = 0.
pub fn bridge(size: Vec3) -> RawMeshData {
    let mut shape = Shape::default();
    let long = size.z * 0.5 + 0.10;
    let y = size.y + 0.30;
    for x in [-1.0, 1.0] {
        let at = x * 0.70;
        // An I-beam: two flanges and a web.
        for s in [-1.0, 1.0] {
            shape.block(
                Vec3::new(at, y + s * 0.095, 0.0),
                Vec3::new(0.085, 0.018, long),
                0.006,
                PLATE,
            );
        }
        shape.block(
            Vec3::new(at, y, 0.0),
            Vec3::new(0.022, 0.09, long),
            0.0,
            PLATE,
        );
        // A line of light on top: seen from above, it says where the pole is.
        shape.block(
            Vec3::new(at, y + 0.118, 0.0),
            Vec3::new(0.018, 0.006, long - 0.25),
            0.0,
            tube(1.9, CYAN),
        );
    }
    for z in [-1.0, 1.0] {
        let at = z * (size.z * 0.5 + 0.02);
        // The trucks, with a lamp on each.
        shape.block(
            Vec3::new(0.0, y + 0.02, at),
            Vec3::new(1.02, 0.13, 0.17),
            0.03,
            STRIPES,
        );
        for x in [-0.86, 0.86] {
            shape.block(
                Vec3::new(x, y + 0.165, at),
                Vec3::new(0.07, 0.02, 0.07),
                0.008,
                tube(3.0, HOT),
            );
        }
        // Struts between the girders.
        for i in 1..4 {
            let along = z * (0.9 + (size.z * 0.5 - 1.1) * i as f32 / 4.0 * 1.2);
            shape.block(
                Vec3::new(0.0, y - 0.05, along),
                Vec3::new(0.66, 0.022, 0.03),
                0.0,
                PLATE,
            );
        }
    }
    shape.raw()
}

/// One of the great pillars around the hall, its lit seam towards +z.
pub fn pillar() -> RawMeshData {
    let mut shape = Shape::default();
    let high = 15.0;
    for (x, w, d) in [(-1.55, 1.15, 1.5), (1.55, 1.15, 1.5)] {
        shape.block(Vec3::new(x, high, 0.0), Vec3::new(w, high, d), 0.18, PLATE);
    }
    shape.block(
        Vec3::new(0.0, high, -0.6),
        Vec3::new(0.5, high, 0.7),
        0.0,
        PLATE,
    );
    for y in [3.0, 9.5, 17.0, 25.0] {
        shape.block(
            Vec3::new(0.0, y, 0.1),
            Vec3::new(3.0, 0.35, 1.8),
            0.12,
            PLATE,
        );
    }
    shape.block(
        Vec3::new(0.0, high, 0.16),
        Vec3::new(0.10, high, 0.03),
        0.0,
        tube(1.0, MAIN),
    );
    shape.raw()
}

/// The carriage, 1.25 high: the hero. Its lower edge is at 0: that is where
/// the beam ends. The game stops it below the cap.
pub fn carriage() -> RawMeshData {
    let mut shape = Shape::default();
    shape.lathe(
        &[
            (0.12, 0.00, lamp(1.6, HOT)),
            (0.44, 0.00, METAL),
            (0.55, 0.03, PLATE),
            (0.60, 0.08, PLATE),
            (0.60, 0.13, lamp(2.0, CYAN)),
            (0.60, 0.18, METAL),
            (0.57, 0.21, METAL),
            (0.53, 0.23, SCREEN),
            (0.53, 1.02, METAL),
            (0.57, 1.04, METAL),
            (0.60, 1.07, lamp(2.0, CYAN)),
            (0.60, 1.12, PLATE),
            (0.60, 1.17, METAL),
            (0.55, 1.22, PRINT),
            (0.44, 1.25, METAL),
            (0.40, 1.25, lamp(1.4, CYAN)),
            (0.34, 1.25, METAL),
            (0.10, 1.25, METAL),
        ],
        80,
    );
    shape.raw()
}

/// The space the beam is drawn in: radius 1, height 1.
pub fn beam_space() -> RawMeshData {
    let mut shape = Shape::default();
    shape.lathe(
        &[
            (0.0, 0.0, METAL),
            (1.0, 0.0, METAL),
            (1.0, 1.0, METAL),
            (0.0, 1.0, METAL),
        ],
        40,
    );
    shape.raw()
}
