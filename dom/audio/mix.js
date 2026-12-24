// mix.js — the mix: how loud, how high, how often, and what plays when. Every
// number to turn while listening is here. The sounds themselves are made in the
// audio editor (docs/sound.md).

// Levels are in dB: 0 is as the editor made it, −6 is half.
export const gain = (db) => 10 ** (db / 20);

export const BUS = {
  master: 1,
  effects: 0,
  music: 3,
  // (wave_clear and victory are in A major: the music, in minor, has to go.)
  // The music steps back for a moment under something big: [dB, seconds to return].
  duck: { blast: [-9, 1.4], core_hit: [-8, 1.0], core_end: [-14, 3.2], hurt: [-10, 1.1], volt: [-4, 0.8], game_over: [-40, 6], victory: [-26, 4.5], wave_start: [-3, 1.2], wave_clear: [-16, 2.6] },
};

// One line per sound.
//   db      its level
//   pitch   how far it wanders from one time to the next, in cents each way
//   vary    the same for its level, in dB
//   gap     not again within this many ms
//   most    how many at once; one more ends the oldest
export const EFFECTS = {
  beam_rise: { db: -11, pitch: 35, vary: 1, gap: 60, most: 2 },
  beam_top: { db: -9, pitch: 35, vary: 1.5, gap: 80, most: 2 },
  beam_return: { db: -15, pitch: 35, vary: 1, gap: 60, most: 1 },
  beam_ready: { db: -14, pitch: 35, vary: 1, gap: 60, most: 2 },
  pop_s: { db: -7, pitch: 10, vary: 1, gap: 15, most: 6 },
  pop_m: { db: -5, pitch: 10, vary: 1, gap: 15, most: 5 },
  pop_l: { db: -3, pitch: 10, vary: 1, gap: 15, most: 4 },
  pop_xl: { db: -1, pitch: 10, vary: 0.5, gap: 30, most: 2 },
  bounce_floor: { db: -13, pitch: 130, vary: 3, gap: 45, most: 5 },
  bounce_glass: { db: -15, pitch: 130, vary: 3, gap: 45, most: 5 },
  clash: { db: -15, pitch: 130, vary: 3, gap: 60, most: 3 },
  spawn: { db: -13, pitch: 85, vary: 1.5, gap: 70, most: 4 },
  blast: { db: 0, pitch: 70, vary: 1, gap: 40, most: 3 },
  volt: { db: -6, pitch: 0, vary: 0, gap: 200, most: 1 },
  overdrive_end: { db: -10, pitch: 0, vary: 0, gap: 200, most: 1 },
  heart: { db: -8, pitch: 0, vary: 0, gap: 200, most: 1 },
  hurt: { db: -2, pitch: 70, vary: 0, gap: 200, most: 1 },
  miss: { db: -8, pitch: 0, vary: 0, gap: 200, most: 1 },
  core_hit: { db: 0, pitch: 70, vary: 0, gap: 100, most: 2 },
  // `from`: skip this much of its beginning (s). Its explosion comes after a
  // swell of 0.6 s, but the boss is gone at once.
  core_end: { from: 0.45, db: 0, pitch: 0, vary: 0, gap: 500, most: 1 },
  wave_start: { db: -4, pitch: 0, vary: 0, gap: 500, most: 1 },
  wave_clear: { db: -6, pitch: 0, vary: 0, gap: 500, most: 1 },
  game_over: { db: -6, pitch: 0, vary: 0, gap: 500, most: 1 },
  victory: { db: -6, pitch: 0, vary: 0, gap: 500, most: 1 },
  tick: { db: -12, pitch: 0, vary: 0, gap: 300, most: 1 },
  ui_move: { db: -18, pitch: 0, vary: 0, gap: 30, most: 2 },
  ui_select: { db: -12, pitch: 0, vary: 0, gap: 60, most: 1 },
  ui_back: { db: -14, pitch: 0, vary: 0, gap: 60, most: 1 },
};

// The steady ones: their level when fully on, and after how many seconds they
// repeat. They are made to join exactly there (docs/sound.md).
export const LOOPS = {
  beam_loop: { db: -14, period: 4 },
  overdrive_loop: { db: -22, period: 4 },
  motor_loop: { db: -20, period: 4 },
  hall_loop: { db: -14, period: 8 },
  heart_loop: { db: -6, period: 1 },
};

// A bar of the music, in seconds: 120 beats a minute, 8 bars a round.
export const BAR = 2;
// The layers of the music.
//   db     level
//   come   how long it takes to come in (s), from the next bar line on
//   go     and to go
//   every  it comes in only at every so many bars, where its phrases begin
export const LAYERS = {
  title_pad: { db: -6, come: 1.5, go: 2, every: 1 },
  pulse: { db: -13, come: 0.4, go: 1.5, every: 1 },
  bass: { db: -11, come: 0.1, go: 1.5, every: 1 },
  drums: { db: -8, come: 0.1, go: 0.8, every: 1 },
  arp: { db: -13, come: 1.5, go: 1.5, every: 1 },
  lead: { db: -12, come: 1.2, go: 2, every: 2 },
  boss_bass: { db: -11, come: 0.1, go: 1.5, every: 1 },
  boss_drums: { db: -8, come: 0.1, go: 0.8, every: 1 },
  boss_choir: { db: -12, come: 3, go: 2, every: 1 },
};

export const COMBO_FOR_LEAD = 5; // from this combo on, the lead joins early
const BOSS_EVERY = 5;

// Pops climb this scale with the combo: A minor pentatonic, in semitones.
const SCALE = [0, 3, 5, 7, 10, 12, 15, 17, 19];

// How much faster a pop is played at this combo (1 to 9).
export function comboRate(combo) {
  const step = SCALE[Math.min(Math.max(Math.round(combo), 1), SCALE.length) - 1];
  return 2 ** (step / 12);
}

// Which pop a ball of this size and kind makes. Radii: docs/design.md.
export function popName(radius) {
  if (radius < 0.47) return 'pop_s';
  if (radius < 0.73) return 'pop_m';
  return radius < 1.1 ? 'pop_l' : 'pop_xl';
}

// Sideways, never all the way: a pop in one ear alone is unpleasant.
export const panOf = (x) => Math.max(-1, Math.min(1, x)) * 0.7;

// Which layers of the music play. `phase` is one of PHASE_NAMES (ui/protocol.js).
// Returns name → 0..1.
export function layersFor({ phase, wave = 1, combo = 1, danger = false, overdrive = false }) {
  switch (phase) {
    case 'title':
      return { title_pad: 1 };
    case 'paused':
      return { pulse: 0.35 };
    case 'over':
      return { title_pad: 0.7 };
    case 'won':
      return { title_pad: 1, arp: 0.8 };
    case 'cleared':
      return { pulse: 0.8, bass: 0.7 };
    case 'ready':
    case 'playing': {
      const boss = wave % BOSS_EVERY === 0;
      const layers = { pulse: 1 };
      if (boss) Object.assign(layers, { boss_bass: 1, boss_drums: 1, boss_choir: 1, arp: 0.55 });
      else {
        layers.bass = 1;
        if (wave >= 2) layers.drums = 1;
        if (wave >= 3) layers.arp = 1;
        if (wave >= 4 || combo >= COMBO_FOR_LEAD || overdrive) layers.lead = 1;
      }
      // The beat holds back while the next balls form, and drops when it starts.
      if (phase === 'ready') {
        layers.drums = 0;
        layers.boss_drums = 0;
        layers.lead = 0;
      }
      // One heart left: less music, more heartbeat.
      if (danger) {
        for (const name of ['arp', 'lead']) layers[name] = (layers[name] ?? 0) * 0.4;
      }
      return layers;
    }
    default:
      return {};
  }
}
