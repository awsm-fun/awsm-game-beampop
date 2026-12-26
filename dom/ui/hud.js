// hud.js — what is always on screen while playing: score, combo, wave, hearts,
// time, the controls line, and the bars for the boss and overdrive.
//
// The game sends its numbers up to 20 times a second. Text is only written
// when it changes, and everything that moves is a transform or an opacity.

import { h, icon, mouseIcon, setText } from './dom.js';
import { countTowards, formatScore, formatTime } from './format.js';

const HEARTS = 3;
const HURRY = 10; // seconds left when the clock turns red
const BOSS_HITS = 6;

const play = (element, frames, ms, easing = 'cubic-bezier(.2,.9,.3,1)') =>
  element.animate(frames, { duration: ms, easing });

export class Hud {
  root;
  #score = h('div', { class: 'hud-value digits' }, '0');
  #combo = h('div', { class: 'hud-combo' });
  #lost = h('div', { class: 'hud-combo hud-combo-lost', 'aria-hidden': 'true' });
  #wave = h('div', { class: 'hud-value digits' });
  #time = h('div', { class: 'hud-value digits hud-clock' });
  #hearts = [];
  #note = h('b', { class: 'hud-note digits', 'aria-hidden': 'true' });
  #heartBox = h('div', { class: 'hud-hearts', role: 'img' });
  #boss;
  #bossFill = h('i');
  #drive;
  #driveFill = h('i');
  #pace;
  #paceName = h('span', { class: 'label' });
  #paceFill = h('i');
  #hint;
  #used = new Set();
  #shown = 0; // the score on screen, running after the real one
  #state = null;

  constructor() {
    for (let i = 0; i < HEARTS; i += 1) {
      const full = icon('heart', 'heart-full');
      const heart = h('span', { class: 'heart' }, icon('heartLine', 'heart-line'), full);
      this.#hearts.push({ root: heart, full, on: true });
      this.#heartBox.append(heart);
    }
    const key = (text, wide = false) => h('kbd', { class: wide ? 'wide' : null }, text);
    this.#hint = h(
      'div',
      { class: 'hud-hint', 'aria-hidden': 'true' },
      h('span', { class: 'hint-keys', 'data-use': 'move' }, key('W'), key('A'), key('S'), key('D'), h('em', {}, 'move pole')),
      h('span', { class: 'hint-keys', 'data-use': 'look' }, mouseIcon(), h('em', {}, 'orbit camera')),
      h('span', { class: 'hint-keys', 'data-use': 'hold' }, key('SPACE', true), h('em', {}, 'hold cylinder')),
    );
    this.#boss = h(
      'div',
      { class: 'hud-boss', hidden: true },
      h('span', { class: 'label' }, 'THE CORE'),
      h('div', { class: 'bar-track', style: `--parts:${BOSS_HITS}` }, this.#bossFill),
    );
    this.#drive = h(
      'div',
      { class: 'hud-drive', hidden: true },
      h('span', { class: 'label' }, 'OVERDRIVE'),
      h('div', { class: 'bar-track' }, this.#driveFill),
    );
    this.#pace = h('div', { class: 'hud-drive hud-pace', hidden: true }, this.#paceName, h('div', { class: 'bar-track' }, this.#paceFill));
    this.root = h(
      'div',
      { class: 'hud', hidden: true },
      h(
        'div',
        { class: 'hud-corner hud-score' },
        h('span', { class: 'label' }, 'SCORE'),
        this.#score,
        h('div', { class: 'hud-combo-box' }, this.#combo, this.#lost),
      ),
      h('div', { class: 'hud-corner hud-wave' }, h('span', { class: 'label' }, 'WAVE'), this.#wave),
      h('div', { class: 'hud-corner hud-time' }, h('span', { class: 'label' }, 'NEXT WAVE'), this.#time),
      this.#heartBox,
      this.#note,
      this.#boss,
      this.#drive,
      this.#pace,
      this.#hint,
    );
  }

  show(on) {
    this.root.hidden = !on;
  }

  // A new run: no counting down from the last one, no broken hearts.
  reset() {
    this.#shown = 0;
    this.#state = null;
    setText(this.#score, '0');
    this.#combo.classList.remove('on');
    this.#lost.getAnimations().forEach((animation) => animation.cancel());
    for (const heart of this.#hearts) this.#setHeart(heart, true, false);
  }

  // state: { score, combo, wave, pace (1..0 Rush, -1..0 Drag), hearts, time, overdrive, boss }
  update(state) {
    const before = this.#state;
    this.#state = { ...state };

    setText(this.#wave, String(Math.max(state.wave, 1)));

    if (state.combo > 1 && state.combo !== before?.combo) {
      setText(this.#combo, `combo x${state.combo}`);
      this.#combo.classList.toggle('max', state.combo >= 9);
      if (state.combo > (before?.combo ?? 1)) {
        play(this.#combo, [{ transform: 'scale(1.55)' }, { transform: 'scale(.94)', offset: 0.6 }, { transform: 'none' }], 300);
      }
    }
    this.#combo.classList.toggle('on', state.combo > 1);

    this.#hearts.forEach((heart, i) => this.#setHeart(heart, i < state.hearts, before !== null));
    if (state.hearts !== before?.hearts) this.#heartBox.setAttribute('aria-label', `${state.hearts} of ${HEARTS} hearts`);

    const time = formatTime(state.time);
    const hurry = state.time <= HURRY && state.time > 0;
    if (time !== this.#time.__text) {
      setText(this.#time, time);
      if (hurry && before) {
        play(this.#time, [{ transform: 'scale(1.22)' }, { transform: 'none' }], 420);
      }
    }
    this.#time.parentElement.classList.toggle('hurry', hurry);

    this.#bar(this.#boss, this.#bossFill, state.boss >= 0, state.boss);
    if (state.pace !== 0) {
      setText(this.#paceName, state.pace > 0 ? 'RUSH' : 'DRAG');
      this.#pace.dataset.kind = state.pace > 0 ? 'rush' : 'drag';
    }
    this.#bar(this.#pace, this.#paceFill, state.pace !== 0, Math.abs(state.pace));
    this.#bar(this.#drive, this.#driveFill, state.overdrive > 0, state.overdrive);
  }

  // The combo is gone: it breaks and falls.
  comboLost(combo) {
    if (!(combo > 1)) return;
    setText(this.#lost, `combo x${combo}`);
    play(
      this.#lost,
      [
        { opacity: 1, transform: 'none' },
        { opacity: 1, transform: 'translate(3px, 0) rotate(2deg)', offset: 0.12 },
        { opacity: 0.9, transform: 'translate(-3px, 2px) rotate(-3deg)', offset: 0.24 },
        { opacity: 0, transform: 'translate(6px, 34px) rotate(9deg)' },
      ],
      620,
      'ease-in',
    );
  }

  // A heart came back, or points because all of them were there.
  healed(bonus) {
    setText(this.#note, bonus > 0 ? `+${formatScore(bonus)}` : '+1');
    play(
      this.#note,
      [
        { opacity: 0, transform: 'translateX(-10px)' },
        { opacity: 1, transform: 'none', offset: 0.15 },
        { opacity: 1, transform: 'none', offset: 0.75 },
        { opacity: 0, transform: 'translateX(6px)' },
      ],
      1500,
      'ease-out',
    );
  }

  // The player did it: once all three are done the controls line steps back.
  used(what) {
    if (this.#used.has(what)) return;
    this.#used.add(what);
    this.#hint.querySelector(`[data-use=${what}]`)?.classList.add('used');
    this.#hint.classList.toggle('learned', this.#used.size === 3);
  }

  frame(dt) {
    const target = this.#state?.score ?? 0;
    if (this.#shown === target) return;
    this.#shown = countTowards(this.#shown, target, dt);
    setText(this.#score, formatScore(this.#shown));
  }

  #bar(root, fill, on, value) {
    if (root.hidden === on) root.hidden = !on;
    if (on) fill.style.transform = `scaleX(${Math.min(Math.max(value, 0), 1).toFixed(3)})`;
  }

  #setHeart(heart, on, animated) {
    if (heart.on === on) return;
    heart.on = on;
    heart.root.classList.toggle('lost', !on);
    if (!animated) return;
    if (on) {
      play(heart.full, [{ transform: 'scale(.2)', opacity: 0 }, { transform: 'scale(1.35)', opacity: 1, offset: 0.6 }, { transform: 'none', opacity: 1 }], 480);
    } else {
      play(heart.full, [{ transform: 'none', opacity: 1 }, { transform: 'scale(1.3)', opacity: 1, offset: 0.25 }, { transform: 'scale(2.1)', opacity: 0 }], 560);
      play(heart.root, [{ transform: 'translateX(-5px)' }, { transform: 'translateX(5px)' }, { transform: 'translateX(-3px)' }, { transform: 'none' }], 320);
    }
  }
}
