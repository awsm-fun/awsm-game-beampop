// RUNTIME: shared by every game; your game goes in app/src/game/ and dom/game.js
//
// main.js — starts everything and connects it, all on the page's one thread, and
// hands everything a player sees or presses to dom/game.js. No framework, no
// build step.
//
//   renderer.js       runs the renderer (Rust), which draws into the canvas from
//                     the snapshots the app publishes
//   app.js            runs the C app (your game and its runtime); all logic and
//                     state live there
//
// The app's memory holds the "bridge block" (see app/src/runtime/bridge.h).
// Once the app is loaded, its memory goes to the renderer (`attach`), and this
// keeps its own view (bridge.js) to send input and read game events. The
// renderer's frame runs the app's steps, then draws them.
//
//   loading.js        the loading screen and the screens for errors
//   kit/settings.js   resolution and anti-aliasing, and the canvas size that
//                     follows from them (the game opens it from its options)
//   kit/stats.js      the stats panel (likewise)
//
// The files in kit/ are awsm-renderer-kit's page side, shared by every
// awsm-renderer app: copies synced from the kit (its scripts/sync-js.sh),
// not edited here. They show what the renderer sends; the policy and
// the numbers live in the kit's Rust crates, which the renderer links.

import { STORAGE_PREFIX, createGame } from '../game.js';
import { id as portalId, sdk } from '../portal.js';
import { Portal } from '../portals/portal.js';
import { load as loadApp } from './app.js';
import { Bridge, RECORD } from './bridge.js';
import { fatal, loadingDone, loadingDownload, loadingLog, loadingStart, loadingStep, showErrors } from './loading.js';
import { storageGet, storageSet } from './kit/kit-web.js';
import { Settings, resetSettingsIfAsked } from './kit/settings.js';
import { Tuner } from './kit/tune.js';
import { startRenderer as loadRenderer } from './renderer.js';
import { SlowDevice } from './slow.js';
import { installStats } from './kit/stats.js';
import { fullscreenAvailable, installFullscreen, isFullscreen, toggleFullscreen } from './kit/fullscreen.js';

const canvas = document.getElementById('view');
const gameLayer = document.getElementById('game');
const kitLayer = document.getElementById('kit');

// The kit's words, in the game's voice. Its Settings dialog is opened from the
// game's options, so it is "Graphics" here.
const KIT_WORDS = {
  title: 'GRAPHICS',
  hint: 'Lower the resolution if the game feels slow. Auto finds a good one by itself.',
  closeClass: 'dialog-close',
  compileTitle: 'ONE MOMENT',
  compileText: 'Preparing the new picture quality. The next time is instant.',
  escapeStops: true, // closing the dialog must not close the options under it
};

// ── Errors ────────────────────────────────────────────────────────────────

// Messages by source ('page', 'renderer', 'app'), so replacing the app
// can clear the old app's errors without hiding the renderer's.
const errors = new Map();

function showError(source, message) {
  console.error(`[${source}]`, message);
  loadingLog(`ERROR: ${message}`);
  errors.set(source, [...(errors.get(source) ?? []), message]);
  renderErrors();
}

function clearErrors(source) {
  if (errors.delete(source)) renderErrors();
}

function renderErrors() {
  showErrors([...errors].flatMap(([source, list]) => list.map((message) => `${source}: ${message}`)));
}

// ── Start ─────────────────────────────────────────────────────────────────

function main() {
  const oldBrowser = {
    title: 'This browser is missing a piece',
    help: 'Beampop is drawn with WebGL2. A current Chrome, Edge, Firefox or Safari has it: try one of those, or update this one.',
  };
  if (typeof WebGL2RenderingContext === 'undefined') {
    fatal('No WebGL2: WebGL2RenderingContext is missing.', oldBrowser);
    return;
  }

  // Before anything reads a stored setting. Clears the Settings and the
  // stats panel's keys only, never the best score.
  if (resetSettingsIfAsked({ prefix: STORAGE_PREFIX })) {
    loadingLog('?reset — stored settings cleared, booting with defaults');
  }
  loadingLog('main thread booting');

  // dist/ root, for the renderer's asset URLs.
  const baseUrl = new URL('./', document.baseURI).href;

  // ── Renderer ──
  //
  // It starts by probing the GPU and posting `settings-options`: the
  // Settings menu, the defaults per device class and the resolution policy.
  // Only then can the page size the canvas and pick the anti-aliasing, so
  // `init` waits for it (see startRenderer below).

  loadingLog('starting the renderer…');
  const renderer = loadRenderer({ baseUrl, onMessage: onRenderer });
  let settings = null; // once `settings-options` is in
  let tuner = null; // likewise
  let slowDevice = null; // likewise
  let simple = false; // what the renderer was told last
  let size = null; // the canvas's backing-store size the renderer has
  function onRenderer(msg) {
    if (msg?.type === 'settings-options') {
      startRenderer(msg);
      return;
    }
    // The kit's messages: the compiling overlay, the stats reports (which
    // also feed the resolution auto-tuner, about once a second).
    if (settings?.handleMessage(msg)) return;
    if (stats.handleMessage(msg)) {
      // The auto-tuner may raise the canvas size only while nobody plays: a
      // new size is a hitch. What a frame costs on the title is not what it
      // costs in play, so it hears which of the two this is.
      tuner?.report(msg, game.calmMoment(), game.inMenu() ? 'menu' : 'play');
      if (game.inMenu()) slowDevice?.menu();
      return;
    }
    switch (msg?.type) {
      case 'progress':
        loadingStep(msg.message);
        break;
      // The scene is being loaded again (the app asked, or a hot swap): the
      // same loading screen as at start-up, until the next `ready`.
      case 'loading':
        loadingStart();
        break;
      // The scene is on screen: after start-up, and after every reload.
      // (The kit's notice about a phone's lower quality, settings.ready(),
      // is left out: a dialog over the title is a poor welcome.)
      case 'ready':
        loadingLog('first frames rendered — ready');
        loadingDone();
        tuner?.ready();
        game.ready();
        break;
      case 'error':
        showError('renderer', msg.message);
        break;
      // The WebGL context is gone (a driver reset, say) and drawing has
      // stopped; only a reload brings it back.
      case 'gpu-lost':
        showError('renderer', `the graphics device was lost (${msg.reason}): reload the page`);
        break;
      // A packed scene's files as they arrive, in bytes (renderer/web/early.js).
      case 'download':
        loadingDownload(msg);
        break;
      default:
        console.warn('[renderer] unexpected message', msg);
    }
  }
  // The renderer's options are in: the Settings can work out the canvas
  // size and the anti-aliasing. From here on only the renderer changes the
  // canvas's size. The
  // anti-aliasing comes with `init`, so the renderer is built with it
  // instead of recompiling right after start-up.
  function startRenderer(options) {
    if (settings) return;
    settings = new Settings({
      prefix: STORAGE_PREFIX,
      canvas,
      container: kitLayer,
      options,
      ui: KIT_WORDS,
      log: loadingLog,
    });
    size = settings.backing();
    const { width, height } = size;
    renderer.post({ type: 'init', canvas, baseUrl, width, height, aa: settings.aa() });
    // The kit's resolution auto-tuner (kit/tune.js): it follows the GPU
    // from the stats reports, never moves a resolution the user chose, and
    // under TAA moves TAA's render scale (`taa-scale`) before the canvas. When
    // that is not enough, or not allowed, slow.js decides what happens.
    const slow = new SlowDevice({
      settings,
      container: kitLayer,
      simplify: () => game.simplify(),
    });
    slowDevice = slow;
    tuner = new Tuner({
      settings,
      post: (msg) => renderer.post(msg),
      log: (line) => console.info(`[tune] ${line}`),
      banner: slow,
      onStruggling: () => slow.struggling(),
    });
    settings.start({
      // A new backing-store size: the window was resized, or the resolution
      // setting changed. The renderer owns the canvas now, so it resizes it
      // (and works out the camera's aspect ratio from it).
      onResize(next) {
        if (next.width === size.width && next.height === size.height) return;
        size = next;
        renderer.post({ type: 'resize', width: size.width, height: size.height });
      },
      onAntiAlias(mode) {
        renderer.post({ type: 'anti-alias', mode });
      },
    });
    followDialog(document.getElementById('settings'));
  }

  // ── The kit's dialogs ──
  //
  // While one is open it has the keyboard to itself: the game's screens are
  // `inert`, so Tab stays inside, and the focus goes back when it closes.

  let focusBefore = null;
  const dialogOpen = () => [...kitLayer.querySelectorAll('.settings-overlay')].some((dialog) => !dialog.hidden);

  function followDialog(dialog) {
    new MutationObserver(() => {
      const open = !dialog.hidden;
      if (open === gameLayer.inert) return;
      if (open) {
        focusBefore = document.activeElement;
        gameLayer.inert = true;
        game.dialogOpened();
        dialog.querySelector('input')?.focus({ preventScroll: true });
      } else {
        gameLayer.inert = false;
        if (focusBefore?.isConnected) focusBefore.focus({ preventScroll: true });
      }
    }).observe(dialog, { attributes: true, attributeFilter: ['hidden'] });
  }

  // ── Fullscreen ──
  //
  // The browser's real fullscreen of the whole page (canvas and HUD), from
  // the options or with F; the canvas follows through Settings' resize
  // observer.

  const portal = new Portal(sdk, { id: portalId, storage: { get: storageGet, set: storageSet }, log: loadingLog });
  const { allows } = portal;

  const fullscreenListeners = [];
  installFullscreen({
    ...(allows.fullscreen ? {} : { key: null }),
    onChange(active, how) {
      for (const listener of fullscreenListeners) listener(active, how);
    },
  });

  // ── App ──
  //
  // `app` is the current one plus its bridge view (null until it is loaded).
  // Replaced wholesale by swapApp().

  let app = null;

  async function startApp() {
    loadingLog('starting the app…');
    const entry = { stop: () => {}, bridge: null };
    app = entry;
    const failed = (error) => {
      if (app !== entry) return; // it has since been replaced
      console.error('[app]', error);
      showError('app', error instanceof Error ? error.message : String(error));
    };
    try {
      const { memory, bridgePtr, step, stop } = await loadApp(failed);
      if (app !== entry) return;
      entry.stop = stop;
      entry.bridge = new Bridge(memory, bridgePtr);
      loadingStep('app ready');
      renderer.post({ type: 'attach', memory, bridgePtr, step });
      game.attached();
    } catch (error) {
      failed(error);
    }
  }

  // Hot swap: replace the app with a freshly loaded one (the dev server's
  // reload client calls this after an app rebuild). The renderer keeps
  // showing the last frame, then resets its scene for the new app.
  function swapApp() {
    if (app) {
      app.stop();
      renderer.post({ type: 'detach' });
    }
    app = null;
    clearErrors('app');
    game.detached();
    startApp();
  }

  // The renderer measures and posts the numbers (the C app's too, from
  // the bridge block); this shows them, and tells it which groups are open.
  const stats = installStats({
    prefix: STORAGE_PREFIX,
    panel: document.getElementById('stats'),
    post: (msg) => renderer.post(msg),
    pagePart: 'game events + HUD',
  });

  const game = createGame({
    baseUrl,
    log: loadingLog,
    canvas,
    layer: gameLayer,
    bridge: () => app?.bridge ?? null,
    openGraphics: () => settings?.open(),
    dialogOpen,
    stats,
    portal,
    allows,
    setSimple(on) {
      if (on === simple) return;
      simple = on;
      renderer.post({ type: 'simple', on });
      tuner?.costChanged(); // it may find room for more pixels now
    },
    fullscreen: {
      available: allows.fullscreen && fullscreenAvailable(),
      isOn: isFullscreen,
      toggle: toggleFullscreen,
      onChange: (listener) => fullscreenListeners.push(listener),
    },
  });

  // Take the keyboard from the start, so the first key counts without a click.
  // In an iframe the browser ignores this without a user gesture: then the
  // page around it has to focus the frame (awsm.fun does, once it loads), or
  // the first press on the canvas takes the keyboard.
  window.focus();

  // ── Per frame: input out, game events in (the app → dom ring) ──

  let last = performance.now();
  function frame() {
    const start = performance.now();
    // A tab that slept wakes up with a small step, not with the whole night.
    const dt = Math.min((start - last) / 1000, 0.1);
    last = start;
    app?.bridge?.drain((record) => {
      if (record.type === RECORD.APP_EVENT) game.onEvent(record);
    });
    game.frame(dt);
    // For the stats panel: what this thread spends per frame.
    stats.pageFrame(performance.now() - start);
    requestAnimationFrame(frame);
  }
  requestAnimationFrame(frame);

  // ── Go ──

  if (allows.tools) {
    window.__awsm = {
      swapApp,
      get bridge() {
        return app?.bridge ?? null;
      },
    };
  }
  startApp();
}

try {
  main();
} catch (err) {
  showError('page', err instanceof Error ? err.stack || err.message : String(err));
}
