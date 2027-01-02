/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
 * etc_Plug-in: MusashiGB の公式プラグイン集 / official plugins for MusashiGB */
/* blank_core.c — 説明は blank_core.h */
#include "blank_core.h"

int blank_read(const GbxIo *io, uint8_t *buf, int backward, void (*tick)(uint32_t done)) {
    int r;
    gbx_stat_reset();
    if ((r = gbx_mode_dmg(io))) return r;
    if ((r = gbx_cart_write(io, 0x3000, 0))) return r;      /* バンクの上の 1 ビット。256 までなので、いつも 0 */
    for (uint32_t i = 0; i < BLANK_BANKS; i++) {
        uint32_t b = backward ? BLANK_BANKS - 1 - i : i;
        if (b && (r = gbx_cart_write(io, 0x2000, (uint8_t)b))) return r;
        if ((r = gbx_rom_read(io, b ? 0x4000 : 0x0000, buf + b * BLANK_BANK, BLANK_BANK))) return r;
        if (tick) tick(i + 1);
    }
    return gbx_mbc_reset(io);
}

void blank_look(const uint8_t *buf, BlankLook *o) {
    uint32_t i;
    o->value = buf[0];
    for (i = 1; i < BLANK_SIZE && buf[i] == buf[0]; i++) { }
    o->same = i == BLANK_SIZE;
    for (o->period = BLANK_BANK; o->period < BLANK_SIZE; o->period <<= 1) {
        for (i = o->period; i < BLANK_SIZE && buf[i] == buf[i - o->period]; i++) { }
        if (i == BLANK_SIZE) break;
    }
    /* バンクが切り替わらない時、先頭（0 番）だけは違う中身になるので、1 番から後ろを別に見る */
    for (i = 2 * BLANK_BANK; i < BLANK_SIZE && buf[i] == buf[i - BLANK_BANK]; i++) { }
    o->rest = i == BLANK_SIZE;
    o->fill = buf[BLANK_BANK];
    for (i = 1; i < BLANK_BANK && buf[BLANK_BANK + i] == o->fill; i++) { }
    o->flat = o->rest && i == BLANK_BANK;
    o->used = 0;
    for (uint32_t b = 0; b < BLANK_BANKS; b++) {
        for (i = 0; i < BLANK_BANK && buf[b * BLANK_BANK + i] == 0xFF; i++) { }
        o->used += i < BLANK_BANK;
    }
    uint8_t x = 0;
    for (i = 0x134; i < 0x14D; i++) x = (uint8_t)(x - buf[i] - 1);
    o->header = !o->same && x == buf[0x14D];
}

uint32_t blank_diff(const uint8_t *a, const uint8_t *b, uint32_t n, uint32_t *first) {
    uint32_t c = 0;
    *first = n;
    for (uint32_t i = 0; i < n; i++) if (a[i] != b[i] && c++ == 0) *first = i;
    return c;
}

uint32_t blank_crc32(const uint8_t *b, uint32_t n) {
    uint32_t c = 0xFFFFFFFFu;
    while (n--) { c ^= *b++; for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1))); }
    return ~c;
}
