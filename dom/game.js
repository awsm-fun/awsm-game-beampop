// YOUR GAME: start here
//
// game.js — Beampop's side of the page: the title, the HUD, the menus, and
// what a key, a finger or a gamepad means. The rules are the C app's
// (app/src/game/); this file hears about them as events and answers with
// actions. The tables both sides follow are in docs/design.md.
//
// The runtime (dom/runtime/main.js) owns the canvas, starts the app and the renderer, and
// calls createGame() once.

import { Sound } from './audio/sound.js';
import { KEY } from './runtime/bridge.js';
import { queryGet, queryHas, storageGet, storageSet } from './runtime/kit/kit-web.js';
import { h } from './ui/dom.js';
import { Hud } from './ui/hud.js';
import { installInput } from './ui/input.js';
import { Menus } from './ui/menus.js';
import { Moments } from './ui/moments.js';
import { BestScore, Options } from './ui/options.js';
import { ACTION, EVENT, FX, PHASE, PHASE_NAMES } from './ui/protocol.js';
import { byeScreen, creditsScreen, optionsScreen, pauseScreen, resultsScreen, titleScreen } from './ui/screens.js';

export const GAME_NAME = 'Beampop';

// Every localStorage key the page uses starts with this prefix: localStorage
// is shared by everything on the same origin.
export const STORAGE_PREFIX = 'beampop_gl_';

// KeyboardEvent.code → bridge key. Codes name physical keys, so W A S D sit in
// the same place on every keyboard layout. Escape and Enter are not here: the
// page answers them itself, with actions.
export const KEY_CODES = {
  KeyW: KEY.W,
  KeyA: KEY.A,
  KeyS: KEY.S,
  KeyD: KEY.D,
  ArrowUp: KEY.UP,
  ArrowDown: KEY.DOWN,
  ArrowLeft: KEY.LEFT,
  ArrowRight: KEY.RIGHT,
  Space: KEY.SPACE,
};

// How long the end of a run is left to be seen before the results cover it.
const RESULTS_DELAY_MS = 1100;

const IN_PLAY = [PHASE.READY, PHASE.PLAYING];

// `host` is what the runtime offers:
//   baseUrl, log(line)                  the site's root; where to note things
//   canvas, layer                       the picture, and where everything over it goes
//   bridge()                            the way to the game, or null while there is none
//   openGraphics(), dialogOpen()        the kit's Settings dialog
//   stats { isOpen, setOpen }           the kit's stats panel
//   fullscreen { available, isOn, toggle, onChange }
//   setSimple(on)  simple graphics
//   portal, allows                      the games portal (dom/portals/portal.js)
export function createGame(host) {
  const storage = { get: storageGet, set: storageSet };
  const reducedMotion = window.matchMedia?.('(prefers-reduced-motion: reduce)').matches ?? false;
  const options = new Options({ prefix: STORAGE_PREFIX, storage, reducedMotion, slow: matchMedia('(pointer: coarse)').matches });
  const { portal, allows } = host;
  const best = new BestScore({ prefix: STORAGE_PREFIX, storage: portal.storage });
  const wanted = allows.tools ? Number.parseInt(queryGet('wave') ?? '', 10) : 1;
  const firstWave = wanted >= 1 && wanted <= 99 ? wanted : 1;
  const shot = allows.tools && queryHas('shot'); // pictures of the scene alone
  document.body.classList.toggle('shot', shot);

  let phase = PHASE.TITLE;
  let shown = false; // the first picture is up
  let run = { wave: 1, score: 0, best: 0 }; // the run going on: where it began, its score
  let result = null;
  let resultsTimer = 0;
  let lastHud = { score: 0, combo: 1, wave: 1, pace: 0, hearts: 3, time: 0, overdrive: 0, boss: -1 };

  const action = (id, value = 0) => host.bridge()?.sendAction(id, value) ?? false;

  // ── Sound ──

  const sound = new Sound({ log: host.log });
  const setSound = () => sound.setLevels({ effects: options.get('effects'), music: options.get('music'), on: options.get('sound') });
  setSound();
  window.addEventListener('keydown', (event) => {
    if (event.code !== 'KeyM' || event.repeat || event.ctrlKey || event.metaKey || event.altKey) return;
    options.set('sound', !options.get('sound'));
  });

  // ── Screens ──

  const screens = h('div', { class: 'screens' });
  const hud = new Hud();
  const moments = new Moments({ calm: () => options.get('calm') });
  const playing = () => shown && IN_PLAY.includes(phase) && menus.top === null;
  const menus = new Menus({
    onChange(top) {
      if (top !== null) input.release();
      document.body.dataset.menu = top ?? '';
    },
  });
  // The numbers last: the colour at the edge of the screen never covers them.
  host.layer.append(moments.root, hud.root);

  const input = installInput({
    canvas: host.canvas,
    root: host.layer,
    menus,
    keyCodes: KEY_CODES,
    holdKey: KEY.SPACE,
    send: {
      key: (key, down) => host.bridge()?.sendKey(key, down) ?? false,
      look: (dx, dy, zoom) => host.bridge()?.sendLook(dx, dy, zoom),
      stick: (x, y) => host.bridge()?.sendStick(x, y),
      hold: (on) => action(ACTION.HOLD, on ? 1 : 0),
    },
    playing,
    dialogOpen: () => host.dialogOpen() || held || portal.waiting,
    escape: allows.escape,
    onPause: pause,
    onUsed: (what) => hud.used(what),
    onPad: () => sound.wake(),
  });
  host.layer.append(screens);
  // Every button and slider of every screen sounds alike.
  const control = (event) => event.target.closest?.('button, input, a');
  screens.addEventListener('click', (event) => {
    if (control(event)) sound.ui(control(event).textContent.trim() === 'BACK' ? 'back' : 'select');
  });
  screens.addEventListener('focusin', (event) => event.target.matches(':focus-visible') && sound.ui('move'));
  screens.addEventListener('pointerover', (event) => {
    if (event.pointerType === 'mouse' && control(event) && !control(event).contains(event.relatedTarget)) sound.ui('move');
  });

  const title = titleScreen({
    menus,
    startWave: firstWave,
    onStart: () => {
      // On a phone the browser's own bars take a lot of the picture. It allows
      // this only right after a press.
      const { available, isOn, toggle } = host.fullscreen;
      if (document.body.dataset.input === 'touch' && available && !isOn()) toggle();
      go('start', () => start(firstWave));
    },
    onOptions: () => menus.open('options'),
    onQuit: allows.quit ? () => menus.open('bye') : null,
  });
  const pauseMenu = pauseScreen({
    menus,
    onResume: () => go('resume', () => action(ACTION.PAUSE, 0)),
    onRestart: () => go('again', () => start(run.wave)),
    onOptions: () => menus.open('options'),
    onQuit: quit,
  });
  const optionsMenu = optionsScreen({ menus, options, host });
  const credits = creditsScreen({ menus, links: allows.links });
  const results = resultsScreen({
    menus,
    onAgain: () => go('again', () => start(run.wave)),
    onTitle: quit,
  });
  const bye = byeScreen({ menus });
  for (const { root } of [title, results, pauseMenu, optionsMenu, credits, bye]) screens.append(root);
  title.setBest(best.value);

  // ── Ads ──

  // An ad covers the game: it stands still, silent, and hears no keys.
  let held = false;
  function hold(on) {
    if (on === held) return;
    held = on;
    sound.quiet('ad', on);
    input.release();
    if (on) pause();
  }

  // Plays on, after the ad there may be at this point. One press is enough.
  async function go(at, then) {
    if (portal.waiting) return;
    screens.inert = true;
    await portal.pause(at);
    screens.inert = false;
    then();
    window.focus(); // an ad may have taken the keyboard
  }

  // ── What the player asks for ──

  function start(wave) {
    keepBest();
    run = { wave, score: 0, best: best.value };
    result = null;
    hud.reset();
    moments.clear();
    action(ACTION.START, wave);
  }

  function pause() {
    if (IN_PLAY.includes(phase)) action(ACTION.PAUSE, 1);
  }

  function quit() {
    keepBest();
    action(ACTION.QUIT);
  }

  // A run left half way counts too. One that began at a later wave (?wave=3)
  // does not: it is for trying things.
  function keepBest() {
    if (run.wave !== 1) return false;
    const isBest = best.offer(run.score);
    if (isBest) title.setBest(best.value);
    return isBest;
  }

  // Another window or tab: the arena waits. (Pictures and tests don't.)
  const away = () => {
    input.release();
    if (!shot) pause();
  };
  window.addEventListener('blur', away);
  document.addEventListener('visibilitychange', () => {
    if (document.hidden) away();
  });
  // Escape leaves fullscreen and the page never sees that key.
  host.fullscreen.onChange((active, { byPage }) => {
    if (!active && !byPage) pause();
  });

  // ── What the page tells the game ──

  const SETTINGS = {
    simple: () => host.setSimple(options.get('simple')),
    sensitivity: () => action(ACTION.SENSITIVITY, options.get('sensitivity')),
    invert: () => action(ACTION.INVERT, options.get('invert') ? 1 : 0),
    shake: () => action(ACTION.SHAKE, options.get('shake')),
    calm: () => document.body.classList.toggle('calm', options.get('calm')),
  };
  const SOUND_OPTIONS = ['sound', 'effects', 'music'];
  let wantsFull = false; // the player turned simple graphics off again
  options.onChange((name, value) => {
    if (name === 'simple') wantsFull = !value;
  });
  options.onChange((name) => (SOUND_OPTIONS.includes(name) ? setSound() : SETTINGS[name]()));

  const resized = () => {
    const width = Math.max(window.innerWidth, 1);
    const height = Math.max(window.innerHeight, 1);
    moments.resize(width, height);
    action(ACTION.ASPECT, width / height);
  };
  window.addEventListener('resize', resized);

  // ── What the game tells the page ──

  function setPhase(next) {
    phase = next;
    if (shown) document.body.dataset.phase = PHASE_NAMES[phase] ?? 'title';
    const inRun = phase !== PHASE.TITLE;
    portal.playing(IN_PLAY.includes(phase));
    hud.show(inRun);
    input.showTouch(IN_PLAY.includes(phase));
    clearTimeout(resultsTimer);

    if (phase !== PHASE.PAUSED) menus.close('pause');
    if (phase !== PHASE.OVER) menus.close('results');

    switch (phase) {
      case PHASE.TITLE:
        moments.clear();
        // Everything on top of the title goes, but not the title itself.
        if (menus.has('title')) break;
        menus.closeAll();
        if (shown) menus.open('title');
        break;
      case PHASE.READY:
        menus.closeAll();
        result = null;
        break;
      case PHASE.PLAYING:
        menus.closeAll();
        break;
      case PHASE.PAUSED:
        menus.open('pause');
        break;
      default: // over
        resultsTimer = setTimeout(showResults, RESULTS_DELAY_MS);
    }
  }

  function showResults() {
    if (phase !== PHASE.OVER) return;
    // The phase can arrive a moment before the numbers.
    if (result === null) {
      resultsTimer = setTimeout(showResults, 100);
      return;
    }
    run.score = Math.max(run.score, result.score);
    keepBest();
    const isBest = run.wave === 1 && result.score > run.best;
    if (isBest) portal.happy();
    results.open(result, { isBest, record: run.best });
  }

  // `record.u(0)` is the event's id, `f(1..3)` a place in the arena, `f(4)`
  // and on its values. `record` is reused: nothing here keeps it.
  function onEvent(record) {
    const v = (i) => record.f(4 + i);
    sound.onEvent(record.u(0), v);
    switch (record.u(0)) {
      case EVENT.HUD:
        lastHud = {
          score: v(0),
          combo: Math.round(v(1)),
          wave: Math.round(v(2)),
          pace: v(3),
          hearts: Math.round(v(4)),
          time: v(5),
          overdrive: v(6),
          boss: v(7),
        };
        hud.update(lastHud);
        if (phase !== PHASE.TITLE) run.score = lastHud.score;
        break;
      case EVENT.PHASE:
        setPhase(Math.round(v(0)));
        break;
      case EVENT.POP:
        moments.pop({
          x: v(0),
          y: v(1),
          points: v(2),
          combo: Math.round(v(3)),
          kind: Math.round(v(4)),
          size: Math.round(v(5)),
          time: performance.now() / 1000,
        });
        break;
      case EVENT.COMBO_LOST:
        hud.comboLost(Math.round(v(0)));
        break;
      case EVENT.HURT:
        moments.hurt();
        if (document.body.dataset.input === 'touch' && !options.get('calm')) navigator.vibrate?.(40);
        break;
      case EVENT.HEAL:
        hud.healed(v(1));
        break;
      case EVENT.CLEARED:
        moments.cleared({ time: v(1), untouched: v(2) });
        break;
      case EVENT.RESULT:
        result = {
          score: v(0),
          wave: Math.round(v(1)),
          combo: Math.round(v(2)),
          pops: Math.round(v(3)),
          hits: v(5),
          seconds: v(6),
        };
        break;
      case EVENT.JOINED:
        moments.joined(Math.round(v(0)));
        break;
      case EVENT.FX:
        // The waves follow each other without a pause: this is how the page knows.
        if (v(0) === FX.WAVE_START) moments.waveStart(Math.round(v(3)));
        break;
      default: // an event this page has no words for yet
    }
  }

  SETTINGS.calm();
  resized();

  portal.start({
    hold,
    mute: (on) => sound.quiet('portal', on),
    // The portal may remember more than this browser does.
    ready: () => title.setBest(best.value),
  });

  // For scripts and tests: start a wave, send any action, read the numbers.
  if (allows.tools) {
    window.__beampop = {
      start,
      action,
      get hud() {
        return { ...lastHud };
      },
    };
  }

  return {
    onEvent,
    // A game is there (after start-up, and after a swap): it knows nothing yet.
    attached() {
      input.forget();
      for (const send of Object.values(SETTINGS)) send();
      resized();
    },
    // The game is being replaced: the next one starts on its title.
    detached() {
      setPhase(PHASE.TITLE);
    },
    // The scene is on screen.
    ready() {
      if (shown) return;
      shown = true;
      document.body.dataset.phase = PHASE_NAMES[phase] ?? 'title';
      if (phase === PHASE.TITLE) menus.open('title');
      portal.loaded();
      // Only now: the first picture comes before the first sound.
      sound.load(host.baseUrl);
    },
    // One of the kit's dialogs came up (its advice can, in the middle of a run).
    dialogOpened: pause,
    // Too slow at the lowest resolution (dom/runtime/slow.js).
    simplify() {
      if (options.get('simple') || wantsFull) return false;
      options.set('simple', true);
      return true;
    },
    // Whether the picture may change its size now: not while somebody plays.
    calmMoment: () => phase !== PHASE.READY && phase !== PHASE.PLAYING,
    inMenu: () => !IN_PLAY.includes(phase),
    frame(dt) {
      input.frame(dt);
      hud.frame(dt);
      results.frame(dt);
    },
  };
}
