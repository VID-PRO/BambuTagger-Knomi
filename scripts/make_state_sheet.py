#!/usr/bin/env python3
"""Builds docs/screenshots/preview-states.png from the per-state captures made by web/scripts/shots.mjs.

Usage: python scripts/make_state_sheet.py <outDir>   (outDir = folder with states/manifest.json)
"""
from __future__ import annotations

import json
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parent.parent


def main() -> None:
    out_dir = Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / "docs" / "screenshots"
    states_dir = out_dir / "states"
    manifest = json.loads((states_dir / "manifest.json").read_text(encoding="utf-8"))
    tiles = [Image.open(states_dir / item["file"]).convert("RGBA") for item in manifest]
    cols = 4
    rows = (len(tiles) + cols - 1) // cols
    tw, th = tiles[0].size
    scale = 300 / tw
    w = int(tw * scale)
    h = int(th * scale)
    pad = 26
    label_h = 34
    sheet_w = cols * w + (cols + 1) * pad
    sheet_h = rows * (h + label_h) + (rows + 1) * pad
    sheet = Image.new("RGBA", (sheet_w, sheet_h), (16, 16, 16, 255))
    draw = ImageDraw.Draw(sheet)
    font_path = ROOT / "assets" / "fonts" / "Poppins-SemiBold.ttf"
    try:
        font = ImageFont.truetype(str(font_path), 19)
    except Exception:
        font = ImageFont.load_default()
    for i, (item, tile) in enumerate(zip(manifest, tiles)):
        r, c = divmod(i, cols)
        x = pad + c * (w + pad)
        y = pad + r * (h + label_h + pad)
        tile = tile.resize((w, h), Image.LANCZOS)
        sheet.alpha_composite(tile, (x, y))
        label = item["label"]
        bbox = draw.textbbox((0, 0), label, font=font)
        lw = bbox[2] - bbox[0]
        color = (43, 209, 167) if label.startswith("Live") else (225, 235, 231)
        draw.text((x + (w - lw) / 2, y + h + 8), label, font=font, fill=color)
    out = out_dir / "preview-states.png"
    sheet.convert("RGB").save(out, optimize=True)
    print("wrote", out, sheet.size)


if __name__ == "__main__":
    main()
