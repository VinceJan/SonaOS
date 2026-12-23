#!/usr/bin/env python3
"""Build the demo app folders for Shelf.

Each app is a directory with app.json + icon.png, which is exactly what the
launcher scans on the card. Icons use the Matte Ceramic Tonal Squircle style
from the Tactile Acoustic Material design system (solid Acoustic Terracotta for
the hero Music app, harmonized ceramic tonal tiles with crisp 1 px borders and
filled Material Symbols glyphs for companion and demo apps; zero vertical
gradients to avoid RGB565 banding).
"""
import colorsys
import json
import os
import sys

from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
FONT = os.path.join(HERE, "..", "assets", "icons-src", "MaterialSymbolsOutlined.ttf")
CP = os.path.join(HERE, "..", "assets", "icons-src", "MaterialSymbolsOutlined.codepoints")

# (app_id, name, glyph, bg_hex, fg_hex, rim_hex_or_None, app_accent_hex, order)
# For demo apps (9..21), bg/fg are derived from the seed hue into Matte Ceramic
# Tonal pairs (L~=91%, S~=35% background; L~=34%, S~=55% foreground) when
# bg_hex is None.
APPS = [
    ("music",      "音乐",     "music_note",     "#C84B31", "#FFFFFF", "#B03E26", "#C84B31", 1),
    ("photos",     "图库",     "photo_library",  "#FBE6EA", "#B8324E", None,      "#B8324E", 2),
    ("video",      "视频",     "video_library",  "#F9E8E1", "#B54A26", None,      "#B54A26", 3),
    ("clock",      "时钟",     "schedule",       "#DFF0EC", "#1F685D", None,      "#1F685D", 4),
    ("settings",   "设置",     "settings",       "#E5EAEF", "#3B4859", None,      "#3B4859", 5),
    ("files",      "文件",     "folder",         "#F8ECD6", "#9E6312", None,      "#9E6312", 6),
    ("calculator", "计算器",   "calculate",      "#EAE6F5", "#5B4894", None,      "#5B4894", 7),
    ("notes",      "记事",     "edit_note",      "#F7EEDB", "#8F5E1B", None,      "#8F5E1B", 8),
    ("weather",    "天气",     "wb_sunny",       None,      None,      None,      "#39A0C8", 9),
    ("calendar",   "日历",     "calendar_today", None,      None,      None,      "#D95F8A", 10),
    ("recorder",   "录音机",   "mic",            None,      None,      None,      "#C0564F", 11),
    ("books",      "电子书",   "menu_book",      None,      None,      None,      "#6BA84C", 12),
    ("games",      "游戏",     "sports_esports", None,      None,      None,      "#7D5BE0", 13),
    ("radio",      "收音机",   "radio",          None,      None,      None,      "#E0783C", 14),
    ("podcast",    "播客",     "podcasts",       None,      None,      None,      "#A35BD6", 15),
    ("store",      "应用商店", "storefront",     None,      None,      None,      "#4E9A6A", 16),
    ("browser",    "浏览器",   "public",         None,      None,      None,      "#3C86C9", 17),
    ("maps",       "地图",     "map",            None,      None,      None,      "#2E9E8F", 18),
    ("health",     "健康",     "favorite",       None,      None,      None,      "#E05A7A", 19),
    ("downloads",  "下载",     "download",       None,      None,      None,      "#5C7C99", 20),
    ("timer",      "计时器",   "timer",          None,      None,      None,      "#B85C3C", 21),
]

ICON = 80
SCALE = 4


def hex_rgb(value):
    value = value.lstrip("#")
    return tuple(int(value[i:i + 2], 16) for i in (0, 2, 4))


def rgb_hex(rgb):
    return "#{:02X}{:02X}{:02X}".format(*rgb)


def darken(rgb, amount):
    r, g, b = [c / 255.0 for c in rgb]
    h, l, s = colorsys.rgb_to_hls(r, g, b)
    l = max(0.0, l - amount)
    return tuple(int(round(c * 255)) for c in colorsys.hls_to_rgb(h, l, s))


def ceramic_pair_from_seed(seed_hex):
    r, g, b = [c / 255.0 for c in hex_rgb(seed_hex)]
    h, _, _ = colorsys.rgb_to_hls(r, g, b)
    bg = tuple(int(round(c * 255)) for c in colorsys.hls_to_rgb(h, 0.91, 0.35))
    fg = tuple(int(round(c * 255)) for c in colorsys.hls_to_rgb(h, 0.34, 0.55))
    rim = darken(bg, 0.08)
    return bg, fg, rim


def make_icon(bg_rgb, fg_rgb, rim_rgb, glyph_codepoint):
    size = ICON * SCALE
    radius = int(round(size * 0.22))
    border_w = SCALE  # 1 px crisp border after 4x downsampling

    img = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    draw = ImageDraw.Draw(img)

    # Solid matte ceramic squircle with crisp 1 px subtle rim (zero banding).
    draw.rounded_rectangle(
        [0, 0, size - 1, size - 1],
        radius=radius,
        fill=bg_rgb + (255,),
        outline=rim_rgb + (255,),
        width=border_w,
    )

    glyph = ImageFont.truetype(FONT, int(round(size * 0.52)))
    # Material Symbols axes: FILL, GRAD, opsz, wght.
    glyph.set_variation_by_axes([1.0, 0.0, 48.0, 500.0])
    left, top_, right, bottom_ = draw.textbbox((0, 0), glyph_codepoint, font=glyph)
    w, h = right - left, bottom_ - top_
    draw.text(
        ((size - w) / 2.0 - left, (size - h) / 2.0 - top_),
        glyph_codepoint,
        font=glyph,
        fill=fg_rgb + (255,),
    )

    return img.resize((ICON, ICON), Image.LANCZOS)


def main():
    out = sys.argv[1] if len(sys.argv) > 1 else "apps"
    only = sys.argv[2] if len(sys.argv) > 2 else None
    with open(CP, encoding="utf-8") as f:
        points = {}
        for line in f:
            parts = line.split()
            if len(parts) == 2:
                points[parts[0]] = int(parts[1], 16)
    os.makedirs(out, exist_ok=True)
    for app_id, name, glyph, bg_hex, fg_hex, rim_hex, accent_hex, order in APPS:
        if only and app_id != only:
            continue
        if bg_hex is not None:
            bg_rgb = hex_rgb(bg_hex)
            fg_rgb = hex_rgb(fg_hex)
            rim_rgb = hex_rgb(rim_hex) if rim_hex else darken(bg_rgb, 0.08)
        else:
            bg_rgb, fg_rgb, rim_rgb = ceramic_pair_from_seed(accent_hex)

        folder = os.path.join(out, app_id)
        os.makedirs(folder, exist_ok=True)
        make_icon(bg_rgb, fg_rgb, rim_rgb, chr(points[glyph])).save(
            os.path.join(folder, "icon.png")
        )
        with open(os.path.join(folder, "app.json"), "w", encoding="utf-8") as f:
            json.dump({
                "id": app_id,
                "name": name,
                "exec": app_id,
                "icon": "icon.png",
                "order": order,
                "color": accent_hex if bg_hex else rgb_hex(fg_rgb),
            }, f, ensure_ascii=False, indent=2)
        print("  ", app_id, name)
    print("apps written to", out)


if __name__ == "__main__":
    main()
