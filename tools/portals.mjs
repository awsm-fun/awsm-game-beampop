#!/usr/bin/env node
// portals.mjs — packs the release build in dist/ for the games portals: one folder
// and one zip each, in dist-portals/. `task portals` builds first, then runs this.
//
//   node tools/portals.mjs [<portal> …] [--test-ids]
//
// They differ in little: which file of dom/portals/ the page uses, and the
// portal's own script in the page. Some portals give every game an id, which goes
// into portals.json; without it, that portal is left out. --test-ids packs those
// too, with an id that means nothing, to try them on this computer.

import { execFileSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';

const root = fileURLToPath(new URL('..', import.meta.url));
const dist = path.join(root, 'dist');
const out = path.join(root, 'dist-portals');
const { slug } = JSON.parse(fs.readFileSync(path.join(root, 'meta.json'), 'utf8'));
const ids = JSON.parse(fs.readFileSync(path.join(root, 'portals.json'), 'utf8'));
const TEST_IDS = { y8: { app: 'test', game: 'test' } };

const ALL = ['plain', 'poki', 'crazygames', 'gamedistribution', 'gamemonetize', 'gamepix', 'y8', 'yandex'];

const args = process.argv.slice(2);
const testing = args.includes('--test-ids');
const asked = args.filter((arg) => arg !== '--test-ids');
const unknown = asked.filter((name) => !ALL.includes(name));
if (unknown.length > 0) fail(`no such portal: ${unknown.join(', ')} (there are: ${ALL.join(', ')})`);
if (!fs.existsSync(path.join(dist, 'index.html'))) fail('there is no build in dist/: run task portals');

function fail(message) {
  console.error(`portals: ${message}`);
  process.exit(1);
}

// What the page needs of `name`'s file, and of the files that one imports.
function parts(name) {
  const file = `${name}.js`;
  const source = fs.readFileSync(path.join(dist, 'portals', file), 'utf8');
  return [file, ...[...source.matchAll(/^import .* from '\.\/([^']+)';/gm)].map((match) => match[1])];
}

function replaceOnce(text, from, to) {
  if (text.split(from).length !== 2) fail(`dist/index.html: expected exactly one ${from}`);
  return text.replace(from, () => to);
}

for (const name of asked.length > 0 ? asked : ALL) {
  const wantsId = name in ids;
  const id = ids[name] ?? (testing && wantsId ? (TEST_IDS[name] ?? 'test') : null);
  if (wantsId && id === null) {
    const why = `${name} needs the game's id in portals.json (docs/portals.md)`;
    if (asked.length > 0) fail(why);
    console.log(`  –  ${why}: left out`);
    continue;
  }

  const folder = path.join(out, name);
  const zip = path.join(out, `${slug}-${name}.zip`);
  fs.rmSync(folder, { recursive: true, force: true });
  fs.rmSync(zip, { force: true });
  // The stamps are for the dev server.
  fs.cpSync(dist, folder, { recursive: true, filter: (file) => !/(\.stamp|\.DS_Store)$/.test(file) });

  const keep = new Set([...parts(name), 'portal.js']);
  for (const file of fs.readdirSync(path.join(folder, 'portals'))) {
    if (!keep.has(file)) fs.rmSync(path.join(folder, 'portals', file));
  }
  fs.writeFileSync(
    path.join(folder, 'portal.js'),
    `import { sdk } from './portals/${name}.js';\n\nexport { sdk };\nexport const id = ${JSON.stringify(id)};\n`,
  );

  const { sdk } = await import(pathToFileURL(path.join(dist, 'portals', `${name}.js`)).href);
  const page = path.join(folder, 'index.html');
  const preload = (file) => `<link rel="modulepreload" href="portals/${file}" />`;
  let html = fs.readFileSync(page, 'utf8');
  html = replaceOnce(html, preload('none.js'), parts(name).filter((file) => file !== 'portal.js').map(preload).join('\n    '));
  // First in the page, as the portals ask.
  const tags = [sdk.before && `<script>${sdk.before}</script>`, sdk.script && `<script src="${sdk.script}"></script>`].filter(Boolean);
  if (tags.length > 0) html = replaceOnce(html, '<meta charset="utf-8" />', ['<meta charset="utf-8" />', ...tags].join('\n    '));
  fs.writeFileSync(page, html);

  // -X: no owners or other traces of this computer.
  execFileSync('zip', ['-q', '-r', '-X', zip, '.'], { cwd: folder });
  console.log(`  ok ${path.relative(root, zip)}  ${(fs.statSync(zip).size / 1e6).toFixed(1)} MB${id !== null && ids[name] === null ? '  (test id)' : ''}`);
}
