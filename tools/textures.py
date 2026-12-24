#!/usr/bin/env python3
"""Makes the stage's textures: python3 tools/textures.py (needs numpy and Pillow).

Nothing here is a picture of something: each channel is a mask or a height that
a material in renderer/src/stage/wgsl/ reads. All of them tile. They are our own
work, made from numbers, so there is no licence to keep track of.

  floor-shape   normal x, normal y, how deep a gap or crack is    4 m a tile
  floor-wear    roughness, scratches and dirt, light inlays       4 m a tile
  metal         brushing, grooves between plates, worn spots      1 m a tile
  skin          etched circuits, scratches, cracks                around a ball
  glass         smudges, fine scratches, frosted honeycomb        2 m a tile
  signs         print, hazard stripes, lamps                      a strip around a part

And the sky: a black cube map of 4 x 4 pixels, because nothing here is lit by one.
"""
import os
import struct

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

OUT = os.path.join(os.path.dirname(__file__), "../media/live/bundle/assets/textures")
rng = np.random.default_rng(20)


def noise(n, scale, seed=None):
    """Smooth tiling noise, 0..1; `scale`: how many blobs across."""
    r = np.random.default_rng(seed)
    f = np.fft.fftfreq(n) * n
    fx, fy = np.meshgrid(f, f)
    d = np.sqrt(fx**2 + fy**2)
    spectrum = np.fft.fft2(r.normal(size=(n, n))) * np.exp(-((d / scale) ** 2))
    v = np.real(np.fft.ifft2(spectrum))
    lo, hi = np.percentile(v, [1, 99])
    return np.clip((v - lo) / (hi - lo), 0, 1)


def streaks(n, across, along, seed):
    """Noise that is long in x and thin in y: brushed metal."""
    r = np.random.default_rng(seed)
    f = np.fft.fftfreq(n) * n
    fx, fy = np.meshgrid(f, f)
    spectrum = np.fft.fft2(r.normal(size=(n, n))) * np.exp(-((fx / along) ** 2) - (fy / across) ** 2)
    v = np.real(np.fft.ifft2(spectrum))
    lo, hi = np.percentile(v, [1, 99])
    return np.clip((v - lo) / (hi - lo), 0, 1)


def cells(n, count, seed):
    """Tiling cells: distance to the border between two, 0 on it, in tiles."""
    r = np.random.default_rng(seed)
    points = r.random((count, 2))
    around = np.concatenate([points + [x, y] for x in (-1, 0, 1) for y in (-1, 0, 1)])
    around = around[((around > -0.25) & (around < 1.25)).all(axis=1)]
    grid = (np.arange(n) + 0.5) / n
    out = np.empty((n, n), np.float32)
    for y in range(n):
        near = around[np.abs(around[:, 1] - grid[y]) < 0.25]
        d = np.sqrt((grid[:, None] - near[None, :, 0]) ** 2 + (grid[y] - near[None, :, 1]) ** 2)
        two = np.partition(d, 1, axis=1)
        out[y] = two[:, 1] - two[:, 0]
    return out


def canvas(n, over=2):
    image = Image.new("L", (n * over, n * over), 0)
    return image, ImageDraw.Draw(image)


def done(image, n, blur=0.0):
    image = image.resize((n, n), Image.LANCZOS)
    if blur:
        wide = Image.new("L", (n * 3, n * 3))
        for x in range(3):
            for y in range(3):
                wide.paste(image, (x * n, y * n))
        image = wide.filter(ImageFilter.GaussianBlur(blur)).crop((n, n, 2 * n, 2 * n))
    return np.asarray(image, np.float32) / 255


def scratches(n, count, seed, length=(0.03, 0.25)):
    """Straight, faint lines that wrap around."""
    r = np.random.default_rng(seed)
    image, draw = canvas(n)
    s = n * 2
    for _ in range(count):
        x, y, a = r.random() * s, r.random() * s, r.random() * np.pi
        long = r.uniform(*length) * s
        dx, dy = np.cos(a) * long, np.sin(a) * long
        ink = int(r.uniform(60, 255))
        for ox in (-s, 0, s):
            for oy in (-s, 0, s):
                draw.line([x + ox, y + oy, x + ox + dx, y + oy + dy], fill=ink, width=int(r.choice([2, 2, 3])))
    return done(image, n)


def save(name, *channels, quality=90):
    rgb = np.stack([np.clip(c, 0, 1) for c in channels], axis=-1)
    os.makedirs(OUT, exist_ok=True)
    path = os.path.join(OUT, name + ".webp")
    Image.fromarray((rgb * 255 + 0.5).astype(np.uint8)).save(path, quality=quality, method=6)
    print(f"{name}: {rgb.shape[1]}x{rgb.shape[0]}, {os.path.getsize(path) // 1024} KB")


def split(x0, y0, x1, y1, depth, r):
    """Cuts a square into slabs of different sizes, on a 0.25 m grid."""
    w, h = x1 - x0, y1 - y0
    if depth == 0 or (w <= 4 and h <= 4) or (depth < 3 and r.random() < 0.25):
        return [(x0, y0, x1, y1)]
    if w >= h:
        c = x0 + 2 * int(r.integers(1, max(w // 2, 2)))
        return split(x0, y0, c, y1, depth - 1, r) + split(c, y0, x1, y1, depth - 1, r) if x0 < c < x1 else [(x0, y0, x1, y1)]
    c = y0 + 2 * int(r.integers(1, max(h // 2, 2)))
    return split(x0, y0, x1, c, depth - 1, r) + split(x0, c, x1, y1, depth - 1, r) if y0 < c < y1 else [(x0, y0, x1, y1)]


def floor():
    n = 2048
    unit = n / 16  # 0.25 m
    r = np.random.default_rng(7)
    slabs = split(0, 0, 16, 16, 4, r)
    gap, g = canvas(n)
    inlay, l = canvas(n)
    bolts, b = canvas(n)
    level = np.zeros((n, n), np.float32)
    rough = np.zeros((n, n), np.float32)
    k = 2 * unit
    for i, (x0, y0, x1, y1) in enumerate(slabs):
        g.rectangle([x0 * k - 5, y0 * k - 5, x1 * k + 5, y0 * k + 5], fill=255)
        g.rectangle([x0 * k - 5, y0 * k - 5, x0 * k + 5, y1 * k + 5], fill=255)
        a = [int(v * unit) for v in (y0, y1, x0, x1)]
        level[a[0]:a[1], a[2]:a[3]] = r.random()
        rough[a[0]:a[1], a[2]:a[3]] = r.random()
        m = 0.22 * k
        if (x1 - x0) >= 4 and (y1 - y0) >= 4:
            for x, y in ((x0, y0), (x1, y0), (x0, y1), (x1, y1)):
                cx = x * k + (m if x == x0 else -m)
                cy = y * k + (m if y == y0 else -m)
                b.ellipse([cx - 13, cy - 13, cx + 13, cy + 13], fill=255)
            # A light line runs around some slabs, open at one corner.
            if i % 3 == 0:
                q = 0.55 * k
                p = [(x0 * k + q * 2, y0 * k + q), (x1 * k - q, y0 * k + q), (x1 * k - q, y1 * k - q), (x0 * k + q, y1 * k - q), (x0 * k + q, y0 * k + q * 2)]
                l.line(p, fill=255, width=9, joint="curve")
    g.rectangle([2 * n - 5, 0, 2 * n, 2 * n], fill=255)
    g.rectangle([0, 2 * n - 5, 2 * n, 2 * n], fill=255)
    gaps = done(gap, n)
    soft = done(gap, n, 5)
    broken = np.clip((noise(n, 3, 3) - 0.62) * 6, 0, 1)
    c = cells(n, 260, 5)
    crack = np.clip(1 - c / 0.0035, 0, 1) * broken
    grain = noise(n, 160, 8)
    lumps = noise(n, 14, 9)
    bolt = done(bolts, n, 1.2)
    height = -soft * 5 - crack * 3 + grain * 0.35 + lumps * 1.6 + bolt * 1.3 + np.clip(c, 0, 0.02) * 60 * broken
    gx = (np.roll(height, -1, 1) - np.roll(height, 1, 1)) * 0.5
    gy = (np.roll(height, -1, 0) - np.roll(height, 1, 0)) * 0.5
    save("floor-shape", 0.5 - gx * 0.35, 0.5 - gy * 0.35, np.maximum(gaps, crack), quality=88)
    puddle = np.clip((noise(n, 4, 12) - 0.45) * 5, 0, 1)
    save(
        "floor-wear",
        np.clip(0.25 + rough * 0.35 + grain * 0.25, 0, 1) * (1 - puddle * 0.9) + soft * 0.3,
        scratches(n, 260, 14, (0.02, 0.12)) * 0.8 + np.clip(noise(n, 22, 15) - 0.6, 0, 1) * 0.8,
        done(inlay, n),
        quality=84,
    )


def metal():
    n = 1024
    grooves, g = canvas(n)
    s = 2 * n
    for y in (0.0, 0.25, 0.625):
        g.rectangle([0, y * s - 4, s, y * s + 4], fill=255)
    for x, y0, y1 in ((0.0, 0, 0.25), (0.5, 0.25, 0.625), (0.18, 0.25, 0.625), (0.72, 0.625, 1.0), (0.31, 0.625, 1.0)):
        g.rectangle([x * s - 4, y0 * s, x * s + 4, y1 * s], fill=255)
    for i in range(7):  # vents
        x = (0.56 + i * 0.045) * s
        g.rounded_rectangle([x, 0.36 * s, x + 26, 0.52 * s], 13, fill=255)
    for x, y in ((0.04, 0.05), (0.46, 0.05), (0.54, 0.05), (0.96, 0.05), (0.04, 0.20), (0.96, 0.20), (0.22, 0.3), (0.46, 0.3), (0.22, 0.58), (0.46, 0.58), (0.35, 0.68), (0.68, 0.68), (0.35, 0.95), (0.68, 0.95)):
        g.ellipse([x * s - 11, y * s - 11, x * s + 11, y * s + 11], fill=200)
    worn = np.clip((noise(n, 9, 22) - 0.55) * 4, 0, 1) * (0.4 + 0.6 * noise(n, 60, 23))
    save("metal", streaks(n, 260, 5, 21), done(grooves, n), np.maximum(worn, scratches(n, 160, 24)))


def skin():
    n = 1024
    etched, e = canvas(n)
    s = 2 * n
    r = np.random.default_rng(31)
    step = s / 32
    for _ in range(46):  # circuits: along the grid, with 45 degree turns
        x, y = r.integers(0, 32, 2) * step
        way = int(r.integers(0, 4)) * 2
        path = [(x, y)]
        for _ in range(int(r.integers(2, 5))):
            a = way * np.pi / 4
            long = int(r.integers(2, 6)) * step
            x, y = x + np.cos(a) * long, y + np.sin(a) * long
            path.append((x, y))
            way += int(r.choice([-1, 1]))
        for ox in (-s, 0, s):
            for oy in (-s, 0, s):
                p = [(a + ox, b + oy) for a, b in path]
                e.line(p, fill=255, width=9, joint="curve")
                for a, b in (p[0], p[-1]):
                    e.ellipse([a - 15, b - 15, a + 15, b + 15], outline=255, width=7)
    c = np.minimum(cells(n, 70, 33), cells(n, 240, 34) * 2.2)
    smudge = np.clip(noise(n, 7, 35) - 0.35, 0, 1) * (0.5 + 0.5 * streaks(n, 90, 12, 36))
    save("skin", done(etched, n), np.maximum(smudge * 0.7, scratches(n, 130, 37)), np.clip(1 - c / 0.022, 0, 1))


def glass():
    n = 1024
    combs, h = canvas(n)
    s = 2 * n
    across, down = 16, 18  # an even number of rows, so that it tiles
    w, t = s / across, s / down
    for j in range(-1, down + 2):
        for i in range(-1, across + 2):
            x, y = (i + 0.5 * (j % 2)) * w, j * t
            p = [(x + np.sin(a) * w * 0.50, y + np.cos(a) * t * 0.60) for a in np.arange(6) * np.pi / 3]
            h.line(p + [p[0]], fill=255, width=7)
    smear = noise(n, 5, 41) * 0.6 + streaks(n, 40, 6, 42) * 0.4
    save("glass", np.clip((smear - 0.35) * 1.8, 0, 1), scratches(n, 90, 43), done(combs, n), quality=86)


def signs():
    """1024 x 512, once around a part. Top half: the carriage; below: girders."""
    w, h = 1024, 512
    out = []
    # Print: ticks, numbers as bars, arrows. No letters: they would need a font.
    p = Image.new("L", (w * 2, h * 2), 0)
    d = ImageDraw.Draw(p)
    for i in range(96):
        x = i * w * 2 / 96
        d.rectangle([x, 20, x + 5, 60 if i % 8 else 110], fill=230)
    for q in range(4):
        x = q * w / 2 + 60
        for i, on in enumerate("110101100111010011"):
            if on == "1":
                d.rectangle([x + i * 12, 190, x + i * 12 + 8, 250], fill=230)
        d.rectangle([x, 290, x + 150, 302], fill=200)
        d.rectangle([x, 316, x + 96, 328], fill=200)
        for i in range(3):
            y = 380 + i * 34
            d.line([(x + 300, y + 34), (x + 330, y), (x + 360, y + 34)], fill=230, width=11, joint="curve")
    for i in range(33):
        x = i * w * 2 / 32
        d.rectangle([x, 540, x + 6, 590 if i % 4 else 640], fill=230)
    out.append(p)
    s = Image.new("L", (w * 2, h * 2), 0)
    d = ImageDraw.Draw(s)
    k = w * 2 / 32
    for i in range(-10, 34, 2):
        d.polygon([(i * k, 1000), (i * k + k, 1000), (i * k + k + 150, 850), (i * k + 150, 850)], fill=255)
        for wrap in (-w * 2, w * 2):
            d.polygon([(i * k + wrap, 1000), (i * k + k + wrap, 1000), (i * k + k + 150 + wrap, 850), (i * k + 150 + wrap, 850)], fill=255)
    out.append(s)
    g = Image.new("L", (w * 2, h * 2), 0)
    d = ImageDraw.Draw(g)
    for i in range(16):
        x = i * w * 2 / 16 + 22
        d.rounded_rectangle([x, 720, x + 84, 744], 12, fill=255)
    out.append(g)
    save("signs", *(np.asarray(i.resize((w, h), Image.LANCZOS), np.float32) / 255 for i in out))


def dark_sky():
    """A KTX2 cube map, six faces of RGBA8. Without one the loader draws a
    default sky of 1024 x 1024, which takes longer than all the rest."""
    size = 4
    faces = bytes([0, 0, 0, 255]) * (size * size) * 6
    # The data format descriptor: linear RGBA, 8 bits a channel.
    block = struct.pack("<IHHBBBBIII", 0, 2, 24 + 16 * 4, 1, 1, 1, 0, 0, 4, 0)
    for i, channel in enumerate((0, 1, 2, 15)):
        block += struct.pack("<HBBIII", i * 8, 7, channel, 0, 0, 255)
    dfd = struct.pack("<I", len(block) + 4) + block
    dfd_at = 80 + 24
    data_at = (dfd_at + len(dfd) + 15) // 16 * 16
    out = b"\xabKTX 20\xbb\r\n\x1a\n"
    out += struct.pack("<9I", 37, 1, size, size, 0, 0, 6, 1, 0)  # 37: R8G8B8A8_UNORM
    out += struct.pack("<4I2Q", dfd_at, len(dfd), 0, 0, 0, 0)
    out += struct.pack("<3Q", data_at, len(faces), len(faces))
    out += dfd
    out += bytes(data_at - len(out)) + faces
    with open(os.path.join(OUT, "..", "00000000-0000-4000-8000-0000000000ff.ktx2"), "wb") as f:
        f.write(out)


if __name__ == "__main__":
    dark_sky()
    floor()
    metal()
    skin()
    glass()
    signs()
