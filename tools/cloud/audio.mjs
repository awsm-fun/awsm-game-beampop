// The AWSM audio editor in a cloud session, where nobody can open a browser tab.
//
//   node tools/cloud/audio.mjs start [port]              get it, open it, leave it running
//   node tools/cloud/audio.mjs tools [port] [name]       its tools, or all about one of them
//   node tools/cloud/audio.mjs call <tool> ['<json>' | @file.json | -] [port]
//   node tools/cloud/audio.mjs stop [port]
//
// The port is 9171 unless given. Each port is an editor of its own, with its own
// project, so two people can work side by side. Unsaved work is gone after `stop`.
// Needs Playwright and its Chromium, and audio.awsm.fun under Allowed domains.
import { execFileSync, spawn } from 'node:child_process';
import { createHash } from 'node:crypto';
import fs from 'node:fs';
import { createRequire } from 'node:module';
import os from 'node:os';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const VERSION = '2.7.1'; // the awsm-audio-player in audio/Cargo.toml
const PORT = 9171;
const fail = (why) => { console.error(`✗ ${why}`); process.exit(1); };
const sleep = (ms) => new Promise((done) => setTimeout(done, ms));
const read = (file) => { try { return fs.readFileSync(file, 'utf8'); } catch { return ''; } };
const run = (port) => path.join(os.tmpdir(), `awsm-audio-${port}`);

function get() {
  const home = path.join(os.homedir(), '.cache/awsm-audio', VERSION), program = path.join(home, 'awsm-audio-mcp');
  if (fs.existsSync(program)) return program;
  const name = 'awsm-audio-mcp-x86_64-unknown-linux-gnu.tar.xz';
  const from = `https://github.com/awsm-fun/awsm-audio/releases/download/v${VERSION}/${name}`;
  const temp = fs.mkdtempSync(path.join(os.tmpdir(), 'awsm-audio-get-')), file = path.join(temp, 'archive');
  // curl, because it knows a cloud session's proxy.
  const curl = (...args) => execFileSync('curl', ['-fsSL', '--retry', '3', '--max-time', '300', ...args], { encoding: 'utf8' });
  try {
    curl('-o', file, from);
    const sum = curl(`${from}.sha256`).split(/\s/)[0];
    if (createHash('sha256').update(fs.readFileSync(file)).digest('hex') !== sum) throw new Error('its checksum is wrong');
    // Unpacked beside its place, then moved there: another one may be starting too.
    fs.mkdirSync(path.dirname(home), { recursive: true });
    const fresh = fs.mkdtempSync(`${home}-`);
    execFileSync('tar', ['-xf', file, '-C', fresh, '--strip-components=1']);
    try { fs.renameSync(fresh, home); } catch { fs.rmSync(fresh, { recursive: true }); }
  } catch (error) {
    fail(`couldn't get the audio editor's server ${VERSION}: ${error.message}`);
  }
  return program;
}

// The page, kept open by a process of its own (`page`, below).
async function page(port) {
  const { chromium } = createRequire(import.meta.url)('playwright');
  const proxy = process.env.HTTPS_PROXY && new URL(process.env.HTTPS_PROXY);
  const browser = await chromium.launch({
    proxy: proxy ? { server: proxy.origin, username: decodeURIComponent(proxy.username), password: decodeURIComponent(proxy.password), bypass: '127.0.0.1,localhost' } : undefined,
    args: ['--autoplay-policy=no-user-gesture-required', '--mute-audio', '--disable-features=LocalNetworkAccessChecks,LocalNetworkAccessChecksWebSockets'],
  });
  const tab = await browser.newPage();
  tab.on('crash', () => process.exit(1));
  await tab.goto(`https://audio.awsm.fun/?mcp=127.0.0.1:${port}`, { timeout: 90_000 });
  await new Promise(() => setInterval(() => {}, 1e6));
}

function client(port) {
  const headers = { 'Content-Type': 'application/json', Accept: 'application/json, text/event-stream' };
  let id = 0;
  const send = async (method, params, note = false) => {
    const mine = ++id;
    const answer = await fetch(`http://127.0.0.1:${port}/mcp`, { method: 'POST', headers, body: JSON.stringify({ jsonrpc: '2.0', method, params, ...(note ? {} : { id: mine }) }), signal: AbortSignal.timeout(280_000) });
    const session = answer.headers.get('mcp-session-id');
    if (session) headers['mcp-session-id'] = session;
    const text = await answer.text();
    if (!answer.ok) throw new Error(`the server answered ${answer.status}: ${text}`);
    if (note) return undefined;
    const reply = text.split('\n').map((line) => line.replace(/^data:\s*/, '').trim()).filter((line) => line.startsWith('{')).map((line) => JSON.parse(line)).find((one) => one.id === mine);
    if (reply?.error) throw new Error(reply.error.message);
    return reply?.result;
  };
  return {
    send,
    async open() {
      await send('initialize', { protocolVersion: '2025-06-18', capabilities: {}, clientInfo: { name: 'audio.mjs', version: '1' } });
      await send('notifications/initialized', {}, true);
      return this;
    },
  };
}

async function call(port, name, args) {
  const connection = await client(port).open().catch(() => fail(`nothing answers on port ${port}: start it first`));
  return connection.send('tools/call', { name, arguments: args });
}

async function start(port) {
  const folder = run(port);
  stop(port);
  fs.mkdirSync(folder, { recursive: true });
  const open = (name, command, args) => {
    const child = spawn(command, args, { detached: true, stdio: ['ignore', fs.openSync(path.join(folder, `${name}.log`), 'w'), fs.openSync(path.join(folder, `${name}.log`), 'a')] });
    child.unref();
    return child.pid;
  };
  const server = open('server', get(), ['--port', String(port)]);
  fs.writeFileSync(path.join(folder, 'pids'), `${server}\n`);
  await sleep(700);
  const tab = open('page', process.execPath, [fileURLToPath(import.meta.url), 'page', String(port)]);
  fs.writeFileSync(path.join(folder, 'pids'), `${server}\n${tab}\n`);
  for (let i = 0; i < 90; i++) {
    await sleep(1000);
    const status = await call(port, 'pairing_status', {}).then((r) => JSON.parse(r.content[0].text), () => null);
    if (status?.editor_connected) return console.log(`The audio editor is open on port ${port}.`);
  }
  const log = read(path.join(folder, 'page.log')).slice(-800);
  stop(port);
  fail(`the editor's page never connected.\n${log}`);
}

function stop(port) {
  const file = path.join(run(port), 'pids');
  for (const pid of read(file).split('\n').filter(Boolean)) {
    if (/audio\.mjs|awsm-audio-mcp/.test(read(`/proc/${pid}/cmdline`))) try { process.kill(-pid, 'SIGTERM'); } catch {}
  }
  fs.rmSync(file, { force: true });
}

const [verb, ...rest] = process.argv.slice(2);
const port = Number(rest.find((word) => /^\d{4,5}$/.test(word)) ?? PORT);
const words = rest.filter((word) => !/^\d{4,5}$/.test(word));
if (verb === 'start') { await start(port); process.exit(0); }
else if (verb === 'stop') stop(port);
else if (verb === 'page') page(port).catch((error) => fail(error.message));
else if (verb === 'tools') {
  const { tools } = await (await client(port).open()).send('tools/list', {});
  for (const tool of tools) {
    if (!words[0]) console.log(`${tool.name}: ${(tool.description ?? '').split('\n')[0].slice(0, 140)}`);
    else if (tool.name === words[0]) console.log(`${tool.description}\n${JSON.stringify(tool.inputSchema, null, 1)}`);
  }
} else if (verb === 'call' && words[0]) {
  const given = words[1] ?? '{}';
  const text = given === '-' ? fs.readFileSync(0, 'utf8') : given.startsWith('@') ? fs.readFileSync(given.slice(1), 'utf8') : given;
  const result = await call(port, words[0], JSON.parse(text));
  for (const part of result.content) console.log(part.text ?? `(${part.type})`);
  process.exit(result.isError ? 1 : 0);
} else fail('start | stop | tools [name] | call <tool> [json]; then a port, if not 9171');
