// The portal layer (dom/portals/): what a portal's SDK is told and when, that
// an ad always gives the game back, and that a broken SDK never stops it.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { readdirSync } from 'node:fs';

globalThis.window = globalThis;
const { ALLOWS, Portal } = await import('../portals/portal.js');

const memory = (start = {}) => {
  const data = { ...start };
  return { data, get: (key) => data[key] ?? null, set: (key, value) => (data[key] = value) };
};
const later = (ms) => new Promise((resolve) => setTimeout(resolve, ms));

// A portal with everything it is told written down.
async function open(sdk, { id = 'x', storage = memory() } = {}) {
  const told = [];
  const portal = new Portal(sdk, { id, storage, log: (line) => told.push(`log ${line}`) });
  await portal.start({ hold: (on) => told.push(`hold ${on}`), mute: (on) => told.push(`mute ${on}`), ready: () => told.push('ready') });
  return { portal, told, storage };
}

test('without a portal everything is allowed and nothing waits', async () => {
  const { sdk } = await import('../portals/none.js');
  const { portal } = await open(sdk);
  assert.deepEqual(portal.allows, ALLOWS);
  await portal.pause('again');
  portal.playing(true);
  portal.loaded();
});

test('playing and not playing are said once each, in order, also before the SDK is there', async () => {
  const heard = [];
  const sdk = { name: 't', init: () => later(5), loaded: () => heard.push('loaded'), play: () => heard.push('play'), stop: () => heard.push('stop') };
  const portal = new Portal(sdk, { storage: memory() });
  const ready = portal.start({ hold() {}, mute() {} });
  portal.loaded();
  portal.playing(false);
  for (const on of [true, true, false, false, true]) portal.playing(on);
  await ready;
  await later(1);
  assert.deepEqual(heard, ['loaded', 'play', 'stop', 'play']);
});

test('an SDK that fails, or throws later, never reaches the game', async () => {
  const broken = await open({ name: 't', ads: ['again'], init: () => window.Nothing.init(), ad: () => assert.fail('asked for an ad') });
  await broken.portal.pause('again');
  broken.portal.playing(true);
  assert.ok(!broken.told.includes('ready'));

  const rude = await open({ name: 't', ads: ['again'], play() { throw new Error('no'); }, ad() { throw new Error('no'); } });
  rude.portal.playing(true);
  await rude.portal.pause('again');
  assert.equal(rude.portal.waiting, false);
  assert.ok(!rude.told.includes('hold true'));
});

test('an ad holds the game until it ends, and only where the portal wants one', async () => {
  let shown = 0;
  const { portal, told } = await open({
    name: 't',
    ads: ['again'],
    async ad(begun) {
      shown += 1;
      begun();
      await later(5);
    },
  });
  await portal.pause('resume');
  assert.equal(shown, 0);
  const pause = portal.pause('again');
  assert.equal(portal.waiting, true);
  await portal.pause('again'); // a second press
  await pause;
  assert.equal(shown, 1);
  assert.deepEqual(told, ['ready', 'hold true', 'hold false']);
});

test('an ad that never comes is given up on; one that comes late still holds the game', async () => {
  let begin;
  let end;
  const { portal, told } = await open({
    name: 't',
    ads: ['again'],
    patience: 5,
    ad: (begun) => {
      begin = begun;
      return new Promise((resolve) => (end = resolve));
    },
  });
  await portal.pause('again');
  assert.equal(portal.waiting, false);
  begin();
  end();
  await later(1);
  assert.deepEqual(told, ['ready', 'hold true', 'hold false']);
});

test('an ad that never ends does not keep the game', async () => {
  const { portal, told } = await open({
    name: 't',
    ads: ['again'],
    longest: 5,
    ad(begun) {
      begun();
      return new Promise(() => {});
    },
  });
  await portal.pause('again');
  assert.equal(portal.waiting, false);
  assert.deepEqual(told, ['ready', 'hold true', 'hold false']);
});

test('the portal keeps the best score once it is there, the browser before that', async () => {
  const cloud = memory({ best: '9' });
  const own = memory({ best: '3' });
  const portal = new Portal({ name: 't', storage: cloud }, { storage: own });
  assert.equal(portal.storage.get('best'), '3');
  await portal.start({ hold() {}, mute() {} });
  assert.equal(portal.storage.get('best'), '9');
  portal.storage.set('best', '12');
  assert.equal(cloud.data.best, '12');
  assert.equal(own.data.best, '3');
});

// ── Each SDK, played by a stand-in with the calls of its documentation ──

test('Poki: a break before every run and every return, but not before the first', async () => {
  const calls = [];
  const say = (name) => () => calls.push(name);
  window.PokiSDK = {
    init: async () => {},
    gameLoadingFinished: say('loaded'),
    gameplayStart: say('start'),
    gameplayStop: say('stop'),
    async commercialBreak(begun) {
      calls.push('break');
      begun();
    },
  };
  const { sdk } = await import('../portals/poki.js');
  const { portal, told } = await open(sdk);
  portal.loaded();
  await portal.pause('start');
  portal.playing(true);
  portal.playing(false);
  await later(1);
  await portal.pause('resume');
  await portal.pause('again');
  await portal.pause('start'); // by way of the title
  assert.deepEqual(calls, ['loaded', 'start', 'stop', 'break', 'break', 'break']);
  assert.equal(told.filter((line) => line === 'hold true').length, 3);
  assert.equal(told.at(-1), 'hold false');
  assert.equal(portal.allows.links, false);
});

test('CrazyGames: the sound switch, the save, an ad and a refused one', async () => {
  const calls = [];
  let listener;
  let refuse = false;
  const data = memory({ best: '7' });
  const game = Object.fromEntries(['loadingStart', 'loadingStop', 'gameplayStart', 'gameplayStop', 'happytime'].map((name) => [name, () => calls.push(name)]));
  window.CrazyGames = {
    SDK: {
      environment: 'local',
      init: async () => {},
      game: { ...game, settings: { muteAudio: true }, addSettingsChangeListener: (fn) => (listener = fn) },
      data: { getItem: data.get, setItem: data.set },
      ad: {
        requestAd(kind, { adStarted, adFinished, adError }) {
          calls.push(kind);
          if (refuse) return adError({ code: 'adCooldown' });
          adStarted();
          adFinished();
        },
      },
    },
  };
  const { sdk } = await import('../portals/crazygames.js');
  const { portal, told } = await open(sdk);
  listener({ muteAudio: false });
  await portal.pause('resume');
  await portal.pause('again');
  refuse = true;
  await portal.pause('again');
  assert.deepEqual(calls, ['loadingStart', 'midgame', 'midgame']);
  assert.deepEqual(told, ['mute true', 'ready', 'mute false', 'hold true', 'hold false', 'log crazygames: no ad (adCooldown)']);
  assert.equal(portal.storage.get('best'), '7');
  assert.equal(portal.allows.fullscreen, false);
});

for (const [name, options, show] of [
  ['gamedistribution', 'GD_OPTIONS', (ad) => (window.gdsdk = { showAd: ad })],
  ['gamemonetize', 'SDK_OPTIONS', (ad) => (window.sdk = { showBanner: ad })],
]) {
  test(`${name}: PAUSE holds the game, START gives it back`, async () => {
    let tell;
    let quiet = false;
    window.document = {
      createElement: () => ({}),
      head: {
        append(tag) {
          assert.match(tag.src, /^https:/);
          assert.equal(window[options].gameId, 'x');
          tell = (event) => window[options].onEvent({ name: event });
          tell('SDK_READY');
        },
      },
    };
    show(() => {
      if (!quiet) setTimeout(() => tell('SDK_GAME_PAUSE'), 1);
      setTimeout(() => tell('SDK_GAME_START'), 3);
    });
    const { sdk } = await import(`../portals/${name}.js`);
    const { portal, told } = await open(sdk);
    await portal.pause('start');
    quiet = true; // no ad this time
    await portal.pause('again');
    // One the SDK shows by itself.
    tell('SDK_GAME_PAUSE');
    tell('SDK_GAME_START');
    assert.deepEqual(told, ['ready', 'hold true', 'hold false', 'hold true', 'hold false']);

    const without = await open(sdk, { id: null });
    assert.ok(!without.told.includes('ready'));
  });
}

test('GamePix: starts once, and pauses the game itself', async () => {
  const calls = [];
  const on = {};
  window.GamePix = {
    events: { on: (name, fn) => (on[name] = fn) },
    lifecycle: { loading: (part) => calls.push(part), loaded: async () => calls.push('loaded'), gameStart: () => calls.push('start') },
    ads: {
      async interstitial() {
        on.pause();
        await later(1);
        on.resume();
        return { success: true };
      },
    },
  };
  const { sdk } = await import('../portals/gamepix.js');
  const { portal, told } = await open(sdk);
  portal.loaded();
  for (const playing of [true, false, true]) portal.playing(playing);
  await later(1);
  await portal.pause('again');
  on.pause();
  on.resume();
  assert.deepEqual(calls, [100, 'loaded', 'start']);
  assert.deepEqual(told, ['ready', 'hold true', 'hold false', 'hold true', 'hold false']);
});

test('Y8: with both ids, and none without', async () => {
  let init;
  window.addEventListener = (name, fn) => name === 'y8sdk.ready' && (init = fn);
  window.y8 = {
    emitReadyEvent: () => init(),
    sdk: () => ({
      init: (app, ads) => assert.deepEqual([app.appId, ads.gameId], ['a', 'g']),
      async showAd({ type, beforeAd, afterAd, adBreakDone }) {
        assert.equal(type, 'next');
        beforeAd();
        afterAd();
        adBreakDone({ breakStatus: 'viewed' });
      },
    }),
  };
  const { sdk } = await import('../portals/y8.js');
  const { portal, told } = await open(sdk, { id: { app: 'a', game: 'g' } });
  await portal.pause('again');
  assert.deepEqual(told, ['ready', 'hold true', 'hold false']);
  assert.ok(!(await open(sdk, { id: null })).told.includes('ready'));
});

test('Yandex: ready, start, stop, and an ad that was not shown', async () => {
  const calls = [];
  window.YaGames = {
    init: async () => ({
      features: { LoadingAPI: { ready: () => calls.push('ready') }, GameplayAPI: { start: () => calls.push('start'), stop: () => calls.push('stop') } },
      adv: { showFullscreenAdv: ({ callbacks }) => callbacks.onClose(false) },
    }),
  };
  const { sdk } = await import('../portals/yandex.js');
  const { portal, told } = await open(sdk);
  portal.loaded();
  portal.playing(true);
  portal.playing(false);
  await later(1);
  await portal.pause('again');
  assert.deepEqual(calls, ['ready', 'start', 'stop']);
  assert.deepEqual(told, ['ready']);
});

test('no portal lets the game link away, quit or show its tools', async () => {
  const names = readdirSync(new URL('../portals/', import.meta.url)).filter((file) => !['portal.js', 'events.js', 'none.js'].includes(file));
  assert.equal(names.length, 8);
  for (const file of names) {
    const { sdk } = await import(`../portals/${file}`);
    assert.equal(`${sdk.name}.js`, file);
    for (const what of ['links', 'quit', 'tools']) assert.equal(sdk.allows[what], false, `${file}: ${what}`);
  }
});
