#!/usr/bin/env python3
"""Generate a crisp 128x48 RGBA PNG Homebrew Channel icon for Pac-Math.

Uses only the Python standard library (struct + zlib).
"""
import math
import struct
import sys
import zlib

W = 128
H = 48

# Minimal 5x7 uppercase bitmap font for "PAC-MATH"
FONT_5X7 = {
    'P': [
        "11110",
        "10001",
        "10001",
        "11110",
        "10000",
        "10000",
        "10000",
    ],
    'A': [
        "01110",
        "10001",
        "10001",
        "11111",
        "10001",
        "10001",
        "10001",
    ],
    'C': [
        "01110",
        "10001",
        "10000",
        "10000",
        "10000",
        "10001",
        "01110",
    ],
    '-': [
        "00000",
        "00000",
        "00000",
        "11111",
        "00000",
        "00000",
        "00000",
    ],
    'M': [
        "10001",
        "11011",
        "10101",
        "10101",
        "10001",
        "10001",
        "10001",
    ],
    'T': [
        "11111",
        "00100",
        "00100",
        "00100",
        "00100",
        "00100",
        "00100",
    ],
    'H': [
        "10001",
        "10001",
        "10001",
        "11111",
        "10001",
        "10001",
        "10001",
    ],
    'x': [
        "00000",
        "10001",
        "01010",
        "00100",
        "01010",
        "10001",
        "00000",
    ],
}


def set_px(buf, x, y, color):
    if 0 <= x < W and 0 <= y < H:
        idx = (y * W + x) * 4
        buf[idx:idx + 4] = bytes(color)


def draw_rect(buf, x0, y0, x1, y1, color):
    for y in range(y0, y1):
        for x in range(x0, x1):
            set_px(buf, x, y, color)


def draw_pacman(buf, cx, cy, r, color):
    for y in range(cy - r, cy + r + 1):
        for x in range(cx - r, cx + r + 1):
            dx = x - cx
            dy = y - cy
            if dx * dx + dy * dy <= r * r:
                # Mouth opening to the right (~35 deg each side)
                if dx > 0 and abs(dy) * 10 < dx * 7:
                    continue
                set_px(buf, x, y, color)


def draw_ghost(buf, cx, cy, color):
    # Classic 12x13 silhouette
    for dy in range(-6, 7):
        for dx in range(-6, 6):
            x = cx + dx
            y = cy + dy
            if dy < 0:
                if dx * dx + dy * dy <= 34:
                    set_px(buf, x, y, color)
            elif dy < 4:
                set_px(buf, x, y, color)
            else:
                # Wavy bottom skirt
                wave = (dx + 6) % 4
                if dy == 4 and wave != 1:
                    set_px(buf, x, y, color)
                elif dy == 5 and wave in (0, 3):
                    set_px(buf, x, y, color)
    # Eyes (white sclera + blue pupils)
    for ex in (-2, 2):
        for dy in (-2, -1, 0):
            for dx in (-1, 0):
                set_px(buf, cx + ex + dx, cy + dy, (255, 255, 255, 255))
        set_px(buf, cx + ex, cy - 1, (33, 33, 255, 255))
        set_px(buf, cx + ex, cy, (33, 33, 255, 255))


def draw_text(buf, text, x0, y0, scale, color):
    cx = x0
    for ch in text:
        glyph = FONT_5X7.get(ch)
        if glyph:
            for r, row in enumerate(glyph):
                for c, bit in enumerate(row):
                    if bit == '1':
                        draw_rect(buf, cx + c * scale, y0 + r * scale,
                                  cx + (c + 1) * scale, y0 + (r + 1) * scale, color)
        cx += 6 * scale


def write_png(path, buf):
    def chunk(ctype, data):
        c = ctype + data
        return struct.pack(">I", len(data)) + c + struct.pack(">I", zlib.crc32(c) & 0xFFFFFFFF)

    raw = bytearray()
    for y in range(H):
        raw.append(0)  # filter type 0 (None)
        raw.extend(buf[y * W * 4:(y + 1) * W * 4])

    ihdr = struct.pack(">IIBBBBB", W, H, 8, 6, 0, 0, 0)
    png = b"\x89PNG\r\n\x1a\n"
    png += chunk(b"IHDR", ihdr)
    png += chunk(b"IDAT", zlib.compress(bytes(raw), 9))
    png += chunk(b"IEND", b"")

    with open(path, "wb") as f:
        f.write(png)


def main():
    out = sys.argv[1] if len(sys.argv) > 1 else "apps/pacman_math/icon.png"
    buf = bytearray(W * H * 4)

    # Arcade black background
    draw_rect(buf, 0, 0, W, H, (0, 0, 12, 255))

    # Double neon-blue arcade border
    blue = (33, 33, 222, 255)
    bright_blue = (66, 96, 255, 255)
    draw_rect(buf, 1, 1, W - 1, 3, blue)
    draw_rect(buf, 1, H - 3, W - 1, H - 1, blue)
    draw_rect(buf, 1, 1, 3, H - 1, blue)
    draw_rect(buf, W - 3, 1, W - 1, H - 1, blue)

    draw_rect(buf, 4, 4, W - 4, 5, bright_blue)
    draw_rect(buf, 4, H - 5, W - 4, H - 4, bright_blue)
    draw_rect(buf, 4, 4, 5, H - 4, bright_blue)
    draw_rect(buf, W - 5, 4, W - 4, H - 4, bright_blue)

    # Title "PAC-MATH" at top center
    # 8 chars * 6 * 2 - 2 = 94px wide -> x0 = 17
    draw_text(buf, "PAC-MATH", 18, 9, 2, (255, 220, 0, 255))

    # Subtle pellets in the bottom lane
    peach = (255, 184, 151, 255)
    for px in range(36, 62, 7):
        draw_rect(buf, px, 33, px + 2, 35, peach)

    # Pac-Man on bottom-left
    draw_pacman(buf, 22, 34, 7, (255, 255, 0, 255))

    # Multiplication x badge in middle
    draw_text(buf, "x", 59, 26, 2, (0, 255, 128, 255))

    # Three classic ghosts on bottom-right
    draw_ghost(buf, 82, 34, (255, 0, 0, 255))     # Blinky
    draw_ghost(buf, 97, 34, (255, 184, 255, 255)) # Pinky
    draw_ghost(buf, 112, 34, (0, 255, 255, 255))  # Inky

    # Unused math import guard check (keeps script crisp)
    _ = math.pi

    write_png(out, buf)
    print(f"Generated {out} ({W}x{H})")


if __name__ == "__main__":
    main()
