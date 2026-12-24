// index.html preloads every script the page needs to start. One that is missing
// costs a round trip; one too many, a download.
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { posix } from 'node:path';
import { test } from 'node:test';

const read = (path) => readFileSync(new URL(`../${path}`, import.meta.url), 'utf8');

test('index.html preloads exactly the scripts that are imported', () => {
  const needed = new Set();
  const visit = (path) => {
    if (needed.has(path)) return;
    needed.add(path);
    for (const [, from] of read(path).matchAll(/^(?:import\b[^;]*?|\} )from '(\.[^']+)';/gm)) {
      visit(posix.join(posix.dirname(path), from));
    }
  };
  visit('runtime/main.js');
  const links = [...read('index.html').matchAll(/rel="modulepreload" href="([^"]+)"/g)].map((m) => m[1]);
  assert.deepEqual(links.sort(), [...needed].sort());
});
