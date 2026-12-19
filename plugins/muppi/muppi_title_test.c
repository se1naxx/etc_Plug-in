/* muppi_title_test.c — 名前の絵のテスト（Linux / macOS） */
#include <stdio.h>
#include "muppi_title.h"
static int npass, nfail;
#define CHECK(c, m) do { if (c) npass++; else { nfail++; printf("  NG %s\n", m); } } while (0)
static void show(const uint8_t *b) {
    for (int y = 0; y < 8; y++) {
        for (int t = 0; t < MUPPI_TITLE_CHARS; t++) { uint8_t v = b[t * 16 + y * 2]; for (int x = 0; x < 8; x++) putchar(v >> (7 - x) & 1 ? '#' : '.'); putchar(' '); }
        putchar('\n');
    }
}
int main(void) {
    uint8_t b[MUPPI_TITLE_BYTES]; int used = 0;
    static const uint16_t kirby[] = { 0x307B, 0x3057, 0x306E, 0x30AB, 0x30FC, 0x30D3, 0x30A3 };   /* ほしのカービィ */
    CHECK(muppi_title_bitmap(kirby, 7, b, &used) == 0 && used == 7, "ほしのカービィ：7 字とも絵になる");
    int pairs = 1; for (int i = 0; i < MUPPI_TITLE_BYTES; i += 2) if (b[i] != b[i + 1]) pairs = 0;
    CHECK(pairs, "2 枚の面が同じ（白黒）");
    int ink = 1; for (int t = 0; t < 7; t++) { int any = 0; for (int i = 0; i < 16; i++) any |= b[t * 16 + i]; if (!any) ink = 0; }
    CHECK(ink, "どの字にも点がある");
    show(b);
    static const uint16_t tetris[] = { 'T', 'E', 'T', 'R', 'I', 'S' };
    CHECK(muppi_title_bitmap(tetris, 6, b, &used) == 0 && used == 6, "英字は全角にして絵になる");
    int last = 0; for (int i = 6 * 16; i < MUPPI_TITLE_BYTES; i++) last |= b[i];
    CHECK(last == 0, "使わない 7 字目からは空白");
    show(b);
    static const uint16_t kanji[] = { 0x661F, 0x306E, 0x30AB, 0x30FC, 0x30D3, 0x30A3 };   /* 星のカービィ */
    CHECK(muppi_title_bitmap(kanji, 6, b, &used) == 0, "漢字（第一水準）も絵になる");
    static const uint16_t longname[] = { 'D','R','A','C','U','L','A',' ','2',' ',' ',' ',' ',' ',' ',' ','X' };
    CHECK(muppi_title_bitmap(longname, 17, b, &used) == 0 && used == 16, "16 字まで絵になり、17 字目からは使わない");
    int tail = 0; for (int i = 8 * 16; i < 9 * 16; i++) tail |= b[i];
    CHECK(tail != 0, "9 字目（DRACULA 2 の 2）にも点がある");
    static const uint16_t odd[] = { 0x0041, 0xD83D, 0x0042 };
    CHECK(muppi_title_bitmap(odd, 3, b, &used) == 1, "絵にできない字は数えて、空白にする");
    static const uint16_t sp[] = { 'A', ' ', 'B' };
    int mid = 0; muppi_title_bitmap(sp, 3, b, &used); for (int i = 16; i < 32; i++) mid |= b[i];
    CHECK(mid == 0, "空白は空白");
    CHECK(muppi_title_glyph(0x3042) && !muppi_title_glyph(0xE000), "1 字を引ける・ない字は 0");
    {   /* 本家のメニュー用：頭に（M）、名前は 15 字まで */
        uint8_t m[MUPPI_TITLE_BYTES], p[MUPPI_TITLE_BYTES]; int um = 0, up = 0;
        muppi_title_bitmap_marked(longname, 18, m, &um);
        muppi_title_bitmap(longname, 15, p, &up);
        static const uint8_t mk[8] = { 0x7E, 0xFF, 0xBD, 0x99, 0xA5, 0xBD, 0xFF, 0x7E };
        int ok = 1; for (int y = 0; y < 8; y++) if (m[y * 2] != mk[y] || m[y * 2 + 1] != mk[y]) ok = 0;
        CHECK(ok, "1 字目は（M）の印（くりぬいた M）");
        int same = 1; for (int i = 16; i < MUPPI_TITLE_BYTES; i++) if (m[i] != p[i - 16]) same = 0;
        CHECK(same && um == 15, "2 字目から名前、15 字まで");
    }
    printf("muppi_title_test: %d OK, %d NG\n", npass, nfail);
    return nfail ? 1 : 0;
}
