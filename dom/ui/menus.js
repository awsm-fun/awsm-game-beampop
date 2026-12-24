// menus.js — the screens over the game: which one is open, and moving around
// in it with a keyboard or a gamepad. The top screen has the focus to itself;
// whatever is under it is `inert`.

const FOCUSABLE = 'button:not([disabled]), a[href], input:not([disabled]), select:not([disabled])';

const DIRECTIONS = {
  ArrowUp: [0, -1],
  ArrowDown: [0, 1],
  ArrowLeft: [-1, 0],
  ArrowRight: [1, 0],
  KeyW: [0, -1],
  KeyS: [0, 1],
  KeyA: [-1, 0],
  KeyD: [1, 0],
};

export class Menus {
  #screens = new Map();
  #stack = []; // names, the top one last
  #onChange;
  // Whether the last thing used was a key or a pad: only then does the focus
  // show. (Left alone, the browser would light up START before anyone came.)
  #keyed = false;

  // onChange(name of the top screen, or null) after every change.
  constructor({ onChange = () => {} } = {}) {
    this.#onChange = onChange;
    window.addEventListener('pointerdown', () => (this.#keyed = false), { capture: true });
  }

  // root: the screen's element. first: what gets the focus, and what Enter
  // and Space press while nothing has it. onBack: Escape (none: it stays).
  add(name, { root, first = () => null, onBack = null, onOpen = null }) {
    root.hidden = true;
    root.tabIndex = -1;
    this.#screens.set(name, { root, first, onBack, onOpen, focus: null, timer: 0 });
  }

  get top() {
    return this.#stack.at(-1) ?? null;
  }

  has(name) {
    return this.#stack.includes(name);
  }

  open(name) {
    if (this.has(name)) return;
    const below = this.#screens.get(this.top);
    if (below) below.focus = document.activeElement;
    this.#stack.push(name);
    const screen = this.#screens.get(name);
    screen.onOpen?.();
    this.#show(screen);
    this.#settle();
    this.#focus(screen, null);
  }

  // Closes `name` and everything opened on top of it.
  close(name) {
    const at = this.#stack.indexOf(name);
    if (at < 0) return;
    for (const gone of this.#stack.splice(at)) this.#hide(this.#screens.get(gone));
    this.#settle();
    const screen = this.#screens.get(this.top);
    if (screen) this.#focus(screen, screen.focus);
    else if (document.activeElement instanceof HTMLElement) document.activeElement.blur();
  }

  closeAll() {
    if (this.#stack.length > 0) this.close(this.#stack[0]);
  }

  back() {
    this.#screens.get(this.top)?.onBack?.();
  }

  // A key while a screen is open. Returns whether it was used here (then the
  // page stops its default action); a button that has the focus presses
  // itself.
  key(event) {
    const screen = this.#screens.get(this.top);
    if (!screen) return false;
    this.#keyed = true;
    const focused = this.#focused(screen);
    if (event.code === 'Escape') {
      if (!event.repeat) this.back();
      return true;
    }
    if (event.code === 'Tab') {
      this.#step(screen, event.shiftKey ? -1 : 1);
      return true;
    }
    if (event.code === 'Enter' || event.code === 'NumpadEnter' || event.code === 'Space') {
      if (event.repeat) return true; // held: one press
      if (focused) return false;
      this.press();
      return true;
    }
    const direction = DIRECTIONS[event.code];
    if (!direction) return false;
    // Left and right move a slider.
    if (focused?.matches('input[type=range]') && direction[0] !== 0) {
      this.adjust(direction[0]);
      return true;
    }
    this.move(...direction);
    return true;
  }

  // Presses what has the focus, else the screen's first choice.
  press() {
    this.#keyed = true;
    const screen = this.#screens.get(this.top);
    if (screen) (this.#focused(screen) ?? screen.first())?.click();
  }

  // Moves the focus to the nearest control that way (-1, 0 or 1 each).
  move(dx, dy) {
    const screen = this.#screens.get(this.top);
    if (!screen) return;
    this.#keyed = true;
    const from = this.#focused(screen);
    // Nothing to see yet: the first press only shows where it is.
    if (!from || !from.matches(':focus-visible')) {
      this.#focus(screen, from);
      return;
    }
    const a = from.getBoundingClientRect();
    let best = null;
    let bestCost = Infinity;
    for (const element of this.#controls(screen)) {
      if (element === from) continue;
      const b = element.getBoundingClientRect();
      const x = b.left + b.width / 2 - (a.left + a.width / 2);
      const y = b.top + b.height / 2 - (a.top + a.height / 2);
      const along = x * dx + y * dy;
      if (along < 4) continue;
      const cost = along + Math.abs(x * dy) * 0.1 + Math.abs(y * dx) * 4;
      if (cost < bestCost) {
        bestCost = cost;
        best = element;
      }
    }
    best?.focus({ focusVisible: true });
  }

  // Moves a focused slider by one step of its own times two. Returns whether
  // there was one.
  adjust(direction) {
    const screen = this.#screens.get(this.top);
    const slider = screen && this.#focused(screen);
    if (!slider?.matches('input[type=range]')) return false;
    slider.valueAsNumber += direction * Number(slider.step) * 2;
    slider.dispatchEvent(new Event('input', { bubbles: true }));
    return true;
  }

  // ── private ──

  #controls(screen) {
    return [...screen.root.querySelectorAll(FOCUSABLE)].filter((element) => element.offsetParent !== null);
  }

  #focused(screen) {
    const element = document.activeElement;
    return element !== screen.root && screen.root.contains(element) ? element : null;
  }

  #step(screen, by) {
    const controls = this.#controls(screen);
    if (controls.length === 0) return;
    const at = controls.indexOf(document.activeElement);
    const next = at < 0 ? (by > 0 ? 0 : controls.length - 1) : (at + by + controls.length) % controls.length;
    controls[next].focus({ focusVisible: true });
  }

  #focus(screen, element) {
    const target = (element && screen.root.contains(element) ? element : screen.first()) ?? screen.root;
    // Focusing what already has the focus changes nothing, not even its look.
    if (target === document.activeElement) target.blur();
    target.focus({ preventScroll: true, focusVisible: this.#keyed });
  }

  #show(screen) {
    clearTimeout(screen.timer);
    screen.root.classList.remove('leaving');
    screen.root.hidden = false;
    screen.root.scrollTop = 0;
  }

  // Fades out (menus.css), then is gone.
  #hide(screen) {
    screen.root.classList.add('leaving');
    screen.root.inert = true;
    clearTimeout(screen.timer);
    screen.timer = setTimeout(() => {
      screen.root.hidden = true;
      screen.root.classList.remove('leaving');
    }, 240);
  }

  #settle() {
    for (const [i, name] of this.#stack.entries()) {
      const { root } = this.#screens.get(name);
      const top = i === this.#stack.length - 1;
      root.inert = !top;
      root.classList.toggle('under', !top);
      root.style.zIndex = String(i + 1);
    }
    this.#onChange(this.top);
  }
}
