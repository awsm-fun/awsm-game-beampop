// RUNTIME: shared by every game; your game goes in app/src/game/ and dom/game.js
//
// loading.js — the loading screen, the "cannot start" screen and the panel
// for errors.
//
// The loading screen is in the static HTML, so it shows the moment the page
// arrives, while the wasm modules are still downloading: the logo, dim, and a
// line of light that fills as steps finish and bytes arrive. It comes back
// whenever the renderer loads the scene again. The log behind it is in the
// console, and on screen with `?debug`.

import { LoadingProgress } from '../ui/progress.js';
import { queryHas } from './kit/kit-web.js';

// The newest log lines kept on screen (with ?debug).
const MAX_LOADING_LINES = 14;

const screen = document.getElementById('loading');
const log = document.getElementById('loading-log');
const line = document.getElementById('loading-line');
const bar = document.getElementById('loading-bar');

const debug = queryHas('debug');
log.hidden = !debug;

let progress = new LoadingProgress();

function showProgress(value) {
  line.style.transform = `scaleX(${value.toFixed(3)})`;
  bar.setAttribute('aria-valuenow', String(Math.round(value * 100)));
}

// Adds a line to the log. Every line is stamped with the seconds since the
// page started loading: the gaps between stamps show where a slow start
// spends its time, in a form a user can copy into a report.
export function loadingLog(message) {
  const seconds = (performance.now() / 1000).toFixed(2).padStart(6);
  const text = `[${seconds}s] ${message}`;
  console.log(`loading: ${text}`);
  if (!debug) return;
  const row = document.createElement('div');
  row.textContent = text;
  log.append(row);
  while (log.childElementCount > MAX_LOADING_LINES) log.firstElementChild.remove();
}

// One more part of the start is done.
export function loadingStep(message) {
  loadingLog(message);
  showProgress(progress.step());
}

// Bytes of the scene, as they arrive.
export function loadingDownload({ loaded, total, stopped = false }) {
  showProgress(progress.download(loaded, total, stopped));
}

// Shows the loading screen again: a new load is starting.
export function loadingStart() {
  log.replaceChildren();
  progress = new LoadingProgress();
  showProgress(0);
  screen.classList.remove('done');
}

// Fills the line and fades the loading screen out (loading.css). It stays in
// the page, hidden, for the next loadingStart().
export function loadingDone() {
  showProgress(1);
  screen.classList.add('done');
}

// ── Errors ──

const errorPanel = document.getElementById('error');
const errorText = document.getElementById('error-text');
document.getElementById('error-reload').addEventListener('click', () => window.location.reload());
document.getElementById('error-close').addEventListener('click', () => {
  errorPanel.hidden = true;
});

// The panel with everything that went wrong (none: it goes away).
export function showErrors(lines) {
  errorText.textContent = lines.join('\n\n');
  errorPanel.hidden = lines.length === 0;
  if (lines.length > 0) document.body.dataset.phase = 'error';
}

// The page cannot run at all (no cross-origin isolation, no WebGPU, …): say so
// in words anyone can use, with the reason below for whoever can fix it.
export function fatal(message, { title = "Beampop can't start here", help } = {}) {
  loadingLog(`FATAL: ${message}`);
  document.body.dataset.phase = 'error';
  document.getElementById('ui').hidden = true;
  document.getElementById('fatal-title').textContent = title;
  document.getElementById('fatal-help').textContent = help;
  document.getElementById('fatal-detail').textContent = message;
  document.getElementById('fatal').hidden = false;
  screen.classList.add('stopped');
}
