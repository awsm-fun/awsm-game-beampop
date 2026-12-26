// input.js — keyboard, mouse, touch and gamepad, turned into what the game
// understands: keys, a stick, a look, and hold. While a menu is open the same
// devices move around in the menu, and the game hears nothing.

import { OCTAGON, h, icon } from './dom.js';
import { dragStick, padStick, pinchZoom, standardPad, wheelZoom } from './stick.js';

const STICK_RADIUS = 58; // CSS pixels from the middle to the rim
const PAD_LOOK = 780; // CSS pixels a second at full tilt
const PAD_ZOOM = 5; // notches a second
// Held in a menu, a direction repeats like a key.
const REPEAT_FIRST = 0.38;
const REPEAT_NEXT = 0.13;
const PAD = { A: 0, B: 1, LEFT_TRIGGER: 6, RIGHT_TRIGGER: 7, START: 9, UP: 12, DOWN: 13, LEFT: 14, RIGHT: 15 };
const HOLD_BUTTONS = [PAD.A, PAD.LEFT_TRIGGER, PAD.RIGHT_TRIGGER];

// send: { key(id, down), look(dx, dy, zoom), stick(x, y), hold(on) }
// playing(): whether the game takes input now
// dialogOpen(): one of the kit's own dialogs is open and has the keyboard
// escape: whether Escape pauses (P always does)
// onUsed(what): 'move', 'look' or 'hold' was used
// onPad(): a button of the gamepad went down (the browser has no event for it)
export function installInput({ canvas, root, menus, keyCodes, holdKey, send, playing, dialogOpen, escape = true, onPause, onUsed, onPad }) {
  const held = new Set(); // keys the game has been told are down
  // Pressed in a menu and not let go yet: a held Space that started the game
  // must not also hold.
  const spent = new Set();

  const setDevice = (device) => {
    if (document.body.dataset.input !== device) document.body.dataset.input = device;
  };
  setDevice(window.matchMedia?.('(pointer: coarse)').matches ? 'touch' : 'keys');

  // ── Keyboard ──

  window.addEventListener('keydown', (event) => {
    if (event.ctrlKey || event.metaKey || event.altKey) return; // leave shortcuts alone
    if (dialogOpen()) return;
    if (menus.top !== null) {
      setDevice('keys');
      spent.add(event.code);
      if (menus.key(event)) event.preventDefault();
      return;
    }
    if ((event.code === 'Escape' && escape) || event.code === 'KeyP') {
      if (!event.repeat && playing()) onPause();
      return;
    }
    const key = keyCodes[event.code];
    if (key === undefined) return;
    event.preventDefault(); // no page scrolling on Space or the arrows
    setDevice('keys');
    // A held key repeats its keydown; only the first one is news. One held
    // since before the game listened is taken up by its next repeat (so W
    // held through the start moves the pole), except the one that pressed a
    // button.
    if (!playing() || held.has(key)) return;
    if (spent.has(event.code)) {
      if (event.repeat && key === holdKey) return;
      spent.delete(event.code);
    }
    if (send.key(key, true) === false) return;
    held.add(key);
    onUsed(key === holdKey ? 'hold' : 'move');
  });

  window.addEventListener('keyup', (event) => {
    spent.delete(event.code);
    const key = keyCodes[event.code];
    if (key === undefined || !held.delete(key)) return;
    send.key(key, false);
  });

  // ── Look: a drag on the canvas, the wheel, two fingers ──

  let lookX = 0;
  let lookY = 0;
  let zoom = 0;
  const pointers = new Map(); // the ones that look: id → { x, y }
  let apart = 0; // between two fingers

  const spread = () => {
    const [a, b] = [...pointers.values()];
    return Math.hypot(a.x - b.x, a.y - b.y);
  };

  canvas.addEventListener('pointerdown', (event) => {
    // Inside an iframe the keys go to the page around it until the frame is
    // pressed.
    canvas.focus({ preventScroll: true });
    if (event.pointerType === 'touch') setDevice('touch');
    if (!playing()) return;
    canvas.setPointerCapture(event.pointerId);
    if (event.pointerType === 'touch' && stick.id === null && event.clientX < window.innerWidth / 2) {
      stick.grab(event);
      return;
    }
    pointers.set(event.pointerId, { x: event.clientX, y: event.clientY });
    if (pointers.size === 2) apart = spread();
    if (event.pointerType !== 'touch') canvas.classList.add('dragging');
  });

  canvas.addEventListener('pointermove', (event) => {
    if (event.pointerId === stick.id) {
      stick.drag(event);
      return;
    }
    const pointer = pointers.get(event.pointerId);
    if (!pointer) return;
    // Two fingers turn the view half as much each, so it follows the hand.
    const share = 1 / pointers.size;
    lookX += (event.clientX - pointer.x) * share;
    lookY += (event.clientY - pointer.y) * share;
    pointer.x = event.clientX;
    pointer.y = event.clientY;
    if (pointers.size === 2) {
      const now = spread();
      zoom += pinchZoom(apart, now);
      apart = now;
    }
  });

  const letGo = (event) => {
    if (event.pointerId === stick.id) stick.release();
    pointers.delete(event.pointerId);
    if (pointers.size === 2) apart = spread();
    if (pointers.size === 0) canvas.classList.remove('dragging');
  };
  canvas.addEventListener('pointerup', letGo);
  canvas.addEventListener('pointercancel', letGo);
  canvas.addEventListener('lostpointercapture', letGo);
  canvas.addEventListener('contextmenu', (event) => event.preventDefault());
  canvas.addEventListener(
    'wheel',
    (event) => {
      event.preventDefault(); // no page zoom from a trackpad's pinch
      if (playing()) zoom += wheelZoom(event);
    },
    { passive: false },
  );

  // ── The stick: thumb, or gamepad ──

  let stickX = 0;
  let stickY = 0;
  let sentX = 0;
  let sentY = 0;

  const base = h('div', { class: 'stick', 'aria-hidden': 'true' }, h('i'));
  const knob = base.firstChild;
  const stick = {
    id: null,
    x: 0,
    y: 0,
    grab(event) {
      this.id = event.pointerId;
      // Where the thumb lands is the middle, but the whole ring stays visible.
      const edge = STICK_RADIUS + 12;
      this.x = Math.max(event.clientX, edge);
      this.y = Math.min(event.clientY, window.innerHeight - edge);
      base.style.transform = `translate(${this.x}px, ${this.y}px)`;
      base.classList.add('on');
      this.drag(event);
    },
    drag(event) {
      const at = dragStick(event.clientX - this.x, event.clientY - this.y, STICK_RADIUS);
      stickX = at.x;
      stickY = at.y;
      knob.style.transform = `translate(${at.knobX.toFixed(1)}px, ${at.knobY.toFixed(1)}px)`;
      if (stickX || stickY) onUsed('move');
    },
    release() {
      if (this.id === null) return;
      this.id = null;
      stickX = 0;
      stickY = 0;
      base.classList.remove('on');
      base.style.transform = '';
      knob.style.transform = '';
    },
  };

  // ── Touch buttons ──

  const holdButton = h('button', { type: 'button', class: 'hold', 'aria-label': 'Hold', tabindex: '-1' });
  holdButton.innerHTML = `<svg viewBox="-6 -6 72 72" aria-hidden="true">
    <path d="${OCTAGON}" class="hold-fill"/>
    <g fill="none" stroke="url(#beam-line)"><path d="${OCTAGON}" stroke-width="9" opacity=".1"/><path d="${OCTAGON}" stroke-width="5" opacity=".2"/>
    <path d="${OCTAGON}" stroke-width="1.6"/></g></svg><span>HOLD</span>`;
  // The thumb and the gamepad can both hold; it ends when neither does.
  const holding = new Set();
  const setHold = (who, on) => {
    const before = holding.size > 0;
    if (on) holding.add(who);
    else holding.delete(who);
    if (holding.size > 0 === before) return;
    send.hold(!before);
    if (!before) onUsed('hold');
  };
  holdButton.addEventListener('pointerdown', (event) => {
    event.preventDefault();
    if (!playing()) return;
    holdButton.setPointerCapture(event.pointerId);
    holdButton.classList.add('down');
    setHold('touch', true);
  });
  for (const type of ['pointerup', 'pointercancel', 'lostpointercapture']) {
    holdButton.addEventListener(type, () => {
      holdButton.classList.remove('down');
      setHold('touch', false);
    });
  }
  holdButton.addEventListener('contextmenu', (event) => event.preventDefault());

  const pauseButton = h('button', { type: 'button', class: 'pause-button', 'aria-label': 'Pause', tabindex: '-1', onclick: () => playing() && onPause() });
  pauseButton.append(icon('pause'));
  const touch = h('div', { class: 'touch', hidden: true }, base, holdButton, pauseButton);
  root.append(touch);

  // ── Gamepad ──

  let padDown = new Set();
  let padStickOn = false;
  let repeatIn = 0;
  let lastDirection = '';

  function padFrame(dt) {
    const pad = standardPad();
    if (!pad) {
      // It was unplugged or fell asleep: what it held is let go.
      if (padStickOn) {
        stickX = 0;
        stickY = 0;
        padStickOn = false;
      }
      setHold('pad', false);
      padDown = new Set();
      return;
    }
    const down = new Set();
    pad.buttons.forEach((button, i) => {
      if (button.pressed || button.value > 0.4) down.add(i);
    });
    const pressed = (i) => down.has(i) && !padDown.has(i);
    const left = padStick(pad.axes[0] ?? 0, pad.axes[1] ?? 0);
    const right = padStick(pad.axes[2] ?? 0, pad.axes[3] ?? 0);
    if ([...down].some((i) => !padDown.has(i))) onPad();
    if (down.size > 0 || left.x || left.y || right.x || right.y) setDevice('pad');

    if (menus.top !== null && !dialogOpen()) {
      menuFrame(dt, down, left);
      if (pressed(PAD.A)) menus.press();
      else if (pressed(PAD.B) || (pressed(PAD.START) && menus.top === 'pause')) menus.back();
      else if (pressed(PAD.START) && menus.top === 'title') menus.press();
    } else if (playing()) {
      if (pressed(PAD.START)) onPause();
      const padX = (down.has(PAD.RIGHT) ? 1 : 0) - (down.has(PAD.LEFT) ? 1 : 0);
      const padY = (down.has(PAD.UP) ? 1 : 0) - (down.has(PAD.DOWN) ? 1 : 0);
      const moving = Boolean(left.x || left.y || padX || padY);
      if (stick.id === null && (moving || padStickOn)) {
        stickX = padX || left.x;
        stickY = padY || left.y;
        padStickOn = moving;
        if (moving) onUsed('move');
      }
      lookX += right.x * PAD_LOOK * dt;
      lookY -= right.y * PAD_LOOK * dt;
      zoom += (down.has(4) ? PAD_ZOOM * dt : 0) - (down.has(5) ? PAD_ZOOM * dt : 0);
      // From a press on: the one that chose something in a menu doesn't hold.
      if (HOLD_BUTTONS.some(pressed)) setHold('pad', true);
      else if (!HOLD_BUTTONS.some((i) => down.has(i))) setHold('pad', false);
    }
    padDown = down;
  }

  function menuFrame(dt, down, left) {
    let x = (down.has(PAD.RIGHT) ? 1 : 0) - (down.has(PAD.LEFT) ? 1 : 0);
    let y = (down.has(PAD.DOWN) ? 1 : 0) - (down.has(PAD.UP) ? 1 : 0);
    if (!x && !y && Math.hypot(left.x, left.y) > 0.5) {
      if (Math.abs(left.x) > Math.abs(left.y)) x = Math.sign(left.x);
      else y = -Math.sign(left.y);
    }
    if (y) x = 0;
    const direction = x || y ? `${x},${y}` : '';
    repeatIn -= dt;
    if (direction && (direction !== lastDirection || repeatIn <= 0)) {
      repeatIn = direction === lastDirection ? REPEAT_NEXT : REPEAT_FIRST;
      if (!(x && menus.adjust(x))) menus.move(x, y);
    }
    lastDirection = direction;
  }

  // ── Out ──

  // Everything held is let go: a menu opened, or the page lost the keyboard
  // (then no keyup ever comes).
  function release() {
    for (const key of held) send.key(key, false);
    held.clear();
    stick.release();
    stickX = 0;
    stickY = 0;
    pointers.clear();
    canvas.classList.remove('dragging');
    holdButton.classList.remove('down');
    for (const who of [...holding]) setHold(who, false);
    lookX = 0;
    lookY = 0;
    zoom = 0;
  }

  return {
    release,
    // The game was replaced by a new one, which starts with nothing held.
    forget() {
      release();
      sentX = 0;
      sentY = 0;
    },
    showTouch(on) {
      touch.hidden = !on;
    },
    frame(dt) {
      padFrame(dt);
      if (lookX || lookY || zoom) {
        send.look(lookX, lookY, zoom);
        if (Math.abs(lookX) + Math.abs(lookY) > 2 || zoom) onUsed('look');
        lookX = 0;
        lookY = 0;
        zoom = 0;
      }
      if (stickX !== sentX || stickY !== sentY) {
        sentX = stickX;
        sentY = stickY;
        send.stick(stickX, stickY);
      }
    },
  };
}
