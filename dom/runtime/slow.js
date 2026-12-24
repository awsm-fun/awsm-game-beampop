// slow.js — what happens when the resolution alone doesn't make it smooth
// (kit/tune.js finds that out).
//
// First the game switches to simple graphics by itself. After that it says
// something only if there is something the player can still do.

const WORDS = {
  settingsLabel: 'Graphics',
  strugglingText: 'The game runs slowly here. Lighter anti-aliasing may help.',
  slowText: 'Your resolution ({scale}%) is too heavy for smooth play here. About {suggested}% fits.',
};

// Whether there is still something to change. `kind`: 'slow' (the player chose
// the resolution; `detail` has that `scale` and the `suggested` one) or
// 'struggling' (the resolution can't go lower). `aa`: the anti-aliasing mode.
export function canHelp(kind, detail, aa) {
  if (kind === 'slow') return detail.suggested <= detail.scale - 0.05;
  return aa !== 'off';
}

export class SlowDevice {
  #settings;
  #container;
  #simplify;
  #banner = null;
  #waiting = false; // to say it in the next menu

  // simplify(): switches to simple graphics. Returns false if they are on
  // already, or the player doesn't want them.
  constructor({ settings, container, simplify }) {
    this.#settings = settings;
    this.#container = container;
    this.#simplify = simplify;
  }

  // The tuner: everything is at its lowest and it is still slow.
  struggling() {
    if (!this.#simplify()) this.#waiting = canHelp('struggling', null, this.#settings.aa());
  }

  // A menu is open: a good moment to say something, once.
  menu() {
    if (!this.#waiting) return;
    this.#waiting = false;
    this.show('struggling', null);
  }

  // The tuner wants to tell the player something (its `banner`).
  async show(kind, detail) {
    if (!canHelp(kind, detail, this.#settings.aa())) return;
    const { TuneBanner } = await import('./kit/tune-banner.js');
    this.#banner ??= new TuneBanner({ settings: this.#settings, container: this.#container, ...WORDS });
    this.#banner.show(kind, detail);
  }
}
