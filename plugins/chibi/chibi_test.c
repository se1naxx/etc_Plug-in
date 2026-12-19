/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
 * etc_Plug-in: MusashiGB の公式プラグイン集 / official plugins for MusashiGB */
/* chibi_test.c — チビのテスト（Linux / macOS）
 *
 * 偽の GBxCart RW（L1 ファーム、別スレッド）と socketpair で話させ、口（dumper_api() の表）を通して確かめる。
 * 偽の機械は、FlashGBX を読んでわかった返事の形だけを真似している。ファームウェアのコードは使っていない。
 * カートも偽物（作った ROM）。実機も本物の ROM も要らない。
 */
#define _POSIX_C_SOURCE 200809L
#include "dumper_plugin.h"
#include "chibi_gbx.h"
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sys/socket.h>
#include <unistd.h>

DUMPER_EXPORT const DumperInfo *dumper_info(void);
DUMPER_EXPORT const DumperApi *dumper_api(void);

static int npass, nfail;
#define CHECK(c, ...) do { if (c) npass++; else { nfail++; printf("  NG %s:%d: ", __func__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* ------------------------------------------------------------------ 偽のカート */

typedef enum { CART_MBC5, CART_MBC1, CART_MBC1M, CART_GBMEM, CART_MMM01, CART_HUC1, CART_MBC7, CART_TAMA5, CART_MBC3, CART_HUC3 } CartKind;

typedef struct Cart {
    CartKind kind;
    uint8_t *rom; uint32_t romLen;
    uint8_t ram[0x8000]; uint32_t ramLen;
    uint8_t map[0x100];
    /* MBC の状態 */
    uint32_t bankLo, bankHi, ramBank; int ramOn, mbc1Mode;
    /* GB メモリの状態 */
    int winOpen, winMbc, full;
    uint8_t win[0x20];
    int flashMode;        /* 0 = 読み出し、1 = ID、2 = 地図 */
    int seq; uint8_t lastCmd; int mapCount;
    int mbcOff, wpStep, wpOff, armed, status; int badWin;
    int mmmMapped; uint32_t mmmBase, mmmSel; int winTouch; uint8_t lastLow;
    int hid60, hidUnlocked, hidWrite, hidErase, mapWrites, erase80, chipErases;
    int protStuck;   /* 保護が外れないカートのまね（テスト用） */
    int prot0;   /* ブロック 0（メニュー）は保護されている。60 → 40 で外れ、カートのリセットで戻る（実カートの止まり方のまね） */   /* 地図（隠れた場所）：60 のあと 40 = 保護を外す、E0 = 書く形、04 = 消す */
    /* 記録（書いてはいけないもの） */
    int flashProgram, flashErase, ramWrites, idReads;
    uint8_t eeprom[512]; int mbc7Ram2, eepromReads;
    uint8_t t5reg, t5regs[16], t5ram[32]; int t5on, t5WriteCmd, t5Plain;
    /* MBC3 の時計：rtc は動いている数、rtcL はラッチで写し取った数 */
    uint8_t rtc[5], rtcL[5], latchPrev; int latches, rtcWrites;
    /* HuC-3 の時計：256 ニブルのメモリ、場所、命令、答え。h3Now は今の時刻（命令 0x60 で $00〜$05 へ） */
    uint8_t h3Nib[256], h3Addr, h3Cmd, h3Ans, h3Now[6]; int h3Copies, h3TimeWrites, h3Busy, h3Other;
    /* TAMA5 の時計：4 ページ × 16 レジスタ。t5Clk = 直前の命令が時計を読んだ */
    uint8_t t5clk[64], t5clkOut; int t5Clk, t5ClockWrites;
} Cart;

static void gbm_flash(Cart *c, uint16_t a, uint8_t d) {
    if (d == 0xF0) { c->flashMode = 0; c->seq = 0; c->mapCount = 0; c->status = 0; c->hidWrite = 0; return; }
    if (c->seq == 0 && a == 0x5555 && d == 0xAA) { c->seq = 1; return; }
    if (c->seq == 1 && a == 0x2AAA && d == 0x55) { c->seq = 2; return; }
    if (c->seq == 2 && a == 0x0000 && d == 0x40 && c->hid60) { c->seq = 0; c->hidUnlocked = !c->protStuck; c->hid60 = 0; c->status = 1; return; }
    if (c->seq == 2 && a == 0x5555) {
        c->seq = 0;
        if (d == 0x90) { c->flashMode = 1; c->idReads++; }
        else if (d == 0x77) { if (++c->mapCount >= 2) c->flashMode = 2; }
        else if (d == 0xA0) { c->flashProgram++; c->armed = 1; }
        else if (d == 0x60) { c->hid60 = 1; }
        else if (d == 0x40 && c->hid60) { c->hidUnlocked = 1; c->hid60 = 0; c->status = 1; }
        else if (d == 0xE0 && c->hid60) { c->hidWrite = 1; c->hid60 = 0; }
        else if (d == 0x04 && c->hid60) {
            c->hidErase++; c->hid60 = 0;
            if (c->hidUnlocked) { memset(c->map, 0xFF, 0x80); c->status = 1; }   /* 地図の前半を消す */
        }
        else if (d == 0x80) { c->flashErase++; c->erase80 = 1; }
        else if (d == 0x10 && c->erase80) {   /* チップを消す */
            c->erase80 = 0;
            if (c->wpOff) {   /* 保護されたブロック 0 は残る */
                uint32_t from = (c->prot0 && !c->hidUnlocked) ? 0x20000u : 0;
                memset(c->rom + from, 0xFF, c->romLen - from); c->chipErases++; c->status = 1;
            }
        }
        return;
    }
    c->seq = 0;
}

static void cart_reset(Cart *c) {   /* カートのリセットの線（MBC だけが初めに戻る） */
    c->bankLo = 1; c->bankHi = 0; c->ramBank = 0; c->ramOn = 0; c->mbc1Mode = 0;
    c->mmmMapped = 0; c->mmmBase = 0; c->mmmSel = 0;
    c->hidUnlocked = 0;
}

static void cart_write(Cart *c, uint32_t a, uint8_t v) {
    if (a < 0x2000) c->lastLow = v;
    if (a >= 0x0120 && a <= 0x013F && c->kind != CART_GBMEM) c->winTouch++;
    if (c->kind == CART_MMM01) {
        if (a >= 0xA000 && a < 0xC000) { c->ramWrites++; return; }
        if (a >= 0x4000 && a < 0x6000) c->ramBank = v & 3;
        if (!c->mmmMapped) {
            if (a < 0x2000) { c->ramOn = (v & 0x0F) == 0x0A; if (v & 0x40) c->mmmMapped = 1; }
            else if (a < 0x4000) c->mmmBase = v & 0xE0;
        } else if (a >= 0x2000 && a < 0x4000) c->mmmSel = v & 0x1F;
        return;
    }
    if (c->kind == CART_MBC3 && a >= 0xA000 && a < 0xC000 && c->ramBank >= 8) { c->rtcWrites++; return; }
    if (c->kind == CART_HUC3 && a >= 0xA000 && a < 0xC000 && (c->lastLow == 0x0B || c->lastLow == 0x0D)) {
        if (c->lastLow == 0x0B) { c->h3Cmd = v; return; }
        if (v != 0xFE) return;
        uint8_t k = c->h3Cmd >> 4, n = c->h3Cmd & 15;   /* 合図で命令が動く */
        if (k == 1) { c->h3Ans = c->h3Nib[c->h3Addr] & 15; c->h3Addr++; }
        else if (k == 4) c->h3Addr = (uint8_t)((c->h3Addr & 0xF0) | n);
        else if (k == 5) c->h3Addr = (uint8_t)((n << 4) | (c->h3Addr & 0x0F));
        else if (c->h3Cmd == 0x60) { memcpy(c->h3Nib, c->h3Now, 6); c->h3Copies++; }
        else if (k == 3 || c->h3Cmd == 0x61 || c->h3Cmd == 0x62) c->h3TimeWrites++;
        else c->h3Other++;
        c->h3Busy = 3;   /* しばらく用意ができない */
        return;
    }
    if (c->kind == CART_MBC3 && a >= 0x6000 && a < 0x8000) {   /* 0 → 1 で今の時刻を写し取る */
        if (c->latchPrev == 0 && v == 1) { memcpy(c->rtcL, c->rtc, 5); c->latches++; }
        c->latchPrev = v; return;
    }
    if (a >= 0xA000 && a < 0xC000) {   /* RAM へは、どのテストでも書かない */
        c->ramWrites++;
        if (c->ramOn && c->kind != CART_GBMEM) c->ram[(c->ramBank * 0x2000 + (a - 0xA000)) % 0x8000] = v;
        return;
    }
    if (c->kind == CART_GBMEM && a >= 0x0120 && a <= 0x013F) {
        if (a == 0x013F && v == 0xA5) {
            uint8_t cmd = c->win[0];
            if (cmd == 0x09 && c->win[1] == 0xAA && c->win[2] == 0x55) c->winOpen = 1;
            else if (c->winOpen) {
                if (cmd == 0x11) { c->winMbc = 1; c->mbcOff = 0; }
                else if (cmd == 0x10) { c->winMbc = 0; c->mbcOff = 1; }
                else if (cmd == 0x0A && c->win[5] == 0x62 && c->win[6] == 0x04) c->wpStep = 1;
                else if (cmd == 0x02 && c->wpStep) { c->wpOff = 1; c->wpStep = 0; }
                else if (cmd == 0x04) c->full = 1;
                else if (cmd == 0x08) c->winOpen = 0;
                else if (cmd == 0x0F) gbm_flash(c, (uint16_t)(c->win[5] << 8 | c->win[6]), c->win[7]);
            }
            return;
        }
        if ((a == 0x0123 || a == 0x0124) || (a == 0x0121 && v != 0xAA) || (a == 0x0122 && v != 0x55)) c->badWin++;
        c->win[a - 0x0120] = v;
        return;
    }
    if (c->kind == CART_GBMEM && a >= 0x4000 && a < 0x6000 && v < 0x10 && !c->mbcOff) c->ramBank = v;   /* MBC5 の RAM バンク */
    if (c->kind == CART_GBMEM && a >= 0x4000 && a < 0x8000) {   /* フラッシュへの直接の書き込み */
        if (v == 0xFF) c->status = 1;
        else if (v == 0xF0) { c->status = 0; c->flashMode = 0; }
        return;
    }
    if (c->kind == CART_GBMEM && c->mbcOff && a < 0x4000) {   /* MBC を止めている間は 0 番バンクもフラッシュへ */
        if (v == 0xFF) c->status = 1;
        else if (v == 0xF0) { c->status = 0; c->flashMode = 0; }
        return;
    }   /* MBC への書き込みは止められている */
    if (c->kind == CART_GBMEM && a < 0x80 && v == 0xFF && c->hidUnlocked) c->status = 1;   /* 地図に書いたあとの状態の読み */
    if (c->kind == CART_GBMEM && a < 0x80 && v == 0xF0) { c->status = 0; c->flashMode = 0; }
    if (a < 0x2000) { c->ramOn = (v & 0x0F) == 0x0A; return; }
    if (c->kind == CART_MBC1 || c->kind == CART_MBC1M) {
        if (a < 0x4000) c->bankLo = v & 0x1F;
        else if (a < 0x6000) { c->bankHi = v & 3; c->ramBank = v & 3; }
        else if (a < 0x8000) c->mbc1Mode = v & 1;
        return;
    }
    if (c->kind == CART_MBC7 && a >= 0x4000 && a < 0x6000) { c->mbc7Ram2 = v == 0x40; return; }
    if (a < 0x3000) c->bankLo = v;
    else if (a < 0x4000) c->bankHi = v & 1;
    else if (a < 0x6000) c->ramBank = v & 0x0F;
}

static void tama5_sram_write(Cart *c, uint32_t a, uint8_t v) {
    if (a == 0xA001) { c->t5reg = v & 0x0F; if (v == 0x0A) c->t5on = 1; return; }
    if (a == 0xA000) {
        c->t5regs[c->t5reg] = v & 0x0F;
        if (c->t5reg == 6 && ((v >> 1) & 7) == 0) c->t5WriteCmd++;   /* 0 番の命令 = RAM へ書く */
        if (c->t5reg == 6 && v != 8) c->t5Clk = 0;
        if (c->t5reg == 7 && c->t5regs[6] == 8) {   /* 時計の命令：奇数 = 読む、偶数 = 書く */
            if (v & 1) { c->t5clkOut = c->t5clk[((v >> 1) & 3) * 16 + c->t5regs[4]] & 15; c->t5Clk = 1; }
            else c->t5ClockWrites++;
        }
    }
}

static uint8_t cart_read_rom(Cart *c, uint32_t a) {
    if (c->kind == CART_TAMA5) {
        if (a < 0x4000) return c->rom[a];
        uint32_t bank = (uint32_t)(c->t5regs[1] << 4 | c->t5regs[0]);
        return c->rom[(bank * 0x4000 + a - 0x4000) % c->romLen];
    }
    if (c->kind == CART_MMM01) {
        uint32_t nb = c->romLen / 0x4000, bank;
        if (!c->mmmMapped) return c->rom[(nb - 2) * 0x4000 + a];   /* メニュー（最後の 32KB） */
        if (a < 0x4000) bank = c->mmmBase;
        else { bank = c->mmmBase + (c->mmmSel ? c->mmmSel : 1); a -= 0x4000; }
        return c->rom[(bank * 0x4000 + a) % c->romLen];
    }
    if (c->kind == CART_GBMEM && c->status && a < 0x8000) return 0x80;
    if (c->kind == CART_GBMEM && c->flashMode == 1) { c->flashMode = 1; return (a & 1) ? 0x89 : 0xC2; }
    if (c->kind == CART_GBMEM && c->flashMode == 2) return c->map[a & 0xFF];
    uint32_t bank;
    if (c->kind == CART_MBC1M) {   /* 詰め合わせの線のつなぎ方 */
        uint32_t lo = c->bankLo ? c->bankLo : 1;
        if (a < 0x4000) bank = c->mbc1Mode ? (c->bankHi << 4) : 0;
        else { bank = c->bankHi << 4 | (lo & 0x0F); a -= 0x4000; }
        return c->rom[(bank * 0x4000 + a) % c->romLen];
    }
    if (a < 0x4000) {
        bank = (c->kind == CART_MBC1 && c->mbc1Mode) ? (c->bankHi << 5) : 0;
    } else {
        if (c->kind == CART_MBC1) { uint32_t lo = c->bankLo ? c->bankLo : 1; bank = c->bankHi << 5 | lo; }
        else bank = c->bankHi << 8 | c->bankLo;
        a -= 0x4000;
    }
    return c->rom[(bank * 0x4000 + a) % c->romLen];
}
static uint8_t cart_read_ram(Cart *c, uint32_t a) {
    if (c->kind == CART_TAMA5) {
        uint32_t i = (uint32_t)((c->t5regs[6] & 1) << 4 | c->t5regs[7]) & 31;
        if (c->t5reg == 0x0D) return (uint8_t)(0xF0 | (c->t5ram[i] >> 4));
        if (c->t5reg == 0x0C && c->t5Clk) return (uint8_t)(0xF0 | c->t5clkOut);
        if (c->t5reg == 0x0C) return (uint8_t)(0xF0 | (c->t5ram[i] & 15));
        return (uint8_t)(c->t5on ? 0xF1 : 0xF0);
    }
    if (c->kind == CART_HUC3 && c->lastLow == 0x0D) { if (c->h3Busy) { c->h3Busy--; return 0xFE; } return 0xFF; }
    if (c->kind == CART_HUC3 && c->lastLow == 0x0C) return (uint8_t)(0xF0 | c->h3Ans);
    if (!c->ramOn || a < 0xA000 || a >= 0xC000) return 0xFF;
    if (c->kind == CART_MBC3 && c->ramBank >= 8) return c->ramBank <= 0x0C ? c->rtcL[c->ramBank - 8] : 0xFF;
    return c->ram[(c->ramBank * 0x2000 + (a - 0xA000)) % 0x8000];
}

/* ------------------------------------------------------------------ 偽の GBxCart RW */

typedef struct Dev {
    int fd;
    Cart *cart;
    uint8_t pcb, ofw; char cfw; uint16_t fwVer;
    int silent;
    uint32_t addr, tsize; uint8_t access, cartMode, wePin; int programmed, failProgram;
    int modeDmg, volt5, mbcResets, reads;
    int dropAt, dropBig, dropAll, flaky;   /* 受け取りこぼしのまね：その回だけ／0x80 より大きいとき／いつも半分しか送らない */
    pthread_t th;
} Dev;

static int rd(int fd, uint8_t *b, uint32_t n) {
    while (n) { ssize_t r = read(fd, b, n); if (r <= 0) return -1; b += r; n -= (uint32_t)r; }
    return 0;
}
static void wrb(int fd, const uint8_t *b, uint32_t n) { while (n) { ssize_t w = write(fd, b, n); if (w <= 0) return; b += w; n -= (uint32_t)w; } }
static uint32_t gbe32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }

static void *dev_main(void *arg) {
    Dev *d = arg;
    uint8_t c, b[16], out[0x1000];
    while (rd(d->fd, &c, 1) == 0) {
        if (d->silent) continue;
        switch (c) {
        case GBX_CMD_OFW_PCB_VER: wrb(d->fd, &d->pcb, 1); break;
        case GBX_CMD_OFW_FW_VER: wrb(d->fd, &d->ofw, 1); break;
        case GBX_CMD_QUERY_FW_INFO: {
            uint8_t r[9] = { 8, (uint8_t)d->cfw, (uint8_t)(d->fwVer >> 8), (uint8_t)d->fwVer, d->pcb, 0x5F, 0x00, 0x00, 0x00 };
            wrb(d->fd, r, 9); break;
        }
        case GBX_CMD_SET_MODE_DMG: d->modeDmg++; break;
        case GBX_CMD_SET_VOLTAGE_5V: d->volt5++; break;
        case GBX_CMD_SET_VARIABLE:
            if (rd(d->fd, b, 9)) return 0;
            if (b[0] == 4 && gbe32(b + 1) == GBX_VAR32_ADDRESS) d->addr = gbe32(b + 5);
            else if (b[0] == 2 && gbe32(b + 1) == GBX_VAR16_TRANSFER_SIZE) d->tsize = gbe32(b + 5);
            else if (b[0] == 1 && gbe32(b + 1) == GBX_VAR8_DMG_ACCESS_MODE) d->access = (uint8_t)gbe32(b + 5);
            else if (b[0] == 1 && gbe32(b + 1) == GBX_VAR8_CART_MODE) d->cartMode = (uint8_t)gbe32(b + 5);
            else if (b[0] == 1 && gbe32(b + 1) == GBX_VAR8_FLASH_WE_PIN) d->wePin = (uint8_t)gbe32(b + 5);
            break;
        case GBX_CMD_DMG_MBC_RESET: { uint8_t ack = 1; d->mbcResets++; cart_reset(d->cart); wrb(d->fd, &ack, 1); break; }
        case GBX_CMD_DMG_CART_WRITE:
            if (rd(d->fd, b, 5)) return 0;
            cart_write(d->cart, gbe32(b), b[4]);
            break;
        case GBX_CMD_DMG_CART_READ:
            d->reads++;
            for (uint32_t i = 0; i < d->tsize && i < sizeof out; i++)
                out[i] = d->access == GBX_ACCESS_RAM_READ ? cart_read_ram(d->cart, d->addr + i) : cart_read_rom(d->cart, d->addr + i);
            {
                uint32_t n = d->tsize;
                if ((d->dropAt && d->reads == d->dropAt) || (d->dropBig && n > 0x80) || d->dropAll) n /= 2;
                wrb(d->fd, out, n);
            }
            d->addr += d->tsize;
            break;
        case GBX_CMD_DMG_CART_WRITE_SRAM: {
            uint8_t v, ack = 1;
            if (rd(d->fd, &v, 1)) return 0;
            if (d->cart->kind == CART_TAMA5) tama5_sram_write(d->cart, d->addr, v);
            else d->cart->ramWrites++;
            wrb(d->fd, &ack, 1);
            break;
        }
        case GBX_CMD_DMG_MBC7_READ_EEPROM: {
            uint8_t o[32];
            Cart *c = d->cart;
            int ok = c->kind == CART_MBC7 && c->ramOn && c->mbc7Ram2;
            for (uint32_t i = 0; i < 32; i++) o[i] = ok ? c->eeprom[(d->addr + i) % 512] : 0xFF;
            if (d->flaky) o[(c->eepromReads * 5) % 32] ^= 0x55;
            c->eepromReads++;
            wrb(d->fd, o, 32);
            d->addr += 32;
            break;
        }
        case GBX_CMD_DMG_MMSA_WRITE: {
            uint8_t data[0x100], ack = 1;
            if (d->tsize > sizeof data || rd(d->fd, data, d->tsize)) return 0;
            Cart *c = d->cart;
            if (c->armed && c->wpOff && d->wePin == 1 && !d->failProgram && c->hidWrite && c->hidUnlocked && d->addr < 0x80 && d->tsize <= 0x80) {
                for (uint32_t i = 0; i < d->tsize; i++) c->map[(d->addr + i) & 0xFF] &= data[i];   /* 地図に書く（ビットを落とすだけ） */
                c->mapWrites++;
            } else if (c->armed && c->wpOff && d->wePin == 1 && !d->failProgram && !c->hidWrite && d->addr < 0x8000) {
                uint32_t base = d->addr < 0x4000 ? d->addr : (c->bankHi << 8 | c->bankLo) * 0x4000 + (d->addr - 0x4000);
                if (!(c->prot0 && !c->hidUnlocked && base < 0x20000)) {   /* 保護されたブロック 0 には書けない */
                    for (uint32_t i = 0; i < d->tsize; i++) c->rom[(base + i) % c->romLen] &= data[i];
                    d->programmed++;
                }
            }
            c->armed = 0;
            wrb(d->fd, &ack, 1);
            break;
        }
        default: break;   /* 知らない命令は黙って捨てる */
        }
    }
    return 0;
}

static char portName[32];
static void dev_start(Dev *d, Cart *cart) {
    int sv[2];
    socketpair(AF_UNIX, SOCK_STREAM, 0, sv);
    if (!d->pcb) d->pcb = 4;
    if (!d->cfw) d->cfw = 'L';
    if (!d->fwVer && d->cfw == 'L') d->fwVer = 1;
    d->fd = sv[1]; d->cart = cart;
    snprintf(portName, sizeof portName, "fd:%d", sv[0]);
    pthread_create(&d->th, 0, dev_main, d);
}
static void dev_stop(Dev *d) { shutdown(d->fd, SHUT_RDWR); pthread_join(d->th, 0); close(d->fd); }

/* ------------------------------------------------------------------ 本体の真似 */

static char lastLog[512]; static int nLogs, cancelAt; static uint32_t lastDone, lastTotal;
static char allLogs[8192];
static void h_log(void *u, const char *t) {
    (void)u; nLogs++;
    snprintf(lastLog, sizeof lastLog, "%s", t);
    strncat(allLogs, t, sizeof allLogs - strlen(allLogs) - 2); strcat(allLogs, "\n");
}
static void h_prog(void *u, uint32_t d, uint32_t t) { (void)u; lastDone = d; lastTotal = t; }
static int h_cancel(void *u) { (void)u; return cancelAt && lastDone >= (uint32_t)cancelAt; }
static DumperHost H = { 0, h_prog, h_log, h_cancel };
static void reset_host(void) { lastLog[0] = 0; allLogs[0] = 0; nLogs = 0; cancelAt = 0; lastDone = lastTotal = 0; }

static void make_rom(uint8_t *rom, uint32_t len, uint8_t type, uint8_t romSize, uint8_t ramSize, const char *title) {
    for (uint32_t i = 0; i < len; i++) rom[i] = (uint8_t)(i * 7 + (i >> 14) * 13);
    for (uint32_t b = 0; b < len / 0x4000; b++) rom[b * 0x4000 + 0x2000] = (uint8_t)b;   /* バンクの印 */
    memset(rom + 0x134, 0, 16);
    memcpy(rom + 0x134, title, strlen(title));
    rom[0x147] = type; rom[0x148] = romSize; rom[0x149] = ramSize;
    uint8_t x = 0;
    for (int i = 0x134; i <= 0x14C; i++) x = (uint8_t)(x - rom[i] - 1);
    rom[0x14D] = x;
}

static Cart *new_cart(CartKind k, uint32_t romLen, uint8_t type, uint8_t romSize, uint8_t ramSize, const char *title) {
    Cart *c = calloc(1, sizeof *c);
    c->kind = k; c->romLen = romLen; c->rom = malloc(romLen);
    make_rom(c->rom, romLen, type, romSize, ramSize, title);
    if (k == CART_MMM01)   /* 電源を入れたときに見えるメニューにも、ヘッダーを置く */
        memcpy(c->rom + romLen - 0x8000 + 0x100, c->rom + 0x100, 0x50);
    if (k == CART_MBC1M)   /* 区画ごとに、それぞれのゲームのヘッダー（ロゴの欄は同じ） */
        for (uint32_t g = 1; g < 4; g++) memcpy(c->rom + g * 0x40000 + 0x100, c->rom + 0x100, 0x50);
    for (uint32_t i = 0; i < sizeof c->ram; i++) c->ram[i] = (uint8_t)(i ^ 0x5A);
    for (uint32_t i = 0; i < sizeof c->t5ram; i++) c->t5ram[i] = (uint8_t)(0x91 + i * 13);
    for (uint32_t i = 0; i < sizeof c->eeprom; i++) c->eeprom[i] = (uint8_t)(i * 7 + 3);
    for (uint32_t i = 0; i < sizeof c->map; i++) c->map[i] = (uint8_t)(0x30 + i);
    c->prot0 = k == CART_GBMEM;
    c->bankLo = 1;
    return c;
}
static void free_cart(Cart *c) { free(c->rom); free(c); }

/* 返事のない書き込みは、偽の機械が後から片付ける。状態を見る前に少し待つ */
static void settle(void) { struct timespec t = { 0, 100000000L }; nanosleep(&t, 0); }

static const DumperApi *A;
static DumperSession *open_dev(Dev *d, Cart *c, int *rc) {
    DumperSession *s = 0;
    dev_start(d, c);
    *rc = A->open(&H, portName, &s);
    return s;
}

/* ------------------------------------------------------------------ 場面 */

static void t_info(void) {
    const DumperInfo *i = dumper_info();
    CHECK(i->apiVersion == DUMPER_API_VERSION, "api");
    CHECK(strcmp(i->systems, "gb,gbc") == 0, "systems");
    CHECK((i->caps & DUMPER_CAP_RESTORE) == 0 && (i->caps & DUMPER_CAP_FLASH) && (i->caps & DUMPER_CAP_MAPW), "W1・W2（地図の空き項目）");
    CHECK(DUMPER_HAS(A, dumpMap), "dumpMap がある");
    CHECK(DUMPER_HAS(A, writeMap) && DUMPER_HAS(A, writeFlash) && !DUMPER_HAS(A, restoreSave), "地図は書ける・セーブはまだ書かない");
}

static void t_open_l1(void) {
    reset_host();
    Dev d = { 0 }; Cart *c = new_cart(CART_MBC5, 0x40000, 0x1B, 3, 3, "TESTMBC5");
    int rc; DumperSession *s = open_dev(&d, c, &rc);
    CHECK(rc == DUMPER_OK && s, "open rc=%d", rc);
    CHECK(strstr(allLogs, "v1.3 / Firmware L1") != 0, "log: %s", allLogs);
    CHECK(d.modeDmg == 0 && d.reads == 0, "open は問い合わせだけ");
    int rc2; DumperSession *s2 = 0; rc2 = A->open(&H, portName, &s2);
    CHECK(rc2 == DUMPER_E_DEVICE && !s2, "二重に開かない");
    A->close(s); dev_stop(&d); free_cart(c);
}

static void t_open_refuse(void) {
    reset_host();
    Dev d = { 0 }; d.ofw = 30; d.cfw = ' ';
    Cart *c = new_cart(CART_MBC5, 0x40000, 0x1B, 3, 3, "X");
    int rc; DumperSession *s = open_dev(&d, c, &rc);
    CHECK(rc == DUMPER_E_UNSUPPORTED && !s, "公式ファームは断る rc=%d", rc);
    CHECK(strstr(allLogs, "Firmware R30") != 0, "log: %s", allLogs);
    dev_stop(&d);

    reset_host();
    Dev d2 = { 0 }; d2.fwVer = 12;
    s = open_dev(&d2, c, &rc);
    CHECK(rc == DUMPER_E_UNSUPPORTED && !s, "L12 は断る rc=%d", rc);
    dev_stop(&d2);

    reset_host();
    Dev d3 = { 0 }; d3.pcb = 6;
    s = open_dev(&d3, c, &rc);
    CHECK(rc == DUMPER_E_UNSUPPORTED && !s, "v1.4 は断る rc=%d", rc);
    dev_stop(&d3);

    reset_host();
    Dev d4 = { 0 }; d4.silent = 1;
    s = open_dev(&d4, c, &rc);
    CHECK(rc == DUMPER_E_NO_DEVICE && !s, "黙る機械 rc=%d", rc);
    dev_stop(&d4);

    reset_host();
    s = 0; rc = A->open(&H, "", &s);
    CHECK(rc == DUMPER_E_NO_DEVICE && !s, "ポートなし");
    free_cart(c);
}

static void t_rom(CartKind k, uint32_t len, uint8_t type, uint8_t rs, const char *title) {
    reset_host();
    Dev d = { 0 }; Cart *c = new_cart(k, len, type, rs, 0, title);
    int rc; DumperSession *s = open_dev(&d, c, &rc);
    uint8_t *buf = malloc(len); uint32_t size = 0;
    rc = A->dumpRom(s, &H, 0, buf, len, &size);
    CHECK(rc == DUMPER_OK && size == len, "%s rc=%d size=%u log=%s", title, rc, size, lastLog);
    CHECK(size == len && memcmp(buf, c->rom, len) == 0, "%s 中身が合う", title);
    CHECK(lastDone == len && lastTotal == len, "%s 進み具合 %u/%u", title, lastDone, lastTotal);
    CHECK(c->flashProgram == 0 && c->flashErase == 0 && c->ramWrites == 0, "%s 書き込みなし", title);
    CHECK(d.mbcResets >= 1 && d.volt5 == 1, "%s 準備", title);
    if (k == CART_GBMEM) CHECK(strstr(allLogs, "GB メモリカートリッジ") != 0, "log: %s", allLogs);
    if (k == CART_MBC1M) CHECK(strstr(allLogs, "MBC1M") != 0, "MBC1M と見分けた: %s", allLogs);
    if (k == CART_MMM01) {
        settle();
        CHECK(c->winTouch == 0, "MMM01 に GB メモリの問い合わせを送らない");
        CHECK(!c->mmmMapped, "読み終わったらメニューが見える状態に戻す");
        CHECK(strstr(allLogs, "MMM01 として読みます") != 0, "log");
    }
    if (k == CART_MBC1) CHECK(strstr(allLogs, "MBC1M") == 0, "ふつうの MBC1 を MBC1M と間違えない");
    else { settle(); CHECK(!c->ramOn, "%s ID の問い合わせは無害", title); }
    uint32_t small = 0;
    rc = A->dumpRom(s, &H, 0, buf, len - 1, &small);
    CHECK(rc == DUMPER_E_TOO_SMALL && small == len, "%s TOO_SMALL", title);
    free(buf);
    A->close(s); dev_stop(&d); free_cart(c);
}

static void t_rom_badheader(void) {
    reset_host();
    Dev d = { 0 }; Cart *c = new_cart(CART_MBC5, 0x40000, 0x1B, 3, 3, "BAD");
    c->rom[0x14D] ^= 1;
    int rc; DumperSession *s = open_dev(&d, c, &rc);
    uint8_t *buf = malloc(0x40000); uint32_t size = 7;
    rc = A->dumpRom(s, &H, 0, buf, 0x40000, &size);
    CHECK(rc == DUMPER_E_NO_CART && size == 0, "ヘッダー NG rc=%d", rc);
    CHECK(strstr(allLogs, "ヘッダー検査 NG") != 0, "log");
    free(buf); A->close(s); dev_stop(&d); free_cart(c);
}

static void t_rom_cancel(void) {
    reset_host();
    Dev d = { 0 }; Cart *c = new_cart(CART_MBC5, 0x40000, 0x1B, 3, 3, "CANCEL");
    int rc; DumperSession *s = open_dev(&d, c, &rc);
    uint8_t *buf = malloc(0x40000); uint32_t size = 0;
    cancelAt = 0x8000;
    rc = A->dumpRom(s, &H, 0, buf, 0x40000, &size);
    CHECK(rc == DUMPER_E_CANCELLED && size == 0, "中止 rc=%d", rc);
    free(buf); A->close(s); dev_stop(&d); free_cart(c);
}

/* 途中で届かない分があっても、立て直して最後まで正しく読む */
static void t_rom_recover(int mode) {
    reset_host();
    Dev d = { 0 }; Cart *c = new_cart(CART_MBC5, 0x20000, 0x1B, 2, 0, "RECOVER");
    if (mode == 0) d.dropAt = 12; else if (mode == 1) d.dropBig = 1; else d.dropAll = 1;
    int rc; DumperSession *s = open_dev(&d, c, &rc);
    uint8_t *buf = malloc(0x20000); uint32_t size = 0;
    rc = A->dumpRom(s, &H, 0, buf, 0x20000, &size);
    if (mode < 2) {
        CHECK(rc == DUMPER_OK && size == 0x20000 && memcmp(buf, c->rom, 0x20000) == 0, "立て直し%d rc=%d log=%s", mode, rc, allLogs);
        CHECK(strstr(allLogs, "回読み直しました") != 0, "読み直しをログに出す: %s", allLogs);
    } else {
        CHECK(rc != DUMPER_OK, "ずっと足りないなら失敗にする");
        CHECK(strstr(allLogs, "くわしく：番地 0x") != 0, "どこで止まったかをログに出す: %s", allLogs);
    }
    free(buf);
    A->close(s); dev_stop(&d); free_cart(c);
}

static void t_save(void) {
    reset_host();
    Dev d = { 0 }; Cart *c = new_cart(CART_MBC5, 0x40000, 0x1B, 3, 3, "SAVE5");
    int rc; DumperSession *s = open_dev(&d, c, &rc);
    uint8_t buf[0x8000]; uint32_t size = 0;
    DumperCart dc = { sizeof dc, "gb", c->rom, 0x150, 0 };
    rc = A->dumpSave(s, &H, &dc, buf, sizeof buf, &size);
    CHECK(rc == DUMPER_OK && size == 0x8000, "save rc=%d size=%u %s", rc, size, lastLog);
    CHECK(memcmp(buf, c->ram, 0x8000) == 0, "セーブの中身");
    settle();
    CHECK(!c->ramOn, "RAM を閉じた");
    CHECK(c->ramWrites == 0, "RAM には書かない");
    /* 違うカート */
    uint8_t other[0x150]; memcpy(other, c->rom, 0x150); other[0x134] ^= 1;
    DumperCart dc2 = { sizeof dc2, "gb", other, 0x150, 0 };
    rc = A->dumpSave(s, &H, &dc2, buf, sizeof buf, &size);
    CHECK(rc == DUMPER_E_NO_CART, "違うカートは断る rc=%d", rc);
    A->close(s); dev_stop(&d); free_cart(c);

    reset_host();
    Dev d2 = { 0 }; Cart *g = new_cart(CART_GBMEM, 0x100000, 0x19, 5, 0, "NP M-MENU MENU");
    s = open_dev(&d2, g, &rc);
    rc = A->dumpSave(s, &H, 0, buf, sizeof buf, &size);
    CHECK(rc == DUMPER_E_TOO_SMALL && size == 0x20000, "GB メモリのセーブは 128KB rc=%d size=%u", rc, size);
    A->close(s); dev_stop(&d2); free_cart(g);
}

static void t_map(void) {
    reset_host();
    Dev d = { 0 }; Cart *g = new_cart(CART_GBMEM, 0x100000, 0x19, 5, 0, "NP M-MENU MENU");
    int rc; DumperSession *s = open_dev(&d, g, &rc);
    uint8_t buf[0x100]; uint32_t size = 0;
    rc = A->dumpMap(s, &H, 0, buf, 0x80, &size);
    CHECK(rc == DUMPER_E_TOO_SMALL && size == 0x100, "地図 TOO_SMALL");
    rc = A->dumpMap(s, &H, 0, buf, sizeof buf, &size);
    CHECK(rc == DUMPER_OK && size == 0x100, "地図 rc=%d %s", rc, lastLog);
    CHECK(memcmp(buf, g->map, 0x100) == 0, "地図の中身");
    settle();
    CHECK(g->flashMode == 0, "読み出しの状態に戻した");
    CHECK(g->flashProgram == 0 && g->flashErase == 0, "書かない・消さない");
    /* 地図のあとでも ROM が読める */
    uint8_t *rom = malloc(0x100000); uint32_t rsz = 0;
    rc = A->dumpRom(s, &H, 0, rom, 0x100000, &rsz);
    CHECK(rc == DUMPER_OK && memcmp(rom, g->rom, 0x100000) == 0, "地図のあとの ROM rc=%d", rc);
    free(rom);
    A->close(s); dev_stop(&d); free_cart(g);

    reset_host();
    Dev d2 = { 0 }; Cart *c = new_cart(CART_MBC5, 0x40000, 0x1B, 3, 3, "RETAIL");
    s = open_dev(&d2, c, &rc);
    rc = A->dumpMap(s, &H, 0, buf, sizeof buf, &size);
    CHECK(rc == DUMPER_E_UNSUPPORTED, "市販のカートに地図はない rc=%d", rc);
    A->close(s); dev_stop(&d2); free_cart(c);
}

/* まるごと消して書き直す：確かめてから消し、全部書いて地図も書き直し、読み戻す */
static void t_rewrite(void) {
    reset_host();
    Dev d = { 0 }; Cart *g = new_cart(CART_GBMEM, 0x100000, 0x19, 5, 0, "NP M-MENU MENU");
    memset(g->map + 6, 0xFF, 0x6E - 6);
    for (int i = 0x6E; i < 0x80; i++) g->map[i] = (uint8_t)(0x30 + i);
    static uint8_t img[0x100000]; memcpy(img, g->rom, 0x100000);
    memset(img + 0x40000, 0xFF, 0xC0000);           /* ブロック 2 から後ろは空にする */
    for (int i = 0; i < 0x20000; i++) img[0x20000 + i] = (uint8_t)(i * 7 + 3);   /* ブロック 1 を書き換える */
    uint8_t m[128]; memcpy(m, g->map, 128);
    m[3] = 0x10; m[4] = 0x04; m[5] = 0x00;          /* 項目 1 の値を変える（消さないと書けない形） */
    memcpy(m + 0x54, "20261219052200MUPP", 18);
    int rc; uint32_t w = 0; DumperSession *s = open_dev(&d, g, &rc);

    img[0x0110] ^= 0xFF;
    rc = A->rewriteAll(s, &H, 0, img, 0x100000, m, 128, &w);
    CHECK(rc == DUMPER_E_UNSUPPORTED && g->chipErases == 0, "メニューの頭が違えば消さない");
    img[0x0110] ^= 0xFF;
    m[0x70] ^= 1;
    rc = A->rewriteAll(s, &H, 0, img, 0x100000, m, 128, &w);
    CHECK(rc == DUMPER_E_UNSUPPORTED && g->chipErases == 0, "地図の後ろが違えば消さない");
    m[0x70] ^= 1;
    rc = A->rewriteAll(s, &H, 0, img, 0x80000, m, 128, &w);
    CHECK(rc == DUMPER_E_UNSUPPORTED && g->chipErases == 0, "1MB でなければ消さない");

    rc = A->rewriteAll(s, &H, 0, img, 0x100000, m, 128, &w);
    CHECK(rc == DUMPER_OK && w == 0x100000, "書き直し rc=%d %s", rc, lastLog);
    CHECK(g->chipErases == 1 && g->hidErase == 1, "チップと地図を一度ずつ消す");
    CHECK(memcmp(g->rom, img, 0x100000) == 0, "フラッシュが書いた中身と同じ");
    CHECK(memcmp(g->map, m, 128) == 0, "地図が書いた中身と同じ");
    A->close(s); dev_stop(&d); free_cart(g);

    /* 保護が外れないと（2026-12-19 の実カートと同じ形）：ブロック 0 が残り、空の確かめで止まって、何も書かない */
    reset_host();
    { Dev d3 = { 0 }; Cart *k = new_cart(CART_GBMEM, 0x100000, 0x19, 5, 0, "NP M-MENU MENU");
      memset(k->map + 6, 0xFF, 0x6E - 6);
      for (int i = 0x6E; i < 0x80; i++) k->map[i] = (uint8_t)(0x30 + i);
      uint8_t mk[128]; memcpy(mk, k->map, 128);
      static uint8_t keep0[0x20000]; memcpy(keep0, k->rom, 0x20000);
      k->protStuck = 1;
      int rc3; DumperSession *s3 = open_dev(&d3, k, &rc3);
      rc3 = A->rewriteAll(s3, &H, 0, img, 0x100000, mk, 128, &w);
      CHECK(rc3 == DUMPER_E_DEVICE && w == 0, "保護が外れなければ止まる rc=%d", rc3);
      CHECK(strstr(lastLog, "ブロック 0") && strstr(lastLog, "0x000000") && strstr(lastLog, "書き込みはまだしていません"), "止まった所（ブロック 0、0x000000）を出す：%s", lastLog);
      CHECK(memcmp(k->rom, keep0, 0x20000) == 0 && memcmp(k->map, mk, 128) == 0, "ブロック 0 と地図はそのまま（控えから戻せる）");
      A->close(s3); dev_stop(&d3); free_cart(k); }

    reset_host();
    Dev d2 = { 0 }; Cart *c = new_cart(CART_MBC5, 0x100000, 0x1B, 5, 3, "RETAIL");
    s = open_dev(&d2, c, &rc);
    rc = A->rewriteAll(s, &H, 0, img, 0x100000, m, 128, &w);
    CHECK(rc == DUMPER_E_UNSUPPORTED && c->flashErase == 0, "市販のカートは消さない");
    A->close(s); dev_stop(&d2); free_cart(c);
}

/* 自作のメニューを書く：メニューがないカート（8 ブロック全部で 1 本）を、まるごと書き直す。
   書く中身のブロック 0 は MUPPI MENU で、ロゴは今のカートから写したもの。地図の項目 0 は A8 00 00 */
static void t_rewrite_custom(void) {
    reset_host();
    Dev d = { 0 }; Cart *g = new_cart(CART_GBMEM, 0x100000, 0x1B, 5, 3, "BIG GAME");
    memset(g->map + 3, 0xFF, 0x6E - 3);
    g->map[0] = 0xB8; g->map[1] = 0x00; g->map[2] = 0x00;   /* 項目 0：今の 1 本（MBC5 1 MB） */
    for (int i = 0x6E; i < 0x80; i++) g->map[i] = (uint8_t)(0x30 + i);
    static uint8_t img[0x100000];
    memset(img, 0xFF, sizeof img);
    memcpy(img + 0x104, g->rom + 0x104, 0x30);              /* ロゴは今のカートから写す */
    memset(img + 0x134, 0, 15); memcpy(img + 0x134, "MUPPI MENU", 10);
    img[0x143] = 0x80; img[0x147] = 0x19; img[0x148] = 0x02; img[0x149] = 0x00; img[0x14B] = 0x33;
    { uint8_t x = 0; for (int i = 0x134; i <= 0x14C; i++) x = (uint8_t)(x - img[i] - 1); img[0x14D] = x; }
    for (int i = 0; i < 0x8000; i++) img[0x20000 + i] = (uint8_t)(i * 5 + 1);   /* ブロック 1 のゲーム */
    uint8_t m[128]; memcpy(m, g->map, 128);
    m[0] = 0xA8; m[1] = 0x00; m[2] = 0x00;                 /* 項目 0：自作のメニュー */
    m[3] = 0x00; m[4] = 0x04; m[5] = 0x00;                 /* 項目 1：ROM のみ 32 KB、ブロック 1 */
    int rc; uint32_t w = 0; DumperSession *s = open_dev(&d, g, &rc);
    img[0x0110] ^= 0xFF;                                    /* ロゴを写し忘れた形 */
    rc = A->rewriteAll(s, &H, 0, img, 0x100000, m, 128, &w);
    CHECK(rc == DUMPER_E_UNSUPPORTED && g->chipErases == 0, "ロゴが今のカートと違えば消さない（自作のメニューでも）");
    img[0x0110] ^= 0xFF;
    rc = A->rewriteAll(s, &H, 0, img, 0x100000, m, 128, &w);
    CHECK(rc == DUMPER_OK && w == 0x100000, "自作のメニューの書き直し rc=%d %s", rc, lastLog);
    CHECK(memcmp(g->rom, img, 0x100000) == 0 && memcmp(g->map, m, 128) == 0, "フラッシュと地図が書いた中身と同じ");
    CHECK(memcmp(g->rom + 0x134, "MUPPI MENU", 10) == 0 && g->map[0] == 0xA8, "メニューは MUPPI MENU、項目 0 は A8 00 00");
    A->close(s); dev_stop(&d); free_cart(g);
}

/* 途中で失敗して空になったカートを、控えから戻す */
static void t_restore(void) {
    reset_host();
    Dev d = { 0 }; Cart *g = new_cart(CART_GBMEM, 0x100000, 0x19, 5, 0, "NP M-MENU MENU");
    memset(g->map + 6, 0xFF, 0x6E - 6);
    for (int i = 0x6E; i < 0x80; i++) g->map[i] = (uint8_t)(0x30 + i);
    static uint8_t keep[0x100000]; memcpy(keep, g->rom, 0x100000);   /* 控え */
    uint8_t keepMap[128]; memcpy(keepMap, g->map, 128);
    static uint8_t img[0x100000]; memcpy(img, keep, 0x100000);
    memset(img + 0x40000, 0xFF, 0xC0000);
    uint8_t m[128]; memcpy(m, keepMap, 128);
    int rc; uint32_t w = 0; DumperSession *s = open_dev(&d, g, &rc);

    d.failProgram = 1;   /* 書けないカートのまね：消えたまま止まる */
    rc = A->rewriteAll(s, &H, 0, img, 0x100000, m, 128, &w);
    CHECK(rc == DUMPER_E_DEVICE && w == 0, "書けなければ止まる rc=%d", rc);
    int blank = 1; for (int i = 0; i < 0x100000; i++) if (g->rom[i] != 0xFF) { blank = 0; break; }
    CHECK(blank, "カートは空になっている");
    d.failProgram = 0;
    rc = A->rewriteAll(s, &H, 0, keep, 0x100000, keepMap, 128, &w);
    CHECK(rc == DUMPER_OK && w == 0x100000, "空のカートに控えを戻す rc=%d %s", rc, lastLog);
    CHECK(memcmp(g->rom, keep, 0x100000) == 0 && memcmp(g->map, keepMap, 128) == 0, "元どおり");

    uint8_t junk[0x100000]; memset(junk, 0x00, sizeof junk);
    rc = A->rewriteAll(s, &H, 0, junk, 0x100000, keepMap, 128, &w);
    CHECK(rc == DUMPER_E_UNSUPPORTED && memcmp(g->rom, keep, 0x100000) == 0, "ヘッダーの正しくない中身は書かない");
    A->close(s); dev_stop(&d); free_cart(g);
}

/* W3（名前一覧の空き欄）と W2（地図の空き項目）：空きにだけ、消さずに書く */
static void t_w2w3(void) {
    reset_host();
    Dev d = { 0 }; Cart *g = new_cart(CART_GBMEM, 0x100000, 0x19, 5, 0, "NP M-MENU MENU");
    memset(g->map + 6, 0xFF, 0x100 - 6);           /* 項目 0・1 だけ使っている */
    memset(g->rom + 0x1C400, 0xFF, 0xC00);         /* 欄 2〜7 は空き */
    static uint8_t romBefore[0x100000]; memcpy(romBefore, g->rom, 0x100000);
    int rc; DumperSession *s = open_dev(&d, g, &rc);
    uint8_t rec[512]; for (int i = 0; i < 512; i++) rec[i] = (uint8_t)(i * 13 + 1);
    uint32_t w = 0;
    rc = A->writeFlash(s, &H, 0, 0x1C400, rec, 512, &w);
    CHECK(rc == DUMPER_OK && w == 512 && memcmp(g->rom + 0x1C400, rec, 512) == 0, "W3 欄 2 rc=%d %s", rc, lastLog);
    CHECK(memcmp(g->rom, romBefore, 0x1C400) == 0 && memcmp(g->rom + 0x1C600, romBefore + 0x1C600, 0x100000 - 0x1C600) == 0, "欄 2 のほかは変わらない");
    rc = A->writeFlash(s, &H, 0, 0x1C000, rec, 512, &w);
    CHECK(rc == DUMPER_E_UNSUPPORTED, "欄 0（メニュー自身）は断る");
    rc = A->writeFlash(s, &H, 0, 0x1C300, rec, 512, &w);
    CHECK(rc == DUMPER_E_UNSUPPORTED, "欄の途中からは断る");
    rc = A->writeFlash(s, &H, 0, 0x1C200, rec, 512, &w);
    CHECK(rc == DUMPER_E_UNSUPPORTED && memcmp(g->rom + 0x1C200, romBefore + 0x1C200, 0x200) == 0, "使っている欄 1 には書かない");
    rc = A->writeFlash(s, &H, 0, 0x10000, rec, 512, &w);
    CHECK(rc == DUMPER_E_UNSUPPORTED, "メニューの本体には書かない");

    uint8_t m[128]; memcpy(m, g->map, 128);
    m[6] = 0x00; m[7] = 0x0C; m[8] = 0x00;          /* 項目 2 を足す */
    int pw = g->mapWrites;
    rc = A->writeMap(s, &H, 0, m, 128, &w);
    CHECK(rc == DUMPER_OK && w == 128 && memcmp(g->map, m, 128) == 0, "W2 地図 rc=%d %s", rc, lastLog);
    CHECK(g->mapWrites == pw + 1 && g->hidErase == 0 && g->flashErase == 0, "消さずに 1 ページだけ書く");
    rc = A->writeMap(s, &H, 0, m, 128, &w);
    CHECK(rc == DUMPER_OK && g->mapWrites == pw + 1, "同じ地図は書かない");
    uint8_t bad[128]; memcpy(bad, m, 128); bad[0] |= 0x01; if (bad[0] == m[0]) bad[0] = 0xFF;
    rc = A->writeMap(s, &H, 0, bad, 128, &w);
    CHECK(rc == DUMPER_E_UNSUPPORTED && g->mapWrites == pw + 1 && memcmp(g->map, m, 128) == 0, "ビットを立てる地図は断る");
    rc = A->writeMap(s, &H, 0, m, 256, &w);
    CHECK(rc == DUMPER_E_UNSUPPORTED, "128 バイトでなければ断る");
    A->close(s); dev_stop(&d); free_cart(g);
}

static void t_write(void) {
    reset_host();
    Dev d = { 0 }; Cart *g = new_cart(CART_GBMEM, 0x100000, 0x19, 5, 0, "NP M-MENU MENU");
    memset(g->rom + 0x60000, 0xFF, 0xA0000);
    uint8_t mapBefore[0x100]; memcpy(mapBefore, g->map, 0x100);
    uint8_t romBefore[0x60000]; memcpy(romBefore, g->rom, 0x60000);
    int rc; DumperSession *s = open_dev(&d, g, &rc);
    uint32_t len = 0x8000;
    uint8_t *data = malloc(len);
    for (uint32_t i = 0; i < len; i++) data[i] = (uint8_t)(i * 31 + 7);
    memset(data + 0x100, 0xFF, 0x80);   /* 全部 FF のページは書かない */
    uint32_t w = 0;
    rc = A->writeFlash(s, &H, 0, 0x60000, data, len, &w);
    CHECK(rc == DUMPER_OK && w == len, "W1 rc=%d w=0x%X %s", rc, w, lastLog);
    CHECK(memcmp(g->rom + 0x60000, data, len) == 0, "W1 中身");
    CHECK(d.programmed == (int)(len / 128) - 1, "書いたページ数 %d", d.programmed);
    CHECK(memcmp(g->rom, romBefore, 0x60000) == 0, "0x60000 より前は変わらない");
    CHECK(memcmp(g->map, mapBefore, 0x100) == 0 && g->flashErase == 0, "地図に触らない・消さない");
    CHECK(g->badWin == 0, "窓の 0x0121〜0x0124 を書き換えない");
    CHECK(lastDone == len, "進み具合");

    /* 同じ中身をもう一度：何も書かずに OK */
    int before = d.programmed; w = 0;
    rc = A->writeFlash(s, &H, 0, 0x60000, data, len, &w);
    CHECK(rc == DUMPER_OK && w == len && d.programmed == before, "同じ中身は書かない rc=%d", rc);

    /* 空いていない所 */
    uint8_t other[0x100]; memset(other, 0x11, sizeof other);
    before = d.programmed; w = 7;
    rc = A->writeFlash(s, &H, 0, 0x60000, other, sizeof other, &w);
    CHECK(rc == DUMPER_E_UNSUPPORTED && w == 0 && d.programmed == before, "空いていない所には書かない rc=%d", rc);

    /* 範囲の外・半端な大きさ */
    rc = A->writeFlash(s, &H, 0, 0x5FF80, other, 0x80, &w);
    CHECK(rc == DUMPER_E_UNSUPPORTED && d.programmed == before, "0x60000 より前は断る");
    rc = A->writeFlash(s, &H, 0, 0xFFF80, other, 0x100, &w);
    CHECK(rc == DUMPER_E_UNSUPPORTED, "1MB の外は断る");
    rc = A->writeFlash(s, &H, 0, 0x70000, other, 0x40, &w);
    CHECK(rc == DUMPER_E_UNSUPPORTED, "128 の倍数でなければ断る");

    /* 書き込みが効かない機械：読み戻しで止まる */
    d.failProgram = 1; w = 7;
    rc = A->writeFlash(s, &H, 0, 0x70000, other, 0x100, &w);
    CHECK(rc == DUMPER_E_DEVICE && w == 0, "読み戻しが合わなければ止める rc=%d w=%u", rc, w);
    CHECK(strstr(allLogs, "読み戻しが合いません") != 0, "log");
    d.failProgram = 0;

    /* 書いたあとでも ROM と地図が読める */
    uint8_t m[0x100]; uint32_t ms = 0;
    rc = A->dumpMap(s, &H, 0, m, sizeof m, &ms);
    CHECK(rc == DUMPER_OK && memcmp(m, mapBefore, 0x100) == 0, "書いたあとの地図");
    free(data); A->close(s); dev_stop(&d); free_cart(g);

    /* 市販のカートには書かない */
    reset_host();
    Dev d2 = { 0 }; Cart *c = new_cart(CART_MBC5, 0x100000, 0x1B, 5, 3, "RETAIL");
    s = open_dev(&d2, c, &rc);
    rc = A->writeFlash(s, &H, 0, 0x60000, other, 0x100, &w);
    CHECK(rc == DUMPER_E_UNSUPPORTED && d2.programmed == 0, "市販のカートは断る rc=%d", rc);
    A->close(s); dev_stop(&d2); free_cart(c);
}

static void t_huc1_save(void) {
    reset_host();
    Dev d = { 0 }; Cart *c = new_cart(CART_HUC1, 0x100000, 0xFF, 5, 3, "POKECARD");
    int rc; DumperSession *s = open_dev(&d, c, &rc);
    uint8_t buf[0x8000]; uint32_t size = 0;
    rc = A->dumpSave(s, &H, 0, buf, sizeof buf, &size);
    CHECK(rc == DUMPER_OK && size == 0x8000 && memcmp(buf, c->ram, 0x8000) == 0, "HuC-1 セーブ rc=%d %s", rc, lastLog);
    settle();
    CHECK(c->lastLow == 0x0E && c->ramWrites == 0, "HuC-1 は 0x0E で閉じる・RAM に書かない");
    CHECK(c->winTouch == 0, "HuC-1 に GB メモリの問い合わせを送らない");
    A->close(s); dev_stop(&d); free_cart(c);

    reset_host();
    Dev d2 = { 0 }; Cart *m = new_cart(CART_MMM01, 0x100000, 0x0D, 5, 3, "MOMOCOL2");
    s = open_dev(&d2, m, &rc);
    /* 1 つ目のゲームのヘッダーは、メニューとは違う（吸い出した ROM の先頭はこれ） */
    memcpy(m->rom + 0x134, "FIRSTGAME", 9);
    m->rom[0x147] = 0x01;
    { uint8_t x = 0; for (int i = 0x134; i < 0x14D; i++) x = (uint8_t)(x - m->rom[i] - 1); m->rom[0x14D] = x; }
    DumperCart dc = { sizeof dc, "gb", m->rom, 0x150, 0x8000 };
    rc = A->dumpSave(s, &H, &dc, buf, sizeof buf, &size);
    CHECK(rc == DUMPER_OK && size == 0x8000 && memcmp(buf, m->ram, 0x8000) == 0, "MMM01 セーブ rc=%d %s", rc, allLogs);
    settle();
    CHECK(m->ramWrites == 0 && !m->mmmMapped, "MMM01 は RAM に書かず、メニューに戻す");
    /* 違うカートなら断る */
    uint8_t other[0x150]; memcpy(other, m->rom, 0x150); other[0x134] ^= 1;
    DumperCart dc2 = { sizeof dc2, "gb", other, 0x150, 0x8000 };
    rc = A->dumpSave(s, &H, &dc2, buf, sizeof buf, &size);
    CHECK(rc == DUMPER_E_NO_CART, "MMM01 で違うゲームなら断る rc=%d", rc);
    A->close(s); dev_stop(&d2); free_cart(m);
}

static void t_mbc7(void) {
    reset_host();
    Dev d = { 0 }; Cart *c = new_cart(CART_MBC7, 0x100000, 0x22, 5, 0, "KORO2 KIRBY");
    int rc; DumperSession *s = open_dev(&d, c, &rc);
    uint8_t buf[0x200]; uint32_t size = 0;
    rc = A->dumpSave(s, &H, 0, buf, sizeof buf, &size);
    CHECK(rc == DUMPER_OK && size == 256 && memcmp(buf, c->eeprom, 256) == 0, "MBC7 セーブ rc=%d size=%u %s", rc, size, lastLog);
    settle();
    CHECK(c->ramWrites == 0 && !c->ramOn, "MBC7 は EEPROM に書かず、読んだら閉じる");
    CHECK(c->winTouch == 0, "MBC7 に GB メモリの問い合わせを送らない");
    A->close(s); dev_stop(&d); free_cart(c);

    /* 読むたびに中身が変わるなら、セーブを渡さない */
    reset_host();
    Dev d2 = { 0 }; Cart *c2 = new_cart(CART_MBC7, 0x100000, 0x22, 5, 0, "KORO2 KIRBY");
    d2.flaky = 1;
    s = open_dev(&d2, c2, &rc);
    size = 0;
    rc = A->dumpSave(s, &H, 0, buf, sizeof buf, &size);
    CHECK(rc != DUMPER_OK && size == 0 && strstr(allLogs, "安定しません") != 0, "不安定なら止める rc=%d %s", rc, allLogs);
    A->close(s); dev_stop(&d2); free_cart(c2);
}

static void t_clock(void) {
    /* MBC3 の時計：ラッチして 0x08〜0x0C を読む。時計にも RAM にも書かない。閉じて 0 番のバンクに戻す */
    reset_host();
    Dev d = { 0 }; Cart *c = new_cart(CART_MBC3, 0x100000, 0x10, 5, 3, "POKEMON_SLVAAXJ");
    uint8_t want[5] = { 41, 27, 13, 0xC5, 0x01 };
    memcpy(c->rtc, want, 5); memset(c->rtcL, 0xEE, 5); c->latchPrev = 1;   /* 前から 1 のままでも、0 を書いてから写す */
    int rc; DumperSession *s = open_dev(&d, c, &rc);
    CHECK(DUMPER_HAS(A, dumpClock) && (dumper_info()->caps & DUMPER_CAP_CLOCK), "時計の口がある");
    uint8_t buf[16]; uint32_t size = 0;
    DumperCart dc = { sizeof dc, "gb", c->rom, 0x150, 0 };
    rc = A->dumpClock(s, &H, &dc, buf, 4, &size);
    CHECK(rc == DUMPER_E_TOO_SMALL && size == 5, "小さい場所は 5 を返す rc=%d size=%u", rc, size);
    rc = A->dumpClock(s, &H, &dc, buf, sizeof buf, &size);
    CHECK(rc == DUMPER_OK && size == 5 && memcmp(buf, want, 5) == 0, "MBC3 の時計 rc=%d size=%u %s", rc, size, lastLog);
    settle();
    CHECK(c->latches == 1, "ラッチは 1 回 (%d)", c->latches);
    CHECK(c->rtcWrites == 0 && c->ramWrites == 0, "時計にも RAM にも書かない");
    CHECK(!c->ramOn && c->ramBank == 0, "RAM を閉じ、0 番のバンクに戻した");
    /* 違うカート */
    uint8_t other[0x150]; memcpy(other, c->rom, 0x150); other[0x134] ^= 1;
    DumperCart dc2 = { sizeof dc2, "gb", other, 0x150, 0 };
    rc = A->dumpClock(s, &H, &dc2, buf, sizeof buf, &size);
    CHECK(rc == DUMPER_E_NO_CART, "違うカートは断る rc=%d", rc);
    A->close(s); dev_stop(&d); free_cart(c);

    /* 時計のない MBC3（0x13）、ふつうの MBC5、GB メモリは断る */
    struct { CartKind k; uint32_t len; uint8_t type, rs, ram; const char *t; } no[] = {
        { CART_MBC3, 0x100000, 0x13, 5, 3, "POKEMON_GLD" },
        { CART_MBC5, 0x40000, 0x1B, 3, 3, "TESTMBC5" },
        { CART_GBMEM, 0x100000, 0x19, 5, 0, "NP M-MENU MENU" },
    };
    for (unsigned i = 0; i < sizeof no / sizeof no[0]; i++) {
        reset_host();
        Dev d2 = { 0 }; Cart *n = new_cart(no[i].k, no[i].len, no[i].type, no[i].rs, no[i].ram, no[i].t);
        s = open_dev(&d2, n, &rc);
        rc = A->dumpClock(s, &H, 0, buf, sizeof buf, &size);
        settle();
        CHECK(rc == DUMPER_E_UNSUPPORTED && size == 0 && n->ramWrites == 0 && n->t5WriteCmd == 0 && n->flashProgram == 0,
              "%s の時計は断る rc=%d", no[i].t, rc);
        A->close(s); dev_stop(&d2); free_cart(n);
    }

    {   /* HuC-3：0x60 で今の時刻を $00〜$05 に写し、場所 0 から 256 ニブルを読む。時刻を変える命令は送らない */
        reset_host();
        Dev d3 = { 0 }; Cart *c3 = new_cart(CART_HUC3, 0x100000, 0xFE, 5, 3, "ROBOPON SUN");
        for (int i = 0; i < 256; i++) c3->h3Nib[i] = (uint8_t)((i * 5 + 3) & 15);
        uint8_t now[6] = { 4, 0xB, 1, 7, 2, 0 };
        memcpy(c3->h3Now, now, 6);
        s = open_dev(&d3, c3, &rc);
        static uint8_t big[300];
        DumperCart dc3 = { sizeof dc3, "gb", c3->rom, 0x150, 0 };
        rc = A->dumpClock(s, &H, &dc3, big, 100, &size);
        CHECK(rc == DUMPER_E_TOO_SMALL && size == 256, "HuC-3 は 256 を返す rc=%d size=%u", rc, size);
        rc = A->dumpClock(s, &H, &dc3, big, sizeof big, &size);
        uint8_t want3[256]; for (int i = 0; i < 256; i++) want3[i] = (uint8_t)((i * 5 + 3) & 15);
        memcpy(want3, now, 6);
        CHECK(rc == DUMPER_OK && size == 256 && memcmp(big, want3, 256) == 0, "HuC-3 の時計 rc=%d size=%u %s", rc, size, lastLog);
        settle();
        CHECK(c3->h3Copies == 1 && c3->h3TimeWrites == 0 && c3->h3Other == 0, "HuC-3：0x60 は 1 回、時刻を変える命令なし (%d %d %d)", c3->h3Copies, c3->h3TimeWrites, c3->h3Other);
        CHECK(c3->lastLow == 0x00 && c3->ramWrites == 0, "HuC-3：終わったら読むだけに戻し、RAM には書かない (%X)", c3->lastLow);
        A->close(s); dev_stop(&d3); free_cart(c3);
    }
    {   /* HuC-3 の時計のマイコンが答えないとき：300 ms ほどであきらめ、読むだけに戻して知らせる */
        reset_host();
        Dev d5 = { 0 }; Cart *c5 = new_cart(CART_HUC3, 0x100000, 0xFE, 5, 3, "ROBOPON SUN");
        s = open_dev(&d5, c5, &rc);
        c5->h3Busy = 1 << 30;
        uint8_t b5[256];
        rc = A->dumpClock(s, &H, 0, b5, sizeof b5, &size);
        settle();
        CHECK(rc == DUMPER_E_DEVICE && size == 0 && strstr(lastLog, "時計が答えません") && c5->lastLow == 0x00,
              "HuC-3 の時計が答えない rc=%d %s", rc, lastLog);
        A->close(s); dev_stop(&d5); free_cart(c5);
    }
    {   /* TAMA5：4 ページ × 13 レジスタを読む命令だけ。13〜15 は 0、後ろの 8 バイトは 0 */
        reset_host();
        Dev d4 = { 0 }; Cart *c4 = new_cart(CART_TAMA5, 0x80000, 0xFD, 4, 0, "GB TAMAGOTCHI 3");
        for (int i = 0; i < 64; i++) c4->t5clk[i] = (uint8_t)((i * 3 + 1) & 15);
        s = open_dev(&d4, c4, &rc);
        uint8_t b4[80];
        DumperCart dc4 = { sizeof dc4, "gb", c4->rom, 0x150, 0 };
        rc = A->dumpClock(s, &H, &dc4, b4, 71, &size);
        CHECK(rc == DUMPER_E_TOO_SMALL && size == 72, "TAMA5 は 72 を返す rc=%d size=%u", rc, size);
        rc = A->dumpClock(s, &H, &dc4, b4, sizeof b4, &size);
        int ok4 = rc == DUMPER_OK && size == 72;
        for (int i = 0; ok4 && i < 64; i++) if (b4[i] != ((i & 15) >= 13 ? 0 : c4->t5clk[i])) ok4 = 0;
        for (int i = 64; ok4 && i < 72; i++) if (b4[i]) ok4 = 0;
        CHECK(ok4, "TAMA5 の時計 rc=%d size=%u %s", rc, size, lastLog);
        settle();
        CHECK(c4->t5ClockWrites == 0 && c4->t5WriteCmd == 0 && c4->ramWrites == 0, "TAMA5：書く命令は送らない");
        A->close(s); dev_stop(&d4); free_cart(c4);
    }
}

int main(void) {
    signal(SIGPIPE, SIG_IGN);
    A = dumper_api();
    t_info();
    t_open_l1();
    t_open_refuse();
    t_rom(CART_MBC5, 0x40000, 0x1B, 3, "TESTMBC5");
    t_rom(CART_MBC1, 0x100000, 0x03, 5, "TESTMBC1");
    t_rom(CART_MBC1M, 0x100000, 0x01, 5, "BOMCOL");
    t_rom(CART_MMM01, 0x100000, 0x0B, 5, "MOMOCOL2");
    t_rom(CART_HUC1, 0x100000, 0xFF, 5, "POKECARD");
    t_rom(CART_GBMEM, 0x100000, 0x19, 5, "NP M-MENU MENU");
    t_rom(CART_MBC7, 0x100000, 0x22, 5, "KORO2 KIRBY");
    t_rom(CART_MBC5, 0x100000, 0xFE, 5, "ROBOPON SUN");
    t_rom(CART_TAMA5, 0x80000, 0xFD, 4, "GB TAMAGOTCHI 3");
    t_rom(CART_MBC5, 0x20000, 0x06, 2, "F1RACE");
    t_rom_badheader();
    t_rom_cancel();
    t_rom_recover(0); t_rom_recover(1); t_rom_recover(2);
    t_save();
    t_clock();
    t_map();
    t_write();
    t_w2w3();
    t_rewrite();
    t_rewrite_custom();
    t_restore();
    t_huc1_save();
    t_mbc7();
    {   /* GB メモリのセーブ：128KB を MBC5 の RAM として読む。書かない */
        reset_host();
        Dev d = { 0 }; Cart *c = new_cart(CART_GBMEM, 0x100000, 0x19, 5, 0, "NP M-MENU MENU");
        int rc; DumperSession *s = open_dev(&d, c, &rc);
        static uint8_t buf[0x20000]; uint32_t size = 0; int ok = 1;
        rc = A->dumpSave(s, &H, 0, buf, sizeof buf, &size);
        for (uint32_t i = 0; i < 0x20000; i++) if (buf[i] != c->ram[i % 0x8000]) { ok = 0; break; }
        CHECK(rc == DUMPER_OK && size == 0x20000 && ok, "GB メモリのセーブ rc=%d size=%u %s", rc, size, allLogs);
        settle();
        CHECK(c->ramWrites == 0 && c->flashProgram == 0 && c->flashErase == 0, "GB メモリのセーブで書かない");
        A->close(s); dev_stop(&d); free_cart(c);
    }
    {   /* MBC2 のセーブ：512 バイト、上の 4 ビットは 0 */
        reset_host();
        Dev d = { 0 }; Cart *c = new_cart(CART_MBC5, 0x20000, 0x06, 2, 0, "F1RACE");
        int rc; DumperSession *s = open_dev(&d, c, &rc);
        uint8_t buf[0x200]; uint32_t size = 0; int ok = 1;
        rc = A->dumpSave(s, &H, 0, buf, sizeof buf, &size);
        for (int i = 0; i < 0x200; i++) if (buf[i] != (c->ram[i] & 0x0F)) ok = 0;
        CHECK(rc == DUMPER_OK && size == 0x200 && ok, "MBC2 セーブ rc=%d size=%u %s", rc, size, lastLog);
        A->close(s); dev_stop(&d); free_cart(c);
    }
    {   /* TAMA5 のセーブ：読む命令だけ、RAM へは書かない */
        reset_host();
        Dev d = { 0 }; Cart *c = new_cart(CART_TAMA5, 0x80000, 0xFD, 4, 0, "GB TAMAGOTCHI 3");
        int rc; DumperSession *s = open_dev(&d, c, &rc);
        uint8_t buf[64]; uint32_t size = 0;
        rc = A->dumpSave(s, &H, 0, buf, sizeof buf, &size);
        CHECK(rc == DUMPER_OK && size == 32 && memcmp(buf, c->t5ram, 32) == 0, "TAMA5 セーブ rc=%d size=%u %s", rc, size, lastLog);
        CHECK(strstr(lastLog, "0.9.0a") != 0, "TAMA5 は時計のことを知らせる");
        settle();
        CHECK(c->t5WriteCmd == 0 && c->ramWrites == 0 && c->winTouch == 0, "TAMA5 は書く命令を送らない (%d)", c->t5WriteCmd);
        A->close(s); dev_stop(&d); free_cart(c);
    }
    {   /* HuC-3 のセーブ（時計の命令は送らない：0x0000 には 0x0A と 0x00 だけ） */
        reset_host();
        Dev d = { 0 }; Cart *c = new_cart(CART_MBC5, 0x100000, 0xFE, 5, 3, "ROBOPON SUN");
        int rc; DumperSession *s = open_dev(&d, c, &rc);
        static uint8_t buf[0x8000]; uint32_t size = 0;
        rc = A->dumpSave(s, &H, 0, buf, sizeof buf, &size);
        CHECK(rc == DUMPER_OK && size == 0x8000 && memcmp(buf, c->ram, 0x8000) == 0, "HuC-3 セーブ rc=%d %s", rc, lastLog);
        CHECK(strstr(lastLog, "0.9.0a") != 0, "HuC-3 は時計のことを知らせる");
        settle();
        CHECK(c->ramWrites == 0 && c->lastLow == 0x00 && c->winTouch == 0, "HuC-3 は書かず、閉じる");
        A->close(s); dev_stop(&d); free_cart(c);
    }
    printf("chibi_test: %d OK, %d NG\n", npass, nfail);
    return nfail ? 1 : 0;
}
