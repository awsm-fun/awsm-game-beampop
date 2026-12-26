// gamedistribution.js — https://github.com/GameDistribution/GD-HTML5/wiki/SDK-Implementation
// Wants an ad before the first run too. Needs the game's id (portals.json).
import { eventSdk } from './events.js';
import { ON_A_PORTAL } from './portal.js';

export const sdk = eventSdk({
  name: 'gamedistribution',
  options: 'GD_OPTIONS',
  script: 'https://html5.api.gamedistribution.com/main.min.js',
  allows: ON_A_PORTAL,
  show: () => window.gdsdk.showAd(),
});
