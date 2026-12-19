/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 KuroiLoliko (MusashiGBProject) */
/* muppi_title.c — メニューに出す名前の絵。字の形は美咲フォント（門真なむ、自由に利用・改変・再配布できる。無保証） */
#include "muppi_title.h"
#include "misaki_font.h"

static uint16_t to_full(uint16_t c) {
    if (c == 0x20) return 0x3000;                      /* 半角の空白 → 全角の空白 */
    if (c > 0x20 && c < 0x7F) return (uint16_t)(c - 0x21 + 0xFF01);   /* 英数字・記号 → 全角 */
    return c;
}

const uint8_t *muppi_title_glyph(uint16_t c) {
    c = to_full(c);
    int lo = 0, hi = MISAKI_COUNT - 1;
    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        if (misaki_code[mid] == c) return misaki_glyph[mid];
        if (misaki_code[mid] < c) lo = mid + 1; else hi = mid - 1;
    }
    return 0;
}

int muppi_title_bitmap(const uint16_t *s, int n, uint8_t out[MUPPI_TITLE_BYTES], int *used) {
    int miss = 0, k = 0;
    for (int i = 0; i < MUPPI_TITLE_BYTES; i++) out[i] = 0;
    for (; s && k < n && k < MUPPI_TITLE_CHARS && s[k]; k++) {
        uint16_t c = to_full(s[k]);
        if (c == 0x3000) continue;
        const uint8_t *g = muppi_title_glyph(c);
        if (!g) { miss++; continue; }
        for (int y = 0; y < 8; y++) { out[k * 16 + y * 2] = g[y]; out[k * 16 + y * 2 + 1] = g[y]; }
    }
    if (used) *used = k;
    return miss;
}

/* ムッピーで書いた印（M）：塗った四角から M をくりぬいた 8×8（リコと決めた形、2026-12-19） */
static const uint8_t kMark[8] = { 0x7E, 0xFF, 0xBD, 0x99, 0xA5, 0xBD, 0xFF, 0x7E };

int muppi_title_bitmap_marked(const uint16_t *s, int n, uint8_t out[MUPPI_TITLE_BYTES], int *used) {
    uint8_t tmp[MUPPI_TITLE_BYTES];
    int miss = muppi_title_bitmap(s, n < MUPPI_TITLE_CHARS - 1 ? n : MUPPI_TITLE_CHARS - 1, tmp, used);
    for (int y = 0; y < 8; y++) { out[y * 2] = kMark[y]; out[y * 2 + 1] = kMark[y]; }
    for (int i = 16; i < MUPPI_TITLE_BYTES; i++) out[i] = tmp[i - 16];
    return miss;
}
