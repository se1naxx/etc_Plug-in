/* muppi_write_test.c — 書き込みの計画の確かめ方のテスト（Linux / macOS） */
#include <stdio.h>
#include "../include/muppi_write.h"
static int npass, nfail;
#define CHECK(c, m) do { if (c) npass++; else { nfail++; printf("  NG %s\n", m); } } while (0)
static uint8_t data[0x8000];
static MuppiWritePlan good(void) {
    MuppiWritePlan p = { 0 };
    p.version = MUPPI_WRITE_VERSION; p.structSize = sizeof p;
    p.flashStart = 0x60000; p.flashLen = 0x8000; p.data = data; p.firstBlock = 3; p.blockCount = 1; p.title = "TETRIS";
    return p;
}
int main(void) {
    MuppiWritePlan p = good();
    CHECK(muppi_write_check_w1(&p) == MUPPI_WE_OK, "テトリス 32 KB をブロック 3 に");
    p = good(); p.flags = MUPPI_W_HAS_MAP; CHECK(muppi_write_check_w1(&p) == MUPPI_WE_FUTURE, "W2 の印は断る");
    p = good(); p.flags = MUPPI_W_HAS_DIR; CHECK(muppi_write_check_w1(&p) == MUPPI_WE_FUTURE, "W3 の印は断る");
    p = good(); p.flags = 0x80; CHECK(muppi_write_check_w1(&p) == MUPPI_WE_FORMAT, "知らない印は断る");
    p = good(); p.version = 2; CHECK(muppi_write_check_w1(&p) == MUPPI_WE_FORMAT, "知らない版は断る");
    p = good(); p.structSize = 8; CHECK(muppi_write_check_w1(&p) == MUPPI_WE_FORMAT, "小さすぎる形は断る");
    p = good(); p.data = 0; CHECK(muppi_write_check_w1(&p) == MUPPI_WE_FORMAT, "データなしは断る");
    p = good(); p.title = 0; CHECK(muppi_write_check_w1(&p) == MUPPI_WE_FORMAT, "名前なしは断る");
    p = good(); p.flashStart = 0x40000; p.firstBlock = 2; CHECK(muppi_write_check_w1(&p) == MUPPI_WE_RANGE, "ブロック 2 は断る");
    p = good(); p.flashStart = 0; p.firstBlock = 0; CHECK(muppi_write_check_w1(&p) == MUPPI_WE_RANGE, "ブロック 0 は断る");
    p = good(); p.flashStart = 0x60001; CHECK(muppi_write_check_w1(&p) == MUPPI_WE_RANGE, "128 の倍数でない番地は断る");
    p = good(); p.flashLen = 100; CHECK(muppi_write_check_w1(&p) == MUPPI_WE_RANGE, "128 の倍数でない長さは断る");
    p = good(); p.flashStart = 0xF0000; p.flashLen = 0x20000; p.firstBlock = 7; p.blockCount = 1; CHECK(muppi_write_check_w1(&p) == MUPPI_WE_RANGE, "1 MB を超えるのは断る");
    p = good(); p.firstBlock = 4; CHECK(muppi_write_check_w1(&p) == MUPPI_WE_MISMATCH, "ブロック番号が番地と合わなければ断る");
    p = good(); p.blockCount = 2; CHECK(muppi_write_check_w1(&p) == MUPPI_WE_MISMATCH, "ブロック数が合わなければ断る");
    p = good(); p.flashStart = 0x7FF80; p.flashLen = 0x100; p.firstBlock = 3; p.blockCount = 2; CHECK(muppi_write_check_w1(&p) == MUPPI_WE_OK, "ブロックをまたぐときは 2");
    p = good(); p.flashLen = 0xA0000; p.blockCount = 5; CHECK(muppi_write_check_w1(&p) == MUPPI_WE_OK, "ブロック 3〜7 全部");
    CHECK(muppi_write_check_w1(0) == MUPPI_WE_FORMAT, "NULL は断る");

    /* W1 の計画を作る：テトリス（32 KB）をブロック 3 に */
    static uint8_t rom[0x8000], b[0x20000];
    for (int i = 0; i < 0x8000; i++) rom[i] = (uint8_t)(i * 3 + 1);
    MuppiWritePlan w;
    CHECK(muppi_write_build_w1(rom, 0x8000, 3, MUPPI_STAGE_TEST1, "TETRIS", b, sizeof b, &w) == 0
          && w.flashStart == 0x64000 && w.flashLen == 128 && w.firstBlock == 3 && w.blockCount == 1 && b[0] == rom[0x4000] && b[127] == rom[0x407F],
          "試し書き 1：0x64000 に、ゲームの 0x4000〜 の 128 バイト");
    CHECK(((w.flashStart >> 14) & 1) == 1, "試し書き 1 は奇数のバンク");
    CHECK(muppi_write_build_w1(rom, 0x8000, 3, MUPPI_STAGE_TEST2, "TETRIS", b, sizeof b, &w) == 0
          && w.flashStart == 0x60000 && w.flashLen == 128 && b[0] == rom[0] && ((w.flashStart >> 14) & 1) == 0,
          "試し書き 2：0x60000（偶数のバンク）に、ゲームの先頭 128 バイト");
    CHECK(muppi_write_build_w1(rom, 0x8000, 3, MUPPI_STAGE_FULL, "TETRIS", b, sizeof b, &w) == 0
          && w.flashStart == 0x60000 && w.flashLen == 0x8000 && w.flags == 0 && b[0x7FFF] == rom[0x7FFF],
          "全部：0x60000 から 32 KB、W2・W3 の印は立てない");
    CHECK(muppi_write_build_w1(rom, 0x8000 + 5, 3, MUPPI_STAGE_FULL, "X", b, sizeof b, &w) == 0 && w.flashLen == 0x8080 && b[0x8005] == 0xFF,
          "長さは 128 の倍数に FF でそろえる");
    CHECK(muppi_write_build_w1(rom, 0x8000, 2, MUPPI_STAGE_FULL, "X", b, sizeof b, &w) == MUPPI_WE_RANGE, "ブロック 2 には作らない");
    CHECK(muppi_write_build_w1(rom, 0x8000, 0, MUPPI_STAGE_TEST2, "X", b, sizeof b, &w) == MUPPI_WE_RANGE, "ブロック 0 には作らない");
    CHECK(muppi_write_build_w1(rom, 0x8000, 8, MUPPI_STAGE_FULL, "X", b, sizeof b, &w) == MUPPI_WE_RANGE, "ブロック 8 はない");
    CHECK(muppi_write_build_w1(rom, 0x40000, 7, MUPPI_STAGE_FULL, "X", b, sizeof b, &w) == MUPPI_WE_RANGE, "1 MB からはみ出すのは作らない");
    CHECK(muppi_write_build_w1(rom, 0x8000, 3, MUPPI_STAGE_FULL, "X", b, 0x100, &w) == MUPPI_WE_FORMAT, "置き場所が足りなければ作らない");
    CHECK(muppi_write_build_w1(rom, 0x8000, 3, 9, "X", b, sizeof b, &w) == MUPPI_WE_FORMAT, "知らない段は作らない");

    /* 書く前の比べ方（読んだカートと計画） */
    {
        static uint8_t fl[0x100000]; uint32_t at;
        for (int i = 0; i < 0x100000; i++) fl[i] = 0xFF;
        CHECK(muppi_write_build_w1(rom, 0x8000, 3, MUPPI_STAGE_FULL, "TETRIS", b, sizeof b, &w) == 0, "比べる計画");
        CHECK(muppi_write_precheck(fl, sizeof fl, &w, &at) == MUPPI_PRE_NEW, "全部 FF：新しく書く");
        for (int i = 0; i < 0x100; i++) fl[0x60000 + i] = rom[i];
        CHECK(muppi_write_precheck(fl, sizeof fl, &w, &at) == MUPPI_PRE_RESUME, "書いたページと FF だけ：続きから");
        for (int i = 0; i < 0x8000; i++) fl[0x60000 + i] = rom[i];
        CHECK(muppi_write_precheck(fl, sizeof fl, &w, &at) == MUPPI_PRE_SAME, "もう全部同じ：書く必要なし");
        fl[0x63000 + 5] ^= 0x01;
        CHECK(muppi_write_precheck(fl, sizeof fl, &w, &at) == MUPPI_PRE_CONFLICT && at == 0x63000, "違うページ：書かない、番地が分かる");
        for (int i = 0; i < 0x8000; i++) fl[0x60000 + i] = (uint8_t)~rom[i];
        CHECK(muppi_write_precheck(fl, sizeof fl, &w, &at) == MUPPI_PRE_CONFLICT && at == 0x60000, "ほかのゲームが入っている：書かない");
        CHECK(muppi_write_precheck(fl, 0x60000, &w, &at) == MUPPI_PRE_CONFLICT, "読んだ大きさが足りなければ書かない");
        CHECK(muppi_write_precheck(0, sizeof fl, &w, &at) == MUPPI_PRE_CONFLICT, "NULL は書かない");
    }
    printf("muppi_write_test: %d OK, %d NG\n", npass, nfail);
    return nfail ? 1 : 0;
}
