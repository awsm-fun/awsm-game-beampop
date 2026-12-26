// portal.js — the games portal the game runs on (Poki, CrazyGames, …), as the
// game sees it: one shape for all of them. Each portal's own SDK is wrapped in
// a small file next to this one; docs/portals.md has the table.
//
// Nothing here may stop the game. An SDK that is blocked, late or broken means
// no ads, and that is all.
//
// A portal's file exports `sdk`:
//   name
//   script            the SDK's address: `task portals` puts it in the page
//   allows            what the portal lets the game show (see ALLOWS)
//   ads               where it wants ads: 'start', 'again', 'resume'
//   patience          how long an ad may take to begin, ms
//   longest           how long one may last, ms: after that something is broken
//   async init({ id, hold, mute })   resolves when the SDK can be used
//   loaded(), play(), stop(), happy()   optional
//   ad(begun)         shows one: calls begun() when it begins, resolves at its end
//   storage           optional { get(key), set(key, value) }, once init is done

// Links out, a QUIT button, the game's own fullscreen button, Escape to pause,
// and the tools for working on the game (?wave=, stats, …).
export const ALLOWS = { links: true, quit: true, fullscreen: true, escape: true, tools: true };
export const ON_A_PORTAL = { links: false, quit: false, fullscreen: true, escape: true, tools: false };

const INIT_MS = 10000;

export class Portal {
  #sdk;
  #id;
  #storage;
  #log;
  #live = false;
  #ready = Promise.resolve();
  #hold = () => {};
  #playing = false;
  #waiting = false;

  // `storage`: the browser's own, used where the portal has none.
  constructor(sdk, { id = null, storage, log = () => {} }) {
    this.#sdk = sdk;
    this.#id = id;
    this.#storage = storage;
    this.#log = log;
    this.allows = { ...ALLOWS, ...sdk.allows };
  }

  // `hold(on)`: an ad covers the game, which has to stand still and be silent.
  // `mute(on)`: the portal's own sound switch. `ready()`: the SDK is there.
  start({ hold, mute, ready }) {
    this.#hold = hold;
    const init = async () => this.#sdk.init?.({ id: this.#id, hold, mute });
    let timer;
    const timeout = new Promise((resolve) => (timer = setTimeout(resolve, INIT_MS, 'timeout')));
    this.#ready = Promise.race([init(), timeout]).finally(() => clearTimeout(timer)).then(
      (how) => {
        if (how === 'timeout') return this.#log(`${this.#sdk.name}: no answer from the SDK, playing without it`);
        this.#live = true;
        ready?.();
      },
      (error) => this.#log(`${this.#sdk.name}: playing without the SDK (${error?.message ?? error})`),
    );
    return this.#ready;
  }

  // In order, also what happened before the SDK was there.
  #tell(what) {
    this.#ready = this.#ready.then(() => {
      if (!this.#live) return;
      try {
        this.#sdk[what]?.();
      } catch (error) {
        this.#log(`${this.#sdk.name}: ${what}: ${error?.message ?? error}`);
      }
    });
  }

  // The game can be played.
  loaded() {
    this.#tell('loaded');
  }

  // Somebody plays, or not. Saying it twice is an error for some portals.
  playing(on) {
    if (on === this.#playing) return;
    this.#playing = on;
    this.#tell(on ? 'play' : 'stop');
  }

  // Something to celebrate.
  happy() {
    this.#tell('happy');
  }

  // Between an ad being asked for and the game going on.
  get waiting() {
    return this.#waiting;
  }

  // A pause in the game, where an ad may be shown: 'start', 'again' or
  // 'resume'. Resolves when the game may go on, ad or no ad; never rejects.
  // Whether there is an ad, and how often, is up to the portal.
  async pause(at) {
    if (this.#waiting || !this.#live || !this.#sdk.ads?.includes(at)) return;
    this.#waiting = true;
    await new Promise((resolve) => {
      let begun = false;
      let over = false;
      let end;
      const finish = () => {
        if (over) return;
        over = true;
        clearTimeout(late);
        clearTimeout(end);
        if (begun) this.#hold(false);
        resolve();
      };
      const begin = () => {
        if (begun || over) return;
        begun = true;
        end = setTimeout(finish, this.#sdk.longest ?? 180000);
        this.#hold(true);
      };
      // Not finished: one that begins after this still holds the game.
      const late = setTimeout(() => begun || resolve(), this.#sdk.patience ?? 8000);
      Promise.resolve()
        .then(() => this.#sdk.ad(begin))
        .catch((error) => this.#log(`${this.#sdk.name}: no ad (${error?.message ?? error})`))
        .then(finish);
    });
    this.#waiting = false;
  }

  // What is remembered between visits. Asked every time: the portal's own
  // storage is only there once its SDK is.
  storage = {
    get: (key) => this.#store().get(key),
    set: (key, value) => this.#store().set(key, value),
  };

  #store() {
    return (this.#live && this.#sdk.storage) || this.#storage;
  }
}
