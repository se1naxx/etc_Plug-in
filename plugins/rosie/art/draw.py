#!/usr/bin/env python3
# ロージー（オリジナルのコッカースパニエル）の絵を作り、../rosie_art.h に書く。
# 使う道具：rsvg-convert と Pillow。絵を変えた時だけ動かす（ふだんの組み立てには要らない）。
import io, os, subprocess, sys
from PIL import Image
W, H = 320, 210          # 絵の広さ
Z = 1.5                  # 持っておく大きさ（480 x 315）
BG = '#FAECE7'
GOLD, DEEP, LIGHT, DARK, LINE, SHADE = '#D9A05B', '#B5722F', '#F3D9AE', '#2C2C2C', '#C99A5E', '#F5C4B3'

def curl(x, y, r, color):      # 毛のふさ
    return f'<ellipse cx="{x}" cy="{y}" rx="{r}" ry="{r*1.15:.1f}" fill="{color}"/>'

def ear(side):                 # 長くて波うつ耳
    m = 1 if side else -1
    X = lambda v: 160 + m * v
    top = f'M{X(24)} 40 C{X(50)} 34 {X(64)} 56 {X(66)} 84 C{X(70)} 104 {X(66)} 124 {X(54)} 134 C{X(44)} 140 {X(34)} 132 {X(34)} 116 C{X(34)} 90 {X(28)} 66 {X(24)} 40 Z'
    tufts = ''.join(curl(X(x), y, r, DEEP) for x, y, r in ((62, 108, 9), (60, 122, 10), (50, 132, 10), (40, 128, 8)))
    return (f'<path d="{top}" fill="{DEEP}"/>{tufts}<path d="M{X(46)} 62 C{X(54)} 80 {X(46)} 94 {X(52)} 112 M{X(56)} 78 C{X(62)} 92 {X(56)} 104 {X(58)} 118" '
            f'fill="none" stroke="{GOLD}" stroke-width="2.4" stroke-linecap="round"/>')

def paw(side):                 # 耳をおさえる前足
    m = 1 if side else -1
    X = lambda v: 160 + m * v
    return f'''<path d="M{X(36)} 168 C{X(70)} 164 {X(88)} 132 {X(66)} 96" fill="none" stroke="{GOLD}" stroke-width="22" stroke-linecap="round"/>
<ellipse cx="{X(60)}" cy="86" rx="17" ry="15" fill="{LIGHT}" stroke="{LINE}" stroke-width="1.5"/>
<path d="M{X(53)} 77 L{X(52)} 85 M{X(60)} 74 L{X(60)} 83 M{X(67)} 77 L{X(68)} 85" stroke="{LINE}" stroke-width="2" stroke-linecap="round"/>'''

def eyes(kind):
    if kind == 'open':
        return ('<ellipse cx="142" cy="70" rx="7" ry="8" fill="#2A1608"/><ellipse cx="178" cy="70" rx="7" ry="8" fill="#2A1608"/>'
                '<circle cx="144.5" cy="67" r="2.5" fill="#fff"/><circle cx="180.5" cy="67" r="2.5" fill="#fff"/>')
    return '<path d="M134 73 Q142 65 150 73 M170 73 Q178 65 186 73" fill="none" stroke="#2A1608" stroke-width="3" stroke-linecap="round"/>'

def head(kind):
    return f'''<path d="M116 74 C116 40 134 22 160 22 C186 22 204 40 204 74 C204 104 186 122 160 122 C134 122 116 104 116 74 Z" fill="{GOLD}"/>
{curl(148, 25, 10, LIGHT)}{curl(161, 21, 11, LIGHT)}{curl(173, 26, 10, LIGHT)}
<path d="M160 78 C140 78 132 92 136 106 C140 120 152 124 160 124 C168 124 180 120 184 106 C188 92 180 78 160 78 Z" fill="{LIGHT}"/>
{eyes(kind)}<ellipse cx="160" cy="88" rx="11" ry="8" fill="{DARK}"/><ellipse cx="157" cy="85" rx="3.3" ry="1.7" fill="#878787"/>
<path d="M160 96 L160 102 M147 102 Q153 110 160 102 Q167 110 173 102" fill="none" stroke="{DARK}" stroke-width="2.2" stroke-linecap="round"/>'''

def body():
    return f'''<ellipse cx="160" cy="194" rx="96" ry="9" fill="{SHADE}"/>
<path d="M108 192 C98 146 118 110 160 110 C202 110 222 146 212 192 Z" fill="{GOLD}"/>
<path d="M132 118 C122 150 128 176 134 192 L186 192 C192 176 198 150 188 118 Z" fill="{LIGHT}"/>
<path d="M146 154 Q150 164 156 156 M164 156 Q170 164 174 154 M150 172 Q155 180 160 172 Q165 180 170 172" fill="none" stroke="{LINE}" stroke-width="2" stroke-linecap="round"/>
<path d="M128 114 Q160 132 192 114 L190 127 Q160 145 131 127 Z" fill="#993556"/><circle cx="160" cy="139" r="6" fill="#FAC775"/>'''

FEET = f'<ellipse cx="143" cy="190" rx="17" ry="9" fill="{LIGHT}" stroke="{LINE}"/><ellipse cx="177" cy="190" rx="17" ry="9" fill="{LIGHT}" stroke="{LINE}"/>'
def listen(): return body() + FEET + head('open') + ear(0) + ear(1)
def guard(): return body() + FEET + head('happy') + ear(0) + ear(1) + paw(0) + paw(1)

def nap():
    return f'''<ellipse cx="164" cy="190" rx="124" ry="10" fill="{SHADE}"/>
<path d="M100 190 C100 138 146 116 198 120 C250 124 274 156 266 190 Z" fill="{GOLD}"/>
{curl(264, 162, 12, LIGHT)}{curl(273, 172, 10, LIGHT)}
<path d="M196 190 C188 158 210 140 236 146 C262 152 270 174 266 190 Z" fill="{DEEP}"/>
<ellipse cx="226" cy="187" rx="26" ry="9" fill="{LIGHT}" stroke="{LINE}"/>
<ellipse cx="60" cy="187" rx="28" ry="9" fill="{LIGHT}" stroke="{LINE}"/><ellipse cx="138" cy="187" rx="26" ry="9" fill="{LIGHT}" stroke="{LINE}"/>
<path d="M44 146 C44 114 66 98 92 100 C120 102 136 122 132 150 C128 174 106 184 84 184 C58 184 44 170 44 146 Z" fill="{GOLD}"/>
{curl(80, 101, 10, LIGHT)}{curl(93, 98, 11, LIGHT)}
<path d="M46 148 C36 156 38 172 52 178 C68 186 88 182 90 168 C92 154 74 142 46 148 Z" fill="{LIGHT}"/>
<path d="M100 102 C128 98 146 122 148 152 C150 176 136 186 122 180 C106 172 112 140 98 118 Z" fill="{DEEP}"/>
{curl(145, 162, 9, DEEP)}{curl(139, 174, 9, DEEP)}{curl(126, 178, 9, DEEP)}
<path d="M118 116 C130 132 124 146 132 164" fill="none" stroke="{GOLD}" stroke-width="2.4" stroke-linecap="round"/>
<path d="M58 134 Q64 140 71 134 M90 136 Q96 142 103 136" fill="none" stroke="#2A1608" stroke-width="3" stroke-linecap="round"/>
<ellipse cx="50" cy="154" rx="10" ry="7.5" fill="{DARK}"/><ellipse cx="47" cy="151" rx="3" ry="1.5" fill="#878787"/>
<path d="M54 163 Q62 172 74 167" fill="none" stroke="{DARK}" stroke-width="2.2" stroke-linecap="round"/>'''

def png(body):
    svg = f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {W} {H}" width="{W*4}" height="{H*4}"><rect width="{W}" height="{H}" fill="{BG}"/>{body}</svg>'
    r = subprocess.run(['rsvg-convert'], input=svg.encode(), stdout=subprocess.PIPE, check=True).stdout
    return Image.open(io.BytesIO(r)).convert('RGB').resize((int(W*Z), int(H*Z)), Image.LANCZOS)

ims = [png(listen()), png(guard()), png(nap())]
if len(sys.argv) > 1:                    # 見るだけ
    s = Image.new('RGB', (ims[0].width*3, ims[0].height))
    for i, m in enumerate(ims): s.paste(m, (i * m.width, 0))
    s.save(sys.argv[1]); sys.exit()
w, h = ims[0].size
strip = Image.new('RGB', (w, h*3))
for i, m in enumerate(ims): strip.paste(m, (0, i*h))
q = strip.quantize(64, method=Image.MEDIANCUT, dither=Image.NONE); pal = q.getpalette()[:192]
def rle(b):                               # (長さ, 色) の並び
    o = bytearray(); i = 0
    while i < len(b):
        n = 1
        while n < 255 and i+n < len(b) and b[i+n] == b[i]: n += 1
        o += bytes((n, b[i])); i += n
    return bytes(o)
out = ['/* SPDX-License-Identifier: MIT */', '/* art/draw.py が作ったもの。手で直さない。ロージーは、この plugin のためのオリジナルの犬。 */',
       f'#define ART_W {w}', f'#define ART_H {h}',
       'static const uint32_t ART_PAL[64] = {' + ','.join('0x%02X%02X%02X' % tuple(pal[i*3:i*3+3]) for i in range(64)) + '};']
for i, n in enumerate(('ART_LISTEN', 'ART_GUARD', 'ART_NAP')):
    r = rle(q.crop((0, i*h, w, (i+1)*h)).tobytes())
    out.append(f'static const uint8_t {n}[{len(r)}] = {{' + ','.join(map(str, r)) + '};')
open(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'rosie_art.h'), 'w').write('\n'.join(out) + '\n')
