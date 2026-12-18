/* muppi_write_test.c — 書き込みの計画の確かめ方のテスト（Linux / macOS） */
#include <stdio.h>
#include <string.h>
#include "../../include/muppi_write.h"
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

    /* W2：地図の項目 */
    {
        uint8_t e[3];
        CHECK(muppi_map_entry(0x00, 0x8000, 0, 3, 0, e) == 0 && e[0] == 0x00 && e[1] == 0x0C && e[2] == 0x00, "テトリス（ROM のみ 32 KB、ブロック 3）は 00 0C 00");
        CHECK(muppi_map_entry(0x00, 0x8000, 0, 4, 0, e) == 0 && e[1] == 0x10, "ブロック 4 なら 2 バイト目は 10（ミューズのすき間シミュレーションと同じ）");
        CHECK(muppi_map_entry(0x01, 0x40000, 0, 1, 0, e) == 0 && e[0] == 0x2C && e[1] == 0x04 && e[2] == 0x00, "カービィ（MBC1 256 KB、ブロック 1）は 2C 04 00（リコのカートと同じ）");
        CHECK(muppi_map_entry(0x19, 0x20000, 0, 1, 0, e) == 0 && e[0] == 0xA8, "MBC5 128 KB は A8（メニューの項目と同じ形）");
        CHECK(muppi_map_entry(0x03, 0x40000, 0x04, 1, 0, e) == MUPPI_WE_FUTURE, "128 KB のセーブはまだ作らない");
        CHECK(muppi_map_entry(0x10, 0x40000, 0x03, 1, 0, e) == MUPPI_WE_FUTURE && muppi_map_entry(0x1C, 0x40000, 0, 1, 0, e) == MUPPI_WE_FUTURE, "時計つき MBC3・振動つき MBC5 はまだ作らない");
        CHECK(muppi_map_entry(0x00, 0x8000, 0, 0, 0, e) == MUPPI_WE_RANGE && muppi_map_entry(0x00, 0x8000, 0, 8, 0, e) == MUPPI_WE_RANGE, "ブロック 0・8 は作らない");
        CHECK(muppi_map_entry(0x01, 0x30000, 0, 1, 0, e) == MUPPI_WE_FORMAT, "2 のべき乗でない大きさは作らない");
        CHECK(muppi_map_entry(0x01, 0x40000, 0, 7, 0, e) == MUPPI_WE_RANGE && muppi_map_entry(0x01, 0x40000, 0, 6, 0, e) == 0, "1 MB からはみ出すのは作らない（ブロック 6〜7 はちょうど入る）");
        static const uint8_t ten[10] = { 0x01, 0x00, 0x30, 0x40, 0x00, 0x03, 0x24, 0x09, 0x10, 0x58 };
        uint8_t cur[128], out[128];
        for (int i = 0; i < 128; i++) cur[i] = 0xFF;
        cur[0] = 0xA8; cur[1] = 0; cur[2] = 0; cur[3] = 0x2C; cur[4] = 0x04; cur[5] = 0;
        for (int i = 0; i < 10; i++) cur[0x6E + i] = ten[i];
        cur[0x7E] = 0; cur[0x7F] = 0;
        muppi_map_entry(0x00, 0x8000, 0, 3, 0, e);
        CHECK(muppi_map_apply(cur, 2, e, out) == 0 && out[6] == 0 && out[7] == 0x0C && out[8] == 0, "項目 2 に足す");
        int diff = 0; for (int i = 0; i < 128; i++) if (out[i] != cur[i]) diff++;
        CHECK(diff == 3 && out[0x6E] == 0x01 && out[0x7F] == 0, "変わるのは 3 バイトだけ。10 バイトと終わりはそのまま");
        CHECK(muppi_map_apply(cur, 1, e, out) == MUPPI_WE_RANGE, "FF でない項目（カービィ）には足さない");
        CHECK(muppi_map_apply(cur, 0, e, out) == MUPPI_WE_RANGE && muppi_map_apply(cur, 8, e, out) == MUPPI_WE_RANGE, "項目 0・8 には足さない");
        cur[0x7F] = 1;
        CHECK(muppi_map_apply(cur, 2, e, out) == MUPPI_WE_FORMAT, "地図の形がおかしければ作らない");
    }

    /* W2：地図に足すだけの計画 */
    {
        MuppiWritePlan q;
        CHECK(muppi_write_build_w2(0x00, 0x8000, 0, 3, 0, 2, "TETRIS", &q) == 0 && q.flags == MUPPI_W_HAS_MAP && q.flashLen == 0
              && q.mapIndex == 2 && q.mapEntry[0] == 0 && q.mapEntry[1] == 0x0C && q.firstBlock == 3 && q.blockCount == 1, "テトリスを項目 2 に登録する計画");
        CHECK(muppi_write_check_w1(&q) == MUPPI_WE_FUTURE, "W1 の本体は W2 の計画を断る（今までどおり）");
        MuppiWritePlan r = q; r.mapIndex = 0; CHECK(muppi_write_check_w2(&r) == MUPPI_WE_RANGE, "項目 0 は断る");
        r = q; r.mapIndex = 8; CHECK(muppi_write_check_w2(&r) == MUPPI_WE_RANGE, "項目 8 は断る");
        r = q; r.firstBlock = 4; CHECK(muppi_write_check_w2(&r) == MUPPI_WE_MISMATCH, "確認画面のブロックが項目と合わなければ断る");
        r = q; r.flashLen = 128; CHECK(muppi_write_check_w2(&r) == MUPPI_WE_FORMAT, "本体も書く計画は W2 では断る");
        r = q; r.flags = MUPPI_W_HAS_MAP | MUPPI_W_HAS_DIR; CHECK(muppi_write_check_w2(&r) == MUPPI_WE_FUTURE, "W3 の印は断る");
        r = q; r.mapEntry[2] = 4; CHECK(muppi_write_check_w2(&r) == MUPPI_WE_RANGE, "セーブなしの項目にセーブの場所が入っていれば断る");
        r = q; r.mapEntry[0] = 0x80; CHECK(muppi_write_check_w2(&r) == MUPPI_WE_FORMAT, "知らない種類（4・6・7）は断る");
        r = q; r.title = 0; CHECK(muppi_write_check_w2(&r) == MUPPI_WE_FORMAT, "名前なしは断る");
        CHECK(muppi_write_build_w2(0x0F, 0x40000, 0, 3, 0, 2, "X", &q) == MUPPI_WE_FUTURE, "時計つき MBC3 の計画は作らない");
        CHECK(muppi_write_build_w2(0x01, 0x40000, 0, 1, 0, 2, "KIRBY", &q) == 0 && q.blockCount == 2 && q.mapEntry[0] == 0x2C, "2 ブロックのゲームの計画");
    }

    /* W3（形だけ）：ディレクトリの欄 */
    {
        static uint8_t rec[512], bm[MUPPI_DIR_TITLE_BYTES];
        for (int i = 0; i < 256; i++) bm[i] = (uint8_t)(i & 1 ? bm[i - 1] : i * 3);
        static const uint8_t sj[] = { 0x83, 0x65, 0x83, 0x67, 0x83, 0x8A, 0x83, 0x58 };   /* テトリス */
        const uint8_t tet[3] = { 0x00, 0x0C, 0x00 };   /* 地図の項目：ROM のみ 32 KB、ブロック 3、セーブなし */
        CHECK(muppi_dir_record(2, tet, "DMG -    -  ", sj, sizeof sj, bm, 2026, 12, 13, 9, 5, 7, rec) == 0, "欄 2：テトリス（地図の項目 00 0C 00 から）");
        CHECK(rec[0] == 2 && rec[1] == 3 && rec[2] == 0 && rec[3] == 1 && rec[4] == 0 && rec[5] == 0 && rec[6] == 0 && rec[7] == 'D', "頭の 7 バイト：セーブなしは 02・04〜06 が 00");
        CHECK(rec[0x13] == 0x83 && rec[0x1A] == 0x58 && rec[0x1B] == 0x20 && rec[0x3D] == 0x20 && rec[0x3E] == 0x20, "文字の名前は空白で埋める（44 バイト）");
        CHECK(rec[0x3F] == bm[0] && rec[0x13E] == bm[255] && memcmp(rec + 0x3F, bm, 256) == 0, "名前の絵は 3F〜13E（256 バイト）");
        int z = 1; for (int i = 0x13F; i < 0x1BF; i++) if (rec[i]) z = 0;
        CHECK(z, "13F〜1BE は 00");
        CHECK(memcmp(rec + 0x1BF, "12/13/202609:05:07MUPPI001", 26) == 0, "記録は 日付・時刻・MUPPI001");
        int f = 1; for (int i = 0x1D9; i < 512; i++) if (rec[i] != 0xFF) f = 0;
        CHECK(f, "1D9〜1FF は FF のまま");
        /* セーブあり：02 = 先頭の枠（8 KB 単位）、05〜06 = 大きさ（128 バイト単位、小さいほうが先）（ミューズの B ゲージのシミュレーション） */
        uint8_t e[3];
        muppi_map_entry(0x13, 0x80000, 0x02, 1, 3, e);   /* MBC3 512 KB・セーブ 8 KB・枠 3 */
        CHECK(muppi_dir_record(1, e, "DMG -    -  ", sj, 8, bm, 2026, 12, 13, 9, 5, 7, rec) == 0
              && rec[1] == 1 && rec[3] == 4 && rec[2] == 3 && rec[4] == 0 && rec[5] == 64 && rec[6] == 0, "8 KB：02 = 3、05〜06 = 64（40 00）");
        muppi_map_entry(0x1B, 0x40000, 0x03, 2, 8, e);   /* MBC5 256 KB・セーブ 32 KB・枠 8 */
        CHECK(muppi_dir_record(2, e, "DMG -    -  ", sj, 8, bm, 2026, 12, 13, 9, 5, 7, rec) == 0
              && rec[2] == 8 && rec[5] == 0x00 && rec[6] == 0x01, "32 KB：02 = 8、05〜06 = 256（00 01）");
        muppi_map_entry(0x06, 0x20000, 0x00, 5, 1, e);   /* MBC2 128 KB・枠 1 */
        CHECK(muppi_dir_record(3, e, "DMG -    -  ", sj, 8, bm, 2026, 12, 13, 9, 5, 7, rec) == 0
              && rec[1] == 5 && rec[2] == 1 && rec[5] == 4 && rec[6] == 0, "MBC2：02 = 1、05〜06 = 4");
        /* ムッピーの印：いつも入る・見分けられる */
        muppi_dir_record(2, tet, "DMG -    -  ", sj, 8, bm, 2026, 12, 13, 9, 5, 7, rec);
        CHECK(memcmp(rec + 0x1BF + 18, MUPPI_MARK, 8) == 0 && muppi_dir_has_mark(rec), "ムッピーで作った欄にはいつも印がある");
        { uint8_t shop[512]; memcpy(shop, rec, 512); memcpy(shop + 0x1BF + 18, "ABC00000", 8);
          CHECK(!muppi_dir_has_mark(shop), "お店の記録（3 文字 + 数字 5 けた）は印なしと分かる"); }
        { uint8_t brk[512]; memcpy(brk, rec, 512); brk[0x1BF + 2] = '-';
          CHECK(!muppi_dir_has_mark(brk), "日付の形がくずれていれば印とみなさない"); }
        { uint8_t ff[512]; memset(ff, 0xFF, 512); CHECK(!muppi_dir_has_mark(ff), "空きの欄は印なし"); }
        CHECK(muppi_dir_record(0, tet, "DMG -    -  ", sj, 8, bm, 2026, 12, 13, 9, 5, 7, rec) == MUPPI_WE_RANGE, "欄 0（メニュー）は作らない");
        const uint8_t over[3] = { 0x2C, 0x1C, 0x00 };   /* 256 KB をブロック 7 から：はみ出す */
        CHECK(muppi_dir_record(2, over, "DMG -    -  ", sj, 8, bm, 2026, 12, 13, 9, 5, 7, rec) == MUPPI_WE_RANGE, "はみ出すブロックは作らない");
        const uint8_t bad[3] = { 0x01, 0x0C, 0x00 };    /* ROM のみにセーブの印 */
        CHECK(muppi_dir_record(2, bad, "DMG -    -  ", sj, 8, bm, 2026, 12, 13, 9, 5, 7, rec) == MUPPI_WE_FORMAT, "作れない形の項目からは作らない");
        const uint8_t sbad[3] = { 0x00, 0x0C, 0x04 };   /* セーブなしなのに枠 */
        CHECK(muppi_dir_record(2, sbad, "DMG -    -  ", sj, 8, bm, 2026, 12, 13, 9, 5, 7, rec) == MUPPI_WE_RANGE, "セーブなしの項目に枠があれば作らない");
        CHECK(muppi_dir_record(2, tet, "DMG -    -  ", sj, 45, bm, 2026, 12, 13, 9, 5, 7, rec) == MUPPI_WE_FORMAT, "文字の名前が長すぎれば作らない");
        CHECK(muppi_dir_record(2, tet, "DMG -    -  ", sj, 8, bm, 2026, 13, 13, 9, 5, 7, rec) == MUPPI_WE_FORMAT, "13 月は作らない");
    }
    /* セーブありの項目（nesdev の例と同じ形になるか）・セーブの割り当て */
    {
        uint8_t e[3], code; uint32_t u, rb;
        CHECK(muppi_map_entry(0x13, 0x80000, 0x02, 1, 0, e) == 0 && e[0] == 0x71 && e[1] == 0x04 && e[2] == 0x00, "MBC3 512 KB・セーブ 8 KB・ブロック 1・セーブ 0 番は 71 04 00（skaman の例と同じ）");
        CHECK(muppi_map_entry(0x06, 0x20000, 0x00, 5, 1, e) == 0 && e[0] == 0x48 && e[1] == 0x94 && e[2] == 0x04, "MBC2 128 KB・ブロック 5・セーブ 1 番は 48 94 04（skaman の例と同じ）");
        CHECK(muppi_map_entry(0x03, 0x40000, 0x03, 1, 4, e) == 0 && (e[0] & 3) == 1 && (e[1] & 0x80) && e[2] == 0x10, "MBC1 のセーブ 32 KB は印 011、セーブ 4 番は 10");
        CHECK(muppi_map_entry(0x03, 0x40000, 0x03, 1, 2, e) == MUPPI_WE_RANGE, "32 KB のセーブは 4 の倍数の位置だけ");
        CHECK(muppi_map_entry(0x1B, 0x40000, 0x02, 1, 16, e) == MUPPI_WE_RANGE && muppi_map_entry(0x1B, 0x40000, 0x03, 1, 16, e) == MUPPI_WE_RANGE, "セーブ 128 KB の外は作らない");
        CHECK(muppi_map_entry(0x01, 0x40000, 0x02, 1, 7, e) == 0 && e[2] == 0 && (e[0] & 3) == 0 && !(e[1] & 0x80), "RAM のない種類はヘッダーの RAM を見ない（セーブなし）");
        CHECK(muppi_save_code(0x1B, 0x01, &code, &u) == 0 && code == 2 && u == 1, "2 KB のセーブは 8 KB の枠");
        CHECK(muppi_save_code(0x06, 0x00, &code, &u) == 0 && code == 1 && u == 1, "MBC2 のセーブは 1 枠");
        CHECK(muppi_save_code(0x1B, 0x05, &code, &u) == MUPPI_WE_FUTURE, "64 KB のセーブはまだ作らない");
        uint8_t map[128];
        for (int i = 0; i < 128; i++) map[i] = 0xFF;
        map[0] = 0xA8; map[1] = 0; map[2] = 0; map[0x7E] = 0; map[0x7F] = 0;
        CHECK(muppi_map_sram_alloc(map, 1, &rb) == 0 && rb == 0, "セーブが空なら 0 番から");
        muppi_map_entry(0x13, 0x80000, 0x02, 1, 0, e); map[3] = e[0]; map[4] = e[1]; map[5] = e[2];   /* 項目 1：セーブ 0 番 */
        CHECK(muppi_map_sram_alloc(map, 1, &rb) == 0 && rb == 1, "0 番を使っていれば 1 番");
        CHECK(muppi_map_sram_alloc(map, 4, &rb) == 0 && rb == 4, "32 KB は 4 番から（4 の倍数）");
        uint8_t used[16]; CHECK(muppi_map_sram_used(map, used) == 0 && used[0] && !used[1], "使っている枠が分かる");
        /* 重なり：項目 2 にセーブ 0 番を足そうとすると断る */
        uint8_t out[128];
        muppi_map_entry(0x1B, 0x40000, 0x02, 5, 0, e);
        CHECK(muppi_map_apply(map, 2, e, out) == MUPPI_WE_RANGE, "ほかのゲームのセーブと重なるなら足さない");
        muppi_map_entry(0x1B, 0x40000, 0x02, 5, 1, e);
        CHECK(muppi_map_apply(map, 2, e, out) == 0 && out[8] == 0x04, "重ならなければ足す");
        /* 容量の超過：16 枠をうめる */
        for (int k = 1; k <= 4; k++) { muppi_map_entry(0x03, 0x8000 << 0, 0x03, (uint32_t)k, (uint32_t)(k - 1) * 4, e); map[k * 3] = e[0]; map[k * 3 + 1] = e[1]; map[k * 3 + 2] = e[2]; }
        CHECK(muppi_map_sram_used(map, used) == 0, "32 KB × 4 で 128 KB をうめる");
        CHECK(muppi_map_sram_alloc(map, 1, &rb) == MUPPI_WE_RANGE, "セーブの空きがなければ断る（容量の超過）");
        /* 壊れた地図：項目どうしが重なっている */
        map[6] = map[3]; map[7] = (uint8_t)((map[4] & 0x80) | 0x08); map[8] = map[5];
        CHECK(muppi_map_sram_used(map, used) == MUPPI_WE_FORMAT && muppi_map_sram_alloc(map, 1, &rb) == MUPPI_WE_FORMAT, "今の地図でセーブが重なっていれば、割り当てない");
        /* セーブありの W2 の計画 */
        MuppiWritePlan q;
        CHECK(muppi_write_build_w2(0x13, 0x80000, 0x02, 1, 3, 2, "POKEMON", &q) == 0 && q.mapEntry[2] == 0x0C && q.blockCount == 4, "セーブありの W2 の計画");
        MuppiWritePlan r2 = q; r2.mapEntry[2] = 0x40; CHECK(muppi_write_check_w2(&r2) == MUPPI_WE_RANGE, "セーブの場所が 128 KB の外なら断る");
        r2 = q; r2.mapEntry[0] = (uint8_t)(q.mapEntry[0] & ~3); r2.mapEntry[1] |= 0x80; CHECK(muppi_write_check_w2(&r2) == MUPPI_WE_FORMAT, "MBC3 に MBC2 のセーブの印なら断る");
    }
    printf("muppi_write_test: %d OK, %d NG\n", npass, nfail);
    return nfail ? 1 : 0;
}
