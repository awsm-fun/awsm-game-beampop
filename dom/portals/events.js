// events.js — for the two SDKs that share a design, GameDistribution's and
// GameMonetize's: options in a global, then a script, then events. A PAUSE event
// covers the game, a START event gives it back, also when there was no ad.

export function eventSdk({ name, options, script, show, allows, patience }) {
  let begun = null;
  let over = null;
  const finish = () => {
    over?.();
    begun = null;
    over = null;
  };
  return {
    name,
    allows,
    patience,
    ads: ['start', 'again'],
    init: ({ id, hold }) =>
      new Promise((resolve, reject) => {
        if (!id) throw new Error('no game id (portals.json)');
        window[options] = {
          gameId: id,
          onEvent({ name: event }) {
            if (event === 'SDK_READY') resolve();
            // Not asked for by the game: the SDK may show one by itself.
            else if (event === 'SDK_GAME_PAUSE') begun ? begun() : hold(true);
            else if (event === 'SDK_GAME_START') over ? finish() : hold(false);
            else if (event === 'SDK_ERROR') {
              reject(new Error('SDK_ERROR'));
              finish();
            }
          },
        };
        const tag = document.createElement('script');
        tag.src = script;
        tag.onerror = () => reject(new Error('blocked'));
        document.head.append(tag);
      }),
    ad: (onBegun) =>
      new Promise((resolve) => {
        let started = false;
        begun = () => {
          started = true;
          onBegun();
        };
        over = resolve;
        // Some answer with a promise as well. It only counts when nothing began.
        Promise.resolve(show()).then(
          () => {},
          () => started || finish(),
        );
      }),
  };
}
