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
    printf("muppi_write_test: %d OK, %d NG\n", npass, nfail);
    return nfail ? 1 : 0;
}
