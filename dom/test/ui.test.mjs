// The page's own logic (dom/ui/): numbers as the player reads them, the chain
// of pops, what is remembered between visits, the loading line, and thumbs
// turned into directions.
import { test } from 'node:test';
import assert from 'node:assert/strict';

const { countTowards, formatScore, formatTime } = await import('../ui/format.js');
const { CHAIN_GAP, PopChain } = await import('../ui/chain.js');
const { BestScore, Options, defaultOptions } = await import('../ui/options.js');
const { LoadingProgress } = await import('../ui/progress.js');
const { dragStick, padStick, pinchZoom, standardPad, wheelZoom } = await import('../ui/stick.js');
const { waveName } = await import('../ui/protocol.js');

const near = (a, b, e = 1e-9) => assert.ok(Math.abs(a - b) <= e, `${a} is not ${b}`);
const memory = (start = {}) => {
  const data = { ...start };
  return { data, get: (key) => data[key] ?? null, set: (key, value) => (data[key] = value) };
};

test('scores have thousands separators', () => {
  assert.equal(formatScore(0), '0');
  assert.equal(formatScore(999), '999');
  assert.equal(formatScore(15230), '15,230');
  assert.equal(formatScore(1234567.4), '1,234,567');
  assert.equal(formatScore(Number.NaN), '0');
  assert.equal(formatScore(-5), '0');
});

test('times are mm:ss, and a started second still counts', () => {
  assert.equal(formatTime(102), '01:42');
  assert.equal(formatTime(9.2), '00:10');
  assert.equal(formatTime(0.01), '00:01');
  assert.equal(formatTime(0), '00:00');
  assert.equal(formatTime(-3), '00:00');
  assert.equal(formatTime(3600), '60:00');
});

test('the score runs up, arrives, and drops at once for a new run', () => {
  let shown = 0;
  let frames = 0;
  while (shown < 15230) {
    const next = countTowards(shown, 15230, 1 / 60);
    assert.ok(next > shown && next <= 15230);
    shown = next;
    frames += 1;
  }
  assert.ok(frames < 90, `${frames} frames`);
  assert.equal(countTowards(500, 0, 1 / 60), 0);
});

test('three pops in one breath are a chain, with their points added up', () => {
  const chain = new PopChain();
  assert.equal(chain.add(1, 100), null);
  assert.equal(chain.add(1.1, 200), null);
  assert.deepEqual(chain.add(1.2, 300), { count: 3, points: 600 });
  // Each pop keeps the chain alive for as long again.
  assert.deepEqual(chain.add(1.2 + CHAIN_GAP - 0.01, 400), { count: 4, points: 1000 });
  assert.equal(chain.add(3, 100), null);
  assert.equal(chain.count, 1);
  chain.reset();
  assert.equal(chain.add(3.01, 100), null);
  assert.equal(chain.count, 1);
});

test('options: stored, clamped, and back on the next visit', () => {
  const storage = memory();
  const options = new Options({ prefix: 'p_', storage });
  assert.equal(options.get('sensitivity'), 1);
  const heard = [];
  options.onChange((name, value) => heard.push([name, value]));
  options.set('sensitivity', 99);
  options.set('invert', true);
  options.set('invert', 'yes'); // not a choice
  options.set('nonsense', true);
  assert.deepEqual(heard, [['sensitivity', 3], ['invert', true]]);
  const later = new Options({ prefix: 'p_', storage });
  assert.equal(later.get('sensitivity'), 3);
  assert.equal(later.get('invert'), true);
  assert.equal(later.get('shake'), 1);
});

test('options: damaged storage means the defaults', () => {
  for (const bad of ['{', '7', 'null', '{"shake":"lots","calm":1}']) {
    const options = new Options({ prefix: '', storage: memory({ options: bad }) });
    for (const [name, value] of Object.entries(defaultOptions())) assert.equal(options.get(name), value);
  }
});

test('options: less motion is the default for who asks for it, until they choose', () => {
  const storage = memory();
  const options = new Options({ prefix: '', storage, reducedMotion: true });
  assert.equal(options.get('calm'), true);
  assert.equal(options.get('shake'), 0);
  options.set('invert', true); // choosing one thing does not freeze the others
  assert.equal(new Options({ prefix: '', storage }).get('calm'), false);
  // A phone starts with simple graphics, until the player says otherwise.
  assert.equal(new Options({ prefix: 'a', storage }).get('simple'), false);
  const phone = new Options({ prefix: 'a', storage, slow: true });
  assert.equal(phone.get('simple'), true);
  phone.set('simple', false);
  assert.equal(new Options({ prefix: 'a', storage, slow: true }).get('simple'), false);
  options.set('calm', false);
  assert.equal(new Options({ prefix: '', storage, reducedMotion: true }).get('calm'), false);
});

test('the best score only goes up', () => {
  const storage = memory({ p_best: 'junk' });
  const best = new BestScore({ prefix: 'p_', storage });
  assert.equal(best.value, 0);
  assert.equal(best.offer(0), false);
  assert.equal(best.offer(500), true);
  assert.equal(best.offer(500), false);
  assert.equal(best.offer(499), false);
  assert.equal(best.value, 500);
});

test('the loading line moves forward only, and leaves the end for the first picture', () => {
  const progress = new LoadingProgress();
  let last = 0;
  const up = (value) => {
    assert.ok(value >= last && value < 1, `${last} → ${value}`);
    last = value;
  };
  up(progress.step());
  up(progress.download(1, 10)); // the bytes start low: the line waits
  up(progress.download(10, 10));
  up(progress.download(10, 10, true)); // the download gives up
  for (let i = 0; i < 40; i += 1) up(progress.step());
  assert.ok(last > 0.9);
});

test('the thumb stick: y is up, the rim is 1, and the middle is quiet', () => {
  assert.deepEqual(dragStick(0, 0, 50), { x: 0, y: 0, knobX: 0, knobY: 0 });
  const small = dragStick(3, 0, 50);
  assert.equal(small.x, 0);
  assert.equal(small.knobX, 3); // but the knob follows
  const up = dragStick(0, -200, 50);
  near(up.y, 1);
  near(up.knobY, -50);
  const diagonal = dragStick(200, 200, 50);
  near(Math.hypot(diagonal.x, diagonal.y), 1);
  assert.ok(diagonal.x > 0 && diagonal.y < 0);
});

test('the gamepad stick has a round dead zone and no jump at its edge', () => {
  assert.deepEqual(padStick(0.1, 0.1), { x: 0, y: 0 });
  near(padStick(0, -1).y, 1);
  assert.ok(padStick(0.17, 0).x < 0.02);
  near(Math.hypot(...Object.values(padStick(1, 1))), 1);
});

test('a browser that refuses gamepads is one without a gamepad', () => {
  const pad = { connected: true, mapping: 'standard' };
  assert.equal(standardPad({ getGamepads: () => [null, { connected: true, mapping: '' }, pad] }), pad);
  assert.equal(standardPad({}), undefined);
  assert.equal(standardPad({ getGamepads() { throw new Error('SecurityError'); } }), undefined);
});

test('one notch of the wheel is one step of zoom, whatever the browser counts in', () => {
  near(wheelZoom({ deltaY: 100, deltaMode: 0 }), 1);
  near(wheelZoom({ deltaY: -3, deltaMode: 1 }), -1);
  near(wheelZoom({ deltaY: 1, deltaMode: 2 }), 1);
  near(wheelZoom({ deltaY: 5000, deltaMode: 0 }), 2);
});

test('fingers apart come closer, fingers together go away', () => {
  assert.ok(pinchZoom(100, 200) < 0);
  assert.ok(pinchZoom(200, 100) > 0);
  near(pinchZoom(100, 200) + pinchZoom(200, 100), 0);
  assert.equal(pinchZoom(0, 100), 0);
});

test('every wave has a name', () => {
  assert.equal(waveName(5), 'The Core');
  assert.equal(waveName(10), 'The Core');
  assert.notEqual(waveName(9), 'The Core');
  for (let wave = 0; wave < 40; wave += 1) assert.equal(typeof waveName(wave), 'string');
});
