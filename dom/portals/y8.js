// y8.js — https://docs.y8.com/sdk/advertising/
// Needs the ids of the game and of its app (portals.json).
import { ON_A_PORTAL } from './portal.js';

let y8 = null;

export const sdk = {
  name: 'y8',
  script: 'https://cdn.y8.com/minimal-sdk/2-0/y8.min.js',
  allows: ON_A_PORTAL,
  ads: ['again'],
  init: ({ id }) =>
    new Promise((resolve, reject) => {
      if (!id?.app || !id?.game) throw new Error('no app id and game id (portals.json)');
      const ready = () => {
        y8 = window.y8.sdk();
        // No accounts: the game has nothing to log in for.
        y8.init({ appId: id.app, autoLogin: false }, { gameId: id.game, preloadAdBreaks: 'on', sound: 'on', onReady: () => {} });
        resolve();
      };
      window.addEventListener('y8sdk.ready', ready, { once: true });
      if (window.y8?.emitReadyEvent) window.y8.emitReadyEvent();
      else if (!window.y8) reject(new Error('blocked'));
    }),
  ad: (begun) =>
    new Promise((resolve, reject) => {
      y8.showAd({ type: 'next', name: 'play-again', beforeAd: begun, afterAd: () => {}, adBreakDone: resolve }).catch(reject);
    }),
};
