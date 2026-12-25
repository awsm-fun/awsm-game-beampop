// engine.js — the page's sound engine: renders the audio projects (audio/, in
// Rust), and plays the results. What to play and how loud is decided in
// sound.js and mix.js; nothing here knows about the game.
//
//   effects ─┐
//   loops  ──┼─ effects ─┐
//   layers ──┴─ music ── duck ─┴─ master ─ limiter ─ out

import { BAR, BUS, EFFECTS, LAYERS, LOOPS, gain } from './mix.js';

const SETTLE = 0.5; // a steady sound needs this long to become steady
const ONE_SHOT_SECONDS = 5; // no effect is longer
const MUSIC_RATE = 32000; // enough for the music, and a third less memory

export class Engine {
  #context = null;
  #nodes = {};
  #buffers = new Map();
  #playing = new Map(); // name → sources of one-shots, oldest first
  #last = new Map(); // name → when it was last started, ms
  #loops = new Map(); // name → { source, level, filter, pan }
  #layers = new Map(); // name → { source, level, wanted }
  #wanted = {}; // layers that should be heard, also before they are rendered
  #musicStart = null;
  #levels = { effects: 1, music: 1 };
  #quiet = false; // the page isn't seen

  constructor({ log = () => {} } = {}) {
    this.log = log;
  }

  get running() {
    return this.#context?.state === 'running' && !this.#quiet;
  }

  // ── Loading ──

  // Renders every sound of both projects, the effects first. Resolves when all
  // are there; each can be played as soon as it is. Never rejects: a game
  // without sound is still a game.
  async load(baseUrl) {
    try {
      this.#open();
      const module = await import(`${baseUrl}audio/audio.js`);
      await module.default();
      for (const part of ['effects', 'music']) {
        const answer = await fetch(`${baseUrl}sound/${part}/project.toml`);
        if (!answer.ok) throw new Error(`${part}: HTTP ${answer.status}`);
        const project = new module.Project(this.#context, await answer.text());
        const there = new Set(project.names());
        const wanted = part === 'music' ? Object.keys(LAYERS) : [...Object.keys(EFFECTS), ...Object.keys(LOOPS)];
        for (const name of wanted) {
          if (!there.has(name)) {
            this.log(`sound: there is no ${name} in ${part}`);
            continue;
          }
          try {
            await this.#render(project, name, part === 'music');
          } catch (error) {
            this.log(`sound: ${error?.message ?? error}`);
          }
        }
        project.free();
      }
      this.log(`sound: ${this.#buffers.size} sounds ready`);
    } catch (error) {
      this.log(`sound: off (${error?.message ?? error})`);
    }
  }

  #open() {
    const context = new AudioContext({ latencyHint: 'interactive' });
    const bus = (db, to) => {
      const node = new GainNode(context, { gain: gain(db) });
      node.connect(to);
      return node;
    };
    // Catches the moments when everything happens at once; idle otherwise.
    const limiter = new DynamicsCompressorNode(context, { threshold: -5, knee: 4, ratio: 14, attack: 0.002, release: 0.16 });
    limiter.connect(context.destination);
    const master = bus(BUS.master, limiter);
    const duck = bus(0, master);
    this.#context = context;
    this.#nodes = { master, duck, effects: bus(BUS.effects, master), music: bus(BUS.music, duck) };
    this.#applyLevels();
  }

  async #render(project, name, music) {
    const loop = name in LOOPS;
    const seconds = loop ? SETTLE + LOOPS[name].period + 0.05 : ONE_SHOT_SECONDS;
    const buffer = await project.render(name, seconds, music ? MUSIC_RATE : this.#context.sampleRate, loop);
    this.#buffers.set(name, buffer);
    if (music) this.#startLayer(name);
  }

  // ── Whether it is heard at all ──

  // Browsers play nothing before a click or a key: call this from one.
  wake() {
    if (this.#context && !this.#quiet && this.#context.state !== 'running') this.#context.resume().catch(() => {});
  }

  // The tab went out of sight, or came back.
  setQuiet(quiet) {
    this.#quiet = quiet;
    if (!this.#context) return;
    if (quiet) this.#context.suspend().catch(() => {});
    else this.#context.resume().catch(() => {});
  }

  // The two sliders, 0..1.
  setLevel(bus, level) {
    this.#levels[bus] = level;
    this.#applyLevels();
  }

  #applyLevels() {
    if (!this.#context) return;
    for (const bus of ['effects', 'music']) {
      // Squared: half way on the slider sounds about half as loud.
      this.#glide(this.#nodes[bus].gain, gain(BUS[bus]) * this.#levels[bus] ** 2, 0.05);
    }
  }

  #glide(param, value, seconds) {
    param.cancelScheduledValues(this.#context.currentTime);
    param.setTargetAtTime(value, this.#context.currentTime, Math.max(seconds / 3, 0.004));
  }

  // ── One-shots ──

  // `pan` −1..1, `rate` how fast (2 = an octave up), `db` on top of the mix,
  // `delay` in seconds.
  play(name, { pan = 0, rate = 1, db = 0, delay = 0 } = {}) {
    const mix = EFFECTS[name];
    const buffer = this.#buffers.get(name);
    if (!mix || !buffer || !this.running) return;
    const now = performance.now();
    if (now - (this.#last.get(name) ?? -1e9) < mix.gap) return;
    this.#last.set(name, now);

    const wander = () => Math.random() * 2 - 1;
    const source = new AudioBufferSourceNode(this.#context, { buffer, playbackRate: rate * 2 ** ((wander() * mix.pitch) / 1200) });
    const level = new GainNode(this.#context, { gain: gain(mix.db + db + wander() * mix.vary) });
    const side = new StereoPannerNode(this.#context, { pan });
    source.connect(level).connect(side).connect(this.#nodes.effects);
    source.start(this.#context.currentTime + delay, mix.from ?? 0);

    const others = this.#playing.get(name) ?? [];
    this.#playing.set(name, others);
    others.push({ source, level });
    if (others.length > mix.most) {
      const oldest = others.shift();
      this.#glide(oldest.level.gain, 0, 0.03);
      oldest.source.stop(this.#context.currentTime + 0.06);
    }
    source.onended = () => {
      side.disconnect();
      const at = others.findIndex((one) => one.source === source);
      if (at >= 0) others.splice(at, 1);
    };
    if (BUS.duck[name]) this.#duck(...BUS.duck[name], delay);
  }

  #duck(db, seconds, delay) {
    const param = this.#nodes.duck.gain;
    const at = this.#context.currentTime + delay;
    param.cancelScheduledValues(at);
    param.setTargetAtTime(gain(db), at, 0.015);
    param.setTargetAtTime(1, at + 0.09, seconds / 3);
  }

  // ── Steady sounds ──

  // Sets how a steady sound is now: `level` 0..1, `rate`, `tone` (Hz: what is
  // above is cut), `pan`. It runs only while it can be heard.
  loop(name, { level, rate = 1, tone = 20000, pan = 0, glide = 0.06 }) {
    if (!this.#context) return;
    let one = this.#loops.get(name);
    if (!one) {
      const buffer = this.#buffers.get(name);
      if (!buffer || level <= 0 || !this.running) return;
      one = {
        source: new AudioBufferSourceNode(this.#context, { buffer, loop: true, loopStart: SETTLE, loopEnd: SETTLE + LOOPS[name].period, playbackRate: rate }),
        filter: new BiquadFilterNode(this.#context, { type: 'lowpass', frequency: Math.min(tone, this.#context.sampleRate * 0.45), Q: 0.4 }),
        level: new GainNode(this.#context, { gain: 0 }),
        pan: new StereoPannerNode(this.#context, { pan }),
      };
      one.source.connect(one.filter).connect(one.level).connect(one.pan).connect(this.#nodes.effects);
      // Somewhere in it, so that it never begins the same. The heart: just
      // before a beat.
      one.source.start(0, SETTLE + (name === 'heart_loop' ? 0.45 : Math.random() * LOOPS[name].period));
      this.#loops.set(name, one);
    }
    this.#glide(one.level.gain, level * level * gain(LOOPS[name].db), glide);
    this.#glide(one.source.playbackRate, rate, glide);
    this.#glide(one.filter.frequency, Math.min(tone, this.#context.sampleRate * 0.45), glide);
    this.#glide(one.pan.pan, pan, glide);
    if (level <= 0) {
      one.source.stop(this.#context.currentTime + glide * 2 + 0.05);
      one.source.onended = () => one.pan.disconnect();
      this.#loops.delete(name);
    }
  }

  // ── Music ──

  // Which layers are heard, name → 0..1. They all run all the time, in step.
  // One that comes in waits for a bar line; one that goes, goes now.
  music(layers) {
    this.#wanted = layers;
    if (!this.#context) return;
    const now = this.#context.currentTime;
    for (const [name, layer] of this.#layers) {
      const wanted = layers[name] ?? 0;
      if (wanted === layer.wanted) continue;
      const { db, come, go, every } = LAYERS[name];
      const param = layer.level.gain;
      param.cancelScheduledValues(now);
      if (wanted > layer.wanted) {
        const bars = every * BAR;
        const line = this.#musicStart + Math.ceil(Math.max(now - this.#musicStart, 0) / bars) * bars;
        param.setTargetAtTime(wanted * gain(db), Math.max(line, now), come / 3);
      } else param.setTargetAtTime(wanted > 0 ? wanted * gain(db) : 0, now, go / 3);
      layer.wanted = wanted;
    }
  }

  #startLayer(name) {
    const buffer = this.#buffers.get(name);
    const context = this.#context;
    // The first one sets the time; later ones join at the same place in the bar.
    this.#musicStart ??= context.currentTime + 0.05;
    const at = Math.max(context.currentTime + 0.02, this.#musicStart);
    const source = new AudioBufferSourceNode(context, { buffer, loop: true });
    const level = new GainNode(context, { gain: 0 });
    source.connect(level).connect(this.#nodes.music);
    source.start(at, (at - this.#musicStart) % buffer.duration);
    this.#layers.set(name, { source, level, wanted: 0 });
    this.music(this.#wanted);
  }
}
