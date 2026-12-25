//! The scene: `media/live/bundle/scene.toml`, read as far as this game goes.
//!
//! It holds the arena's size, the camera, the bloom, and an empty node for
//! everything the game moves. The stage makes the rest.

use std::collections::HashMap;

use glam::{Quat, Vec3};
use serde::Deserialize;

use crate::bridge::bridge_hash;
use crate::early;

#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Place {
    pub translation: Vec3,
    pub rotation: Quat,
    pub scale: Vec3,
}

pub struct Node {
    pub name_hash: u32,
    pub place: Place,
}

#[derive(Clone, Copy)]
pub struct Lens {
    /// The node it belongs to.
    pub node: usize,
    pub fov_y: f32,
    pub near: f32,
}

/// What happens to the picture after it is drawn.
#[derive(Clone, Copy)]
pub struct Post {
    pub exposure: f32,
    pub threshold: f32,
    pub knee: f32,
    pub intensity: f32,
    pub scatter: f32,
}

pub struct Scene {
    nodes: Vec<Node>,
    by_name: HashMap<u32, usize>,
    pub lens: Lens,
    pub post: Post,
}

// ── The file ──

#[derive(Deserialize)]
struct File {
    post_process: FilePost,
    nodes: Vec<FileNode>,
}

#[derive(Deserialize)]
struct FilePost {
    #[serde(default)]
    exposure: f32,
    bloom_threshold: f32,
    bloom_knee: f32,
    bloom_intensity: f32,
    bloom_scatter: f32,
}

#[derive(Deserialize)]
struct FileNode {
    name: String,
    transform: Option<FileTransform>,
    kind: FileKind,
}

#[derive(Deserialize)]
struct FileTransform {
    translation: [f32; 3],
    rotation: [f32; 4],
    scale: [f32; 3],
}

#[derive(Deserialize)]
#[serde(rename_all = "snake_case")]
enum FileKind {
    Group,
    Camera(FileCamera),
}

#[derive(Deserialize)]
struct FileCamera {
    projection: FileProjection,
    near: f32,
}

#[derive(Deserialize)]
#[serde(rename_all = "snake_case")]
enum FileProjection {
    Perspective { fov_y_rad: f32 },
}

impl Scene {
    pub fn parse(text: &str) -> Result<Self, String> {
        let file: File = toml::from_str(text).map_err(|err| format!("scene.toml: {err}"))?;
        let mut nodes = Vec::new();
        let mut by_name = HashMap::new();
        let mut lens = None;
        for node in file.nodes {
            let place = node.transform.map_or(
                Place {
                    translation: Vec3::ZERO,
                    rotation: Quat::IDENTITY,
                    scale: Vec3::ONE,
                },
                |t| Place {
                    translation: t.translation.into(),
                    rotation: Quat::from_array(t.rotation).normalize(),
                    scale: t.scale.into(),
                },
            );
            if let FileKind::Camera(camera) = node.kind {
                let FileProjection::Perspective { fov_y_rad } = camera.projection;
                lens = Some(Lens {
                    node: nodes.len(),
                    fov_y: fov_y_rad,
                    near: camera.near,
                });
            }
            let name_hash = bridge_hash(&node.name);
            by_name.entry(name_hash).or_insert(nodes.len());
            nodes.push(Node { name_hash, place });
        }
        Ok(Self {
            nodes,
            by_name,
            lens: lens.ok_or("scene.toml has no camera")?,
            post: Post {
                exposure: file.post_process.exposure,
                threshold: file.post_process.bloom_threshold,
                knee: file.post_process.bloom_knee,
                intensity: file.post_process.bloom_intensity,
                scatter: file.post_process.bloom_scatter,
            },
        })
    }

    pub fn nodes(&self) -> &[Node] {
        &self.nodes
    }

    /// The index of the node whose name hashes to `name_hash`.
    pub fn find(&self, name_hash: u32) -> Option<usize> {
        self.by_name.get(&name_hash).copied()
    }
}

/// `base_url` ends in `/`.
pub async fn fetch(base_url: &str) -> Result<Scene, String> {
    let url = format!("{base_url}bundle/scene.toml");
    // Started by the worker's script when the worker started (crate::early).
    let text = match early::take(&url).await {
        Some(bytes) => String::from_utf8(bytes).map_err(|err| err.to_string())?,
        None => {
            // `NoCache` still uses the HTTP cache but revalidates first, so an
            // edited scene is picked up by a plain page reload.
            let response = gloo_net::http::Request::get(&url)
                .cache(web_sys::RequestCache::NoCache)
                .send()
                .await
                .map_err(|err| format!("could not fetch {url}: {err}"))?;
            if !response.ok() {
                return Err(format!("could not fetch {url}: HTTP {}", response.status()));
            }
            response
                .text()
                .await
                .map_err(|err| format!("could not read {url}: {err}"))?
        }
    };
    Scene::parse(&text)
}
