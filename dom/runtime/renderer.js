// RUNTIME: shared by every game; your game goes in app/src/game/ and dom/game.js
//
// renderer.js — runs the renderer (the Rust crate in renderer/, built to
// renderer/renderer.js + renderer_bg.wasm) on the page's own thread.
//
// Everything of substance happens in that Rust code. This file loads it and
// carries messages both ways:
//
//     { type: 'init', canvas, baseUrl, width, height, aa }  →  init(...)
//     { type: 'resize', width, height }                     →  resize(...)
//     { type: 'attach', memory, bridgePtr, step }           →  attach(...)
//     { type: 'detach' }                                    →  detach()
//     { type: 'simple', on }                                →  simple(...)
//     { type: 'anti-alias', mode }, { type: 'taa-scale', scale },
//     { type: 'stats-view', … }, { type: 'stats-page', … }  →  kit(message)
//
// The last four are awsm-renderer-kit's (Settings and the stats panel),
// passed on whole. Messages back to the page (`settings-options`, `loading`,
// `progress`, `ready`, `aa-compile-start`, `aa-compile-progress`,
// `aa-compile-done`, `stats`, `gpu-lost`, `error`) come from the Rust code
// through `rendererSays`; the ones sent from here are `error` and `download`.
//
// They are delivered in a microtask, never at once: Rust sends them in the
// middle of its work, and the page's answer may call straight back into it.
//
// Start-up does not wait in line. The moment this starts it begins, side by
// side:
//
//   * the wasm module's download (compiled as it streams in), rather than
//     after `renderer.js` has arrived and asked for it;
//   * the scene bundle (early.js): `scene.toml`, then the pack files it lists
//     (most of the bytes of a first visit), rather than after the module is
//     compiled and the shaders started. The Rust loader takes them from here
//     (`takeEarlyAsset`, renderer/src/early.rs) instead of fetching them
//     itself; anything not started here, or that failed here, it fetches as
//     before. Their progress goes to the page as
//     `{ type: 'download', loaded, total }` (bytes of the packs);
//   * a tiny WebGL2 context, to ask what the GPU can do: the page has to know
//     before it hands over the canvas (`probe` in renderer/src/gpu.rs, which
//     also lets it go). Without one nothing of the bundle is downloaded.

// `baseUrl`: the site's root, ending in `/`. `onMessage(message)` hears what the
// renderer says. Returns { post(message) }.
export function startRenderer({ baseUrl, onMessage }) {
  const tell = (message) => queueMicrotask(() => onMessage(message));
  globalThis.rendererSays = tell;

  const wasmResponse = fetch(new URL('renderer/renderer_bg.wasm', baseUrl));
  wasmResponse.catch(() => {}); // reported once, by the instantiation below
  const bindings = import('../renderer/renderer.js');
  const probe = document.createElement('canvas');
  probe.width = 1;
  probe.height = 1;
  globalThis.glProbe = probe.getContext('webgl2', { powerPreference: 'high-performance' });
  const able = globalThis.glProbe !== null;
  const early = import('../renderer/early.js').then(({ prefetchBundle }) =>
    prefetchBundle(new URL('bundle/', baseUrl), { able, post: tell, warn: (text) => console.warn(text) }),
  );
  early.catch((error) => console.warn('renderer: no early download', error));

  // The Rust loader's way in (renderer/src/early.rs): a promise of the bytes of
  // `url` (absolute) as a Uint8Array if this started fetching them, of
  // undefined otherwise. Each is handed over once: a later load (the scene
  // reloaded) fetches afresh.
  globalThis.takeEarlyAsset = (url) => early.then((bundle) => bundle.take(String(url)), () => undefined);

  // The renderer could not start: the early downloads are no use now. (The Rust
  // code calls it too: most of its start-up fails outside a message.)
  function dropEarly(reason) {
    early.then((bundle) => bundle.clear(reason), () => {});
  }
  globalThis.dropEarlyAssets = dropEarly;

  function reportError(error) {
    tell({ type: 'error', message: error instanceof Error ? error.message : String(error) });
  }

  // The page does not wait for the wasm module before it starts sending. What
  // comes early is kept here, in order, and delivered once the module is ready.
  let module = null;
  let queued = [];

  function deliver(message) {
    try {
      switch (message.type) {
        case 'init':
          module.init(message.canvas, message.baseUrl, message.width, message.height, String(message.aa));
          break;
        case 'resize':
          module.resize(message.width, message.height);
          break;
        case 'anti-alias':
        case 'taa-scale':
        case 'stats-view':
        case 'stats-page':
          module.kit(message);
          break;
        case 'simple':
          module.simple(message.on);
          break;
        case 'attach':
          module.attach(message.memory, message.bridgePtr, message.step);
          break;
        case 'detach':
          module.detach();
          break;
        default:
          console.warn('renderer: ignoring unknown message', message);
      }
    } catch (error) {
      if (message.type === 'init') dropEarly('init failed');
      reportError(error);
    }
  }

  // The bindings, then the module from the download started above.
  bindings
    .then(async (loaded) => {
      await loaded.default({ module_or_path: wasmResponse });
      module = loaded;
      const messages = queued;
      queued = null;
      messages.forEach(deliver);
    })
    .catch((error) => {
      // Without the module nothing can be delivered; drop what was queued.
      queued = null;
      dropEarly('the renderer module did not load');
      reportError(error);
    });

  return {
    post(message) {
      if (module) deliver(message);
      else queued?.push(message);
    },
  };
}
