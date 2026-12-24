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
  FIRE: 4,
  STOP: 5,
  HURT: 6,
  WAVE_START: 7,
  WAVE_CLEAR: 8,
  GAME_OVER: 9,
  SPAWN: 10,
  OVERDRIVE: 11,
  HEAL: 12,
  CLASH: 13,
};

export const PHASE = { TITLE: 0, READY: 1, PLAYING: 2, CLEARED: 3, OVER: 4, WON: 5, PAUSED: 6 };

// `document.body.dataset.phase`, by phase id (scripts wait for these).
export const PHASE_NAMES = ['title', 'ready', 'playing', 'cleared', 'over', 'won', 'paused'];

// GAME_ACTION_*: page → game
export const ACTION = {
  START: 1,
  PAUSE: 2,
  QUIT: 3,
  CONTINUE: 4,
  FIRE: 5,
  ASPECT: 6,
  SHAKE: 7,
  SENSITIVITY: 8,
  INVERT: 9,
};

// The kinds of ball, by id: the CSS name, and what a player needs to know.
export const KINDS = [
  { id: 'chrome', name: 'CHROME', text: 'Splits in two. Keep it off your pole.' },
  { id: 'nova', name: 'NOVA', text: 'Explodes. Pop it near others.' },
  { id: 'volt', name: 'VOLT', text: 'Harmless. Pop it for overdrive.' },
  { id: 'heart', name: 'HEART', text: 'Harmless. Pop it to heal.' },
  { id: 'core', name: 'THE CORE', text: 'Takes six hits, and gets faster with each.' },
];

const WAVE_NAMES = ['First Light', 'Short Fuse', 'Crossfire', 'Heavy Chrome', 'The Core'];
// Past wave 5 there is no end: these take turns.
const ENDLESS_NAMES = ['Afterglow', 'No Ceiling', 'Overtime', 'Hall of Mirrors', 'Last Light'];

export function waveName(wave) {
  if (wave <= WAVE_NAMES.length) return WAVE_NAMES[Math.max(wave, 1) - 1];
  return ENDLESS_NAMES[(wave - WAVE_NAMES.length - 1) % ENDLESS_NAMES.length];
}
