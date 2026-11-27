#!/usr/bin/env python3
"""Generate every VOXEL ENGINE brand asset from the traced logo shape.

Run from the engine root:   python3 misc/logo/generate_brand_assets.py

Needs: Pillow, fontTools, and `rsvg-convert` on PATH. Fonts: Poppins Bold and Inter SemiBold
(override with VOXEL_FONT_TITLE / VOXEL_FONT_TAG). Text is converted to vector outlines, so the
generated SVGs do not depend on any installed font.
"""

import json
import os
import re
import subprocess
import sys

from fontTools.pens.svgPathPen import SVGPathPen
from fontTools.pens.transformPen import TransformPen
from fontTools.ttLib import TTFont
from PIL import Image

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
LOGO = os.path.join(ROOT, "misc", "logo")

TITLE_FONT = os.environ.get("VOXEL_FONT_TITLE", "/usr/share/fonts/truetype/google-fonts/Poppins-Bold.ttf")
TAG_FONT = os.environ.get("VOXEL_FONT_TAG", "/usr/share/fonts/opentype/inter/Inter-SemiBold.otf")

NAME = "VOXEL ENGINE"
TAGLINE = "MADE BY ANTISPIRAL"

TILE_FILL = "#f4f4f5"
TILE_STROKE = "#cfcfd2"
GRAY = None  # filled from the shape file
INK = "#1b1b1d"
INK_SOFT = "#6b6b70"

shape = json.load(open(os.path.join(LOGO, "voxel_logo_shape.json")))
GRAY = "#%02x%02x%02x" % ((shape["gray"],) * 3)
_nums = [float(n) for n in re.findall(r"-?\d+\.?\d*", shape["union"])]
SX0, SX1 = min(_nums[0::2]), max(_nums[0::2])
SY0, SY1 = min(_nums[1::2]), max(_nums[1::2])
SW, SH = SX1 - SX0, SY1 - SY0


def write(path, data, mode="w"):
    full = os.path.join(ROOT, path)
    os.makedirs(os.path.dirname(full), exist_ok=True)
    with open(full, mode) as f:
        f.write(data)
    print("wrote", path)


def render(svg, out_png, width=None, height=None):
    cmd = ["rsvg-convert", "-o", out_png]
    if width:
        cmd += ["-w", str(width)]
    if height:
        cmd += ["-h", str(height)]
    subprocess.run(cmd, input=svg.encode(), check=True)


def render_img(svg, size):
    tmp = os.path.join(LOGO, ".tmp_render.png")
    render(svg, tmp, size, size)
    im = Image.open(tmp).convert("RGBA")
    im.load()
    os.remove(tmp)
    return im


# ---------------------------------------------------------------- text outlines
_font_cache = {}


def _font(path):
    if path not in _font_cache:
        f = TTFont(path)
        _font_cache[path] = (f, f.getGlyphSet(), f.getBestCmap(), f["head"].unitsPerEm, f["hmtx"])
    return _font_cache[path]


def text_path(font_path, text, size, tracking=0.0, x=0.0, y=0.0):
    """Return (svg path data, advance width) for `text`, baseline at y. tracking is in em."""
    _, gs, cmap, upm, hmtx = _font(font_path)
    s = size / upm
    pen = SVGPathPen(gs)
    cx = x
    for ch in text:
        name = cmap.get(ord(ch))
        if name is None:
            continue
        gs[name].draw(TransformPen(pen, (s, 0, 0, -s, cx, y)))
        cx += hmtx[name][0] * s + tracking * size
    return pen.getCommands(), cx - x - tracking * size


# ---------------------------------------------------------------- building blocks
def shape_group(box, x, y, union=None, black="#000", extra=""):
    """Place the logo shape so it fits a `box`-sized square whose top-left is (x, y)."""
    union = union or GRAY
    s = box / max(SW, SH)
    tx = x + (box - SW * s) / 2 - SX0 * s
    ty = y + (box - SH * s) / 2 - SY0 * s
    return (
        f'<g transform="translate({tx:.3f} {ty:.3f}) scale({s:.5f})"{extra}>'
        f'<path fill="{union}" d="{shape["union"]}"/><path fill="{black}" d="{shape["black"]}"/></g>'
    )


def silhouette(box, x, y, fill="#fff"):
    s = box / max(SW, SH)
    tx = x + (box - SW * s) / 2 - SX0 * s
    ty = y + (box - SH * s) / 2 - SY0 * s
    return f'<g transform="translate({tx:.3f} {ty:.3f}) scale({s:.5f})"><path fill="{fill}" d="{shape["union"]}"/></g>'


def tile(x=0, y=0, size=128, shape_fraction=0.66):
    """Rounded tile with the logo; drawn in a 128-unit coordinate space scaled to `size`."""
    k = size / 128
    inner = shape_group(128 * shape_fraction, 128 * (1 - shape_fraction) / 2, 128 * (1 - shape_fraction) / 2)
    return (
        f'<g transform="translate({x} {y}) scale({k:.5f})">'
        f'<rect x="2" y="2" width="124" height="124" rx="28" fill="{TILE_FILL}" stroke="{TILE_STROKE}" stroke-width="3"/>'
        f"{inner}</g>"
    )


def svg_doc(w, h, body, vb=None):
    vb = vb or f"0 0 {w} {h}"
    return f'<svg xmlns="http://www.w3.org/2000/svg" width="{w}" height="{h}" viewBox="{vb}">{body}</svg>\n'


# ---------------------------------------------------------------- icons
def icon_svg(size=128):
    return svg_doc(size, size, tile(0, 0, size), f"0 0 {size} {size}")


def foreground_svg(size, fraction=0.5):
    # Android adaptive icon foreground: content kept inside the central safe zone.
    return svg_doc(size, size, shape_group(size * fraction, size * (1 - fraction) / 2, size * (1 - fraction) / 2))


def mono_svg(size, fraction=0.5):
    o = size * (1 - fraction) / 2
    return svg_doc(size, size, silhouette(size * fraction, o, o))


def console_badge(size_total=1024):
    k = size_total / 1024
    d, w = text_path(TITLE_FONT, ">_", 150 * k, 0.0)
    pad = 28 * k
    bw, bh = w + 2 * pad, 150 * k + 2 * pad * 0.9
    bx, by = size_total - bw - 70 * k, size_total - bh - 70 * k
    d, w = text_path(TITLE_FONT, ">_", 150 * k, 0.0, bx + pad, by + bh - pad * 0.9 - 14 * k)
    return (
        f'<rect x="{bx:.1f}" y="{by:.1f}" width="{bw:.1f}" height="{bh:.1f}" rx="{28*k:.1f}" fill="#1b1b1d" stroke="#f4f4f5" stroke-width="{8*k:.1f}"/>'
        f'<path fill="#f4f4f5" d="{d}"/>'
    )


# ---------------------------------------------------------------- wordmark logo
def wordmark(dark_text=True, tile_size=256, title_size=104, tag_size=36):
    ink = INK if dark_text else "#ffffff"
    soft = INK_SOFT if dark_text else "#b4b6c0"
    gap = 56
    tx = tile_size + gap
    d1, w1 = text_path(TITLE_FONT, NAME, title_size, 0.03, tx, tile_size / 2 + title_size * 0.12)
    d2, w2 = text_path(TAG_FONT, TAGLINE, tag_size, 0.34, tx + 4, tile_size / 2 + title_size * 0.12 + tag_size * 1.9)
    width = int(tx + max(w1, w2) + 32)
    height = tile_size
    body = (
        tile(0, 0, tile_size)
        + f'<path fill="{ink}" d="{d1}"/><path fill="{soft}" d="{d2}"/>'
    )
    return svg_doc(width, height, body)


# ---------------------------------------------------------------- editor SVGs
def editor_logo_svg():
    """About-dialog logo: two stacked white lines (187 x 69)."""
    W, H = 187, 69
    # Fit "ENGINE" (the wider line) to the width, then stack.
    size = 40.0
    _, w_engine = text_path(TITLE_FONT, "ENGINE", size, 0.04)
    size = size * (W - 4) / w_engine
    d1, w1 = text_path(TITLE_FONT, "VOXEL", size, 0.04)
    d2, w2 = text_path(TITLE_FONT, "ENGINE", size, 0.04)
    cap = size * 0.70
    gap = size * 0.16
    top = (H - (2 * cap + gap)) / 2
    d1, w1 = text_path(TITLE_FONT, "VOXEL", size, 0.04, (W - w1) / 2, top + cap)
    d2, w2 = text_path(TITLE_FONT, "ENGINE", size, 0.04, (W - w2) / 2, top + 2 * cap + gap)
    return svg_doc(W, H, f'<path fill="#fff" d="{d1}"/><path fill="#fff" d="{d2}"/>')


def title_bar_logo_svg():
    W, H = 100, 24
    mark = shape_group(20, 0, 2, union="#8b8d96", black="#f2f2f5")
    size = 12.5
    d, w = text_path(TITLE_FONT, NAME, size, 0.04, 27, 17.2)
    return svg_doc(W, H, mark + f'<path fill="#e0e0e0" d="{d}"/>')


def dark_bg_mark(size):
    return shape_group(size, 0, 0, union="#8b8d96", black="#f2f2f5")


# ---------------------------------------------------------------- splash
def splash_svg(W=800, H=600):
    """Pure black screen with the engine name glowing in the middle."""
    logo_box = 150
    logo_y = 140
    name_y = logo_y + logo_box + 96
    d1, w1 = text_path(TITLE_FONT, NAME, 60, 0.06)
    d1, w1 = text_path(TITLE_FONT, NAME, 60, 0.06, (W - w1) / 2, name_y)
    d2, w2 = text_path(TAG_FONT, TAGLINE, 18, 0.46)
    d2, w2 = text_path(TAG_FONT, TAGLINE, 18, 0.46, (W - w2) / 2 + 4, name_y + 48)
    tile_x = (W - logo_box) / 2

    body = (
        "<defs>"
        '<filter id="g1" x="-40%" y="-120%" width="180%" height="340%"><feGaussianBlur stdDeviation="22"/></filter>'
        '<filter id="g2" x="-40%" y="-120%" width="180%" height="340%"><feGaussianBlur stdDeviation="9"/></filter>'
        '<filter id="g3" x="-40%" y="-120%" width="180%" height="340%"><feGaussianBlur stdDeviation="3"/></filter>'
        '<filter id="tg" x="-60%" y="-60%" width="220%" height="220%"><feGaussianBlur stdDeviation="20"/></filter>'
        '<radialGradient id="halo" cx="0.5" cy="0.5" r="0.5"><stop offset="0" stop-color="#7fc4ff" stop-opacity="0.16"/><stop offset="1" stop-color="#7fc4ff" stop-opacity="0"/></radialGradient>'
        "</defs>"
        f'<rect width="{W}" height="{H}" fill="#000000"/>'
        f'<ellipse cx="{W/2}" cy="{name_y - 20}" rx="{W*0.46}" ry="{H*0.34}" fill="url(#halo)"/>'
        # logo glow + logo
        f'<g filter="url(#tg)" opacity="0.55">{tile(tile_x, logo_y, logo_box)}</g>'
        + tile(tile_x, logo_y, logo_box)
        # name glow: wide soft halo, tight halo, crisp text
        + f'<path fill="#6fb8ff" opacity="0.85" filter="url(#g1)" d="{d1}"/>'
        f'<path fill="#bfe3ff" opacity="0.9" filter="url(#g2)" d="{d1}"/>'
        f'<path fill="#ffffff" opacity="0.9" filter="url(#g3)" d="{d1}"/>'
        f'<path fill="#ffffff" d="{d1}"/>'
        f'<path fill="#8a8d98" d="{d2}"/>'
    )
    return svg_doc(W, H, body)


# ---------------------------------------------------------------- driver
def main():
    # SVG masters
    icon = icon_svg(128)
    write("misc/logo/icon.svg", icon)
    write("misc/logo/icon_outlined.svg", icon)
    write("icon.svg", icon)
    write("misc/dist/html/logo.svg", icon)
    logo_light = wordmark(True)
    logo_dark = wordmark(False)
    write("misc/logo/logo.svg", logo_light)
    write("misc/logo/logo_outlined.svg", logo_dark)
    write("logo.svg", logo_light)
    write("logo_outlined.svg", logo_dark)

    # PNG masters
    render(icon_svg(256), os.path.join(LOGO, "icon.png"), 256, 256)
    render(icon_svg(256), os.path.join(LOGO, "icon_outlined.png"), 256, 256)
    for name, svg in (("logo", logo_light), ("logo_outlined", logo_dark)):
        w = int(re.search(r'width="(\d+)"', svg).group(1))
        h = int(re.search(r'height="(\d+)"', svg).group(1))
        render(svg, os.path.join(LOGO, name + ".png"), 1024, int(1024 * h / w))
    print("wrote misc/logo/*.png")

    # Engine boot splash + window icon
    render(splash_svg(), os.path.join(ROOT, "main", "splash.png"), 800, 600)
    render(splash_svg(), os.path.join(ROOT, "main", "splash_editor.png"), 800, 600)
    render(icon_svg(128), os.path.join(ROOT, "main", "app_icon.png"), 128, 128)
    print("wrote main/splash.png, main/app_icon.png")

    # Editor icons (these are rendered by the editor itself at runtime)
    write("editor/icons/Godot.svg", svg_doc(16, 16, tile(0, 0, 16), "0 0 16 16"))
    write("editor/icons/DefaultProjectIcon.svg", icon_svg(128))
    write("editor/icons/GodotFile.svg", svg_doc(64, 64, tile(8, 8, 48), "0 0 64 64"))
    write("editor/icons/GodotMonochrome.svg", svg_doc(16, 16, silhouette(14, 1, 1), "0 0 16 16"))
    write("editor/icons/Logo.svg", editor_logo_svg())
    write("editor/icons/TitleBarLogo.svg", title_bar_logo_svg())

    # Windows icons
    sizes = [(16, 16), (32, 32), (48, 48), (64, 64), (128, 128), (256, 256)]
    big = render_img(icon_svg(256), 256)
    big.save(os.path.join(ROOT, "platform/windows/godot.ico"), sizes=sizes)
    console = svg_doc(1024, 1024, tile(0, 0, 1024) + console_badge(1024))
    render_img(console, 256).save(os.path.join(ROOT, "platform/windows/godot_console.ico"), sizes=sizes)
    write("misc/dist/windows/icon_console.svg", console)
    print("wrote platform/windows/*.ico")

    # macOS icons
    mac_big = render_img(icon_svg(1024), 1024)
    mac_big.save(os.path.join(ROOT, "misc/dist/macos_tools.app/Contents/Resources/GodotLG.icns"))
    mac_big.save(os.path.join(ROOT, "misc/dist/macos_template.app/Contents/Resources/icon.icns"))
    print("wrote macOS .icns")

    # Android launcher icons (same pixel sizes as the files being replaced)
    res = os.path.join(ROOT, "platform/android/java/lib/src/main/res")
    for d in sorted(os.listdir(res)):
        if not d.startswith("mipmap") or d.endswith("v26"):
            continue
        for fn in os.listdir(os.path.join(res, d)):
            if not fn.endswith(".webp"):
                continue
            path = os.path.join(res, d, fn)
            size = Image.open(path).size[0]
            if fn == "icon.webp":
                im = render_img(icon_svg(size), size)
            elif fn == "icon_foreground.webp":
                im = render_img(foreground_svg(size), size)
            elif fn == "icon_monochrome.webp":
                im = render_img(mono_svg(size), size)
            elif fn == "icon_background.webp":
                im = Image.new("RGBA", (size, size), TILE_FILL)
            else:
                continue
            im.save(path, "WEBP", lossless=True)
    render_img(foreground_svg(432), 432).save(os.path.join(res, "drawable/splash_icon.webp"), "WEBP", lossless=True)
    print("wrote Android mipmaps")


if __name__ == "__main__":
    sys.exit(main())
