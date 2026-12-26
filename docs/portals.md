# Games portals

How the game gets onto Poki, CrazyGames and the others. It is offered to all of them, and exclusive
to none.

## Packing it

```sh
task portals               # a release build, then a zip for each portal in dist-portals/
task portals -- poki yandex   # only these
```

They hold the same game. What differs is one line in `portal.js`, which names the portal's file in
`dom/portals/`, and the portal's own script in `index.html`. No zip mentions another portal.

Three portals give each game an id, which their SDK wants. Get it on their site first, then put it
into `portals.json` (it isn't secret: everybody who plays can see it). Without it, that zip is left
out:

```json
{
  "gamedistribution": "…",
  "gamemonetize": "…",
  "y8": { "app": "…", "game": "…" }
}
```

To try those before there is an id: `node tools/portals.mjs --test-ids`. Never upload such a zip.

## What each one gets

| Portal | File | An ad may come | Also |
| --- | --- | --- | --- |
| [Poki](https://developers.poki.com) | `poki.js` | before every run but the first, and on RESUME | |
| [CrazyGames](https://docs.crazygames.com) | `crazygames.js` | on AGAIN and RESTART | their sound switch, the best score in the player's account, no fullscreen button, Esc doesn't pause (P does) |
| [GameDistribution](https://gamedistribution.com) | `gamedistribution.js` | on START, AGAIN and RESTART | needs an id |
| [GameMonetize](https://gamemonetize.com) | `gamemonetize.js` | on START, AGAIN and RESTART | needs an id |
| [GamePix](https://partners.gamepix.com) | `gamepix.js` | on AGAIN and RESTART | it can pause the game itself |
| [Y8](https://docs.y8.com) | `y8.js` | on AGAIN and RESTART | needs two ids |
| [Yandex Games](https://yandex.com/dev/games/) | `yandex.js` | on AGAIN and RESTART | |
| itch.io, Newgrounds | `plain.js` | never | no SDK |

The portal decides whether an ad really comes, and how often. On all of them the game hides its links,
QUIT, the stats panel, and the tools for working on it (`?wave=`, `?shot`).

## Rules for the code

- **An SDK can never stop the game.** Blocked, late or broken, it means no ads, and that is all.
- While an ad shows, the game stands still, is silent and hears no keys.
- The game only knows `dom/portals/portal.js`. What is special about a portal stays in its file.

`dom/test/portals.test.mjs` plays each SDK with a stand-in. That shows we call what the documentation
says, not that a portal is happy: each has a preview or a checking tool of its own, so use it before
submitting.

## Trying one

```sh
node tools/dev-server.mjs --root dist-portals --port 9000
```

Then open `http://localhost:9000/poki/index.html`. Poki and CrazyGames show a stand-in for an ad there.
Yandex' script exists only on Yandex, so there the game plays without it.
