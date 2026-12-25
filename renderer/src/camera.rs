//! The view, from the scene's camera node: where the scene puts it, or where
//! the app has moved it.

use glam::{Mat4, Vec3};

use crate::scene::{Place, Scene};
use crate::slots::Slots;

/// From the world to the screen, and where the eye is. `aspect`: width by
/// height. Depth is reversed, with no far end: 1 at the near plane, 0 at
/// infinity.
pub fn view(scene: &Scene, slots: &Slots, aspect: f32) -> (Mat4, Vec3) {
    let lens = &scene.lens;
    let place = slots
        .of_node(lens.node)
        .map_or(scene.nodes()[lens.node].place, |at| Place {
            translation: at.position,
            rotation: at.rotation,
            scale: Vec3::ONE,
        });
    let world = Mat4::from_rotation_translation(place.rotation, place.translation);
    let project = Mat4::perspective_infinite_reverse_rh(lens.fov_y, aspect.max(0.01), lens.near);
    (project * world.inverse(), place.translation)
}
