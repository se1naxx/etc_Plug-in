#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
"""Builds the Muppi menu: block 0 (128 KiB) of a GB Memory cartridge.

usage: build_menu.py ja|en OUT.gb

The menu lists the games in the name list (flash $1C000 + $200 * n, n = 1..7),
shows which blocks and save areas each one uses, and starts the chosen one with
the cartridge's switch command (window $0120-$013F: open, then $80 | entry).

The Nintendo logo at $0104-$0133 is NOT in this file (all zero). Muppi copies it from
the cartridge being written (the Game Boy checks it at power-on), so the bytes never
live in this repository.
"""
import sys
import os

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import gfx  # noqa: E402
from gfx import C, BG_PALS, OBJ_PALS  # noqa: E402
from sm83asm import Asm  # noqa: E402
import music  # noqa: E402

PAL_BG, PAL_HEAD, PAL_PANEL, PAL_LIST, PAL_RED, PAL_TICK, PAL_USED, PAL_SEL = range(8)
BG_PALS[:] = [
    [C['bg'], C['bg2'], C['ink2'], C['ink']],
    [C['white'], C['band'], C['band2'], C['edge']],
    [C['panel'], C['panel2'], C['ink2'], C['ink']],
    [C['panel'], C['hl'], C['ink2'], C['ink']],      # 3 list bitmap: idx1 = the bar
    [C['white'], C['accent2'], C['accent'], C['edge']],
    [C['white'], C['hl'], C['band'], C['edge']],
    [C['bg'], C['accent2'], C['accent'], C['edge']],
    [C['bg'], C['hl'], C['hl2'], C['edge']],
]


LIST_ROW0, LIST_COL0, LIST_COLS, INFO_ROW = 4, 1, 17, 12   # badge + 16 name tiles
# list columns: 16 in ids 128..255, the 17th in ids 120..127
COL_IDS = [128 + 8 * j for j in range(16)] + [120]


def pal_of(c, r):
    if r <= 2:
        return PAL_HEAD
    if 3 <= r <= 12:
        return PAL_PANEL
    if r >= 16:
        return PAL_TICK
    return PAL_BG


class Tiles:
    """256 BG tile slots ($8800 addressing): ids 128.. are $8800, 0..127 are $9000.
    The list bitmap takes 128..255 and 120..127 (17 columns x 8 rows, each column
    8 tiles in a row); everything else fills 0..119."""
    def __init__(self):
        self.data = [bytes(16)] * 256
        self.free = list(range(0, 120))
        self.index = {}

    def add(self, t, share=True):
        if share and t in self.index:
            return self.index[t]
        i = self.free.pop(0)
        self.data[i] = t
        if share:
            self.index[t] = i
        return i


def tile_from_rows(rows, pal):
    """rows: 8 strings of palette indices '0'..'3'"""
    out = bytearray()
    for y in range(8):
        lo = hi = 0
        for x in range(8):
            i = int(rows[y][x])
            lo |= (i & 1) << (7 - x)
            hi |= (i >> 1 & 1) << (7 - x)
        out += bytes((lo, hi))
    return bytes(out)


def glyph_rows(ch, fg, bg):
    g = gfx.glyph(ch) if ch != ' ' else [0] * 8
    return [''.join(str(fg if g[y] >> (7 - x) & 1 else bg) for x in range(8)) for y in range(8)]


def strip_tiles(lang, text_fn, width_tiles, fg, bg):
    """render a strip with ptext/text into width_tiles tiles (palette indices)"""
    cv = gfx.Canvas(width_tiles * 8, 8, bg)
    text_fn(cv)
    out = []
    for t in range(width_tiles):
        rows = [''.join(str(cv.p[y][t * 8 + x]) for x in range(8)) for y in range(8)]
        out.append(tile_from_rows(rows, None))
    return out


def build_graphics(lang):
    T = gfx.TEXT[lang]
    tiles = Tiles()
    # ---- static background
    cv = gfx.draw_background(lang)
    st, smap, sattr = gfx.cut_tiles(cv, pal_of)
    remap = [tiles.add(t) for t in st]
    bgmap = [[remap[smap[r][c]] for c in range(20)] for r in range(18)]
    attr = [row[:] for row in sattr]
    g = {}
    # list bitmap: rows 4..11, cols 2..15 -> ids 128 + (c-2)*8 + (r-4)
    for r in range(LIST_ROW0, LIST_ROW0 + 8):
        for c in range(LIST_COL0, LIST_COL0 + LIST_COLS):
            bgmap[r][c] = COL_IDS[c - LIST_COL0] + (r - LIST_ROW0)
            attr[r][c] = PAL_LIST
    # badge digits 1..7 as raw tiles for the bitmap (idx3 on idx0)
    def shifted(rows, k):                     # move the digit k dots left: a gap before the name
        return [r[k:] + '0' * k for r in rows]
    g['bdig'] = b''.join(tile_from_rows(shifted(glyph_rows(str(n), 3, 0), 2), None) for n in range(1, 8))

    # info line glyphs on row 12: idx3 on idx0, with the panel's bottom frame line
    def lined(rows):
        return rows
    def itile(ch):
        return tiles.add(tile_from_rows(lined(glyph_rows(ch, 3, 0)), None))
    g['digit'] = [itile(str(n)) for n in range(10)]
    g['dash'] = itile('-')
    g['K'] = itile('K')
    g['B'] = itile('B')
    g['iblank'] = tiles.add(tile_from_rows(lined(['0' * 8] * 8), None))

    def label(s):
        if lang == 'ja':
            return [itile(ch) for ch in s]
        n = (gfx.Canvas(200, 8, 0).ptext(0, 0, s, 3) + 7) // 8
        out = []
        for t in strip_tiles(lang, lambda cv: cv.ptext(0, 0, s, 3), n, 3, 0):
            out.append(tiles.add(t))
        return out
    g['lab_b'] = label(T['info_b'])
    g['lab_s'] = label(T['info_s'])
    g['none'] = label(T['none'])
    # ---- block boxes 16x8: L/R per state. free = BG pal, used = USED pal, sel = SEL pal
    def box(fill, mark):
        rows = []
        for y in range(8):
            r = ''
            for x in range(16):
                if x == 15 or (y in (0, 7) and x in (0, 14)):
                    r += '0'
                elif y in (0, 7) or x in (0, 14):
                    r += '3'
                elif y == 1 and fill != 1:
                    r += '1'                  # highlight stripe
                else:
                    r += str(fill)
            rows.append(r)
        if mark:                              # small diamond in the middle
            for (x, y) in ((7, 2), (6, 3), (7, 3), (8, 3), (6, 4), (7, 4), (8, 4), (7, 5)):
                rows[y] = rows[y][:x] + '3' + rows[y][x + 1:]
        return [tiles.add(tile_from_rows([r[0:8] for r in rows], None)),
                tiles.add(tile_from_rows([r[8:16] for r in rows], None))]
    g['box_free'] = box(1, False)
    g['box_used'] = box(2, False)
    g['box_sel'] = box(1, True)
    # ---- save dots
    def dot(fill, outline):
        rows = []
        for y in range(8):
            r = ''
            for x in range(8):
                inside = 0 <= x <= 6 and 1 <= y <= 6
                corner = x in (0, 6) and y in (1, 6)
                ring = inside and not corner and (x in (0, 6) or y in (1, 6))
                if not inside or corner:
                    r += '0'
                elif ring and outline:
                    r += '3'
                else:
                    r += str(fill)
            rows.append(r)
        return tiles.add(tile_from_rows(rows, None))
    g['dot_free'] = dot(1, False)
    g['dot_used'] = dot(2, True)
    g['dot_sel'] = dot(1, True)
    # ---- ticker strip, 32 tiles, TICK pal: text idx0 (white), wordmark idx1 (hl), bg idx3
    cv = gfx.Canvas(256, 8, 3)
    x = 8
    if lang == 'ja':
        word(cv, x, 0, 1); x += 25
        cv.text(x, 0, T['tick_post'], 0)
    else:
        x = cv.ptext(x, 0, T['tick_pre'], 0)
        word(cv, x, 0, 1); x += 25
        cv.ptext(x, 0, T['tick_post'], 0)
    g['tick'] = []
    for t in range(32):
        rows = [''.join(str(cv.p[y][t * 8 + xx]) for xx in range(8)) for y in range(8)]
        g['tick'].append(tiles.add(tile_from_rows(rows, None)))
    # ---- the "no games" line (PANEL)
    if lang == 'ja':
        g['empty'] = [tiles.add(tile_from_rows(glyph_rows(ch, 3, 0), None)) for ch in T['empty']]
    else:
        n = 16
        g['empty'] = [tiles.add(t) for t in strip_tiles(lang, lambda cv: cv.ptext(0, 0, T['empty'], 3), n, 3, 0)]
    return tiles, bgmap, attr, g


def word(cv, x, y, c):
    for j, row in enumerate(gfx.WORD):
        for i, ch in enumerate(row):
            if ch == '#':
                cv.px(x + i, y + j, c)


def sprite_tiles(lang):
    """OBJ tiles at $8000: 0-3 Muppi (16x16, rows TL TR BL BR), 4 cursor, 5.. news label (2 rows)"""
    out = []
    m = gfx.MUPPI
    pal = {'g': 2, 'k': 3, 'w': 1, 'p': 2, '.': 0}
    for ty in (0, 8):
        for tx in (0, 8):
            out.append(tile_from_rows([''.join(str(pal[m[ty + y][tx + x]]) for x in range(8)) for y in range(8)], None))
    cur = ["...3....", "..323...", ".32223..", "3222223.", ".32223..", "..323...", "...3....", "........"]
    out.append(tile_from_rows([r.replace('.', '0') for r in cur], None))
    # news label: box 16 px tall, text white (1) on accent (2), edge (3) outline
    T = gfx.TEXT[lang]
    n = 5 if lang == 'ja' else 4
    cv = gfx.Canvas(n * 8, 16, 0)
    w = n * 8 - 2
    cv.rect(1, 1, w, 13, 2)
    for x in range(1, w + 1):
        cv.px(x, 0, 3); cv.px(x, 14, 3)
    for y in range(1, 14):
        cv.px(0, y, 3); cv.px(w + 1, y, 3)
    if lang == 'ja':
        cv.text(3, 4, T['news'], 1)
    else:
        cv.ptext(4, 4, T['news'], 1)
    for ty in (0, 8):
        for t in range(n):
            out.append(tile_from_rows([''.join(str(cv.p[ty + y][t * 8 + x]) for x in range(8)) for y in range(8)], None))
    return out, n


def ticker_offsets():
    return


def main(lang, path):
    tiles, bgmap, attr, g = build_graphics(lang)
    stiles, lab_n = sprite_tiles(lang)

    # ---- data blocks
    bins = {}
    bins['bgtiles'] = b''.join(tiles.data)                      # 4096 bytes, ids 0..255
    bins['objtiles'] = b''.join(stiles)
    m = bytearray()
    for r in range(18):
        m += bytes(bgmap[r]) + bytes(12)
    bins['bgmap'] = bytes(m)                                    # 18 rows of 32
    a = bytearray()
    for r in range(18):
        a += bytes(attr[r]) + bytes(12)
    bins['bgattr'] = bytes(a)
    bp = bytearray()
    for p in BG_PALS:
        for c in p:
            v = gfx.rgb555(c); bp += bytes((v & 0xFF, v >> 8))
    bins['bgpal'] = bytes(bp)
    op = bytearray()
    for p in OBJ_PALS:
        for c in p:
            v = gfx.rgb555(c); op += bytes((v & 0xFF, v >> 8))
    bins['objpal'] = bytes(op)
    bins['tick'] = bytes(g['tick'])
    for name, fn in music.SONGS.items():
        for i, st in enumerate(fn(), 1):
            bins['%s%d' % (name, i)] = st
    bins['bdig'] = g['bdig']
    bins['digits'] = bytes(g['digit'])
    bins['empty'] = bytes(g['empty'])
    # info line: layout in columns from INFO_COL
    lb, ls = g['lab_b'], g['lab_s']
    col = gfx.INFO_COL
    assert INFO_ROW == 12
    info_lb = col; col += len(lb)
    if lang == 'ja':
        pass
    else:
        col += 0
    info_b0 = col; col += 3              # n - m
    col += 1 if col + 1 + len(ls) + 5 <= 19 else 0
    info_ls = col; col += len(ls)
    info_s0 = col                        # 5 tiles: right aligned size
    assert info_s0 + 5 <= 19, ('info line too long', info_lb, len(lb), info_b0, info_ls, len(ls), info_s0)
    bins['lab_b'] = bytes(lb)
    bins['lab_s'] = bytes(ls)
    # save size text for 0..16 units of 8 KiB, 5 tiles each
    st = bytearray()
    for n in range(17):
        if n == 0:
            t = list(g['none']) + [g['iblank']] * (5 - len(g['none']))
        else:
            s = str(n * 8)
            t = [g['iblank']] * (3 - len(s)) + [g['digit'][int(ch)] for ch in s] + [g['K'], g['B']]
        assert len(t) == 5
        st += bytes(t)
    bins['savetxt'] = bytes(st)

    eq = dict(
        LIST_Y0=LIST_ROW0 * 8, LIST_COLS=LIST_COLS, LIST_MSG_ROW=LIST_ROW0, INFO_ROW=INFO_ROW, INFO_LB=info_lb, INFO_B0=info_b0,
        INFO_LS=info_ls, INFO_S0=info_s0, LAB_B_N=len(lb), LAB_S_N=len(ls),
        BOX_ROW=gfx.BOX_ROW, BOX_COL=gfx.BOX_COL, SAVE_ROW=gfx.SAVE_ROW, SAVE_COL=gfx.SAVE_COL,
        TICK_ROW=gfx.TICK_ROW, EMPTY_N=len(g['empty']),
        T_DASH=g['dash'], T_IBLANK=g['iblank'],
        T_BOXF_L=g['box_free'][0], T_BOXF_R=g['box_free'][1],
        T_BOXU_L=g['box_used'][0], T_BOXU_R=g['box_used'][1],
        T_BOXS_L=g['box_sel'][0], T_BOXS_R=g['box_sel'][1],
        T_DOTF=g['dot_free'], T_DOTU=g['dot_used'], T_DOTS=g['dot_sel'],
        PAL_BG=PAL_BG,
        PAL_USED=PAL_USED, PAL_SEL=PAL_SEL,
        LAB_N=lab_n, OBJ_N=len(stiles),
    )
    lab = []
    for row in range(2):
        for i in range(lab_n):
            lab.append('    db %d, %d, %d, 3' % (16 + 128 + 8 * row, 8 + 8 * i, 5 + row * lab_n + i))
    src = '\n'.join('%s = %d' % kv for kv in eq.items()) + '\n' + open(
        os.path.join(os.path.dirname(os.path.abspath(__file__)), 'menu.asm'), encoding='utf-8').read()
    src = src.replace('    LABEL_OAM\n', '\n'.join(lab) + '\n')
    cb = ['$%04X' % ((0x8800 + (i - 128) * 16) if i >= 128 else (0x9000 + i * 16)) for i in COL_IDS]
    src = src.replace('    COLBASE\n', '    dw ' + ', '.join(cb) + '\n')
    for name, env in music.ENV.items():
        src = src.replace('ENV_' + name.upper(), ','.join(str(v) for v in env))
    out = Asm(bins).assemble(src)

    rom = bytearray(b'\xFF' * 0x20000)
    for addr, b in out.items():
        rom[addr] = b
    rom[0x104:0x134] = bytes(0x30)            # logo: filled in by Muppi from the cartridge
    title = b'MUPPI MENU'
    rom[0x134:0x143] = title.ljust(15, b'\0')
    rom[0x143] = 0x80                          # CGB-enhanced, also runs on DMG
    rom[0x144:0x146] = b'\0\0'
    rom[0x146] = 0x00
    rom[0x147] = 0x19                          # MBC5 (the cartridge acts as MBC5 for the menu)
    rom[0x148] = 0x02                          # 128 KiB
    rom[0x149] = 0x00
    rom[0x14A] = 0x00
    rom[0x14B] = 0x33
    rom[0x14C] = 0x00
    hc = 0
    for i in range(0x134, 0x14D):
        hc = (hc - rom[i] - 1) & 0xFF
    rom[0x14D] = hc
    # name list: slot 0 is the menu itself; slots 1-7 are left empty (FF) for Muppi
    rom[0x1C000:0x1D000] = b'\xFF' * 0x1000
    gc = (sum(rom) - rom[0x14E] - rom[0x14F]) & 0xFFFF
    rom[0x14E] = gc >> 8
    rom[0x14F] = gc & 0xFF
    code_end = max(a for a in out if a < 0x4000)
    open(path, 'wb').write(rom)
    print('wrote %s (%s), bank 0 used up to $%04X, BG tiles used %d (+136 list)' % (path, lang, code_end, 120 - len(tiles.free)))


if __name__ == '__main__':
    main(sys.argv[1], sys.argv[2])
