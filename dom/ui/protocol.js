// protocol.js — the words the page and the game share. The tables are in
// docs/design.md and app/src/game/game.h: change them together.

// GAME_EVENT_*: game → page
export const EVENT = {
  HUD: 1,
  PHASE: 2,
  POP: 3,
  COMBO_LOST: 4,
  HURT: 5,
  HEAL: 6,
  OVERDRIVE: 7,
  CLEARED: 8,
  RESULT: 9,
  JOINED: 10,
  FX: 11,
  MOTION: 12,
};

// GAME_FX_*: what an FX event is about
export const FX = {
  BOUNCE: 1,
  POP: 2,
  BLAST: 3,
  HOLD: 4,
  TURN: 5,
  HURT: 6,
  WAVE_START: 7,
  WAVE_CLEAR: 8,
  GAME_OVER: 9,
  SPAWN: 10,
  OVERDRIVE: 11,
  HEAL: 12,
  CLASH: 13,
};

export const PHASE = { TITLE: 0, READY: 1, PLAYING: 2, OVER: 3, PAUSED: 4 };

// `document.body.dataset.phase`, by phase id (scripts wait for these).
export const PHASE_NAMES = ['title', 'ready', 'playing', 'over', 'paused'];

// GAME_ACTION_*: page → game
export const ACTION = {
  START: 1,
  PAUSE: 2,
  QUIT: 3,
  HOLD: 4,
  ASPECT: 5,
  SHAKE: 6,
  SENSITIVITY: 7,
  INVERT: 8,
};

// The kinds of ball, by id: the CSS name, and what a player needs to know.
export const KINDS = [
  { id: 'chrome', name: 'CHROME', text: 'Splits in two. Keep it off your pole.' },
  { id: 'nova', name: 'NOVA', text: 'Explodes. Pop it near others.' },
  { id: 'volt', name: 'VOLT', text: 'Harmless. Pop it for overdrive.' },
  { id: 'heart', name: 'HEART', text: 'Harmless. Pop it to heal.' },
  { id: 'core', name: 'THE CORE', text: 'Takes six hits, and gets faster with each.' },
  { id: 'rush', name: 'RUSH', text: 'Pop it, and your cylinder goes twice as fast for a while.' },
  { id: 'drag', name: 'DRAG', text: 'Pop it, and your cylinder goes half as fast for a while.' },
];

export const CORE_EVERY = 5; // the boss comes in every fifth wave
export const isCoreWave = (wave) => wave > 0 && wave % CORE_EVERY === 0;

const WAVE_NAMES = ['First Light', 'Short Fuse', 'Crossfire', 'Heavy Chrome'];
// There is no end: after the first ones these take turns.
const ENDLESS_NAMES = ['Afterglow', 'No Ceiling', 'Overtime', 'Hall of Mirrors', 'Last Light'];

export function waveName(wave) {
  if (isCoreWave(wave)) return 'The Core';
  if (wave <= WAVE_NAMES.length) return WAVE_NAMES[Math.max(wave, 1) - 1];
  return ENDLESS_NAMES[(wave - WAVE_NAMES.length - 1) % ENDLESS_NAMES.length];
}
