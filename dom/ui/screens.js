// screens.js — every screen that stops the game: the title, pause, options,
// credits, the results and "see you". Each function builds one, adds it to
// the menus and returns what the game needs of it.

import { OPTION_RANGES } from './options.js';
import { divider, h, hexButton, iconButton, setText } from './dom.js';
import { easeOut, formatScore, formatTime } from './format.js';

const screen = (name, label, ...children) =>
  h('section', { class: `screen ${name}`, role: 'dialog', 'aria-modal': 'true', 'aria-label': label }, ...children);

const heading = (text, props = {}) => h('h2', { ...props, class: `heading ${props.class ?? ''}` }, text);

// ── Title ─────────────────────────────────────────────────────────────────

const TIP_MS = 5200;
const TIPS = [
  'One press sends the cylinder to the other end. Always, at once.',
  'Only the cylinder pops. The rest of the pole is your weak spot.',
  'It pops what is in its way, up and down.',
  'The pole turns red where a ball comes close.',
  'Orange explodes. Let it take friends along.',
  'Green turns the whole pole into a weapon.',
  'Every pop builds your combo. Being hit ends it.',
];
const TIP_KEYS = 'W A S D moves the pole. SPACE flips the cylinder.';
const TIP_TOUCH = 'Left thumb moves the pole. FLIP sends the cylinder.';

// The logo's own life: a light that runs along the letters, and a beam that
// pulses. Both are the same picture, masked (title.css).
export function logo() {
  return h(
    'div',
    { class: 'logo', role: 'img', 'aria-label': 'Beampop' },
    h('img', { class: 'logo-base', src: 'assets/logo.webp', alt: '', draggable: 'false' }),
    h('img', { class: 'logo-beam', src: 'assets/logo.webp', alt: '', draggable: 'false' }),
    h('div', { class: 'logo-bolt' }, h('i')),
    h('div', { class: 'logo-sweep' }, h('i')),
  );
}

export function titleScreen({ menus, startWave, onStart, onOptions, onQuit }) {
  const start = hexButton('START', { class: 'hex-start', onclick: onStart });
  if (startWave > 1) start.append(h('span', { class: 'hex-note' }, `from wave ${startWave}`));
  const tip = h('p', { class: 'tip-text' });
  const best = h('b', { class: 'digits' });
  const bestBox = h('div', { class: 'best', hidden: true }, h('span', { class: 'label' }, 'BEST'), best);
  const root = screen(
    'title',
    'Beampop',
    logo(),
    h('div', { class: 'tip' }, h('span', { class: 'label' }, 'HOW TO PLAY'), tip),
    bestBox,
    h(
      'div',
      { class: 'title-menu' },
      start,
      h(
        'div',
        { class: 'title-row' },
        iconButton('gear', 'OPTIONS', { onclick: onOptions }),
        h('span', { class: 'bar', 'aria-hidden': 'true' }),
        iconButton('power', 'QUIT', { onclick: onQuit }),
      ),
      divider(),
    ),
  );
  let at = 0;
  const showTip = () => {
    const touch = document.body.dataset.input === 'touch';
    const tips = [touch ? TIP_TOUCH : TIP_KEYS, ...TIPS];
    tip.textContent = tips[(at + 1) % tips.length]; // the rule of the game first
    at += 1;
    // The same animation again: from its start.
    for (const animation of tip.getAnimations()) {
      animation.cancel();
      animation.play();
    }
  };
  setInterval(() => {
    if (menus.top === 'title') showTip();
  }, TIP_MS);
  menus.add('title', { root, first: () => start });
  showTip();
  return {
    root,
    setBest(score) {
      bestBox.hidden = !(score > 0);
      best.textContent = formatScore(score);
    },
  };
}

// ── Pause ─────────────────────────────────────────────────────────────────

export function pauseScreen({ menus, onResume, onRestart, onOptions, onQuit }) {
  const resume = hexButton('RESUME', { onclick: onResume });
  const root = screen(
    'pause',
    'Paused',
    heading('PAUSED'),
    divider(),
    resume,
    h(
      'div',
      { class: 'choices' },
      iconButton('restart', 'RESTART', { onclick: onRestart }),
      iconButton('gear', 'OPTIONS', { onclick: onOptions }),
      iconButton('home', 'QUIT TO TITLE', { onclick: onQuit }),
    ),
  );
  menus.add('pause', { root, first: () => resume, onBack: onResume });
  return { root };
}

// ── Options and credits ───────────────────────────────────────────────────

function toggle(label, note, isOn, onChange) {
  const button = h('button', { type: 'button', role: 'switch', class: 'switch', 'aria-label': label }, h('i'));
  const show = () => button.setAttribute('aria-checked', String(Boolean(isOn())));
  button.addEventListener('click', () => {
    onChange(!isOn());
    show();
  });
  show();
  const row = optionRow(label, note, button);
  // The whole row is a big enough target for a thumb.
  row.addEventListener('click', (event) => {
    if (!button.contains(event.target)) button.click();
  });
  return { row, show };
}

const optionRow = (label, note, ...controls) =>
  h(
    'div',
    { class: 'option' },
    h('span', { class: 'option-name' }, label, note ? h('small', {}, note) : null),
    ...controls,
  );

function slider(options, name, label) {
  const { min, max, step } = OPTION_RANGES[name];
  const value = h('output', { class: 'option-value' });
  const input = h('input', { type: 'range', min, max, step, 'aria-label': label });
  const show = () => {
    const now = options.get(name);
    input.valueAsNumber = now;
    input.style.setProperty('--fill', String((now - min) / (max - min)));
    value.textContent = `${Math.round(now * 100)}%`;
  };
  input.addEventListener('input', () => {
    options.set(name, input.valueAsNumber);
    show();
  });
  show();
  return optionRow(label, null, input, value);
}

// `host`: what the page around the game can do (dom/runtime/main.js).
export function optionsScreen({ menus, options, host }) {
  const back = iconButton('back', 'BACK', { onclick: () => menus.close('options') });
  const graphics = h('button', { type: 'button', class: 'pill', onclick: () => host.openGraphics() }, 'OPEN');
  const fullscreen = toggle('Fullscreen', null, host.fullscreen.isOn, () => host.fullscreen.toggle());
  const stats = toggle('Stats', 'frame rate and timings', host.stats.isOpen, (on) => host.stats.setOpen(on));
  host.fullscreen.onChange(() => fullscreen.show());
  const sound = toggle('Sound', 'M turns it on and off', () => options.get('sound'), (on) => options.set('sound', on));
  options.onChange((name) => name === 'sound' && sound.show()); // M works here too
  const simple = toggle('Simple graphics', 'faster on slow devices', () => options.get('simple'), (on) => options.set('simple', on));
  options.onChange((name) => name === 'simple' && simple.show()); // the game may do it itself
  const flag = (name, label, note) =>
    toggle(label, note, () => options.get(name), (on) => options.set(name, on)).row;
  const root = screen(
    'options',
    'Options',
    h(
      'div',
      { class: 'panel' },
      heading('OPTIONS'),
      divider(),
      h(
        'div',
        { class: 'option-list' },
        sound.row,
        slider(options, 'effects', 'Effects'),
        slider(options, 'music', 'Music'),
        slider(options, 'sensitivity', 'Camera speed'),
        flag('invert', 'Invert camera', 'drag down to look up'),
        slider(options, 'shake', 'Camera shake'),
        flag('calm', 'Reduced flashes', 'softer screen effects'),
        optionRow('Graphics', 'resolution, anti-aliasing', graphics),
        simple.row,
        host.fullscreen.available ? fullscreen.row : null,
        stats.row,
      ),
      h(
        'div',
        { class: 'panel-foot' },
        back,
        h('button', { type: 'button', class: 'quiet', onclick: () => menus.open('credits') }, 'CREDITS'),
      ),
    ),
  );
  menus.add('options', {
    root,
    first: () => root.querySelector('input'),
    onBack: () => menus.close('options'),
    onOpen: () => {
      sound.show();
      fullscreen.show();
      stats.show();
    },
  });
  return { root };
}

export function creditsScreen({ menus }) {
  const back = iconButton('back', 'BACK', { onclick: () => menus.close('credits') });
  const link = (href, text) => h('a', { href, target: '_blank', rel: 'noopener' }, text);
  const root = screen(
    'credits',
    'Credits',
    h(
      'div',
      { class: 'panel' },
      heading('CREDITS'),
      divider(),
      h('p', {}, 'Made with ', link('https://github.com/awsm-fun/awsm-renderer', 'AWSM renderer'), ', drawn with WebGPU. Sound made with the ', link('https://audio.awsm.fun', 'AWSM audio editor'), '.'),
      h('p', {}, 'A love letter to every game where you popped things from below.'),
      h(
        'p',
        { class: 'fine' },
        'Fonts: Exo 2 (',
        link('assets/fonts/exo-2-OFL.txt', 'licence'),
        ') and Montserrat (',
        link('assets/fonts/montserrat-OFL.txt', 'licence'),
        '), both under the SIL Open Font License 1.1.',
      ),
      h('div', { class: 'panel-foot' }, back),
    ),
  );
  menus.add('credits', { root, first: () => back, onBack: () => menus.close('credits') });
  return { root };
}

// ── Results: game over and victory ────────────────────────────────────────

const COUNT_SECONDS = 1.3;

export function resultsScreen({ menus, onAgain, onContinue, onTitle }) {
  const kicker = h('p', { class: 'kicker' });
  const title = heading('', { class: 'results-title' });
  const score = h('div', { class: 'results-score digits' });
  const best = h('div', { class: 'results-best' });
  const again = hexButton('PLAY AGAIN', { onclick: onAgain });
  const goOn = hexButton('KEEP GOING', { onclick: onContinue });
  const againSmall = iconButton('restart', 'PLAY AGAIN', { onclick: onAgain });
  const cells = {};
  const cell = (name, label) => {
    cells[name] = h('b', { class: 'digits' });
    return h('div', { class: 'stat' }, h('span', { class: 'label' }, label), cells[name]);
  };
  const root = screen(
    'results',
    'Results',
    kicker,
    title,
    divider(),
    h('span', { class: 'label' }, 'SCORE'),
    score,
    best,
    h(
      'div',
      { class: 'stat-row' },
      cell('hits', 'HITS TAKEN'),
      cell('combo', 'BEST COMBO'),
      cell('pops', 'POPS'),
      cell('time', 'TIME'),
    ),
    goOn,
    again,
    h('div', { class: 'choices' }, againSmall, iconButton('home', 'TITLE', { onclick: onTitle })),
  );
  let result = null;
  let since = 0;
  const show = (part) => {
    setText(score, formatScore(result.score * part));
    setText(cells.hits, String(Math.round(result.hits * part)));
    setText(cells.combo, `x${Math.max(1, Math.round(result.combo * part))}`);
    setText(cells.pops, String(Math.round(result.pops * part)));
    setText(cells.time, formatTime(result.seconds * part));
  };
  menus.add('results', { root, first: () => (goOn.hidden ? again : goOn) });
  return {
    root,
    // `record`: the best score to compare with, 0 if this one is it.
    open(next, { isBest, record }) {
      result = next;
      since = 0;
      root.classList.toggle('won', result.won);
      kicker.textContent = result.won ? 'THE CORE IS GONE' : `YOU REACHED WAVE ${result.wave}`;
      title.textContent = result.won ? 'YOU WON' : 'GAME OVER';
      best.classList.toggle('new', isBest);
      best.textContent = isBest ? 'NEW BEST' : record > 0 ? `best ${formatScore(record)}` : '';
      goOn.hidden = !result.won;
      again.hidden = result.won;
      againSmall.hidden = !result.won;
      show(0);
      menus.open('results');
    },
    frame(dt) {
      if (result === null || menus.top !== 'results' || since > COUNT_SECONDS) return;
      since += dt;
      show(easeOut((since - 0.25) / (COUNT_SECONDS - 0.25)));
      if (since > COUNT_SECONDS) {
        show(1);
        root.classList.add('counted');
      } else root.classList.remove('counted');
    },
  };
}

// ── See you ───────────────────────────────────────────────────────────────

// A page can't close its own tab, so QUIT says goodbye and leaves the door open.
export function byeScreen({ menus }) {
  const back = iconButton('back', 'COME BACK', { onclick: () => menus.close('bye') });
  const root = screen(
    'bye',
    'See you',
    heading('SEE YOU'),
    divider(),
    h('p', {}, 'Thanks for playing. You can close this tab now.'),
    back,
  );
  menus.add('bye', { root, first: () => back, onBack: () => menus.close('bye') });
  return { root };
}
