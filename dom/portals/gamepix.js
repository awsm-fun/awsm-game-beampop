// gamepix.js — https://partners.gamepix.com/sdk/doc/javascript
// It says itself when the game has to stand still, around its ads and otherwise.
import { ON_A_PORTAL } from './portal.js';

const pix = () => window.GamePix;
let started = false;
let begins = null; // an ad the game asked for and still waits for

export const sdk = {
  name: 'gamepix',
  script: 'https://integration.gamepix.com/sdk/v3/gamepix.sdk.js',
  // In the page before the script.
  before: "window.GamePixConfig = { lifecycle: 'manual' };",
  allows: ON_A_PORTAL,
  ads: ['again'],
  async init({ hold }) {
    pix().events.on('pause', () => (begins ? begins() : hold(true)));
    pix().events.on('resume', () => begins ?? hold(false));
  },
  loaded: () => {
    pix().lifecycle.loading(100);
    return pix().lifecycle.loaded();
  },
  play() {
    if (started) return;
    started = true;
    pix().lifecycle.gameStart();
  },
  happy: () => pix().happyMoment('new-best'),
  async ad(begun) {
    begins = begun;
    try {
      const { success, message } = await pix().ads.interstitial();
      if (!success) throw new Error(message ?? 'no ad');
    } finally {
      begins = null;
    }
  },
};
