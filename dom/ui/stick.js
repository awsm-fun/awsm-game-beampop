// stick.js — turning thumbs into numbers. Pure: tested in dom/test/.

// A finger dragged (dx, dy) CSS pixels (y down) from where it landed →
// x to the right and y up, each -1..1, and where the knob is drawn.
export function dragStick(dx, dy, radius, dead = 0.12) {
  const length = Math.hypot(dx, dy);
  if (length === 0) return { x: 0, y: 0, knobX: 0, knobY: 0 };
  const held = Math.min(length, radius);
  const ux = dx / length;
  const uy = dy / length;
  const push = pushed(held / radius, dead);
  return { x: ux * push, y: -uy * push || 0, knobX: ux * held, knobY: uy * held };
}

// A gamepad's stick (y down) → x to the right, y up. The dead zone is round,
// so a diagonal is as sensitive as a straight push.
export function padStick(x, y, dead = 0.16) {
  const length = Math.hypot(x, y);
  if (length <= dead) return { x: 0, y: 0 };
  const push = pushed(Math.min(length, 1), dead);
  return { x: (x / length) * push, y: (-y / length) * push || 0 };
}

// The first gamepad with the usual layout, if there is one. A page in a frame
// (on awsm.fun the game is in one) may be refused gamepads, and then the
// browser throws: that is only a visitor without a gamepad.
export function standardPad(from = globalThis.navigator) {
  try {
    return [...(from?.getGamepads?.() ?? [])].find((one) => one?.connected && one.mapping === 'standard');
  } catch {
    return undefined;
  }
}

// 0..1 → 0..1 with nothing under the dead zone and no jump at its edge.
function pushed(amount, dead) {
  return amount <= dead ? 0 : (amount - dead) / (1 - dead);
}

// One wheel event → the zoom it means, about ±1 per notch. Browsers report
// pixels, lines or pages; a trackpad sends many small ones.
export function wheelZoom({ deltaY, deltaMode, ctrlKey }) {
  const notch = deltaMode === 1 ? 3 : deltaMode === 2 ? 1 : 100;
  // A pinch on a trackpad arrives as ctrl + a tenth of the usual amount.
  const zoom = (deltaY / notch) * (ctrlKey ? 8 : 1);
  return Math.min(Math.max(zoom, -2), 2);
}

// Two fingers from `before` to `after` pixels apart → zoom (> 0: further away).
export function pinchZoom(before, after) {
  if (!(before > 0) || !(after > 0)) return 0;
  return Math.log2(before / after) * 6;
}
