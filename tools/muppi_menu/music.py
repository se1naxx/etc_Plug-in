# SPDX-License-Identifier: MIT
# Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
"""Menu music. Both pieces are long out of copyright (the composers died in the 1700s);
these are our own simple three-voice arrangements, typed in note by note. No recording
or published edition is copied.

  DMG: Pachelbel, Canon in D (ground bass, the first violin lines; voice 2 plays the
       same lines two bars later, as in a canon).
  CGB: J. S. Bach, "Jesu, Joy of Man's Desiring" (BWV 147), the opening triplet line
       over a simple bass.

Stream format, per channel: events of 4 bytes (frames, gate, lo, hi); the note sounds for
`gate` frames and is then cut, so notes are let go before the next one (phrasing);
hi = $FF is a rest; frames = 0 ends the stream (it loops).
"""

NAMES = {'C': 0, 'D': 2, 'E': 4, 'F': 5, 'G': 7, 'A': 9, 'B': 11}


def midi(n):
    """'F#5' -> MIDI number"""
    name, acc, octv = n[0], n[1:-1], int(n[-1])
    v = NAMES[name] + (1 if acc == '#' else -1 if acc == 'b' else 0)
    return 12 * (octv + 1) + v


def freq(m):
    return 440.0 * 2 ** ((m - 69) / 12)


def gbval(m, wave=False):
    x = 2048 - round((65536 if wave else 131072) / freq(m))
    assert 0 < x < 2048, m
    return x


def stream(events, wave=False):
    """events: list of (note or None, frames, gate)"""
    out = bytearray()
    for note, frames, gate in events:
        assert 0 < frames < 256 and 0 < gate <= frames
        out += bytes((frames, gate)) + (bytes((0, 0xFF)) if note is None else enc(note, wave))
    out += bytes((0, 0, 0, 0))
    return bytes(out)


def enc(note, wave):
    x = gbval(midi(note), wave)
    return bytes((x & 0xFF, x >> 8))


def seq(notes, frames, gate=None):
    """notes separated by spaces; 'X~' holds a note one more step (tie), '-' is a rest"""
    out = []
    for n in notes.split():
        steps = 1 + n.count('~')
        n = n.rstrip('~')
        f = frames * steps
        g = f - (frames - gate if gate else 0)
        out.append((None if n == '-' else n, f, f if n == '-' else g))
    return out


# ---------------------------------------------------------------- Canon (DMG)
BEAT = 42         # one beat in frames, the same for both pieces (about 85 per minute)
Q = BEAT          # Canon: a quarter note is a beat
E = Q // 2
CANON_GROUND = 'D3 A2 B2 F#2 G2 D2 G2 A2'
C1 = seq('F#5 E5 D5 C#5 B4 A4 B4 C#5', Q, Q - 3)         # sung, let go just before the next
C2 = seq('D5 C#5 B4 A4 G4 F#4 G4 E4', Q, Q - 3)
C3 = seq('D4 F#4 A4 G4 F#4 D4 F#4 E4 D4 B3 D4 A4 G4 B4 A4 G4', E, E - 4)   # lighter, detached
C4 = seq('F#4 D4 E4 C#5 D5 F#5 A5 A4 B4 G4 A4 F#4 D4 D5 D5 C#5', E, E - 4)


def canon():
    v1 = C1 + C2 + C3 + C4
    v2 = C4 + C1 + C2 + C3          # the same lines, two bars later
    bass = seq(' '.join([CANON_GROUND] * 4), Q, Q - 8)     # the ground, stepped
    return stream(v1), stream(v2), stream(bass, wave=True)


# ---------------------------------------------------------------- Jesu, Joy (CGB)
T = BEAT // 3     # Jesu: three triplet eighths make a beat
JESU = ('G4 A4 B4 D5 C5 C5 E5 D5 D5 G5 F#5 G5 D5 B4 G4 A4 B4 C5 '
        'D5 E5 D5 C5 B4 A4 B4 G4 A4 F#4 G4 A4 D4 F#4 A4 C5 B4 A4')
JESU_BASS = 'G2 G2 C3 B2 G2 A2 B2 C3 D3 D3 D3 D2'
JESU_MID = 'B3 B3 E4 D4 D4 C4 D4 E4 F#4 F#4 F#4 F#4'


def jesu():
    v1 = seq(JESU, T, T - 3)                # flowing, each note let go a little
    v2 = seq(JESU_MID, 3 * T, 3 * T - 2)    # held under the line
    bass = seq(JESU_BASS, 3 * T, 3 * T - 10)
    return stream(v1), stream(v2), stream(bass, wave=True)


SONGS = {'canon': canon, 'jesu': jesu}
# envelope (NRx2) for pulse 1 and pulse 2, wave volume (NR32) per song
ENV = {'canon': (0xC7, 0x56, 0x60), 'jesu': (0xB7, 0x40, 0x60)}   # melody loud, the others softer (wave 25%)
