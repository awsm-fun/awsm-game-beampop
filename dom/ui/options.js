// options.js — what the player can set, remembered between visits.
// `storage` is { get(key), set(key, value) }, so this runs under node too
// (dom/test/).

export const OPTION_RANGES = {
  sensitivity: { min: 0.25, max: 3, step: 0.05 },
  shake: { min: 0, max: 1, step: 0.05 },
  effects: { min: 0, max: 1, step: 0.05 },
  music: { min: 0, max: 1, step: 0.05 },
};

// `slow`: probably a slow device, such as a phone.
export function defaultOptions(reducedMotion = false, slow = false) {
  return {
    sound: true,
    effects: 0.9,
    music: 0.8,
    sensitivity: 1,
    invert: false,
    shake: reducedMotion ? 0 : 1,
    calm: reducedMotion, // reduced flashes
    simple: slow, // simple graphics
  };
}

// `value` if it makes sense for the option `name`, else null.
export function validOption(name, value) {
  const range = OPTION_RANGES[name];
  if (range) {
    if (typeof value !== 'number' || !Number.isFinite(value)) return null;
    return Math.min(Math.max(value, range.min), range.max);
  }
  return typeof value === 'boolean' ? value : null;
}

export class Options {
  #storage;
  #key;
  #values;
  #chosen = {}; // only what the player touched: the rest follows the defaults
  #listeners = [];

  constructor({ prefix, storage, reducedMotion = false, slow = false }) {
    this.#storage = storage;
    this.#key = `${prefix}options`;
    this.#values = defaultOptions(reducedMotion, slow);
    let stored = null;
    try {
      stored = JSON.parse(storage.get(this.#key) ?? 'null');
    } catch {} // damaged: the defaults
    if (stored === null || typeof stored !== 'object') return;
    for (const name of Object.keys(this.#values)) {
      const value = validOption(name, stored[name]);
      if (value === null) continue;
      this.#values[name] = value;
      this.#chosen[name] = value;
    }
  }

  get(name) {
    return this.#values[name];
  }

  set(name, value) {
    const valid = validOption(name, value);
    if (valid === null || !(name in this.#values)) return;
    this.#values[name] = valid;
    this.#chosen[name] = valid;
    this.#storage.set(this.#key, JSON.stringify(this.#chosen));
    for (const listener of this.#listeners) listener(name, valid);
  }

  onChange(listener) {
    this.#listeners.push(listener);
  }
}

// The best score so far.
export class BestScore {
  #storage;
  #key;

  constructor({ prefix, storage }) {
    this.#storage = storage;
    this.#key = `${prefix}best`;
  }

  get value() {
    const stored = Number(this.#storage.get(this.#key));
    return Number.isSafeInteger(stored) && stored > 0 ? stored : 0;
  }

  // Remembers `score` if it is a new best. Returns whether it is.
  offer(score) {
    const whole = Math.round(score);
    if (!(whole > this.value)) return false;
    this.#storage.set(this.#key, String(whole));
    return true;
  }
}
