// dom.js — small helpers for building the screens.

// h('div', { class: 'x', onclick }, 'text', child): an element. `html` sets
// markup of our own (the icons); nothing from outside goes through it.
export function h(tag, props = {}, ...children) {
  const element = document.createElement(tag);
  for (const [name, value] of Object.entries(props)) {
    if (value === null || value === undefined || value === false) continue;
    if (name.startsWith('on')) element.addEventListener(name.slice(2), value);
    else if (name === 'html') element.innerHTML = value;
    else element.setAttribute(name, value === true ? '' : value);
  }
  element.append(...children.filter((child) => child !== null && child !== undefined));
  return element;
}

// Changes the text only when it is different: writing the same text again
// would still make the browser lay it out again.
export function setText(element, text) {
  if (element.__text === text) return;
  element.__text = text;
  element.textContent = text;
}

const HEART = 'M12 21 2.9 11.9C.4 9.4.4 5.4 2.9 2.9c2.4-2.4 6.3-2.4 8.7 0l.4.4.4-.4c2.4-2.4 6.3-2.4 8.7 0 2.5 2.5 2.5 6.5 0 9z';

// A gear with eight teeth, drawn once here rather than as a long path by hand.
function gear() {
  let teeth = '';
  for (let i = 0; i < 8; i += 1) teeth += `<path d="M10.2 1.8h3.6l.7 4.4h-5z" transform="rotate(${i * 45} 12 12)"/>`;
  return `<g fill="currentColor">${teeth}</g><circle cx="12" cy="12" r="5.6" fill="none" stroke="currentColor" stroke-width="3.6"/>`;
}

const LINE = 'fill="none" stroke="currentColor" stroke-width="2.6" stroke-linecap="round" stroke-linejoin="round"';
const ICONS = {
  heart: `<path d="${HEART}" fill="currentColor"/>`,
  heartLine: `<path d="${HEART}" fill="none" stroke="currentColor" stroke-width="1.5"/>`,
  gear: gear(),
  power: `<path d="M7.4 5.6a8.2 8.2 0 1 0 9.2 0M12 2.4v9" ${LINE}/>`,
  restart: `<path d="M19.6 12a7.6 7.6 0 1 1-2.4-5.5M19.8 2.8v4.6h-4.6" ${LINE}/>`,
  back: `<path d="M14.5 5 7.5 12l7 7" ${LINE}/>`,
  home: `<path d="M4 11.4 12 4.6l8 6.8M6.6 10v9h10.8v-9" ${LINE}/>`,
  pause: `<path d="M8.4 5v14M15.6 5v14" ${LINE}/>`,
  // The infinity sign of the endless waves.
  endless: `<path d="M12 12c-2-3-3.6-4.4-5.8-4.4a4.4 4.4 0 0 0 0 8.8C8.4 16.4 10 15 12 12s3.6-4.4 5.8-4.4a4.4 4.4 0 0 1 0 8.8C15.6 16.4 14 15 12 12z" fill="none" stroke="currentColor" stroke-width="1.5"/>`,
};

export function icon(name, className = '') {
  return h('span', {
    class: `icon ${className}`,
    'aria-hidden': 'true',
    html: `<svg viewBox="0 0 24 24">${ICONS[name]}</svg>`,
  });
}

// The mouse of the controls line: left button and wheel, and arrows that say
// "drag it".
export function mouseIcon() {
  return h('span', {
    class: 'mouse',
    'aria-hidden': 'true',
    html: `<svg viewBox="0 0 64 56" fill="none" stroke="currentColor" stroke-width="1.6" stroke-linecap="round" stroke-linejoin="round">
      <rect x="18" y="5" width="28" height="46" rx="14"/>
      <path d="M18 24h28M32 5v5M32 19v5" />
      <rect x="29.5" y="10" width="5" height="9" rx="2.5" class="mouse-wheel"/>
      <path d="M19.5 21.5V19A12.5 12.5 0 0 1 29 6.9V21.5z" class="mouse-button"/>
      <path d="M9.5 23.5 5 28l4.5 4.5M54.5 23.5 59 28l-4.5 4.5" class="mouse-arrows"/>
    </svg>`,
  });
}

// The long six-sided button (START). The glow is a stack of wide, faint
// strokes: a blur filter would cost GPU time the scene needs.
const HEX = 'M36 65 69 20H451L484 65 451 110H69z';
export function hexButton(label, props = {}) {
  const button = h('button', { type: 'button', ...props, class: `hex ${props.class ?? ''}` });
  button.innerHTML = `<svg viewBox="0 0 520 130" aria-hidden="true">
      <path d="${HEX}" class="hex-fill"/>
      <g class="hex-glow" fill="none" stroke="url(#beam-line)" stroke-linejoin="round">
        <path d="${HEX}" stroke-width="30" opacity=".05"/><path d="${HEX}" stroke-width="20" opacity=".08"/>
        <path d="${HEX}" stroke-width="12" opacity=".13"/><path d="${HEX}" stroke-width="6" opacity=".28"/>
      </g>
      <path d="${HEX}" fill="none" stroke="url(#beam-line)" stroke-width="2.2" stroke-linejoin="round"/>
      <path d="M130 11.5 260 10.3 390 11.5 260 12.7z" fill="url(#flare-pink)"/>
      <path d="M130 118.5 260 117.3 390 118.5 260 119.7z" fill="url(#flare-blue)"/>
    </svg>`;
  button.append(h('span', { class: 'hex-label' }, label));
  return button;
}

// An eight-sided frame with an icon in it, and its word: OPTIONS, QUIT.
export function iconButton(name, label, props = {}) {
  const button = h('button', { type: 'button', ...props, class: `octo ${props.class ?? ''}` });
  button.append(
    h('span', {
      class: 'octo-frame',
      'aria-hidden': 'true',
      html: `<svg viewBox="0 0 60 60"><path d="${OCTAGON}" class="octo-fill"/><path d="${OCTAGON}" fill="none" stroke="url(#octo-line)" stroke-width="1.4"/></svg>`,
    }),
    h('span', { class: 'octo-label' }, label),
  );
  button.firstChild.append(icon(name));
  return button;
}
export const OCTAGON = 'M30 2 49.8 10.2 58 30 49.8 49.8 30 58 10.2 49.8 2 30 10.2 10.2z';

// The thin line with a diamond in the middle.
export function divider() {
  return h('div', { class: 'divider', 'aria-hidden': 'true' }, h('i'), h('b'), h('i'));
}
