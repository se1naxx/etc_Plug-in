/* filter_lcd_test.c — 偽の本体で液晶フィルターを試す。ROM は要らない。
 * PREVIEW=dir を付けると、見た目の確認用に PPM を書く（作った絵だけ。ゲームの画面は使わない）。 */
#define _POSIX_C_SOURCE 199309L
#include "filter_plugin.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
FILTER_EXPORT uint32_t filter_api_version(void);
FILTER_EXPORT const FilterInfo *filter_info(void);
FILTER_EXPORT const FilterApi *filter_api(void);
static int np, nf;
#define CHECK(c, ...) do { if (c) np++; else { nf++; printf("  NG %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static uint32_t src[144][160];
static uint32_t dst[144 * 8 * 1280];
static const FilterApi *A;

static FilterSession *op(uint32_t var, uint32_t sys, uint32_t k) {
    FilterOpen o = { sizeof o, var, sys, 160, 144, k }; FilterSession *s = 0;
    return A->open(&o, &s) == 0 ? s : 0;
}
static int run(FilterSession *s, uint32_t k, uint32_t fr) {
    FilterFrame f = { sizeof f, &src[0][0], 160, dst, 160 * k, fr, 0 };
    return A->apply(s, &f);
}
static void fill(uint32_t c) { for (int y = 0; y < 144; y++) for (int x = 0; x < 160; x++) src[y][x] = c; }
#define D(k, x, y) dst[(size_t)(y) * 160 * (k) + (x)]

/* ---- 見た目の確認用の絵（作りもの） ---- */
static const uint32_t PAL_GREEN[4] = { 0xE0F8D0, 0x88C070, 0x346856, 0x081820 };
static const uint32_t PAL_POCKET[4] = { 0xE0E0D0, 0xA8A898, 0x585850, 0x181818 };
static void scene_dmg(const uint32_t *pal, int t) {
    for (int y = 0; y < 144; y++) for (int x = 0; x < 160; x++) {
        int v = 0;
        if (y >= 112) v = ((x / 8 + y / 8) & 1) ? 1 : 2;                 /* 地面 */
        else if (y < 24) v = (x % 16 < 12 && y % 8 < 6 && y > 4) ? 3 : 0; /* 文字っぽい行 */
        else if ((x - 40) * (x - 40) + (y - 64) * (y - 64) < 400) v = 1;  /* 丸 */
        int bx = 60 + t * 3;                                               /* 動くブロック */
        if (x >= bx && x < bx + 16 && y >= 80 && y < 96) v = 3;
        src[y][x] = pal[v];
    }
}
static void scene_cgb(int t) {
    for (int y = 0; y < 144; y++) for (int x = 0; x < 160; x++) {
        uint32_t r = (uint32_t)(x * 255 / 159), g = (uint32_t)(y * 255 / 143), b = 255 - r;
        uint32_t c = r << 16 | g << 8 | b;
        if (y >= 112) c = ((x / 8 + y / 8) & 1) ? 0x30A040 : 0x206030;
        if ((x - 40) * (x - 40) + (y - 64) * (y - 64) < 400) c = 0xF8D030;
        int bx = 60 + t * 3;
        if (x >= bx && x < bx + 16 && y >= 80 && y < 96) c = 0xE03030;
        src[y][x] = c;
    }
}
static void ppm(const char *dir, const char *name, uint32_t w, uint32_t h, const uint32_t *p, uint32_t stride) {
    char path[512]; snprintf(path, sizeof path, "%s/%s.ppm", dir, name);
    FILE *f = fopen(path, "wb"); if (!f) return;
    fprintf(f, "P6\n%u %u\n255\n", w, h);
    for (uint32_t y = 0; y < h; y++) for (uint32_t x = 0; x < w; x++) {
        uint32_t c = p[y * stride + x]; unsigned char b[3] = { c >> 16, c >> 8, c }; fwrite(b, 1, 3, f);
    }
    fclose(f);
}
static void preview(const char *dir) {
    const uint32_t k = 4;
    struct { const char *n; uint32_t var, sys; int cgb; const uint32_t *pal; } P[] = {
        { "dmg", 1, FILTER_SYS_DMG, 0, PAL_GREEN }, { "pocket", 2, FILTER_SYS_DMG, 0, PAL_POCKET },
        { "cgb", 3, FILTER_SYS_CGB, 1, 0 } };
    for (int i = 0; i < 3; i++) {
        FilterSession *s = op(P[i].var, P[i].sys, k);
        for (int t = 0; t < 6; t++) {   /* 動かしてにじみを出す */
            if (P[i].cgb) scene_cgb(t); else scene_dmg(P[i].pal, t);
            run(s, k, (uint32_t)t + 1);
        }
        ppm(dir, P[i].n, 640, 576, dst, 640);
        char raw[32]; snprintf(raw, sizeof raw, "%s_raw", P[i].n);
        ppm(dir, raw, 160, 144, &src[0][0], 160);
        A->close(s);
    }
}

int main(void) {
    const FilterInfo *in = filter_info(); A = filter_api();
    CHECK(filter_api_version() == FILTER_API_VERSION && in->apiVersion == FILTER_API_VERSION && in->structSize == sizeof(FilterInfo), "info");
    CHECK(FILTER_INFO_HAS(in, variants) && strcmp(in->variants, "自動\n初代\nポケット\nカラー\nにじみなし") == 0, "variants");
    CHECK(in->scales == 0x1FC && (in->caps & FILTER_CAP_HISTORY) && (in->caps & FILTER_CAP_NO_GHOST) && !(in->caps & FILTER_CAP_SMOOTH), "caps/scales");
    CHECK(in->systems == (FILTER_SYS_BIT(FILTER_SYS_DMG) | FILTER_SYS_BIT(FILTER_SYS_CGB)), "systems");
    CHECK(FILTER_HAS(A, open) && FILTER_HAS(A, close) && FILTER_HAS(A, apply) && FILTER_HAS(A, reset), "api");

    /* 全部の画素を書く・上のバイトは 0（入力の上のバイトが汚れていても） */
    for (uint32_t var = 0; var < 5; var++) for (uint32_t k = 2; k <= 8; k++) {
        FilterSession *s = op(var, var == 3 ? FILTER_SYS_CGB : FILTER_SYS_DMG, k);
        fill(0xAB808080u);
        memset(dst, 0xEE, sizeof(uint32_t) * 160 * k * 144 * k);
        int rc = run(s, k, 1), ok = rc == 0;
        for (size_t i = 0; ok && i < (size_t)160 * k * 144 * k; i++) ok = (dst[i] >> 24) == 0;
        CHECK(ok, "all pixels var=%u k=%u rc=%d", var, k, rc);
        A->close(s);
    }

    /* 初代：すき間は「地の色」（画面でいちばん明るい色）に寄る。明るい背景では見えず、黒いドットの間に明るい筋 */
#define DOT() do { fill(0xFFFFFF); src[0][0] = 0; } while (0)
    FilterSession *a = op(0, FILTER_SYS_DMG, 4), *b = op(1, FILTER_SYS_DMG, 4);
    DOT(); run(a, 4, 1); uint32_t ga = D(4, 3, 0), ia = D(4, 1, 1), bga = D(4, 23, 20);
    run(b, 4, 1); uint32_t gb = D(4, 3, 0);
    CHECK(ia == 0 && ga == gb && ga == 0x6D6D6D && bga == 0xFFFFFF, "dmg gap on black %06x, on white %06x", ga, bga);
    A->close(a); A->close(b);
    /* カラー：すき間は少し暗い（自動でも同じ） */
    a = op(0, FILTER_SYS_CGB, 4); b = op(3, FILTER_SYS_DMG, 4);
    fill(0xC0C0C0); run(a, 4, 1); ga = D(4, 3, 0); run(b, 4, 1); gb = D(4, 3, 0);
    CHECK(ga == gb && ga == ((0xC0 * 232 >> 8) * 0x010101u), "auto cgb gap %06x", ga);
    A->close(a); A->close(b);

    /* 見た目の違い：黒いドットの間の筋は 初代 > ポケット。k=2 では薄く（黒に近く）なる */
    { FilterSession *s = op(2, FILTER_SYS_DMG, 4); DOT(); run(s, 4, 1);
      CHECK(D(4, 3, 0) == 0x4F4F4F && D(4, 23, 20) == 0xFFFFFF, "pocket gap %06x", D(4, 3, 0)); A->close(s); }
    { FilterSession *s = op(1, FILTER_SYS_DMG, 2); DOT(); run(s, 2, 1);
      CHECK((D(2, 1, 0) & 0xFF) < 0x6D && (D(2, 1, 0) & 0xFF) > 0, "k=2 fainter %06x", D(2, 1, 0)); A->close(s); }
    /* 初代の太いすき間：k=8 で 2 画素 */
    { FilterSession *s = op(1, FILTER_SYS_DMG, 8); DOT(); run(s, 8, 1);
      CHECK(D(8, 5, 0) == 0 && D(8, 6, 0) != 0 && D(8, 7, 0) != 0, "gap 2px at k=8"); A->close(s); }
    { FilterSession *s = op(2, FILTER_SYS_DMG, 8); DOT(); run(s, 8, 1);
      CHECK(D(8, 6, 0) == 0 && D(8, 7, 0) != 0, "pocket gap 1px at k=8"); A->close(s); }
    /* 一色の画面ではマス目が見えない（初代・ポケット） */
    { FilterSession *s = op(1, FILTER_SYS_DMG, 4); fill(0x88C070); run(s, 4, 1);
      CHECK(D(4, 3, 0) == 0x88C070 && D(4, 3, 3) == 0x88C070, "flat screen no grid %06x", D(4, 3, 0)); A->close(s); }

    /* にじみ：白 → 黒にしたとき、初代はゆっくり、ポケット・カラーは早く、必ず黒に着く */
    int steps[3];
    for (int v = 0; v < 3; v++) {
        FilterSession *s = op((uint32_t)v + 1, FILTER_SYS_DMG, 2);
        fill(0xFFFFFF); run(s, 2, 1); fill(0x000000);
        int n = 0; uint32_t fr = 2;
        do { run(s, 2, fr++); n++; } while (D(2, 0, 0) != 0 && n < 100);
        steps[v] = n; A->close(s);
    }
    CHECK(steps[0] < 100 && steps[1] < 100 && steps[2] < 100, "converges %d %d %d", steps[0], steps[1], steps[2]);
    CHECK(steps[0] > steps[1] && steps[1] > steps[2], "ghost order dmg %d pocket %d cgb %d", steps[0], steps[1], steps[2]);
    /* 黒 → 白でも着く */
    { FilterSession *s = op(1, FILTER_SYS_DMG, 2); fill(0); run(s, 2, 1); fill(0xFFFFFF); int n = 0; uint32_t fr = 2;
      do { run(s, 2, fr++); n++; } while (D(2, 0, 0) != 0xFFFFFF && n < 100);
      CHECK(n < 100, "up converges %d", n); A->close(s); }
    /* カラーは 1 フレームで 9 割より先まで着く（速いスクロールでぶれない） */
    { FilterSession *s = op(3, FILTER_SYS_CGB, 2); fill(0xFFFFFF); run(s, 2, 1); fill(0); run(s, 2, 2);
      CHECK((D(2, 0, 0) & 0xFF) <= 0x19, "cgb 1 frame %06x", D(2, 0, 0)); A->close(s); }
    /* にじみなし：すぐ変わる。マス目は自動と同じ（カラー画面ならカラーのすき間） */
    { FilterSession *s = op(4, FILTER_SYS_DMG, 4); fill(0xFFFFFF); run(s, 4, 1); fill(0x808080); run(s, 4, 2);
      CHECK(D(4, 0, 0) == 0x808080 && D(4, 3, 0) == 0x808080, "no ghost dmg %06x %06x", D(4, 0, 0), D(4, 3, 0)); A->close(s);
      s = op(4, FILTER_SYS_CGB, 4); fill(0xC0C0C0); run(s, 4, 1);
      CHECK(D(4, 3, 0) == ((0xC0 * 232 >> 8) * 0x010101u), "no ghost cgb gap %06x", D(4, 3, 0)); A->close(s); }
    /* reset：前のフレームを忘れる */
    { FilterSession *s = op(1, FILTER_SYS_DMG, 2); fill(0xFFFFFF); run(s, 2, 1); fill(0); A->reset(s); run(s, 2, 2);
      CHECK(D(2, 0, 0) == 0, "reset %06x", D(2, 0, 0)); A->close(s); }

    /* 影：初代だけ。左上が暗いと、上と左の縁が少し暗い */
    { fill(0xFFFFFF); src[10][10] = 0x000000;
      FilterSession *s = op(1, FILTER_SYS_DMG, 4); run(s, 4, 1);
      uint32_t edge = D(4, 44, 44), mid = D(4, 45, 45);
      CHECK(mid == 0xFFFFFF && edge < 0xFFFFFF, "dmg shadow edge %06x mid %06x", edge, mid);
      A->close(s);
      s = op(2, FILTER_SYS_DMG, 4); run(s, 4, 1);
      CHECK(D(4, 44, 44) == 0xFFFFFF, "pocket no shadow %06x", D(4, 44, 44)); A->close(s); }

    /* 断る */
    CHECK(op(0, FILTER_SYS_SGB, 4) == 0, "sgb refused");
    { FilterOpen o = { sizeof o, 0, FILTER_SYS_SGB, 256, 224, 4 }; FilterSession *s = 0;
      CHECK(A->open(&o, &s) == FILTER_E_UNSUPPORTED, "sgb unsupported code"); }
    CHECK(op(5, FILTER_SYS_DMG, 4) == 0 && op(0, FILTER_SYS_DMG, 1) == 0 && op(0, FILTER_SYS_DMG, 9) == 0, "bad variant/scale");
    { FilterOpen o = { sizeof o, 0, FILTER_SYS_DMG, 256, 224, 4 }; FilterSession *s = 0;
      CHECK(A->open(&o, &s) == FILTER_E_PARAM, "bad size"); }
    { FilterOpen o = { sizeof o - 4, 0, FILTER_SYS_DMG, 160, 144, 4 }; FilterSession *s = 0;
      CHECK(A->open(&o, &s) == FILTER_E_PARAM, "old FilterOpen"); }
    a = op(0, FILTER_SYS_DMG, 4); b = op(0, FILTER_SYS_CGB, 4);
    CHECK(a && b && op(0, FILTER_SYS_DMG, 4) == 0, "2 sessions then NOMEM");
    { FilterFrame f = { sizeof f, &src[0][0], 160, dst, 639, 1, 0 }; CHECK(A->apply(a, &f) == FILTER_E_PARAM, "short dst stride"); }
    { FilterFrame f = { sizeof f, &src[0][0], 159, dst, 640, 1, 0 }; CHECK(A->apply(a, &f) == FILTER_E_PARAM, "short src stride"); }
    { FilterFrame f = { sizeof f, 0, 160, dst, 640, 1, 0 }; CHECK(A->apply(a, &f) == FILTER_E_PARAM, "null src"); }
    /* 0.8.6 までの本体は totalFrame のない小さい FilterFrame を渡す：それでも動く */
    { FilterFrame f = { offsetof(FilterFrame, totalFrame), &src[0][0], 160, dst, 640, 1, 0 };
      CHECK(A->apply(a, &f) == FILTER_OK, "old FilterFrame without totalFrame still works"); }
    { FilterFrame f = { offsetof(FilterFrame, frame), &src[0][0], 160, dst, 640, 1, 0 };
      CHECK(A->apply(a, &f) == FILTER_E_PARAM, "FilterFrame too small for v1"); }
    A->close(a);
    { FilterFrame f = { sizeof f, &src[0][0], 160, dst, 640, 1, 0 }; CHECK(A->apply(a, &f) == FILTER_E_PARAM, "closed session"); }
    /* 2 画面は別々：片方のにじみがもう片方に混ざらない */
    a = op(1, FILTER_SYS_DMG, 2);
    fill(0xFFFFFF); run(a, 2, 1); fill(0); run(b, 4, 1);
    CHECK(D(4, 0, 0) == 0, "sessions independent %06x", D(4, 0, 0));
    A->close(a); A->close(b);

    /* 速さ：k=8 で 1 フレーム */
    { FilterSession *s = op(1, FILTER_SYS_DMG, 8); scene_dmg(PAL_GREEN, 0);
      struct timespec t0, t1; clock_gettime(CLOCK_MONOTONIC, &t0);
      for (int i = 0; i < 100; i++) run(s, 8, (uint32_t)i + 1);
      clock_gettime(CLOCK_MONOTONIC, &t1);
      double ms = ((t1.tv_sec - t0.tv_sec) * 1e3 + (t1.tv_nsec - t0.tv_nsec) / 1e6) / 100;
      printf("  k=8: %.2f ms / frame, ", ms);
      A->close(s); s = op(1, FILTER_SYS_DMG, 4); clock_gettime(CLOCK_MONOTONIC, &t0);
      for (int i = 0; i < 100; i++) run(s, 4, (uint32_t)i + 1);
      clock_gettime(CLOCK_MONOTONIC, &t1);
      double ms4 = ((t1.tv_sec - t0.tv_sec) * 1e3 + (t1.tv_nsec - t0.tv_nsec) / 1e6) / 100;
      printf("k=4: %.2f ms / frame\n", ms4);
      CHECK(ms4 < 2.0, "k=4 under 2 ms (%.2f)", ms4);
      A->close(s); }
    A->close(0); A->reset(0);   /* NULL は何もしない */

    const char *pv = getenv("PREVIEW"); if (pv) preview(pv);
    printf("filter_lcd_test: %d OK, %d NG\n", np, nf);
    return nf != 0;
}
