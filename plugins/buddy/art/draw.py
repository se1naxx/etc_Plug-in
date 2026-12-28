#!/usr/bin/env python3
# バディ（オリジナルのビーグル犬）の絵を作り、../buddy_art.h に書く。
# 使う道具：rsvg-convert と Pillow。絵を変えた時だけ動かす（ふだんの組み立てには要らない）。
import io, os, subprocess, sys
from PIL import Image
W, H = 320, 210          # 絵の広さ
Z = 1.5                  # 持っておく大きさ（480 x 315）
BG = '#E1F5EE'
BROWN, DARK, BLACK, WHITE, LINE = '#B5712F', '#8A5220', '#2C2C2C', '#FFFDF8', '#D1C7B8'

def tail(a):
    return f'''<g transform="rotate({a} 204 172)"><path d="M204 172 C232 168 246 142 243 116" fill="none" stroke="{BLACK}" stroke-width="13" stroke-linecap="round"/>
<path d="M244 128 C245 122 244 118 243 113" fill="none" stroke="{WHITE}" stroke-width="13" stroke-linecap="round"/></g>'''

def ears_head(tongue):
    return f'''<path d="M120 66 C120 34 140 22 161 22 C182 22 202 34 202 66 C202 98 186 122 161 122 C136 122 120 98 120 66 Z" fill="{BROWN}"/>
<path d="M161 22 C155 40 153 54 149 68 C138 78 138 100 146 110 C154 118 168 118 176 110 C184 100 184 78 173 68 C169 54 167 40 161 22 Z" fill="{WHITE}"/>
<path d="M128 36 C108 36 96 58 98 88 C99 106 110 114 119 106 C129 96 128 70 134 48 Z" fill="{DARK}"/>
<path d="M194 36 C214 36 226 58 224 88 C223 106 212 114 203 106 C193 96 194 70 188 48 Z" fill="{DARK}"/>
<ellipse cx="142" cy="66" rx="6.5" ry="7.5" fill="#2A1608"/><ellipse cx="180" cy="66" rx="6.5" ry="7.5" fill="#2A1608"/>
<circle cx="144" cy="63" r="2.2" fill="#fff"/><circle cx="182" cy="63" r="2.2" fill="#fff"/>
''' + (f'<path d="M153 101 Q161 98 169 101 L168 111 Q161 119 154 111 Z" fill="#ED93B1"/>' if tongue else '') + f'''
<ellipse cx="161" cy="85" rx="10" ry="7.5" fill="{BLACK}"/><ellipse cx="158" cy="82" rx="3" ry="1.6" fill="#878787"/>
<path d="M161 92 L161 98 M147 98 Q154 106 161 98 Q168 106 175 98" fill="none" stroke="{BLACK}" stroke-width="2.2" stroke-linecap="round"/>'''

def sit(a, tongue):
    return f'''<ellipse cx="160" cy="194" rx="92" ry="9" fill="#9FE1CB"/>{tail(a)}
<path d="M112 192 C104 150 118 112 160 110 C202 112 218 150 210 192 Z" fill="{BLACK}"/>
<path d="M112 192 C106 170 110 152 122 146 C134 156 134 178 132 192 Z" fill="{BROWN}"/>
<path d="M210 192 C216 170 212 152 199 146 C187 156 187 178 190 192 Z" fill="{BROWN}"/>
<path d="M138 118 C130 150 134 176 138 192 L184 192 C188 176 192 150 184 118 Z" fill="{WHITE}"/>
<path d="M161 158 L161 190" stroke="{LINE}" stroke-width="2"/>
<ellipse cx="146" cy="190" rx="15" ry="8" fill="{WHITE}" stroke="{LINE}"/><ellipse cx="176" cy="190" rx="15" ry="8" fill="{WHITE}" stroke="{LINE}"/>
<path d="M130 112 Q161 130 192 112 L190 126 Q161 143 132 126 Z" fill="#0F6E56"/><circle cx="161" cy="138" r="6" fill="#EF9F27"/>
{ears_head(tongue)}'''

def nap():
    return f'''<ellipse cx="164" cy="190" rx="122" ry="10" fill="#9FE1CB"/>
<path d="M252 176 C276 180 288 170 290 156" fill="none" stroke="{BLACK}" stroke-width="13" stroke-linecap="round"/>
<path d="M290 160 C291 156 291 153 290 150" fill="none" stroke="{WHITE}" stroke-width="13" stroke-linecap="round"/>
<path d="M104 190 C104 138 146 118 196 122 C246 126 268 156 262 190 Z" fill="{BLACK}"/>
<path d="M196 190 C188 158 208 142 232 146 C258 152 266 174 262 190 Z" fill="{BROWN}"/>
<ellipse cx="226" cy="187" rx="24" ry="8" fill="{WHITE}" stroke="{LINE}"/>
<path d="M112 190 C114 166 128 156 146 158 L160 190 Z" fill="{WHITE}"/>
<ellipse cx="62" cy="187" rx="26" ry="8" fill="{WHITE}" stroke="{LINE}"/><ellipse cx="136" cy="187" rx="24" ry="8" fill="{WHITE}" stroke="{LINE}"/>
<path d="M118 126 Q136 144 134 168 L125 170 Q126 148 110 132 Z" fill="#0F6E56"/>
<path d="M46 148 C46 116 68 102 92 104 C118 106 134 124 130 150 C126 174 106 184 84 184 C60 184 46 170 46 148 Z" fill="{BROWN}"/>
<path d="M78 104 C74 122 70 130 62 138 C44 142 38 162 50 174 C62 186 84 184 90 172 C98 158 96 128 90 104 Z" fill="{WHITE}"/>
<path d="M106 108 C126 104 142 122 142 150 C142 170 132 180 122 174 C110 166 112 142 100 122 Z" fill="{DARK}"/>
<path d="M60 134 Q65 139 71 134 M92 138 Q98 143 104 138" fill="none" stroke="#2A1608" stroke-width="2.8" stroke-linecap="round"/>
<ellipse cx="54" cy="156" rx="9.5" ry="7" fill="{BLACK}"/><ellipse cx="51" cy="153" rx="3" ry="1.5" fill="#878787"/>
<path d="M57 164 Q64 174 76 169" fill="none" stroke="{BLACK}" stroke-width="2.2" stroke-linecap="round"/>'''

def png(body):
    svg = f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {W} {H}" width="{W*4}" height="{H*4}"><rect width="{W}" height="{H}" fill="{BG}"/>{body}</svg>'
    r = subprocess.run(['rsvg-convert'], input=svg.encode(), stdout=subprocess.PIPE, check=True).stdout
    return Image.open(io.BytesIO(r)).convert('RGB').resize((int(W*Z), int(H*Z)), Image.LANCZOS)

ANG = list(range(-24, 25, 4))            # しっぽの向き 13 こま
rest, nap_ = png(sit(0, False)), png(nap())
wag = [png(sit(a, True)) for a in ANG]
if len(sys.argv) > 1:                    # 見るだけ
    s = Image.new('RGB', (rest.width*2, rest.height*2))
    for i, m in enumerate([rest, wag[0], wag[-1], nap_]): s.paste(m, (i % 2 * rest.width, i // 2 * rest.height))
    s.save(sys.argv[1]); sys.exit()
allim = [rest, nap_] + wag
strip = Image.new('RGB', (rest.width, rest.height*len(allim)))
for i, m in enumerate(allim): strip.paste(m, (0, i*rest.height))
q = strip.quantize(64, method=Image.MEDIANCUT, dither=Image.NONE)
pal = q.getpalette()[:192]; w, h = rest.size
idx = [q.crop((0, i*h, w, (i+1)*h)).tobytes() for i in range(len(allim))]
x0 = y0 = 10**9; x1 = y1 = 0             # しっぽで変わる所だけを持つ
base = idx[2]
for im in idx[3:]:
    for p in range(w*h):
        if im[p] != base[p]:
            x, y = p % w, p // w; x0, x1, y0, y1 = min(x0, x), max(x1, x), min(y0, y), max(y1, y)
x0 &= ~3; x1 = min(w, (x1 + 4) & ~3); y1 += 1
def cut(im): return b''.join(im[y*w+x0:y*w+x1] for y in range(y0, y1))
def rle(b):                               # (長さ, 色) の並び
    o = bytearray(); i = 0
    while i < len(b):
        n = 1
        while n < 255 and i+n < len(b) and b[i+n] == b[i]: n += 1
        o += bytes((n, b[i])); i += n
    return bytes(o)
parts = [('ART_REST', idx[0]), ('ART_NAP', idx[1]), ('ART_WAG', base)] + [(f'ART_TAIL{i}', cut(im)) for i, im in enumerate(idx[2:])]
out = ['/* SPDX-License-Identifier: MIT */', '/* art/draw.py が作ったもの。手で直さない。バディは、この plugin のためのオリジナルの犬。 */',
       f'#define ART_W {w}', f'#define ART_H {h}', f'#define ART_TX {x0}', f'#define ART_TY {y0}', f'#define ART_TW {x1-x0}', f'#define ART_TH {y1-y0}',
       f'#define ART_TAILS {len(ANG)}', '#define ART_BG 0xE1F5EEu',
       'static const uint32_t ART_PAL[64] = {' + ','.join('0x%02X%02X%02X' % tuple(pal[i*3:i*3+3]) for i in range(64)) + '};']
tot = 0
for n, b in parts:
    r = rle(b); tot += len(r)
    out.append(f'static const uint8_t {n}[{len(r)}] = {{' + ','.join(map(str, r)) + '};')
out.append('static const struct { const uint8_t *p; uint32_t n; } ART_TAIL[ART_TAILS] = {' + ','.join(f'{{ART_TAIL{i},sizeof ART_TAIL{i}}}' for i in range(len(ANG))) + '};')
open(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'buddy_art.h'), 'w').write('\n'.join(out) + '\n')
print('絵のデータ', tot, 'バイト、しっぽの枠', x0, y0, x1-x0, y1-y0)
