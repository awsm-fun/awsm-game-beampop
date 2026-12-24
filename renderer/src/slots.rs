//! Pose slots: which scene node each slot of a snapshot moves.
//!
//! The app publishes a pose per slot per step. A slot means nothing until the
//! app sends `BIND`, naming the scene node that follows it. The stage and the
//! camera ask [`Slots::placement`] where a slot is.

use glam::{Quat, Vec3};

use crate::bridge::{Sample, Snapshot};
use crate::scene::Scene;

/// What the app says about one object at the moment being drawn.
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Placement {
    pub position: Vec3,
    pub rotation: Quat,
    /// Multiplies the authored scale. 0: the object is not there.
    pub size: f32,
    /// The game's own numbers, for the stage.
    pub params: Vec3,
}

impl Placement {
    fn blend(&self, to: &Self, alpha: f32) -> Self {
        Self {
            position: self.position.lerp(to.position, alpha),
            rotation: self.rotation.slerp(to.rotation, alpha),
            size: self.size + (to.size - self.size) * alpha,
            params: self.params.lerp(to.params, alpha),
        }
    }
}

pub struct Slots {
    /// One entry per pose slot of the attached bridge; `None` while the app
    /// has not bound the slot.
    entries: Vec<Option<Slot>>,
}

struct Slot {
    /// Index of the bound node in the scene.
    node: usize,
    /// Where the app last had it.
    written: Option<Placement>,
}

impl Slots {
    /// `capacity` slots, none bound.
    pub fn new(capacity: usize) -> Self {
        let mut entries = Vec::new();
        entries.resize_with(capacity, || None);
        Self { entries }
    }

    /// Where slot `index` was last drawn, once the app has moved it.
    pub fn placement(&self, index: usize) -> Option<Placement> {
        self.entries.get(index)?.as_ref()?.written
    }

    /// The same for the slot that moves scene node `node`.
    pub fn of_node(&self, node: usize) -> Option<Placement> {
        let mut slots = self.entries.iter().flatten();
        slots.find(|slot| slot.node == node)?.written
    }

    /// `BRIDGE_CMD_BIND`: the scene node named `node_hash` follows `slot`.
    pub fn bind(&mut self, scene: &Scene, slot: u32, node_hash: u32) {
        let Some(node) = scene.find(node_hash) else {
            tracing::warn!("BIND: no scene node has the name hash {node_hash:#010x}");
            return;
        };
        let index = slot as usize;
        if index >= self.entries.len() {
            tracing::warn!(
                "BIND: slot {slot} is out of range (the bridge has {} slots)",
                self.entries.len()
            );
            return;
        }
        // A node can only be in one place, so it can only follow one slot.
        for entry in &mut self.entries {
            if entry.as_ref().is_some_and(|bound| bound.node == node) {
                *entry = None;
            }
        }
        self.entries[index] = Some(Slot {
            node,
            written: None,
        });
    }

    /// Moves every bound node to where `sample` says it is.
    pub fn apply(&mut self, sample: &Sample<'_>) {
        for (index, entry) in self.entries.iter_mut().enumerate() {
            let Some(slot) = entry else {
                continue;
            };
            let older = placement_in(sample.older, index);
            let newer = placement_in(sample.newer, index);
            slot.written = match (older, newer) {
                // The normal case: somewhere between two consecutive steps.
                (Some((from, _)), Some((to, false))) => Some(from.blend(&to, sample.alpha)),
                // The next step is a teleport or has no pose for this slot:
                // stay at the older pose rather than sweep towards it.
                (Some((held, _)), _) => Some(held),
                // The slot came alive in the newer step: nothing to come from.
                (None, Some((arrived, _))) => Some(arrived),
                // Not active in either step. It stays where it is.
                (None, None) => continue,
            };
        }
    }
}

/// Where one snapshot puts slot `index`, and whether the pose is a teleport.
///
/// `None` when there is no snapshot, the slot is inactive in it, or the pose
/// is not usable (a non-finite position or a zero quaternion).
fn placement_in(snapshot: Option<Snapshot<'_>>, index: usize) -> Option<(Placement, bool)> {
    let pose = snapshot?.pose(index)?;
    let position = Vec3::from_array(pose.position);
    let rotation = Quat::from_array(pose.rotation);
    let length_squared = rotation.length_squared();
    let params = Vec3::from_array(pose.params);
    if !position.is_finite()
        || !length_squared.is_finite()
        || length_squared < 1e-12
        || !pose.scale.is_finite()
        || !params.is_finite()
    {
        return None;
    }
    let placement = Placement {
        position,
        rotation: rotation.normalize(),
        size: pose.scale,
        params,
    };
    Some((placement, pose.is_teleport()))
}
