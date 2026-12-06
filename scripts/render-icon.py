#!/usr/bin/env python3
"""Draw the AROS ImageOptim program icon (our own artwork): a photograph with four
arrows pressing in from the corners, "the same picture, smaller". Drawn at 512 px
and reduced, so the 64 px Workbench icon stays clean. Host-only: needs Pillow.

    python3 scripts/render-icon.py      # writes assets/runtime/imageoptim-{48,64,128}.png
"""
from pathlib import Path
from PIL import Image, ImageDraw, ImageFilter

R = Path(__file__).resolve().parents[1]
N = 512


def lerp(a, b, t):
    return tuple(int(a[i] + (b[i] - a[i]) * t) for i in range(len(a)))


def draw():
    img = Image.new("RGBA", (N, N), (0, 0, 0, 0))
    # photograph: white frame with a soft shadow
    x0, y0, x1, y1 = 118, 118, 394, 394
    shadow = Image.new("RGBA", (N, N), (0, 0, 0, 0))
    ImageDraw.Draw(shadow).rounded_rectangle((x0 + 8, y0 + 12, x1 + 8, y1 + 12), 26, fill=(0, 0, 0, 110))
    img.alpha_composite(shadow.filter(ImageFilter.GaussianBlur(10)))
    d = ImageDraw.Draw(img)
    d.rounded_rectangle((x0, y0, x1, y1), 26, fill=(250, 250, 247, 255), outline=(120, 120, 120, 255), width=4)
    # the picture: sky, sun, two hills
    px0, py0, px1, py1 = x0 + 22, y0 + 22, x1 - 22, y1 - 22
    pic = Image.new("RGBA", (px1 - px0, py1 - py0))
    pd = ImageDraw.Draw(pic)
    w, h = pic.size
    for y in range(h):
        pd.line((0, y, w, y), fill=lerp((52, 118, 210, 255), (170, 214, 245, 255), y / h))
    pd.ellipse((w * 0.60, h * 0.14, w * 0.84, h * 0.38), fill=(255, 205, 60, 255))
    pd.polygon([(0, h), (0, h * 0.62), (w * 0.30, h * 0.40), (w * 0.62, h * 0.70), (w * 0.62, h)], fill=(46, 140, 86, 255))
    pd.polygon([(w * 0.35, h), (w * 0.72, h * 0.52), (w, h * 0.74), (w, h)], fill=(30, 108, 70, 255))
    mask = Image.new("L", pic.size, 0)
    ImageDraw.Draw(mask).rounded_rectangle((0, 0, w - 1, h - 1), 12, fill=255)
    img.paste(pic, (px0, py0), mask)
    # four arrows from the corners towards the picture
    col, edge = (235, 96, 40, 255), (150, 50, 15, 255)
    for sx, sy in ((1, 1), (-1, 1), (1, -1), (-1, -1)):
        cx = N / 2 - sx * 205
        cy = N / 2 - sy * 205
        tip = (N / 2 - sx * 128, N / 2 - sy * 128)       # just outside the frame
        u = (sx * 0.7071, sy * 0.7071)                  # direction of travel
        v = (-u[1], u[0])
        head, half, shaft = 62, 54, 20
        base = (tip[0] - u[0] * head, tip[1] - u[1] * head)
        tail = (cx - u[0] * 6, cy - u[1] * 6)
        pts = [tip,
               (base[0] + v[0] * half, base[1] + v[1] * half),
               (base[0] + v[0] * shaft, base[1] + v[1] * shaft),
               (tail[0] + v[0] * shaft, tail[1] + v[1] * shaft),
               (tail[0] - v[0] * shaft, tail[1] - v[1] * shaft),
               (base[0] - v[0] * shaft, base[1] - v[1] * shaft),
               (base[0] - v[0] * half, base[1] - v[1] * half)]
        d.polygon(pts, fill=col, outline=edge, width=5)
    return img


def main():
    big = draw()
    out = R / "assets/runtime"
    out.mkdir(parents=True, exist_ok=True)
    big.save(R / "assets/source/imageoptim-512.png", optimize=True)
    for size in (48, 64, 128):
        small = big.resize((size, size), Image.Resampling.LANCZOS)
        a = small.getchannel("A").point(lambda v: 0 if v <= 8 else v)
        small.putalpha(a)
        small.save(out / f"imageoptim-{size}.png", optimize=True)
        print(out / f"imageoptim-{size}.png")


if __name__ == "__main__":
    main()
