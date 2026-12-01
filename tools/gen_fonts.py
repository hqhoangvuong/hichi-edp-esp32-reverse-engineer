#!/usr/bin/env python3
"""Generate 1-bit bitmap fonts for prototype/components/hichi_gfx.

Rasterizes Noto Sans (SIL Open Font License 1.1) with FreeType's monochrome
hinted renderer through Pillow, crops each glyph to its ink box and writes C
sources in the hichi_font_t format. Output depends on the font file and the
Pillow/FreeType versions, which are recorded in every generated file.

    python3 -m venv .venv && .venv/bin/pip install -r tools/requirements-fonts.txt
    .venv/bin/python tools/gen_fonts.py --font-dir /usr/share/fonts/noto

Use the hinted NotoSans-Regular.ttf and NotoSans-Bold.ttf of the NotoSans-v2.015
release (SHA-256 recorded in every generated file). Pillow's Raqm layout must be
available (it needs FriBiDi), or existing fonts change by a pixel here and there.
"""
import argparse
import hashlib
import sys
import unicodedata
from pathlib import Path

from fontTools.ttLib import TTFont
from PIL import Image, ImageDraw, ImageFont, __version__ as PIL_VERSION, features

OUT = Path(__file__).resolve().parent.parent / 'prototype' / 'components' / 'hichi_gfx' / 'fonts'

TONES = ['', '̀', '́', '̃', '̉', '̣']
VI_VOWELS = 'aăâeêioôơuưy'
SYMBOLS = '°…–—‘’“”•·×'


def vietnamese_letters():
    letters = set('đĐ')
    for vowel in VI_VOWELS + VI_VOWELS.upper():
        for tone in TONES:
            letters.add(unicodedata.normalize('NFC', vowel + tone))
    return letters


CHARSETS = {
    'vi': set(chr(c) for c in range(0x20, 0x7f)) | vietnamese_letters() | set(SYMBOLS),
    'digits': set('0123456789 +-.,:/%°CF?') | {'−'},
}

# name, font file, pixel size, charset
FONTS = [
    ('sans_14', 'NotoSans-Regular.ttf', 14, 'vi'),
    ('sans_20', 'NotoSans-Regular.ttf', 20, 'vi'),
    ('sans_bold_28', 'NotoSans-Bold.ttf', 28, 'vi'),
    ('sans_bold_digits_72', 'NotoSans-Bold.ttf', 72, 'digits'),
    # Station layout (prototype/components/hichi_station).
    ('sans_12', 'NotoSans-Regular.ttf', 12, 'vi'),
    ('sans_bold_9', 'NotoSans-Bold.ttf', 9, 'vi'),
    ('sans_bold_12', 'NotoSans-Bold.ttf', 12, 'vi'),
    ('sans_bold_16', 'NotoSans-Bold.ttf', 16, 'vi'),
    ('sans_bold_20', 'NotoSans-Bold.ttf', 20, 'vi'),
    ('sans_bold_digits_38', 'NotoSans-Bold.ttf', 38, 'digits'),
]


def compositions(chars):
    """(base, mark) -> composed for every way of reaching a glyph in chars.

    Covers canonical and non-canonical mark order, e.g. both e+U+0323+U+0302
    and e+U+0302+U+0323 reach U+1EC7.
    """
    pairs = {}
    for composed in chars:
        nfd = unicodedata.normalize('NFD', composed)
        base, marks = nfd[0], nfd[1:]
        if len(nfd) < 2 or not all(unicodedata.combining(m) for m in marks):
            continue
        for i, mark in enumerate(marks):
            rest = unicodedata.normalize('NFC', base + marks[:i] + marks[i + 1:])
            if len(rest) == 1 and rest in chars:
                pairs[(ord(rest), ord(mark))] = ord(composed)
    return dict(sorted(pairs.items()))


def render_glyph(font, ch, size):
    canvas = size * 4
    origin = (size, size * 3)
    image = Image.new('L', (canvas, canvas), 0)
    draw = ImageDraw.Draw(image)
    draw.fontmode = '1'  # FreeType monochrome hinting, no anti-aliasing
    draw.text(origin, ch, font=font, fill=255, anchor='ls')
    advance = round(font.getlength(ch))
    box = image.getbbox()
    if box is None:
        return {'width': 0, 'height': 0, 'left': 0, 'top': 0, 'advance': advance, 'rows': []}
    x0, y0, x1, y1 = box
    if x0 == 0 or y0 == 0 or x1 == canvas or y1 == canvas:
        raise SystemExit(f'glyph {ch!r} at {size}px touches the render canvas edge')
    rows = []
    for y in range(y0, y1):
        bits = bytearray((x1 - x0 + 7) // 8)
        for x in range(x0, x1):
            if image.getpixel((x, y)) >= 128:
                bits[(x - x0) >> 3] |= 0x80 >> ((x - x0) & 7)
        rows.append(bytes(bits))
    return {'width': x1 - x0, 'height': y1 - y0, 'left': x0 - origin[0],
            'top': y0 - origin[1], 'advance': advance, 'rows': rows}


def check_range(name, value, lo, hi):
    if not lo <= value <= hi:
        raise SystemExit(f'{name}={value} out of range for the C struct')


def generate(name, font_path, size, charset_name):
    ttf = TTFont(font_path)
    cmap = ttf.getBestCmap()
    names = ttf['name']
    copyright_text = names.getDebugName(0)
    version = names.getDebugName(5)
    license_text = names.getDebugName(13).split('. ')[0].rstrip('.')
    chars = CHARSETS[charset_name]
    missing = sorted(c for c in chars if ord(c) not in cmap)
    if missing:
        raise SystemExit(f'{font_path.name} lacks {missing}')
    font = ImageFont.truetype(str(font_path), size)
    ascent, descent = font.getmetrics()
    glyphs = []
    bitmap = bytearray()
    for ch in sorted(chars, key=ord):
        g = render_glyph(font, ch, size)
        for field, lo, hi in (('width', 0, 255), ('height', 0, 255), ('advance', 0, 255),
                              ('left', -128, 127), ('top', -128, 127)):
            check_range(f'{ch!r}.{field}', g[field], lo, hi)
        glyphs.append((ord(ch), len(bitmap), g))
        for row in g['rows']:
            bitmap += row
    pairs = compositions(chars)
    sha = hashlib.sha256(font_path.read_bytes()).hexdigest()
    lines = [
        f'// Generated by tools/gen_fonts.py. Do not edit.',
        f'// Source: {font_path.name}, {version}',
        f'// Font SHA-256: {sha}',
        f'// {copyright_text}',
        f'// {license_text}. See OFL.txt in this directory.',
        f'// Rasterized at {size} px with Pillow {PIL_VERSION}, '
        f'FreeType {features.version("freetype2")}, monochrome hinting.',
        f'// Charset "{charset_name}": {len(glyphs)} glyphs, {len(pairs)} compositions, '
        f'{len(bitmap)} bitmap bytes.',
        '',
        '#include "hichi_fonts.h"',
        '',
        f'static const uint8_t bitmap[{max(len(bitmap), 1)}] = {{',
    ]
    for i in range(0, len(bitmap), 16):
        lines.append('    ' + ' '.join(f'0x{b:02x},' for b in bitmap[i:i + 16]))
    if not bitmap:
        lines.append('    0x00,')
    lines += ['};', '', f'static const hichi_glyph_t glyphs[{len(glyphs)}] = {{']
    for cp, offset, g in glyphs:
        label = unicodedata.name(chr(cp), f'U+{cp:04X}')
        lines.append(f"    {{0x{cp:04x}, {offset}, {g['width']}, {g['height']}, {g['advance']}, "
                     f"{g['left']}, {g['top']}}},  // {label}")
    lines += ['};', '']
    if pairs:
        lines.append(f'static const hichi_font_compose_t compose[{len(pairs)}] = {{')
        for (base, mark), composed in pairs.items():
            lines.append(f'    {{0x{base:04x}, 0x{mark:04x}, 0x{composed:04x}}},')
        lines += ['};', '']
    lines += [
        f'const hichi_font_t hichi_font_{name} = {{',
        f'    .name = "{name}",',
        f'    .size_px = {size},',
        f'    .line_height = {ascent + descent},',
        f'    .ascent = {ascent},',
        f'    .descent = {descent},',
        '    .bitmap = bitmap,',
        '    .glyphs = glyphs,',
        f'    .glyph_count = {len(glyphs)},',
        f'    .compose = {"compose" if pairs else "NULL"},',
        f'    .compose_count = {len(pairs)},',
        "    .fallback = '?',",
        '};',
        '',
    ]
    return '\n'.join(lines), len(bitmap), len(glyphs)


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--font-dir', type=Path, default=Path('/usr/share/fonts/noto'))
    parser.add_argument('--out', type=Path, default=OUT)
    args = parser.parse_args()
    # The committed fonts were rasterized with Pillow's Raqm layout, which
    # changes some advances and glyph offsets by a pixel. Pillow's wheels load
    # Raqm only when FriBiDi (libfribidi.so.0 / fribidi-0.dll) can be found.
    if not features.check('raqm'):
        raise SystemExit('Pillow has no Raqm layout: make FriBiDi loadable '
                         '(e.g. LD_LIBRARY_PATH=<dir with libfribidi.so.0>)')
    args.out.mkdir(parents=True, exist_ok=True)
    header = [
        '#pragma once',
        '',
        '// Generated by tools/gen_fonts.py. Noto Sans, SIL Open Font License 1.1.',
        '',
        '#include "hichi_font.h"',
        '',
    ]
    for name, file_name, size, charset in FONTS:
        source, size_bytes, count = generate(name, args.font_dir / file_name, size, charset)
        (args.out / f'font_{name}.c').write_text(source, encoding='utf-8')
        header.append(f'extern const hichi_font_t hichi_font_{name};  '
                      f'// {size} px, {count} glyphs, {size_bytes} B')
        print(f'font_{name}.c: {count} glyphs, {size_bytes} bitmap bytes')
    header.append('')
    (args.out / 'hichi_fonts.h').write_text('\n'.join(header), encoding='utf-8')
    return 0


if __name__ == '__main__':
    sys.exit(main())
