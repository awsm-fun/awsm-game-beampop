// format.js — numbers as the player reads them. Pure: tested in dom/test/.

// 15230 → "15,230". Always commas: the same look in every language.
export function formatScore(value) {
  const whole = Math.max(0, Math.round(Number.isFinite(value) ? value : 0));
  return String(whole).replace(/\B(?=(\d{3})+(?!\d))/g, ',');
}

// Seconds left → "01:42". A started second still counts, so "00:00" means over.
export function formatTime(seconds) {
  const whole = Math.max(0, Math.ceil(Number.isFinite(seconds) ? seconds : 0));
  const two = (n) => String(n).padStart(2, '0');
  return `${two(Math.floor(whole / 60))}:${two(whole % 60)}`;
}

// Shots that hit, of all shots → "83%". No shots: a dash, not 0%.
export function formatAccuracy(hits, shots) {
  if (!(shots > 0)) return '–';
  return `${Math.round((Math.min(hits, shots) / shots) * 100)}%`;
}

// The next number to show while `shown` runs up to `target`: fast when far
// away, never slower than a few points a frame, never past the target.
// A lower target (a new run) is taken at once.
export function countTowards(shown, target, dt) {
  if (target <= shown) return target;
  const gap = target - shown;
  const step = Math.max(gap * (1 - Math.exp(-dt * 9)), 180 * dt);
  return Math.min(target, shown + step);
}

// 0..1 → 0..1, fast first (the results running up).
export function easeOut(t) {
  const c = Math.min(Math.max(t, 0), 1);
  return 1 - (1 - c) ** 3;
}
