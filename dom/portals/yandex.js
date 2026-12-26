// yandex.js — https://yandex.com/dev/games/doc/en/sdk/sdk-about
// The address of its script is a path on Yandex's own server, where the game runs.
import { ON_A_PORTAL } from './portal.js';

let ysdk = null;

export const sdk = {
  name: 'yandex',
  script: '/sdk.js',
  allows: ON_A_PORTAL,
  ads: ['again'],
  async init() {
    ysdk = await window.YaGames.init();
  },
  loaded: () => ysdk.features.LoadingAPI?.ready(),
  play: () => ysdk.features.GameplayAPI?.start(),
  stop: () => ysdk.features.GameplayAPI?.stop(),
  ad: (begun) =>
    new Promise((resolve, reject) => {
      ysdk.adv.showFullscreenAdv({ callbacks: { onOpen: begun, onClose: resolve, onError: reject } });
    }),
};
