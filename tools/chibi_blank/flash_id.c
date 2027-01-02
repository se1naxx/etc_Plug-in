/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
 * etc_Plug-in: MusashiGB の公式プラグイン集 / official plugins for MusashiGB */
/* flash_id.c — 説明は flash_id.h */
#include "flash_id.h"

uint8_t flash_swap01(uint8_t v) { return (uint8_t)((v & 0xFC) | (v & 1) << 1 | (v >> 1 & 1)); }

static int same(const uint8_t *a, const uint8_t *b) {
    for (uint32_t i = 0; i < FLASH_ID_LEN; i++) if (a[i] != b[i]) return 0;
    return 1;
}

static int ask_id(const GbxIo *io, int sw, uint8_t *raw) {
    int r, r2;
    uint8_t c1 = 0xAA, c2 = 0x55, c3 = 0x90;
    if (sw) { c1 = flash_swap01(c1); c2 = flash_swap01(c2); c3 = flash_swap01(c3); }
    r = gbx_cart_write(io, 0x000, 0xF0);
    if (!r) r = gbx_cart_write(io, 0xAAA, c1);
    if (!r) r = gbx_cart_write(io, 0x555, c2);
    if (!r) r = gbx_cart_write(io, 0xAAA, c3);
    if (!r) r = gbx_rom_read(io, 0, raw, FLASH_ID_LEN);
    r2 = gbx_cart_write(io, 0x000, 0xF0);
    return r ? r : r2;
}

static int body(const GbxIo *io, FlashId *o) {
    int r;
    for (uint32_t i = 0; i < sizeof *o; i++) ((volatile uint8_t *)o)[i] = 0;
    gbx_stat_reset();                       /* 一度に読む大きさを決める。忘れると、読み終わらない */
    if ((r = gbx_mode_dmg(io))) return r;
    if ((r = gbx_rom_read(io, 0, o->before, FLASH_ID_LEN))) return r;
    for (int sw = 0; sw < 2; sw++) {
        if ((r = ask_id(io, sw, o->raw[sw]))) return r;
        if (same(o->raw[sw], o->before)) continue;
        static const uint8_t at[4] = { 0x00, 0x02, 0x1C, 0x1E };
        for (int i = 0; i < 4; i++) o->id[i] = sw ? flash_swap01(o->raw[sw][at[i]]) : o->raw[sw][at[i]];
        o->swapped = sw;
        o->kind = o->id[0] == 0x01 && o->id[1] == 0x7E && o->id[2] == 0x1A && o->id[3] == 0x00
                ? FLASH_ID_W29GL032CB : FLASH_ID_OTHER;
        break;
    }
    return GBX_OK;
}

int flash_id_read(const GbxIo *io, FlashId *o) {
    uint8_t after[FLASH_ID_LEN];
    int r = body(io, o), a, b, c, d;
    /* うまくいかなかった時も、もどす・RAM の鍵を閉じる・確かめる・MBC を初めにもどす、を全部ためす。
     * 0xAAA への AA は、ゆるい作りの MBC5 だと RAM の鍵を一瞬開けることがあるので、必ず閉じる */
    a = gbx_cart_write(io, 0x0000, 0xF0);
    b = gbx_cart_write(io, 0x0000, 0x00);
    c = gbx_rom_read(io, 0, after, FLASH_ID_LEN);
    d = gbx_mbc_reset(io);
    o->restored = !c && same(after, o->before);
    if (!r) r = a ? a : b ? b : c ? c : d;
    if (r) o->kind = FLASH_ID_NONE;
    return r;
}
