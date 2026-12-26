// sound.js — what the game sounds like: turns its events into sounds. How loud
// and how high is in mix.js, how it is played in engine.js.

import { EVENT, FX, PHASE_NAMES, isCoreWave } from '../ui/protocol.js';
import { Engine } from './engine.js';
import { comboRate, layersFor, panOf, popName } from './mix.js';

const [CORE, RUSH, DRAG] = [4, 5, 6]; // kinds of ball
const LAST_SECONDS = 10;
const [FOOT, TOP] = [0.5, 4.7]; // of the carriage's way, docs/design.md
const RISING = 1; // the carriage's states
const FALLING = 3;

export class Sound {
  #engine;
  #phase = 'title';
  #wave = 1;
  #combo = 1;
  #hearts = 3;
  #second = 0;
  #overdrive = false;
  #core = -1; // what is left of the boss, 0..1
  #ended = -1e9; // when it broke, ms
  #speed = 0;
  #layers = '';
  #silence = new Set(); // why nothing is heard now

  // `engine`: another one, for tests.
  constructor({ log, engine = new Engine({ log }) }) {
    this.#engine = engine;
    // Any click or key will do, and later ones too: a phone may stop the sound
    // when a call comes in.
    for (const event of ['pointerdown', 'pointerup', 'keydown', 'touchend']) {
      window.addEventListener(event, () => engine.wake(), { capture: true, passive: true });
    }
    document.addEventListener('visibilitychange', () => this.quiet('hidden', document.hidden));
  }

  // Silence, for a reason of its own: a page out of sight, an ad, the portal's
  // sound switch. It ends when the last reason has.
  quiet(reason, on) {
    if (on) this.#silence.add(reason);
    else this.#silence.delete(reason);
    this.#engine.setQuiet(this.#silence.size > 0);
  }

  // `baseUrl`: the site's root, ending in `/`.
  load(baseUrl) {
    return this.#engine.load(baseUrl).then(() => this.#score());
  }

  // 0..1 each.
  setLevels({ effects, music, on }) {
    this.#engine.setLevel('effects', on ? effects : 0);
    this.#engine.setLevel('music', on ? music : 0);
  }

  // Something was pressed that the page has no event for: a gamepad's button.
  wake() {
    this.#engine.wake();
  }

  ui(what) {
    this.#engine.play(`ui_${what}`);
  }

  // One event of the game (docs/design.md).
  onEvent(id, value) {
    switch (id) {
      case EVENT.HUD:
        this.#onHud(value);
        break;
      case EVENT.PHASE:
        this.#onPhase(PHASE_NAMES[value(0)] ?? 'title', value(1));
        break;
      case EVENT.FX:
        this.#onFx(value(0), panOf(value(1)), value(2), value(3), value(4));
        break;
      case EVENT.MOTION:
        this.#onMotion(value(0), value(1), value(2), panOf(value(3)));
        break;
      default:
        break;
    }
  }

  #onHud(value) {
    const combo = value(1);
    const seconds = value(5);
    const overdrive = value(6) > 0;
    this.#hearts = value(4);
    this.#combo = combo;
    if (value(7) > 0) this.#core = value(7);
    if (this.#overdrive && !overdrive && this.#phase === 'playing') this.#engine.play('overdrive_end');
    this.#overdrive = overdrive;
    const second = Math.ceil(seconds);
    if (this.#phase === 'playing' && second !== this.#second && second > 0 && second <= LAST_SECONDS) {
      this.#engine.play('tick', { db: (LAST_SECONDS - second) * 0.6 });
    }
    this.#second = second;
    this.#score();
  }

  #onPhase(phase, wave) {
    this.#phase = phase;
    this.#wave = Math.max(wave, 1);
    if (!['ready', 'playing'].includes(phase)) this.#still();
    this.#score();
  }

  // Nothing moves any more: the steady sounds stop, but for the room.
  #still() {
    this.#speed = 0;
    for (const name of ['beam_loop', 'overdrive_loop', 'motor_loop']) this.#engine.loop(name, { level: 0, glide: 0.2 });
  }

  #onFx(effect, pan, size, kind, up) {
    const play = (name, how) => this.#engine.play(name, { pan, ...how });
    // A little of the size is in every knock: heavier is louder and lower.
    const weight = Math.min(Math.max(size, 0.3), 1.5);
    switch (effect) {
      case FX.BOUNCE:
        play(up > 0.5 ? 'bounce_floor' : 'bounce_glass', { db: (weight - 0.6) * 7, rate: (0.6 / weight) ** 0.6 });
        break;
      case FX.CLASH:
        play('clash', { rate: (0.5 / weight) ** 0.5 });
        break;
      case FX.POP:
        if (kind === CORE) {
          // Its last hit brings a blast with it: the end is both in one.
          const last = this.#core <= 1 / 6 + 0.01;
          play(last ? 'core_end' : 'core_hit', { pan: pan * 0.5 });
          if (last) this.#ended = performance.now();
        } else if (kind === 0 || kind === 1) play(popName(size), { rate: comboRate(this.#combo) });
        else {
          play('pop_m', { db: -5, rate: comboRate(this.#combo) });
          // Rush winds up, Drag winds down: a fourth up, a fifth down.
          if (kind === RUSH) play('volt', { pan: 0, db: -4, rate: 4 / 3 });
          if (kind === DRAG) play('volt', { pan: 0, db: -4, rate: 2 / 3 });
        }
        break;
      case FX.BLAST:
        if (performance.now() - this.#ended > 250) play('blast', { pan: pan * 0.6 });
        break;
      case FX.HOLD: // `kind`: 1 taken, 0 let go
        if (kind === 1) play('beam_ready');
        else play(up > 0 ? 'beam_rise' : 'beam_return', { db: -7 });
        break;
      case FX.TURN: // once a second, for ever: a quiet beat to time by, higher at the top
        play('beam_top', { db: -13, rate: up < 0 ? 1.15 : 0.85 });
        break;
      case FX.HURT:
        play('hurt', { pan: pan * 0.5 });
        break;
      case FX.SPAWN:
        play('spawn', { rate: (0.6 / weight) ** 0.5 });
        break;
      case FX.OVERDRIVE:
        play('volt', { pan: 0 });
        break;
      case FX.HEAL:
        play('heart', { pan: 0 });
        break;
      case FX.WAVE_START:
        play('wave_start', { pan: 0 });
        break;
      case FX.WAVE_CLEAR:
        play(isCoreWave(kind) ? 'victory' : 'wave_clear', { pan: 0 });
        break;
      case FX.GAME_OVER:
        play('game_over', { pan: 0 });
        break;
      default:
        break;
    }
  }

  #onMotion(head, state, speed, pan) {
    const height = Math.min(Math.max((head - FOOT) / (TOP - FOOT), 0), 1);
    const under = state === RISING || state === FALLING;
    this.#engine.loop('beam_loop', {
      level: under ? 0.4 : 0.1, // it nearly always travels: a hum to hear its height by
      rate: 0.94 + 0.14 * height,
      tone: 900 * 12 ** height,
      pan,
      glide: under ? 0.03 : 0.12,
    });
    this.#engine.loop('overdrive_loop', { level: this.#overdrive ? 1 : 0, pan, glide: 0.15 });
    // A heavy motor: it needs a moment to get going, and to stop.
    this.#speed += (speed - this.#speed) * 0.25;
    const moving = this.#speed > 0.03 ? this.#speed : 0;
    this.#engine.loop('motor_loop', { level: moving, rate: 0.6 + 0.5 * moving, tone: 500 + 2200 * moving, pan, glide: 0.1 });
  }

  // The room, the heartbeat and the music follow how things stand.
  #score() {
    const inPlay = ['ready', 'playing'].includes(this.#phase);
    const danger = this.#phase === 'playing' && this.#hearts === 1;
    this.#engine.loop('hall_loop', { level: this.#phase === 'paused' ? 0.5 : 1, glide: 1 });
    this.#engine.loop('heart_loop', { level: danger ? 1 : 0, glide: 0.4 });
    const layers = layersFor({ phase: this.#phase, wave: this.#wave, combo: this.#combo, danger, overdrive: inPlay && this.#overdrive });
    const key = JSON.stringify(layers);
    if (key === this.#layers) return;
    this.#layers = key;
    this.#engine.music(layers);
  }
}
