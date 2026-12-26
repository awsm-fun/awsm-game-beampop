// crazygames.js — https://docs.crazygames.com/sdk/intro/
// No fullscreen button and no Escape: the site has its own fullscreen. No ad on
// a button that only leads somewhere, so none on RESUME.
import { ON_A_PORTAL } from './portal.js';

const crazy = () => window.CrazyGames.SDK;

export const sdk = {
  name: 'crazygames',
  script: 'https://sdk.crazygames.com/crazygames-sdk-v3.js',
  allows: { ...ON_A_PORTAL, fullscreen: false, escape: false },
  ads: ['again'],
  async init({ mute }) {
    await crazy().init();
    if (crazy().environment === 'disabled') throw new Error('not on CrazyGames');
    const { game } = crazy();
    game.loadingStart();
    mute(Boolean(game.settings?.muteAudio));
    game.addSettingsChangeListener?.((settings) => mute(Boolean(settings.muteAudio)));
  },
  loaded: () => crazy().game.loadingStop(),
  play: () => crazy().game.gameplayStart(),
  stop: () => crazy().game.gameplayStop(),
  happy: () => crazy().game.happytime(),
  ad: (begun) =>
    new Promise((resolve, reject) => {
      crazy().ad.requestAd('midgame', {
        adStarted: begun,
        adFinished: resolve,
        adError: (error) => reject(new Error(error?.code ?? error?.message ?? 'no ad')),
      });
    }),
  // Follows the player's account from one computer to the next.
  storage: {
    get: (key) => crazy().data.getItem(key),
    set: (key, value) => crazy().data.setItem(key, value),
  },
};
