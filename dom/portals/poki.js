// poki.js — https://developers.poki.com/guide/sdk-html5
// Poki decides which breaks really show an ad, and wants to hear of every one.
import { ON_A_PORTAL } from './portal.js';

const poki = () => window.PokiSDK;
let played = false;

export const sdk = {
  name: 'poki',
  script: 'https://game-cdn.poki.com/scripts/v2/poki-sdk.js',
  allows: ON_A_PORTAL,
  ads: ['start', 'again', 'resume'],
  init: () => poki().init(),
  loaded: () => poki().gameLoadingFinished(),
  play() {
    played = true;
    poki().gameplayStart();
  },
  stop: () => poki().gameplayStop(),
  // Before every run but the first.
  ad: async (begun) => played && poki().commercialBreak(begun),
};
