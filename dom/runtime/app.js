// RUNTIME: shared by every game; your game goes in app/src/game/ and dom/game.js
//
// app.js — runs the C app (app/app.js + app/app.wasm) on the page's own thread.
//
// It loads the Emscripten module, asks the C side to create the bridge block,
// and hands out the app's memory, the block's address and `step`: the function
// that runs the steps of one frame. The renderer calls it at the start of every
// frame it draws (renderer/src/render.rs), so the picture always shows the steps
// of its own frame, and nothing ever waits.
//
// `load(onError)` resolves to { memory, bridgePtr, step, stop }. After stop(),
// step() does nothing: for an app that is being replaced.

let loads = 0;

export async function load(onError) {
  // The number makes a hot swap load the new build: a page keeps every module
  // it has once imported.
  loads += 1;
  const { default: createApp } = await import(`../app/app.js${loads > 1 ? `?${loads}` : ''}`);
  const app = await createApp({
    // C's stdout / stderr, one line per call.
    print: (line) => console.log('[app]', line),
    printErr: (line) => console.error('[app]', line),
  });

  // wasm returns pointers as signed 32-bit numbers; make it unsigned.
  const bridgePtr = app._app_start() >>> 0;
  if (bridgePtr === 0) {
    throw new Error('app_start() failed to create the bridge block (see console)');
  }

  let running = true;
  return {
    memory: app.wasmMemory.buffer,
    bridgePtr,
    // Never throws: it is called from inside the renderer. An app that failed
    // once stays stopped, and the page hears about it once.
    step() {
      if (!running) return;
      try {
        app._app_frame();
      } catch (error) {
        running = false;
        onError(error);
      }
    },
    stop() {
      running = false;
    },
  };
}
