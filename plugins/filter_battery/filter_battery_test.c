/* filter_battery_test.c — 偽の本体でリアル電池フィルターを試す。ROM は要らない。 */
#include "filter_plugin.h"
#include <stdio.h>
#include <string.h>
FILTER_EXPORT uint32_t filter_api_version(void);
FILTER_EXPORT const FilterInfo *filter_info(void);
FILTER_EXPORT const FilterApi *filter_api(void);
uint32_t battery_fade(uint64_t total, uint32_t variant, uint32_t system);
uint32_t battery_line_row(uint32_t seed);
static int np, nf;
#define CHECK(c, ...) do { if (c) np++; else { nf++; printf("  NG %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static uint32_t src[144][160];
static uint32_t dst[144 * 8 * 160 * 8];
static const FilterApi *A;
#define SECF(s) ((uint64_t)(s) * 4194304ull / 70224ull)
#define D(k, x, y) dst[(size_t)(y) * 160 * (k) + (x)]

static FilterSession *op(uint32_t var, uint32_t sys, uint32_t k) {
    FilterOpen o = { sizeof o, var, sys, 160, 144, k }; FilterSession *s = 0;
    return A->open(&o, &s) == 0 ? s : 0;
}
static int run(FilterSession *s, uint32_t k, uint64_t total) {
    FilterFrame f; memset(&f, 0, sizeof f);
    f.structSize = sizeof f; f.src = &src[0][0]; f.srcStride = 160; f.dst = dst; f.dstStride = 160 * k;
    f.frame = 0; f.totalFrame = total;
    return A->apply(s, &f);
}
static int run_old(FilterSession *s, uint32_t k) {   /* 0.8.6 の本体：totalFrame を渡さない */
    FilterFrame f; memset(&f, 0xAB, sizeof f);
    f.structSize = (uint32_t)(offsetof(FilterFrame, frame) + sizeof(uint32_t));
    f.src = &src[0][0]; f.srcStride = 160; f.dst = dst; f.dstStride = 160 * k; f.frame = 0;
    return A->apply(s, &f);
}
static const uint32_t PAL[4] = { 0xE0F8D0, 0x88C070, 0x346856, 0x081820 };
static void scene(void) {
    for (int y = 0; y < 144; y++) for (int x = 0; x < 160; x++) src[y][x] = PAL[(x / 8 + y / 8) & 3];
}
static int all_eq(uint32_t k, uint32_t c) {
    for (uint32_t y = 0; y < 144 * k; y++) for (uint32_t x = 0; x < 160 * k; x++) if (D(k, x, y) != c) return 0;
    return 1;
}
static int same_as_src(uint32_t k) {
    for (uint32_t y = 0; y < 144 * k; y++) for (uint32_t x = 0; x < 160 * k; x++)
        if (D(k, x, y) != src[y / k][x / k]) return 0;
    return 1;
}
static uint32_t luma(uint32_t c) { return ((c >> 16 & 0xFF) * 77 + (c >> 8 & 0xFF) * 150 + (c & 0xFF) * 29) >> 8; }
static int contrast(uint32_t k) {   /* 画面の明るさの幅 */
    uint32_t lo = 255, hi = 0;
    for (uint32_t y = 0; y < 144 * k; y += k) for (uint32_t x = 0; x < 160 * k; x += k) {
        uint32_t l = luma(D(k, x, y)); if (l < lo) lo = l; if (l > hi) hi = l;
    }
    return (int)hi - (int)lo;
}

int main(void) {
    A = filter_api();
    const FilterInfo *I = filter_info();
    printf("リアル電池 テスト\n");
    CHECK(filter_api_version() == FILTER_API_VERSION, "api version");
    CHECK(A->apiVersion == FILTER_API_VERSION && A->structSize == sizeof(FilterApi), "api struct");
    CHECK(I->structSize == sizeof(FilterInfo) && I->scales == 0x1FEu, "info");
    CHECK(I->systems == (FILTER_SYS_BIT(FILTER_SYS_DMG) | FILTER_SYS_BIT(FILTER_SYS_CGB)), "SGB は対象外");
    CHECK(I->caps == FILTER_CAP_HISTORY, "残像のため HISTORY");
    CHECK(strcmp(I->version, "1.2") == 0, "版は 1.2（%s）", I->version);
    CHECK(A->reset != 0, "reset がある");

    /* open の確認 */
    { FilterOpen o = { sizeof o, 0, FILTER_SYS_SGB, 256, 224, 2 }; FilterSession *s = 0;
      CHECK(A->open(&o, &s) == FILTER_E_UNSUPPORTED, "SGB を断る"); }
    { FilterOpen o = { sizeof o, 3, FILTER_SYS_DMG, 160, 144, 2 }; FilterSession *s = 0;
      CHECK(A->open(&o, &s) == FILTER_E_PARAM, "ない種類を断る"); }
    { FilterOpen o = { sizeof o, 0, FILTER_SYS_DMG, 160, 144, 9 }; FilterSession *s = 0;
      CHECK(A->open(&o, &s) == FILTER_E_PARAM, "9 倍を断る"); }

    /* 電池の持ち（境目） */
    uint64_t L35 = SECF(35 * 3600), L20 = SECF(20 * 3600), L1 = SECF(3600), L10 = SECF(600);
    CHECK(battery_fade(0, 0, FILTER_SYS_DMG) == 0, "はじめは 0");
    CHECK(battery_fade(L35 - SECF(3600), 0, FILTER_SYS_DMG) == 0, "初代：最後の 60 分の手前までは 0");
    CHECK(battery_fade(L35 - SECF(3600) + SECF(300), 0, FILTER_SYS_DMG) > 0, "初代：60 分前から薄くなり始める");
    CHECK(battery_fade(L35 - 1, 0, FILTER_SYS_DMG) < 256, "初代：35 時間の直前はまだ消えきらない");
    CHECK(battery_fade(L35, 0, FILTER_SYS_DMG) == 256, "初代：35 時間で消える");
    CHECK(battery_fade(L20, 0, FILTER_SYS_CGB) == 256, "カラー：20 時間で消える");
    CHECK(battery_fade(L20, 0, FILTER_SYS_DMG) == 0, "初代：20 時間ではまだ元気");
    CHECK(battery_fade(L20 - SECF(3600), 0, FILTER_SYS_CGB) == 0, "カラー：最後の 60 分の手前は 0");
    CHECK(battery_fade(L1, 1, FILTER_SYS_DMG) == 256 && battery_fade(L1 - SECF(360), 1, FILTER_SYS_DMG) == 0, "1 時間：最後の 6 分");
    CHECK(battery_fade(L10, 2, FILTER_SYS_CGB) == 256 && battery_fade(L10 - SECF(60), 2, FILTER_SYS_CGB) == 0, "10 分：最後の 1 分");
    CHECK(battery_fade(~0ull, 0, FILTER_SYS_DMG) == 256, "とても大きな値でも消えたまま");
    { int mono = 1; uint32_t prev = 0;
      for (uint64_t t = L35 - SECF(3600); t <= L35; t += SECF(30)) { uint32_t a = battery_fade(t, 0, FILTER_SYS_DMG); if (a < prev) mono = 0; prev = a; }
      CHECK(mono, "時間とともに薄くなるだけ（戻らない）"); }
    { uint64_t st = L35 - SECF(3600);
      uint32_t q1 = battery_fade(st + SECF(900), 0, FILTER_SYS_DMG), q3 = battery_fade(st + SECF(2700), 0, FILTER_SYS_DMG);
      CHECK(q1 < 32 && q3 > 128, "はじめゆっくり、終わりほど速い（%u / %u）", q1, q3); }

    /* 絵の確認 */
    scene();
    for (uint32_t k = 1; k <= 8; k++) {
        FilterSession *s = op(0, FILTER_SYS_DMG, k);
        CHECK(s && run(s, k, 0) == 0 && same_as_src(k), "k=%u：元気なときはそのまま（拡大だけ）", k);
        A->close(s);
    }
    {   FilterSession *s = op(0, FILTER_SYS_DMG, 3);
        run(s, 3, 1000);
        int c0 = contrast(3);
        run(s, 3, L35 - SECF(1800)); int c1 = contrast(3);
        run(s, 3, L35 - SECF(300));  int c2 = contrast(3);
        CHECK(c0 > c1 && c1 > c2 && c2 > 0, "初代：だんだん薄くなる（%d → %d → %d）", c0, c1, c2);
        run(s, 3, L35 + 60);
        CHECK(all_eq(3, PAL[0]), "初代：消えると液晶の地の色（いちばん明るい色）一色");
        /* 消えたあと、画面が暗い場面になっても地の色は覚えたまま */
        for (int y = 0; y < 144; y++) for (int x = 0; x < 160; x++) src[y][x] = PAL[3];
        run(s, 3, L35 + 70);
        CHECK(all_eq(3, PAL[0]), "初代：暗い場面でも消えた色は変わらない");
        scene();
        /* 一時停止中の再描画（同じ値）では同じ絵 */
        run(s, 3, L35 - SECF(600)); uint32_t a1 = D(3, 50, 50);
        run(s, 3, L35 - SECF(600)); uint32_t a2 = D(3, 50, 50);
        CHECK(a1 == a2, "同じ totalFrame なら同じ絵（一時停止）");
        A->close(s);
    }
    {   FilterSession *s = op(0, FILTER_SYS_CGB, 2);
        run(s, 2, L20 + 60);
        CHECK(all_eq(2, 0x1C1C1Cu), "カラー：消えると暗い灰色");
        run(s, 2, L20 - SECF(1800));
        CHECK(contrast(2) > 0 && !all_eq(2, 0x1C1C1Cu), "カラー：消えかけはまだ見える");
        A->close(s);
    }
    /* 1.1：残像とにじみ */
    {   /* 元気なときは、動くものに残像なし */
        FilterSession *s = op(0, FILTER_SYS_DMG, 1);
        scene(); run(s, 1, 100);
        for (int y = 0; y < 144; y++) for (int x = 0; x < 160; x++) src[y][x] = PAL[(x / 8 + y / 8 + 1) & 3];
        run(s, 1, 101);
        CHECK(same_as_src(1), "元気なときは残像なし");
        A->close(s);
    }
    {   /* 消えかけは、前の画面が残る */
        FilterSession *s = op(0, FILTER_SYS_DMG, 1);
        scene(); run(s, 1, 100);                     /* 地の色を覚える */
        uint64_t t = L35 - SECF(600);
        run(s, 1, t);
        uint32_t before = D(1, 4, 4);                /* (4,4) は PAL[0] の場所 */
        for (int y = 0; y < 144; y++) for (int x = 0; x < 160; x++) src[y][x] = PAL[3];   /* 真っ黒な場面に変わる */
        run(s, 1, t + 1);
        uint32_t ghosted = D(1, 4, 4);
        FilterSession *s2 = op(0, FILTER_SYS_DMG, 1);
        scene(); run(s2, 1, 100); A->reset(s2);
        for (int y = 0; y < 144; y++) for (int x = 0; x < 160; x++) src[y][x] = PAL[3];
        run(s2, 1, t + 1);                           /* 前の画面なしで同じ時刻 */
        uint32_t fresh = D(1, 4, 4);
        CHECK(luma(ghosted) > luma(fresh), "消えかけは前の明るい画面が残る（残像）");
        CHECK(before != ghosted, "残像でも少しずつ変わる");
        /* reset で残像を忘れる */
        scene(); run(s, 1, t + 2);
        A->reset(s);
        for (int y = 0; y < 144; y++) for (int x = 0; x < 160; x++) src[y][x] = PAL[3];
        run(s, 1, t + 3);
        uint32_t afterReset = D(1, 4, 4);
        run(s2, 1, t + 3);
        CHECK(afterReset == D(1, 4, 4) || luma(afterReset) <= luma(ghosted), "reset のあとは残像なし");
        A->close(s); A->close(s2);
    }
    {   /* 後半はにじむ：1 ドットの黒が周りに広がる */
        FilterSession *s = op(2, FILTER_SYS_DMG, 1);
        for (int y = 0; y < 144; y++) for (int x = 0; x < 160; x++) src[y][x] = PAL[0];
        src[70][80] = PAL[3];
        uint64_t L10b = SECF(600);
        run(s, 1, L10b - SECF(15));                  /* 後半 */
        uint32_t nb = D(1, 81, 70);
        CHECK(nb != PAL[0] && luma(nb) < luma(PAL[0]), "後半はとなりのドットににじむ");
        A->close(s);
        s = op(2, FILTER_SYS_DMG, 1);
        run(s, 1, L10b - SECF(50));                  /* 前半 */
        CHECK(D(1, 81, 70) == PAL[0] || luma(D(1, 81, 70)) == luma(PAL[0]), "前半はにじまない");
        A->close(s);
        scene();
    }
    /* 1.2：電源が落ちたときの線 */
    {   /* 行の散らばり：上に寄る、毎回ちがう、範囲内 */
        uint32_t cnt[144] = {0}, sum = 0, top = 0, minr = 999, maxr = 0, distinct = 0;
        for (uint32_t i = 0; i < 20000; i++) {
            uint32_t r = battery_line_row(i * 2654435761u);
            if (r < 144) { cnt[r]++; }
            sum += r;
            if (r < 72) { top++; }
            if (r < minr) { minr = r; }
            if (r > maxr) { maxr = r; }
        }
        for (int i = 0; i < 144; i++) if (cnt[i]) distinct++;
        CHECK(minr >= 4 && maxr <= 104, "線は 4〜104 行目（%u〜%u）", minr, maxr);
        CHECK(sum / 20000 >= 30 && sum / 20000 <= 44, "平均は上から約 1/4（%u 行目）", sum / 20000);
        CHECK(top > 20000 * 7 / 10, "7 割以上が上半分（%u）", top);
        CHECK(distinct > 60, "いろいろな行に出る（%u 種類）", distinct);
    }
    {   FilterSession *s = op(2, FILTER_SYS_DMG, 1);
        uint64_t L10c = SECF(600);
        scene(); run(s, 1, 100);
        run(s, 1, L10c - 1);
        int lines = 0;
        for (int y = 0; y < 144; y++) { int dark = 1; for (int x = 0; x < 160; x++) if (D(1, x, y) == PAL[0]) dark = 0; lines += dark; }
        CHECK(lines == 0, "消える前は線なし");
        run(s, 1, L10c);
        int row = -1, n = 0;
        for (int y = 0; y < 144; y++) { int all = 1; for (int x = 0; x < 160; x++) if (D(1, x, y) == PAL[0]) all = 0; if (all) { row = y; n++; } }
        CHECK(n == 1 && row >= 4 && row <= 104, "消えた瞬間に線が 1 本（%d 行目）", row);
        uint32_t c0 = row >= 0 ? D(1, 0, row) : 0;
        CHECK(luma(c0) < luma(PAL[0]) / 2, "線は暗い");
        run(s, 1, L10c);                               /* 一時停止 */
        CHECK(row >= 0 && D(1, 0, row) == c0, "一時停止中は線も止まる");
        run(s, 1, L10c + 30);
        uint32_t c1 = row >= 0 ? D(1, 0, row) : 0;
        CHECK(luma(c1) > luma(c0) && c1 != PAL[0], "線はだんだん薄くなる");
        CHECK(row >= 0 && D(1, 0, row + 1) == PAL[0] && D(1, 0, row - 1) == PAL[0], "線は 1 行だけ");
        run(s, 1, L10c + 60);
        CHECK(all_eq(1, PAL[0]), "約 1 秒で線は消える");
        A->close(s);
        /* ちがう場面なら、ちがう行に出ることがある */
        int rows[8], diff = 0;
        for (int i = 0; i < 8; i++) {
            FilterSession *t2 = op(2, FILTER_SYS_DMG, 1);
            scene(); src[0][i * 5] = PAL[3 - (i & 1)]; src[60][i * 7] = PAL[2];
            run(t2, 1, 100); run(t2, 1, L10c);
            rows[i] = -1;
            for (int y = 0; y < 144; y++) { int all = 1; for (int x = 0; x < 160; x++) if (D(1, x, y) == PAL[0]) all = 0; if (all) rows[i] = y; }
            if (i && rows[i] != rows[0]) diff = 1;
            A->close(t2);
        }
        CHECK(diff, "場面がちがうと線の行もちがう");
        scene();
        /* ずっと前に消えていたら線は出ない（あとからフィルターを選んだとき） */
        s = op(2, FILTER_SYS_DMG, 1);
        run(s, 1, 100); run(s, 1, L10c + 5000);
        CHECK(all_eq(1, PAL[0]), "ずっと前に消えていたら線なし");
        A->close(s);
    }
    /* 古い本体（0.8.6）では何もしない */
    {   FilterSession *s = op(2, FILTER_SYS_DMG, 2);
        CHECK(s && run_old(s, 2) == 0 && same_as_src(2), "古い本体ではそのままの絵");
        A->close(s);
    }
    /* 通信プレイの 2 画面：別々の totalFrame */
    {   FilterSession *s1 = op(2, FILTER_SYS_DMG, 2), *s2 = op(2, FILTER_SYS_DMG, 2);
        CHECK(s1 && s2 && s1 != s2, "2 画面を開ける");
        FilterSession *s3 = op(2, FILTER_SYS_DMG, 2);
        CHECK(s3 == 0, "3 つ目は断る");
        run(s1, 2, L10 + 60); CHECK(all_eq(2, PAL[0]), "1P は消えた");
        run(s2, 2, 100); CHECK(same_as_src(2), "2P はまだ元気");
        A->close(s1); A->close(s2);
    }
    /* おかしな値 */
    {   FilterSession *s = op(0, FILTER_SYS_DMG, 2);
        FilterFrame f; memset(&f, 0, sizeof f); f.structSize = sizeof f; f.src = &src[0][0]; f.srcStride = 160; f.dst = dst; f.dstStride = 100;
        CHECK(A->apply(s, &f) == FILTER_E_PARAM, "dstStride が足りないと断る");
        f.dstStride = 320; f.structSize = 8;
        CHECK(A->apply(s, &f) == FILTER_E_PARAM, "structSize が小さすぎると断る");
        A->close(s);
    }

    printf("%d 項目 OK、%d 項目 NG\n", np, nf);
    return nf ? 1 : 0;
}
