// moments.js — everything that comes and goes over the arena: points at a
// pop, chains, the wave banner, what a new ball does, and the red edge of the
// screen when it hurts.
//
// The arena is what people look at. So everything here is small, short and
// sharp, and stays out of the middle: nothing glows over the balls.
//
// Popups come from a fixed pool and move with transform and opacity only, so
// a chain of ten costs no layout while the scene is busiest.

import { h, setText } from './dom.js';
import { PopChain } from './chain.js';
import { formatScore } from './format.js';
import { KINDS, waveName } from './protocol.js';

const POOL = 20;
const POP_MS = 680;
const CHAIN_MS = 950;
const TOAST_MS = 4600;

const sign = (points) => `+${formatScore(points)}`;

export class Moments {
  root;
  #pool = [];
  #next = 0;
  #chain = new PopChain();
  #chainBox;
  #chainText = h('b');
  #chainPoints = h('span', { class: 'digits' });
  #banner = h('div', { class: 'banner', role: 'status', hidden: true });
  #bannerTimer = 0;
  #toast = h('div', { class: 'toast', role: 'status', hidden: true });
  #toastTimer = 0;
  #toasts = [];
  #hurt = h('div', { class: 'edge-hurt', 'aria-hidden': 'true' });
  #width = 1;
  #height = 1;
  #calm = () => false;

  // calm: () → whether flashes are reduced
  constructor({ calm }) {
    this.#calm = calm;
    this.#chainBox = h('div', { class: 'chain', 'aria-hidden': 'true' }, this.#chainText, this.#chainPoints);
    this.root = h('div', { class: 'moments' }, this.#hurt);
    for (let i = 0; i < POOL; i += 1) {
      const points = h('b', { class: 'digits' });
      const combo = h('i');
      const root = h('div', { class: 'pop', 'aria-hidden': 'true' }, points, combo);
      this.#pool.push({ root, points, combo });
      this.root.append(root);
    }
    this.root.append(this.#chainBox, this.#banner, this.#toast);
  }

  resize(width, height) {
    this.#width = width;
    this.#height = height;
  }

  // x, y: -1..1, y up. size: 0 S … 3 XL, 4 the Core.
  pop({ x, y, points, combo, kind, size, time }) {
    const item = this.#pool[this.#next];
    this.#next = (this.#next + 1) % POOL;
    setText(item.points, points > 0 ? formatScore(points) : '');
    setText(item.combo, combo > 1 ? `x${combo}` : '');
    item.root.dataset.kind = KINDS[kind]?.id ?? 'chrome';
    const [px, py] = this.#place(x, y, 70);
    const scale = Math.min(0.88 + 0.045 * combo + 0.03 * size, 1.35);
    // Pops at the same place lean apart instead of hiding each other.
    const lean = ((this.#next % 5) - 2) * 9;
    this.#fly(item.root, px + lean, py, scale, POP_MS);

    const chain = this.#chain.add(time, points);
    if (chain) {
      setText(this.#chainText, `CHAIN x${chain.count}`);
      setText(this.#chainPoints, sign(chain.points));
      this.#fly(this.#chainBox, px, Math.max(py - 48, 100), Math.min(0.95 + chain.count * 0.03, 1.25), CHAIN_MS);
    }
  }

  // -1..1 → CSS pixels, kept on the screen.
  #place(x, y, margin) {
    const px = ((x + 1) / 2) * this.#width;
    const py = ((1 - y) / 2) * this.#height;
    return [
      Math.min(Math.max(px, margin), this.#width - margin),
      Math.min(Math.max(py, margin), this.#height - margin),
    ];
  }

  #fly(element, x, y, scale, ms) {
    const at = (up, s) => `translate(${x.toFixed(1)}px, ${(y - up).toFixed(1)}px) translate(-50%, -50%) scale(${s.toFixed(3)})`;
    for (const animation of element.getAnimations()) animation.cancel();
    element.animate(
      [
        { transform: at(4, scale * 0.5), opacity: 0 },
        { transform: at(14, scale * 1.1), opacity: 1, offset: 0.14 },
        { transform: at(18, scale), opacity: 1, offset: 0.28 },
        { transform: at(26, scale), opacity: 1, offset: 0.7 },
        { transform: at(34, scale), opacity: 0 },
      ],
      { duration: ms, easing: 'ease-out' },
    );
  }

  // ── The banner: one at a time, in the upper third ──

  #show(tone, ms, ...children) {
    clearTimeout(this.#bannerTimer);
    const banner = this.#banner;
    banner.hidden = true;
    banner.dataset.tone = tone;
    banner.style.setProperty('--stay', `${ms}ms`);
    banner.replaceChildren(...children);
    void banner.offsetWidth; // restarts its animations (rare, and never while popping)
    banner.hidden = false;
    this.#bannerTimer = setTimeout(() => {
      banner.hidden = true;
    }, ms);
  }

  waveStart(wave) {
    this.#show(
      wave === 5 ? 'core' : 'wave',
      1250,
      h('span', { class: 'banner-kicker' }, 'GET READY'),
      h('strong', { class: 'digits' }, `WAVE ${wave}`),
      h('span', { class: 'banner-name' }, waveName(wave)),
    );
  }

  cleared({ time, untouched }) {
    const row = (label, points) =>
      h('span', { class: 'banner-bonus' }, label, h('b', { class: 'digits' }, sign(points)));
    this.#show(
      'cleared',
      1900,
      h('strong', { class: 'digits' }, 'CLEARED'),
      h(
        'div',
        { class: 'banner-row' },
        time > 0 ? row('TIME LEFT', time) : null,
        untouched > 0 ? row('NOT A SCRATCH', untouched) : null,
      ),
    );
  }

  timeUp() {
    this.#show('danger', 1300, h('strong', { class: 'digits' }, 'TIME UP'), h('span', { class: 'banner-name' }, 'A heart for 30 more seconds'));
  }

  // ── The edge of the screen ──

  hurt() {
    const strong = this.#calm() ? 0.35 : 1;
    this.#hurt.animate([{ opacity: 0 }, { opacity: strong, offset: 0.08 }, { opacity: 0 }], {
      duration: this.#calm() ? 900 : 480,
      easing: 'ease-out',
    });
  }

  // ── What a ball does, the first time it shows up ──

  joined(kind) {
    if (KINDS[kind]) this.#toasts.push(KINDS[kind]);
    if (this.#toast.hidden) this.#nextToast();
  }

  #nextToast() {
    clearTimeout(this.#toastTimer);
    const kind = this.#toasts.shift();
    this.#toast.hidden = true;
    if (!kind) return;
    this.#toast.dataset.kind = kind.id;
    this.#toast.replaceChildren(h('i', { class: 'orb' }), h('div', {}, h('b', {}, kind.name), h('span', {}, kind.text)));
    this.#toast.style.setProperty('--stay', `${TOAST_MS}ms`);
    this.#toastTimer = setTimeout(() => {
      this.#toast.hidden = true;
      // A breath between two, so that the second one is seen to be new.
      this.#toastTimer = setTimeout(() => this.#nextToast(), 180);
    }, TOAST_MS);
    this.#toast.hidden = false;
  }

  // Nothing of the last run stays.
  clear() {
    clearTimeout(this.#bannerTimer);
    clearTimeout(this.#toastTimer);
    this.#toasts = [];
    this.#banner.hidden = true;
    this.#toast.hidden = true;
    this.#chain.reset();
    for (const { root } of this.#pool) root.getAnimations().forEach((animation) => animation.cancel());
    this.#chainBox.getAnimations().forEach((animation) => animation.cancel());
  }
}
