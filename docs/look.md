# The look

What Beampop looks like, for everyone who makes something for it. The pictures it grew from are in
[concept/](concept/). The `art-direction` skill says how to get there.

- **In one sentence:** A glass box of neon in a huge, dark hall, with real mirrors bouncing in it.
- **How it is seen:** From outside, a little above, orbiting. In a browser window or on a phone.
- **What the eye sees first, in this order:**
  1. **The carriage**: the brightest thing there is, white and cyan. Its arrows show where it is going; held, they stand still and its border lights up.
     The pole is a thin, fragile line of light that reddens where a ball comes near.
  2. **The balls**: a clean outline all around, a ring on the floor that says where they will land.
  3. **The arena**: thin, saturated lines, dark in between. The edges nearest the camera step back.
- **Light:** only from the things themselves. Black stays black. Glow is a hint around a line, never
  a haze over the picture.
- **Everything is held by something:** the pole hangs from a trolley, the trolley from a bridge, the
  bridge runs on tracks along the glass. From any side, the bridge says where the pole is.
- **Materials:** the balls, the floor and the metal mirror what is really there: `glsl/common.glsl`
  traces it. On top of that every surface has a story: engraved chrome, cracked glaze, brushed plate
  with worn edges, painted stripes, etched glass, wet slabs with light lines in them.
- **Epic when it counts:** the hall answers. A wave that starts or ends, a blast, a heart won or lost
  sends light across the floor and up the pillars. In between it is quiet.
- **Lines never flicker:** every line, ring and speck is drawn at least a pixel wide and fades instead
  of getting thinner. No fine grain, no sparkling noise.
- **Colours mean something:** chrome is the enemy, orange burns, green and pink are good for you,
  gold is faster and blue is slower. Each also has its own shape inside: veins, a swirl, a heart, two arrows, an hourglass.
- **Slow devices** get simple graphics: the arena alone in the dark, without the hall, bloom or
  mirrors in mirrors. Phones start with it, other devices switch to it by themselves when the lowest
  resolution isn't enough, and it is in the options. A frame costs by the pixel, so a phone also
  starts at 40% of its resolution, and may go down to 30%.
- **Not wanted:** real brands, logos or places. Assets are our own or free for any use, and their
  origin is written down.

## Budgets

| | |
| --- | --- |
| Download before one can begin | 5 MB, code included |
| Frame rate | a steady 60 a second at 1080p on an ordinary laptop |
| Meshes | made from numbers when it starts: nothing to download |
| Textures | six, 1 MB together, all masks (`tools/textures.py` makes them) |
