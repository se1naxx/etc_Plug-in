# SPDX-License-Identifier: MIT
# Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
"""A small two-pass SM83 (Game Boy CPU) assembler, enough for the Muppi menu.

Source is a list of lines: labels end with ':', '.' starts a local-free directive.
Directives: org N, db a,b,..., dw a,..., ds N[,fill], incbin NAME (bytes from a dict),
align N, equ NAME VALUE (or NAME = VALUE).
Operands: numbers ($hex, %bin, decimal), labels, simple + - expressions, and
[hl] [hl+] [hl-] [bc] [de] [c] [$ff00+n] [nn] memory forms.
"""
import re

R8 = {'b': 0, 'c': 1, 'd': 2, 'e': 3, 'h': 4, 'l': 5, '[hl]': 6, 'a': 7}
R16 = {'bc': 0, 'de': 1, 'hl': 2, 'sp': 3}
R16S = {'bc': 0, 'de': 1, 'hl': 2, 'af': 3}
CC = {'nz': 0, 'z': 1, 'nc': 2, 'c': 3}
ALU = {'add': 0, 'adc': 1, 'sub': 2, 'sbc': 3, 'and': 4, 'xor': 5, 'or': 6, 'cp': 7}
CB = {'rlc': 0, 'rrc': 1, 'rl': 2, 'rr': 3, 'sla': 4, 'sra': 5, 'swap': 6, 'srl': 7}
REGS = set(R8) | set(R16) | set(R16S) | set(CC) | {'[hl+]', '[hl-]', '[hli]', '[hld]', '[bc]', '[de]', '[c]'}
SIMPLE = {'nop': [0x00], 'halt': [0x76], 'stop': [0x10, 0x00], 'di': [0xF3], 'ei': [0xFB],
          'rlca': [0x07], 'rrca': [0x0F], 'rla': [0x17], 'rra': [0x1F], 'daa': [0x27],
          'cpl': [0x2F], 'scf': [0x37], 'ccf': [0x3F], 'reti': [0xD9]}


class AsmError(Exception):
    pass


class Asm:
    def __init__(self, bins=None):
        self.bins = bins or {}

    def ev(self, s, final):
        s = s.strip()
        def tok(m):
            t = m.group(0)
            if t.startswith('$'):
                return str(int(t[1:], 16))
            if t.startswith('%'):
                return str(int(t[1:], 2))
            if re.fullmatch(r'[A-Za-z_.][\w.]*', t):
                if t.startswith('.'):
                    t = self.glob + t
                if t in self.sym:
                    return str(self.sym[t])
                if final:
                    raise AsmError('undefined symbol ' + t)
                return '0'
            return t
        e = re.sub(r'\$[0-9A-Fa-f]+|%[01]+|[A-Za-z_.][\w.]*|\d+', tok, s)
        if not re.fullmatch(r'[\d\s+\-*/()<>&|^~]*', e):
            raise AsmError('bad expression ' + s)
        return int(eval(e.replace('/', '//')))

    def assemble(self, src, org=0):
        self.sym = {}
        for final in (False, True):
            self.pc = org
            self.out = {}
            self.glob = ''
            self.final = final
            for ln, line in enumerate(src.splitlines(), 1):
                try:
                    self.line(line)
                except AsmError as e:
                    raise AsmError('line %d: %s: %s' % (ln, e, line.strip()))
        return self.out

    def emit(self, *bs):
        for b in bs:
            if self.final and not 0 <= b <= 255:
                raise AsmError('byte out of range %d' % b)
            self.out[self.pc] = b & 0xFF
            self.pc += 1

    def w(self, v):
        self.emit(v & 0xFF, (v >> 8) & 0xFF)

    def line(self, line):
        line = line.split(';')[0].strip()
        if not line:
            return
        m = re.match(r'^([A-Za-z_.][\w.]*):\s*(.*)$', line)
        if m:
            name, line = m.group(1), m.group(2)
            if name.startswith('.'):
                name = self.glob + name
            else:
                self.glob = name
            if self.final and self.sym.get(name) != self.pc:
                raise AsmError('label moved ' + name)
            self.sym[name] = self.pc
            if not line:
                return
        m = re.match(r'^([A-Za-z_][\w.]*)\s*=\s*(.+)$', line)
        if m:
            self.sym[m.group(1)] = self.ev(m.group(2), self.final)
            return
        parts = line.split(None, 1)
        op = parts[0].lower()
        args = [a.strip() for a in split_args(parts[1])] if len(parts) > 1 else []
        f = getattr(self, 'd_' + op, None)
        if f:
            return f(args)
        self.ins(op, [a.lower() if a.lower() in REGS else a for a in args])

    # directives
    def d_org(self, a): self.pc = self.ev(a[0], True)
    def d_db(self, a):
        for x in a:
            if x.startswith('"'):
                for ch in x[1:-1].encode('ascii'):
                    self.emit(ch)
            else:
                self.emit(self.ev(x, self.final) & 0xFF if not self.final else self.ev(x, True))
    def d_dw(self, a):
        for x in a:
            self.w(self.ev(x, self.final))
    def d_ds(self, a):
        n = self.ev(a[0], True); fill = self.ev(a[1], True) if len(a) > 1 else 0
        for _ in range(n):
            self.emit(fill)
    def d_align(self, a):
        n = self.ev(a[0], True)
        while self.pc % n:
            self.emit(0)
    def d_incbin(self, a):
        for b in self.bins[a[0]]:
            self.emit(b)

    def mem(self, x):
        return x.startswith('[') and x.endswith(']')

    def ins(self, op, a):
        E = self.emit
        ev = lambda s: self.ev(s, self.final)
        if op in SIMPLE and not a:
            return E(*SIMPLE[op])
        if op == 'ld':
            d, s = a
            if d in R8 and s in R8:
                if d == '[hl]' and s == '[hl]':
                    raise AsmError('ld [hl],[hl]')
                return E(0x40 | R8[d] << 3 | R8[s])
            if d in R8 and not self.mem(s) and s not in R16:
                return E(0x06 | R8[d] << 3, ev(s) & 0xFF)
            if d in R16 and not self.mem(s) and s not in R8 and s not in R16:
                E(0x01 | R16[d] << 4); return self.w(ev(s))
            if d == 'sp' and s == 'hl':
                return E(0xF9)
            if d == 'a':
                if s == '[bc]': return E(0x0A)
                if s == '[de]': return E(0x1A)
                if s in ('[hl+]', '[hli]'): return E(0x2A)
                if s in ('[hl-]', '[hld]'): return E(0x3A)
                if s == '[c]': return E(0xF2)
                if self.mem(s):
                    v = ev(s[1:-1])
                    return E(0xFA) or self.w(v)
            if s == 'a':
                if d == '[bc]': return E(0x02)
                if d == '[de]': return E(0x12)
                if d in ('[hl+]', '[hli]'): return E(0x22)
                if d in ('[hl-]', '[hld]'): return E(0x32)
                if d == '[c]': return E(0xE2)
                if self.mem(d):
                    v = ev(d[1:-1])
                    return E(0xEA) or self.w(v)
            if self.mem(d) and s == 'sp':
                E(0x08); return self.w(ev(d[1:-1]))
            raise AsmError('bad ld')
        if op == 'ldh':
            d, s = a
            if d == 'a':
                return E(0xF0, ev(s[1:-1]) & 0xFF)
            return E(0xE0, ev(d[1:-1]) & 0xFF)
        if op in ('inc', 'dec'):
            x = a[0]
            if x in R16:
                return E((0x03 if op == 'inc' else 0x0B) | R16[x] << 4)
            return E((0x04 if op == 'inc' else 0x05) | R8[x] << 3)
        if op in ALU:
            if len(a) == 2:
                if op == 'add' and a[0] == 'hl':
                    return E(0x09 | R16[a[1]] << 4)
                if op == 'add' and a[0] == 'sp':
                    return E(0xE8, ev(a[1]) & 0xFF)
                a = a[1:]
            x = a[0]
            if x in R8:
                return E(0x80 | ALU[op] << 3 | R8[x])
            return E(0xC6 | ALU[op] << 3, ev(x) & 0xFF)
        if op in ('push', 'pop'):
            return E((0xC5 if op == 'push' else 0xC1) | R16S[a[0]] << 4)
        if op in ('jp', 'call'):
            if op == 'jp' and a[0] == 'hl':
                return E(0xE9)
            if len(a) == 2:
                E((0xC2 if op == 'jp' else 0xC4) | CC[a[0]] << 3); return self.w(ev(a[1]))
            E(0xC3 if op == 'jp' else 0xCD); return self.w(ev(a[0]))
        if op == 'jr':
            if len(a) == 2:
                E(0x20 | CC[a[0]] << 3); t = a[1]
            else:
                E(0x18); t = a[0]
            d = ev(t) - (self.pc + 1)
            if self.final and not -128 <= d <= 127:
                raise AsmError('jr out of range')
            return E(d & 0xFF)
        if op == 'ret':
            if a:
                return E(0xC0 | CC[a[0]] << 3)
            return E(0xC9)
        if op == 'rst':
            return E(0xC7 | ev(a[0]))
        if op in CB:
            return E(0xCB, CB[op] << 3 | R8[a[0]])
        if op in ('bit', 'res', 'set'):
            base = {'bit': 0x40, 'res': 0x80, 'set': 0xC0}[op]
            return E(0xCB, base | ev(a[0]) << 3 | R8[a[1]])
        raise AsmError('unknown instruction ' + op)


def split_args(s):
    out, cur, q = [], '', False
    for ch in s:
        if ch == '"':
            q = not q
        if ch == ',' and not q:
            out.append(cur); cur = ''
        else:
            cur += ch
    out.append(cur)
    return out
