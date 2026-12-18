# SPDX-License-Identifier: MIT
# Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
"""Pictures for the Muppi menu: the background, sprites and the small tiles the menu
swaps at run time. Everything here is drawn from scratch (shapes and colours chosen
for Muppi). Letters use the Misaki font (門真なむ; free to use, change and share).

The whole screen is drawn as an RGB picture, cut into 8x8 tiles, and every tile is
given one of eight 4-colour palettes. Each palette is ordered light -> dark, so the
same tile data also reads right on a DMG with BGP = $E4.
"""
import os
import re

HERE = os.path.dirname(os.path.abspath(__file__))
MISAKI_H = os.path.join(HERE, '..', '..', 'plugins', 'muppi', 'misaki_font.h')

W, H = 160, 144


def load_misaki():
    src = open(MISAKI_H, encoding='utf-8').read()
    codes_txt = src[src.index('misaki_code[MISAKI_COUNT]'):src.index('misaki_glyph[MISAKI_COUNT]')]
    codes = [int(x, 16) for x in re.findall(r'0x([0-9A-Fa-f]+)', codes_txt.split('{', 1)[1])]
    gl_txt = src[src.index('misaki_glyph[MISAKI_COUNT]'):].split('{', 1)[1]
    rows = [[int(v, 16) for v in re.findall(r'0x([0-9A-Fa-f]+)', g)] for g in re.findall(r'\{([^}]*)\}', gl_txt)]
    return {c: r for c, r in zip(codes, rows)}


GLYPHS = load_misaki()


def full(ch):
    o = ord(ch)
    if ch == ' ':
        return 0x3000
    if 0x21 <= o <= 0x7E:
        return o + 0xFEE0
    return o


def glyph(ch):
    return GLYPHS.get(full(ch))


# ---------------------------------------------------------------- colours
C = dict(
    bg=(214, 238, 228), bg2=(186, 224, 208),
    band=(64, 140, 150), band2=(48, 116, 128),
    edge=(36, 44, 72), white=(255, 252, 240),
    leaf=(96, 190, 96), cheek=(250, 150, 140),
    panel=(255, 250, 236), panel2=(232, 222, 200),
    hl=(255, 232, 140), hl2=(236, 196, 96),
    accent=(240, 112, 88), accent2=(255, 170, 140),
    ink2=(110, 110, 130),
)
C['ink'] = C['edge']

# BG palettes, light -> dark. Index i of a tile means colour i of its palette.
PAL_BG, PAL_HEAD, PAL_PANEL, PAL_HL, PAL_RED, PAL_TICK, PAL_SAVE = range(7)
BG_PALS = [
    [C['bg'], C['bg2'], C['ink2'], C['ink']],          # 0 background, labels
    [C['white'], C['band'], C['band2'], C['edge']],    # 1 header band
    [C['panel'], C['panel2'], C['ink2'], C['ink']],    # 2 list panel, free boxes
    [C['hl'], C['hl2'], C['accent'], C['ink']],        # 3 highlighted row
    [C['white'], C['accent2'], C['accent'], C['edge']],  # 4 badge, used boxes
    [C['white'], C['hl'], C['band'], C['edge']],       # 5 ticker
    [C['panel'], C['bg'], C['accent'], C['edge']],     # 6 save dots
    [C['panel'], C['hl'], C['hl2'], C['edge']],        # 7 selected boxes
]
PAL_SEL = 7
# OBJ palettes (colour 0 is transparent)
OBJ_PALS = [
    [C['white'], C['white'], C['leaf'], C['edge']],    # 0 mascot top (sprout)
    [C['white'], C['white'], C['cheek'], C['edge']],   # 1 mascot bottom (cheeks)
    [C['white'], C['hl'], C['accent'], C['edge']],     # 2 cursor
    [C['white'], C['white'], C['accent'], C['edge']],  # 3 news label
]
DMG_OBP = [0xD0, 0xE0]   # OBP0: 1->0 2->1 3->3 ; OBP1: 1->0 2->2 3->3


def rgb555(c):
    r, g, b = (v >> 3 for v in c)
    return r | g << 5 | b << 10


# ---------------------------------------------------------------- tiny canvas
class Canvas:
    def __init__(self, w, h, fill):
        self.w, self.h = w, h
        self.p = [[fill] * w for _ in range(h)]

    def px(self, x, y, c):
        if 0 <= x < self.w and 0 <= y < self.h:
            self.p[y][x] = c

    def rect(self, x, y, w, h, c):
        for j in range(h):
            for i in range(w):
                self.px(x + i, y + j, c)

    def frame(self, x, y, w, h, edge, fill):
        self.rect(x + 1, y, w - 2, 1, edge); self.rect(x + 1, y + h - 1, w - 2, 1, edge)
        self.rect(x, y + 1, 1, h - 2, edge); self.rect(x + w - 1, y + 1, 1, h - 2, edge)
        self.rect(x + 1, y + 1, w - 2, h - 2, fill)

    def text(self, x, y, s, c, shadow=None):
        for k, ch in enumerate(s):
            g = glyph(ch)
            if not g:
                continue
            for r in range(8):
                for b in range(8):
                    if g[r] >> (7 - b) & 1:
                        if shadow:
                            self.px(x + k * 8 + b + 1, y + r + 1, shadow)
            for r in range(8):
                for b in range(8):
                    if g[r] >> (7 - b) & 1:
                        self.px(x + k * 8 + b, y + r, c)
        return x + 8 * len(s)

    def ptext(self, x, y, s, c, shadow=None):
        """proportional: ASCII letters trimmed to their ink, 1 px apart; space = 4 px"""
        for ch in s:
            if ch == ' ':
                x += 4
                continue
            g = glyph(ch)
            cols = [b for b in range(8) if any(g[r] >> (7 - b) & 1 for r in range(8))]
            a, z = min(cols), max(cols)
            for r in range(8):
                for b in range(a, z + 1):
                    if g[r] >> (7 - b) & 1:
                        if shadow:
                            self.px(x + b - a + 1, y + r + 1, shadow)
                        self.px(x + b - a, y + r, c)
            x += z - a + 2
        return x

    def sprite(self, x, y, rows, pal):
        for j, row in enumerate(rows):
            for i, ch in enumerate(row):
                if ch != '.':
                    self.px(x + i, y + j, pal[ch])


# Muppi: a round puff with a sprout (original), 16x16
MUPPI = [
    "......gg........",
    ".....g..g.......",
    "......gg........",
    ".......k........",
    "....kkkkkkkk....",
    "...kwwwwwwwwk...",
    "..kwwwwwwwwwwk..",
    ".kwwkkwwwwkkwwk.",
    ".kwwkwkwwwkwkwk.",
    ".kwwkkwwwwkkwwk.",
    ".kpwwwwkkwwwwpk.",
    ".kppwwwwwwwwppk.",
    "..kwwwwwwwwwwk..",
    "...kkwwwwwwkk...",
    "....kk.kk.kk....",
    "................"]

# "Muppi" wordmark (hand drawn, 8 rows)
WORD = [
    "#...#.................#",
    "##.##..................",
    "#.#.#.#..#.###..###..##",
    "#.#.#.#..#.#..#.#..#..#",
    "#...#.#..#.#..#.#..#..#",
    "#...#..###.###..###..###",
    "...........#....#......",
    "...........#....#......"]

TEXT = {
    'ja': dict(head='ソフトをえらんでね', blk='ブロック', save='セーブ', news='おしらせ',
               tick_pre='', tick_post='をご利用ありがとうございます', info_b='ブロック', info_s='セーブ',
               empty='ソフトが はいっていません', none='なし'),
    'en': dict(head='SELECT A GAME', blk='BLOCKS', save='SAVE', news='NEWS',
               tick_pre='Thank you for using ', tick_post='!', info_b='BLOCK', info_s='SAVE',
               empty='NO GAMES ON THIS CART', none='NONE'),
}

# layout (tile rows / columns)
LIST_ROW0 = 4          # first game row
LIST_ROWS = 7
TITLE_COL = 4
TITLE_TILES = 12
BADGE_COL = 2
INFO_ROW = 11
INFO_COL = 1
BLK_LABEL_ROW = 13
BOX_ROW = 14
BOX_COL = 2
SAVE_ROW = 15
SAVE_COL = 4
TICK_ROW = 17          # the scrolling text row (row 16 is the band's top, fixed)


def draw_background(lang):
    T = TEXT[lang]
    cv = Canvas(W, H, C['bg'])
    # background: tiny sprouts every third tile
    for ty in (104,):
        for tx in range(48, W, 8):
            if (tx // 8 + ty // 8) % 3 == 0:
                for dx, dy in ((3, 4), (4, 3), (5, 4), (4, 5)):
                    cv.px(tx + dx, ty + dy, C['bg2'])
    # header band, rows 0-1, zigzag edge
    cv.rect(0, 0, W, 16, C['band'])
    for x in range(0, W, 8):
        cv.rect(x, 14, 4, 2, C['band2'])
    cv.rect(0, 16, W, 1, C['edge'])
    head = T['head']
    if lang == 'ja':
        cv.text(24, 4, head, C['white'], C['edge'])
    else:
        cv.ptext(24, 4, head, C['white'], C['edge'])
    # list panel: x 4..155, rows 3..12 (y 24..103)
    cv.rect(0, 24, W, 81, C['edge'])
    cv.rect(1, 25, W - 2, 79, C['panel'])
    # labels
    put = cv.text if lang == 'ja' else cv.ptext
    put(4, BLK_LABEL_ROW * 8 + 1, T['blk'], C['ink'])
    put(4, SAVE_ROW * 8, T['save'], C['ink'])
    # ticker band rows 16-17
    cv.rect(0, 16 * 8, W, 16, C['edge'])
    cv.rect(0, 16 * 8 + 1, W, 1, C['band'])
    return cv


def cut_tiles(cv, pal_of):
    """cut the canvas into 8x8 tiles; pal_of(col,row) gives the preferred palette.
    returns (tiles list of 16-byte 2bpp, map[18][20], attr[18][20])"""
    tiles, index = [], {}
    tmap = [[0] * 20 for _ in range(18)]
    attr = [[0] * 20 for _ in range(18)]
    for r in range(18):
        for c in range(20):
            cols = set(cv.p[r * 8 + y][c * 8 + x] for y in range(8) for x in range(8))
            want = pal_of(c, r)
            order = [want] + [i for i in range(8) if i != want]
            pal = next((i for i in order if cols <= set(BG_PALS[i])), None)
            if pal is None:
                raise ValueError('tile %d,%d has colours %s' % (c, r, cols))
            data = tile_bytes(cv, c * 8, r * 8, BG_PALS[pal])
            if data not in index:
                index[data] = len(tiles)
                tiles.append(data)
            tmap[r][c] = index[data]
            attr[r][c] = pal
    return tiles, tmap, attr


def tile_bytes(cv, x0, y0, pal):
    out = bytearray()
    for y in range(8):
        lo = hi = 0
        for x in range(8):
            i = pal.index(cv.p[y0 + y][x0 + x])
            lo |= (i & 1) << (7 - x)
            hi |= (i >> 1 & 1) << (7 - x)
        out += bytes((lo, hi))
    return bytes(out)


def glyph_tile(ch, fg=3, bg=0, proportional=False):
    g = glyph(ch) if ch != ' ' else [0] * 8
    out = bytearray()
    for y in range(8):
        row = g[y]
        lo = hi = 0
        for x in range(8):
            i = fg if row >> (7 - x) & 1 else bg
            lo |= (i & 1) << (7 - x)
            hi |= (i >> 1 & 1) << (7 - x)
        out += bytes((lo, hi))
    return bytes(out)


def pic_tiles(rows, pal_chars):
    """rows: list of strings (multiple of 8 wide/high), pal_chars: char -> index"""
    out = []
    h, w = len(rows), len(rows[0])
    for ty in range(0, h, 8):
        for tx in range(0, w, 8):
            t = bytearray()
            for y in range(8):
                lo = hi = 0
                for x in range(8):
                    i = pal_chars.get(rows[ty + y][tx + x], 0)
                    lo |= (i & 1) << (7 - x)
                    hi |= (i >> 1 & 1) << (7 - x)
                t += bytes((lo, hi))
            out.append(bytes(t))
    return out


def canvas_tiles(cv, x0, y0, wt, ht, pal):
    return [tile_bytes(cv, x0 + c * 8, y0 + r * 8, pal) for r in range(ht) for c in range(wt)]
