//! Turns the sounds of an AWSM audio project into buffers the page can play.
//!
//! The project is the file the audio editor saves. Every sound is rendered once,
//! faster than real time, and from then on the page (`dom/audio/`) only plays the
//! result: that costs next to nothing in play, however rich the sound is.

use awsm_audio_player::document::sequence_parts;
use awsm_audio_player::{bounce, Player};
use awsm_audio_schema::{flatten, SampleKind, SampleLibrary};
use wasm_bindgen::prelude::*;
use wasm_bindgen_futures::future_to_promise;
use web_sys::{AudioBuffer, AudioBufferOptions, AudioContext};

/// How long the last notes of a sequence may ring over its end. They are laid
/// over its beginning, so that it loops without a seam.
const RING_SECS: f64 = 4.0;

/// The part of `project.toml` that matters here.
#[derive(serde::Deserialize)]
struct ProjectFile {
    library: SampleLibrary,
}

/// One audio project, ready to render.
#[wasm_bindgen]
pub struct Project {
    player: Player,
    library: SampleLibrary,
}

#[wasm_bindgen]
impl Project {
    /// `text`: the project's `project.toml`.
    #[wasm_bindgen(constructor)]
    pub fn new(context: AudioContext, text: &str) -> Result<Project, JsError> {
        let file: ProjectFile =
            toml::from_str(text).map_err(|err| JsError::new(&format!("project.toml: {err}")))?;
        let player =
            Player::with_context(context).map_err(|err| JsError::new(&format!("{err:#}")))?;
        Ok(Self {
            player,
            library: file.library,
        })
    }

    /// The names of its sounds. Those that start with `_` are parts of others.
    pub fn names(&self) -> Vec<String> {
        self.library
            .samples
            .iter()
            .filter(|sample| sample.kind == SampleKind::Sound && !sample.name.starts_with('_'))
            .map(|sample| sample.name.clone())
            .collect()
    }

    /// Renders the sound `name` at `rate` samples a second: a promise of an
    /// `AudioBuffer`. A plain sound is cut where it falls silent, at the latest
    /// after `seconds`; or with `whole`, it is that long in any case, silence
    /// included (for what loops). A sequence comes as one seamless round of itself.
    pub fn render(
        &self,
        name: &str,
        seconds: f64,
        rate: f32,
        whole: bool,
    ) -> Result<js_sys::Promise, JsError> {
        let sample = self
            .library
            .samples
            .iter()
            .find(|sample| sample.name == name)
            .ok_or_else(|| JsError::new(&format!("no sound named {name}")))?;
        let parts = sequence_parts(&self.library, sample.id);
        let mut job = if parts.triggers.is_empty() {
            let graph = flatten(&self.library, sample.id);
            self.player
                .bounce_job(graph, Vec::new(), parts.control, seconds, None)
        } else {
            let round = parts.loop_secs;
            self.player.bounce_job(
                parts.graph,
                parts.triggers,
                parts.control,
                round + RING_SECS,
                Some(round),
            )
        };
        job.sample_rate = rate;
        // It is built from nodes alone; the worklet it would load isn't needed.
        job.shim_source = String::new();
        let name = name.to_owned();
        Ok(future_to_promise(async move {
            let (channels, rate) = bounce::render(job)
                .await
                .map_err(|err| JsValue::from_str(&format!("{name}: {err:#}")))?;
            let least = if whole {
                seconds * f64::from(rate)
            } else {
                1.0
            };
            Ok(buffer(&channels, rate, least.ceil() as usize)?.into())
        }))
    }
}

/// At least `least` samples long; what is missing is silence.
fn buffer(channels: &[Vec<f32>], rate: u32, least: usize) -> Result<AudioBuffer, JsValue> {
    let length = channels.iter().map(Vec::len).max().unwrap_or(0).max(least);
    let options = AudioBufferOptions::new(length as u32, rate as f32);
    options.set_number_of_channels(channels.len().max(1) as u32);
    let buffer = AudioBuffer::new(&options)?;
    for (i, samples) in channels.iter().enumerate() {
        buffer.copy_to_channel(samples, i as i32)?;
    }
    Ok(buffer)
}
