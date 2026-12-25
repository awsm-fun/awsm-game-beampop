// What the game does when it is slow and the resolution can't help.
import assert from 'node:assert/strict';
import { test } from 'node:test';

const { SlowDevice, canHelp } = await import('../runtime/slow.js');

test('no advice when there is nothing left to lower', () => {
  assert.equal(canHelp('struggling', null, 'off'), false);
  assert.equal(canHelp('struggling', null, 'smaa'), true);
  assert.equal(canHelp('slow', { scale: 0.5, suggested: 0.5 }, 'smaa'), false);
  assert.equal(canHelp('slow', { scale: 1, suggested: 0.7 }, 'off'), true);
});

test('simple graphics first, words only after that, and only in a menu', () => {
  const shown = [];
  let simple = false;
  const slow = new SlowDevice({
    settings: { aa: () => 'smaa' },
    container: null,
    simplify: () => {
      if (simple) return false;
      simple = true;
      return true;
    },
  });
  slow.show = (kind) => shown.push(kind);
  slow.struggling();
  slow.menu();
  assert.deepEqual([simple, shown], [true, []]);
  slow.struggling();
  assert.deepEqual(shown, []);
  slow.menu();
  slow.menu();
  assert.deepEqual(shown, ['struggling']);
});
