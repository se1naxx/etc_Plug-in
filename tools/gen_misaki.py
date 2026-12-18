#!/usr/bin/env python3
# 美咲ゴシック（門真なむ、misaki_gothic.ttf）から、ムッピーのメニューの名前用の 8×8 の字の表を作る。
# 使い方：python3 tools/gen_misaki.py misaki_gothic.ttf > plugins/muppi/misaki_font.h
# 全角の字（advance 8）だけを入れる。英数字は全角に直して使う（muppi_title.c）。要るもの：Pillow・fontTools
import sys
from PIL import ImageFont, Image, ImageDraw
from fontTools.ttLib import TTFont

path = sys.argv[1]
tt = TTFont(path)
cmap = tt.getBestCmap()
hmtx = tt['hmtx']
upm = tt['head'].unitsPerEm
font = ImageFont.truetype(path, 8)

def glyph(ch):
    im = Image.new('1', (8, 8), 0)
    d = ImageDraw.Draw(im); d.fontmode = '1'
    d.text((0, 0), ch, font=font, fill=1)
    return bytes(sum((im.getpixel((x, y)) & 1) << (7 - x) for x in range(8)) for y in range(8))

codes = []
for cp, gname in sorted(cmap.items()):
    if cp < 0x80 or cp > 0xFFFF:
        continue
    if 0xFF61 <= cp <= 0xFF9F:          # 半角カナは入れない（全角に直す）
        continue
    if hmtx[gname][0] != upm:           # 全角（幅 8）だけ
        continue
    codes.append(cp)

out = sys.stdout
out.write('/* SPDX-License-Identifier: MIT（このファイルの形）。字の形は美咲フォント（門真なむ）\n')
out.write(' * 美咲フォント：「これらのフォントはフリー（自由な）ソフトウエアです。あらゆる改変の有無に関わらず、\n')
out.write(' * また商業的な利用であっても、自由にご利用、複製、再配布することができますが、全て無保証とさせていただきます。」\n')
out.write(' * tools/gen_misaki.py で misaki_gothic.ttf（2021-05-05）から作った。手で直さない */\n')
out.write('#ifndef MISAKI_FONT_H\n#define MISAKI_FONT_H\n#include <stdint.h>\n')
out.write('#define MISAKI_COUNT %d\n' % len(codes))
out.write('static const uint16_t misaki_code[MISAKI_COUNT] = {\n')
for i in range(0, len(codes), 12):
    out.write('    ' + ', '.join('0x%04X' % c for c in codes[i:i+12]) + ',\n')
out.write('};\n')
out.write('static const uint8_t misaki_glyph[MISAKI_COUNT][8] = {\n')
for c in codes:
    g = glyph(chr(c))
    out.write('    {' + ','.join('0x%02X' % b for b in g) + '},\n')
out.write('};\n#endif\n')
print('glyphs:', len(codes), file=sys.stderr)
