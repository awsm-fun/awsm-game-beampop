// The sound's logic: what plays when. How it sounds, nobody can test here.
import assert from 'node:assert/strict';
import fs from 'node:fs';
import test from 'node:test';

globalThis.window ??= { addEventListener() {} };
globalThis.document ??= { addEventListener() {} };
const { EFFECTS, LAYERS, LOOPS, comboRate, layersFor, popName } = await import('../audio/mix.js');
const { Sound } = await import('../audio/sound.js');
const { EVENT, FX } = await import('../ui/protocol.js');

const media = new URL('../../media/live/audio/', import.meta.url);
const soundsIn = (project) => {
  const text = fs.readFileSync(new URL(`${project}/project.toml`, media), 'utf8');
  // The name directly after a sample's id; nodes have names too.
  return new Set([...text.matchAll(/\[\[library\.samples\]\]\n(?:[a-z_]+ = .*\n)*?name = "([^"]+)"/g)].map((match) => match[1]));
};

test('every sound the game asks for is in the projects', () => {
  const effects = soundsIn('effects');
  for (const name of [...Object.keys(EFFECTS), ...Object.keys(LOOPS)]) assert.ok(effects.has(name), `effects: ${name}`);
  const music = soundsIn('music');
  for (const name of Object.keys(LAYERS)) assert.ok(music.has(name), `music: ${name}`);
});

test('pops climb with the combo and grow with the ball', () => {
  assert.equal(comboRate(1), 1);
  for (let combo = 2; combo <= 9; combo++) assert.ok(comboRate(combo) > comboRate(combo - 1));
  assert.equal(comboRate(99), comboRate(9));
  assert.deepEqual([0.36, 0.58, 0.88, 1.3].map(popName), ['pop_s', 'pop_m', 'pop_l', 'pop_xl']);
});

test('the music grows wave by wave, and the boss has its own', () => {
  const heard = (state) => Object.entries(layersFor(state)).filter(([, level]) => level > 0).map(([name]) => name);
  const count = [1, 2, 3, 4].map((wave) => heard({ phase: 'playing', wave }).length);
  assert.deepEqual(count, [2, 3, 4, 5]);
  assert.ok(heard({ phase: 'playing', wave: 5 }).includes('boss_drums'));
  assert.ok(!heard({ phase: 'playing', wave: 5 }).includes('drums'));
  assert.ok(heard({ phase: 'playing', wave: 10 }).includes('boss_bass'));
  assert.ok(heard({ phase: 'playing', wave: 1, combo: 9 }).includes('lead'));
  for (const phase of ['title', 'ready', 'playing', 'over', 'paused']) {
    for (const name of Object.keys(layersFor({ phase, wave: 5 }))) assert.ok(name in LAYERS, name);
  }
});

// An engine that only writes down what it was told.
function listen() {
  const heard = { played: [], loops: {}, layers: {} };
  const engine = {
    wake() {}, setQuiet() {}, setLevel() {},
    play: (name, how = {}) => heard.played.push({ name, ...how }),
    loop: (name, how) => { heard.loops[name] = how.level; },
    music: (layers) => { heard.layers = layers; },
  };
  const sound = new Sound({ engine });
  const send = (id, ...values) => sound.onEvent(id, (i) => values[i] ?? 0);
  const hud = ({ combo = 1, hearts = 3, time = 60, overdrive = 0, boss = -1 } = {}) => send(EVENT.HUD, 0, combo, 1, 0, hearts, time, overdrive, boss);
  return { heard, send, hud, names: () => heard.played.map(({ name }) => name) };
}

test('the boss: five hits, then its end instead of a blast', () => {
  const { send, hud, names } = listen();
  send(EVENT.PHASE, 2, 5);
  for (let left = 6; left > 0; left--) {
    hud({ boss: left / 6 });
    send(EVENT.FX, FX.POP, 0, 1.5, 4, 0);
  }
  send(EVENT.FX, FX.BLAST, 0, 3.6, 0, 0);
  assert.deepEqual(names(), [...Array(5).fill('core_hit'), 'core_end']);
});

test('the carriage: a hum on its way, a click when it is held, a beat at the ends', () => {
  const { heard, send, names } = listen();
  send(EVENT.PHASE, 2, 1);
  send(EVENT.MOTION, 2, 1, 0, 0);
  const under = heard.loops.beam_loop;
  send(EVENT.FX, FX.HOLD, 0, 1, 1, 1);
  send(EVENT.MOTION, 2, 0, 0, 0);
  assert.ok(heard.loops.beam_loop < under / 2);
  send(EVENT.FX, FX.HOLD, 0, 1, 0, 1);
  send(EVENT.FX, FX.TURN, 0, 1, 0, -1);
  send(EVENT.FX, FX.HOLD, 0, 1, 0, -1);
  send(EVENT.FX, FX.TURN, 0, 1, 0, 1);
  assert.deepEqual(names(), ['beam_ready', 'beam_rise', 'beam_top', 'beam_return', 'beam_top']);
  send(EVENT.MOTION, 2, 1, 1, 0);
  send(EVENT.PHASE, 4, 1); // paused
  assert.equal(heard.loops.beam_loop, 0);
  assert.equal(heard.loops.motor_loop, 0);
});

test('beating the boss is a victory, any other wave a relief', () => {
  const { send, names } = listen();
  send(EVENT.PHASE, 2, 4);
  send(EVENT.FX, FX.WAVE_CLEAR, 0, 1, 4, 1);
  send(EVENT.FX, FX.WAVE_CLEAR, 0, 1, 10, 1);
  assert.deepEqual(names(), ['wave_clear', 'victory']);
});

test('the last heart beats, the last ten seconds tick', () => {
  const { heard, send, hud, names } = listen();
  send(EVENT.PHASE, 2, 1);
  hud({ hearts: 1 });
  assert.equal(heard.loops.heart_loop, 1);
  hud({ hearts: 2 });
  assert.equal(heard.loops.heart_loop, 0);
  for (let time = 12; time > 0; time -= 0.05) hud({ time });
  assert.equal(names().filter((name) => name === 'tick').length, 10);
});
