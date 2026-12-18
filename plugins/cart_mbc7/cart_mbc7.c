/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
 * etc_Plug-in: MusashiGB の公式プラグイン集 / official plugins for MusashiGB */
/*
 * cart_mbc7.c -- MBC7 cartridge extension for MusashiGB (cart API v1, see emu_cart.h).
 * Cartridge type $22: ADXL202E accelerometer + 93LC56 EEPROM
 * (Kirby Tilt 'n' Tumble / Koro Koro Kirby, Command Master).
 * Written from Pan Docs (MBC7) and the 93LC56 data sheet; moved here from etc_ver's mbc7.inc.
 *
 * Registers at $A000-AFFF, selected by address bits 4-7 (mirrored), only while both RAM
 * enables are set (otherwise reads $FF, writes ignored):
 *   Ax0x  write $55: erase the latch (X = Y = $8000)
 *   Ax1x  write $AA: latch a sample (only once after each erase); reads $FF
 *   Ax2x/Ax3x  X low/high,  Ax4x/Ax5x  Y low/high,  Ax6x  $00,  Ax7x  $FF
 *   Ax8x  EEPROM pins: bit 7 CS, bit 6 CLK, bit 1 DI, bit 0 DO (read)
 * Accelerometer: $81D0 at rest, about $70 per 1 g. Lower X = tilted to the right, higher Y =
 * top edge tilted down. Tilt arrives in milli-g through input(EMU_CART_INPUT_TILT); shakes
 * (more than 1 g) pass straight through, clamped to +-4 g.
 * EEPROM: 128 16-bit words, MSB first, a start bit then 10 command bits (2 opcode + 8 address,
 * the top address bit ignored). READ shifts out a dummy 0 then 16 bits per word, continuing
 * to the next word while CS stays high. WRITE/ERASE/WRAL/ERAL need EWEN first; after one,
 * DO reads 0 (busy) for a few accesses and then 1 (ready). Words are stored big-endian in
 * ram[0..255] (high byte first): the .sav layout of mGBA and of a FlashGBX dump of a real cart.
 *
 * No state outside ctx: everything lives in ctx->state (64 bytes) and ctx->ram.
 * No libc, no OS calls, no imports.
 */
#include "emu_cart.h"

#if defined(_WIN32)
#define EXPORT __declspec(dllexport)
int __stdcall _DllMainCRTStartup(void *h, unsigned r, void *p) { (void)h; (void)r; (void)p; return 1; }
#else
#define EXPORT __attribute__((visibility("default")))
#endif

enum { M7_READ = 1, M7_WRITE, M7_ERASE, M7_WRAL, M7_ERAL };
#define M7_BUSY_CLOCKS 8

/* ctx->state layout (64 bytes, bytes only so the layout is the same on every compiler).
 * The last 20 bytes are exactly etc_ver's M7State, which etc_ver kept in the last 20 bytes
 * of the core's reserved[]; the core puts ctx->state at the last 64 bytes of reserved[], so
 * an etc_ver save state lands here unchanged. Bytes 0-43 are new; in an etc_ver state they
 * are 0, and magic != M7_MAGIC marks such a state (see m7Fix). */
typedef struct {
    uint8_t magic;             /* M7_MAGIC once initialised by this extension */
    uint8_t ramEn;             /* RAM enable 1 (0000-1FFF = $0A) -- was the core's g.ramEn */
    uint8_t romBank;           /* 2000-3FFF, 0-127 -- was the core's g.romBank */
    uint8_t tiltXl, tiltXh;    /* last tilt from the host, milli-g, int16 LE */
    uint8_t tiltYl, tiltYh;
    uint8_t pad[37];
    /* ---- etc_ver M7State, unchanged (state + 44) ---- */
    uint8_t ram2;              /* RAM enable 2 (4000-5FFF = $40) */
    uint8_t latched;           /* accelerometer latched since the last erase ($55) */
    uint8_t xl, xh, yl, yh;    /* latched X / Y ($8000 until the first latch) */
    uint8_t cs, clk, di, dout; /* EEPROM pins as last written / driven */
    uint8_t state;             /* 0 = wait start bit, 1 = command, 2 = data in, 3 = data out */
    uint8_t bits;              /* bits received (command: 0-10, data in: 0-16) or left to send */
    uint8_t op, addr;          /* decoded opcode (M7_*), word address 0-127 */
    uint8_t cmdl, cmdh, datal, datah; /* command / data shift registers */
    uint8_t wen;               /* write enable latch (EWEN / EWDS), off at power-on */
    uint8_t busy;              /* programming in progress: accesses until DO reads 1 (ready) */
} M7State;
_Static_assert(sizeof(M7State) == EMU_CART_STATE_SIZE, "M7State must fill the 64-byte state");
_Static_assert(__builtin_offsetof(M7State, ram2) == EMU_CART_STATE_SIZE - 20, "etc_ver tail must be the last 20 bytes");
#define M7_MAGIC 0xB7

#define S (*(M7State *)c->state)

/* An etc_ver save state has bytes 0-43 = 0: RAM enable 1 and the ROM bank were the core's
   then. The core still has the current banks in its own state (g.lo/g.hi), so only RAM
   enable 1 needs a value: 1 (enabled). If the game had it disabled, its next $0000 write
   corrects it; the bank number is only used when the game writes 2000-3FFF, which sets it. */
static void m7Fix(EmuCartCtx *c) {
    if (S.magic == M7_MAGIC) return;
    S.magic = M7_MAGIC; S.ramEn = 1; S.romBank = 1;
}

static uint32_t bankOff(EmuCartCtx *c, int b) {
    uint32_t banks = c->romSize / 0x4000u;
    if (banks < 2) banks = 2;
    return ((uint32_t)b % banks) * 0x4000u;
}
static void m7Clear(uint8_t *p, int n) { volatile uint8_t *q = p; while (n--) *q++ = 0; }

static uint16_t m7Word(EmuCartCtx *c, int i) { return (uint16_t)((c->ram[i * 2] << 8) | c->ram[i * 2 + 1]); }
static void m7SetWord(EmuCartCtx *c, int i, uint16_t w) {
    c->ram[i * 2] = (uint8_t)(w >> 8); c->ram[i * 2 + 1] = (uint8_t)w;
    if (c->setDirty) c->setDirty();
}

static uint16_t m7Axis(int milliG, int sign) {
    if (milliG > 4000) milliG = 4000;
    if (milliG < -4000) milliG = -4000;
    return (uint16_t)(0x81D0 + sign * (milliG * 0x70) / 1000);
}

static void m7Program(EmuCartCtx *c, uint16_t data) {
    if (!S.wen) return;                        /* write-protected: nothing happens, stays ready */
    switch (S.op) {
    case M7_WRITE: m7SetWord(c, S.addr, data); break;
    case M7_ERASE: m7SetWord(c, S.addr, 0xFFFF); break;
    case M7_WRAL:  for (int i = 0; i < 128; i++) m7SetWord(c, i, data); break;
    case M7_ERAL:  for (int i = 0; i < 128; i++) m7SetWord(c, i, 0xFFFF); break;
    }
    S.busy = M7_BUSY_CLOCKS;
    S.dout = 0;
}

static void m7Clock(EmuCartCtx *c, int di) {
    if (S.busy) { if (--S.busy == 0) S.dout = 1; return; }
    switch (S.state) {
    case 0: /* leading zeros are ignored until the start bit */
        if (di) { S.state = 1; S.bits = 0; S.cmdl = S.cmdh = 0; }
        return;
    case 1: {
        uint16_t w = (uint16_t)(((S.cmdh << 8 | S.cmdl) << 1) | (di ? 1 : 0));
        S.cmdl = (uint8_t)w; S.cmdh = (uint8_t)(w >> 8);
        if (++S.bits < 10) return;
        int op = (w >> 8) & 3;
        S.addr = (uint8_t)(w & 0x7F);
        S.state = 0;
        if (op == 2) {                           /* READ: dummy 0, then the word */
            uint16_t d = m7Word(c, S.addr);
            S.datal = (uint8_t)d; S.datah = (uint8_t)(d >> 8);
            S.op = M7_READ; S.state = 3; S.bits = 16; S.dout = 0;
        } else if (op == 1) { S.op = M7_WRITE; S.state = 2; S.bits = 0; }
        else if (op == 3) { S.op = M7_ERASE; m7Program(c, 0xFFFF); }
        else switch ((w >> 6) & 3) {
            case 3: S.wen = 1; break;            /* EWEN */
            case 0: S.wen = 0; break;            /* EWDS */
            case 2: S.op = M7_ERAL; m7Program(c, 0xFFFF); break;
            case 1: S.op = M7_WRAL; S.state = 2; S.bits = 0; break;
        }
        return;
    }
    case 2: {                                    /* 16 data bits for WRITE / WRAL */
        uint16_t d = (uint16_t)(((S.datah << 8 | S.datal) << 1) | (di ? 1 : 0));
        S.datal = (uint8_t)d; S.datah = (uint8_t)(d >> 8);
        if (++S.bits == 16) { S.state = 0; m7Program(c, d); }
        return;
    }
    case 3: {                                    /* shifting a word out, MSB first */
        uint16_t d = (uint16_t)(S.datah << 8 | S.datal);
        S.dout = (d >> 15) & 1;
        d = (uint16_t)(d << 1);
        if (--S.bits == 0) {                     /* sequential read: next word follows */
            S.addr = (uint8_t)((S.addr + 1) & 0x7F);
            d = m7Word(c, S.addr); S.bits = 16;
        }
        S.datal = (uint8_t)d; S.datah = (uint8_t)(d >> 8);
        return;
    }
    }
}

/* ---- the API table ---------------------------------------------------------------------- */

static void m7Init(EmuCartCtx *c, int resetOnly) {
    m7Clear(c->state, EMU_CART_STATE_SIZE);      /* power-on: pins, latch, write enable off */
    S.magic = M7_MAGIC; S.romBank = 1;
    S.xh = S.yh = 0x80; S.dout = 1;
    c->setBanks(0, bankOff(c, 1));
    if (!resetOnly) {
        /* a blank 93LC56 reads all 1s: a fresh (all-zero) RAM becomes $FF; a loaded save
           replaces it. Not on reset: the EEPROM keeps its contents, even all zeros. */
        int blank = 1;
        for (int i = 0; i < 256; i++) if (c->ram[i]) { blank = 0; break; }
        if (blank) for (int i = 0; i < 256; i++) c->ram[i] = 0xFF;
    }
}

/* $0000-7FFF: RAM enable 1 ($0A), ROM bank (00-7F, bank 0 allowed), RAM enable 2 ($40) */
static void m7Write(EmuCartCtx *c, uint16_t a, uint8_t v) {
    m7Fix(c);
    if (a < 0x2000) S.ramEn = v == 0x0A;
    else if (a < 0x4000) { S.romBank = v & 0x7F; c->setBanks(0, bankOff(c, S.romBank)); }
    else if (a < 0x6000) S.ram2 = v == 0x40;
}

/* RAM enable 1 as it reads now: an etc_ver state (no magic yet) counts as enabled (m7Fix) */
static int m7RamEn1(const M7State *s) { return s->magic == M7_MAGIC ? s->ramEn : 1; }

static uint8_t m7Regs(M7State *s, uint16_t a, int sideEffects) {
    if (!m7RamEn1(s) || !s->ram2 || a >= 0xB000) return 0xFF;
    switch ((a >> 4) & 0xF) {
    case 2: return s->xl;
    case 3: return s->xh;
    case 4: return s->yl;
    case 5: return s->yh;
    case 6: return 0x00;
    case 8:
        /* programming is self-timed on the chip (a few ms), so it must finish even when the
           game only polls DO without clocking: every access to the pins counts as time */
        if (sideEffects && s->busy && --s->busy == 0) s->dout = 1;
        return (uint8_t)((s->cs ? 0x80 : 0) | (s->clk ? 0x40 : 0) | (s->di ? 2 : 0) | (s->dout ? 1 : 0));
    default: return 0xFF;
    }
}
static uint8_t m7RamRead(EmuCartCtx *c, uint16_t a) { m7Fix(c); return m7Regs(&S, a, 1); }
/* debugger read: same value, no side effects (no busy countdown, no migration write) */
static uint8_t m7RamPeek(EmuCartCtx *c, uint16_t a) { return m7Regs(&S, a, 0); }

static void m7RamWrite(EmuCartCtx *c, uint16_t a, uint8_t v) {
    m7Fix(c);
    if (!S.ramEn || !S.ram2 || a >= 0xB000) return;
    switch ((a >> 4) & 0xF) {
    case 0:
        if (v == 0x55) { S.latched = 0; S.xl = S.yl = 0x00; S.xh = S.yh = 0x80; }
        return;
    case 1:
        if (v == 0xAA && !S.latched) {
            int tx = (int16_t)(S.tiltXl | S.tiltXh << 8), ty = (int16_t)(S.tiltYl | S.tiltYh << 8);
            uint16_t x = m7Axis(tx, -1), y = m7Axis(ty, 1);
            S.xl = (uint8_t)x; S.xh = (uint8_t)(x >> 8);
            S.yl = (uint8_t)y; S.yh = (uint8_t)(y >> 8);
            S.latched = 1;
        }
        return;
    case 8: {
        int cs = (v & 0x80) != 0, clk = (v & 0x40) != 0, di = (v & 2) != 0;
        if (S.busy && !(clk && !S.clk && cs) && --S.busy == 0) S.dout = 1;
        if (!cs) {
            /* deselected: the command in progress is dropped, DO floats (reads 1) */
            S.state = 0; S.dout = S.busy ? 0 : 1;
        } else {
            if (!S.cs) S.dout = S.busy ? 0 : 1;  /* CS rising: DO shows ready/busy */
            if (clk && !S.clk) m7Clock(c, di);   /* rising clock edge */
        }
        S.cs = (uint8_t)cs; S.clk = (uint8_t)clk; S.di = (uint8_t)di;
        return;
    }
    default: return;
    }
}

/* the 256-byte EEPROM is the save (.sav = 128 big-endian words, high byte first) */
static uint32_t m7SramSize(EmuCartCtx *c) { (void)c; return 256; }
static uint32_t m7SramSave(EmuCartCtx *c, uint8_t *buf, uint32_t max) {
    if (max < 256) return 0;
    for (int i = 0; i < 256; i++) buf[i] = c->ram[i];
    return 256;
}
static int m7SramLoad(EmuCartCtx *c, const uint8_t *buf, uint32_t size) {
    if (size < 256) return 0;
    for (int i = 0; i < 256; i++) c->ram[i] = buf[i];
    return 1;
}

/* tilt in milli-g: x > 0 right side down, y > 0 top edge away. Clamped to int16 here,
   to +-4 g when latched. */
static void m7Input(EmuCartCtx *c, int kind, int x, int y) {
    if (kind != EMU_CART_INPUT_TILT) return;
    m7Fix(c);
    if (x > 32767) x = 32767;
    if (x < -32768) x = -32768;
    if (y > 32767) y = 32767;
    if (y < -32768) y = -32768;
    S.tiltXl = (uint8_t)x; S.tiltXh = (uint8_t)((unsigned)x >> 8);
    S.tiltYl = (uint8_t)y; S.tiltYh = (uint8_t)((unsigned)y >> 8);
}

static const EmuCartApi m7Api = {
    EMU_CART_API_VERSION, sizeof(EmuCartApi),
    m7Init, m7Write, m7RamRead, m7RamWrite, m7SramSize, m7SramSave, m7SramLoad,
    m7RamPeek, 0 /* tick: not needed */, m7Input, 0 /* rumble: none */
};

EXPORT uint32_t cart_api_version(void) { return EMU_CART_API_VERSION; }
EXPORT int cart_handles(uint8_t cartType) { return cartType == 0x22; }
EXPORT const EmuCartApi *cart_api(void) { return &m7Api; }
