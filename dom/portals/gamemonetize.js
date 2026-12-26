// gamemonetize.js — https://gamemonetize.com/sdk
// Needs the game's id (portals.json). It may not say so when it has no ad to
// show, so the game doesn't wait for long.
import { eventSdk } from './events.js';
import { ON_A_PORTAL } from './portal.js';

export const sdk = eventSdk({
  name: 'gamemonetize',
  options: 'SDK_OPTIONS',
  script: 'https://api.gamemonetize.com/sdk.js',
  allows: ON_A_PORTAL,
  patience: 3000,
  show: () => window.sdk?.showBanner?.(),
});
