/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
 * etc_Plug-in: MusashiGB の公式プラグイン集 / official plugins for MusashiGB */
/*
 * filter_template_test.c -- フィルタープラグインを MusashiGB なしで試すための小さな台
 *                           a tiny harness to try a filter plugin without MusashiGB
 *
 *   cc -o filter_template_test filter_template_test.c && ./filter_template_test
 *
 * 本体の役（open → apply を何回か → close）をまねます。
 * 自分のフィルターでは、決まった色の画面を入れて、出てくる画素を確かめてください
 * （見本：plugins/filter_lcd/filter_lcd_test.c。にじみ・リセット・2 画面も確かめています）。
 */
#include <stdio.h>
#include <string.h>
#include "filter_template.c"   /* プラグインそのものを、テストに一緒に入れる */

static int npass, nfail;
#define CHECK(c, msg) do { if (c) npass++; else { nfail++; printf("NG: %s\n", msg); } } while (0)

static uint32_t src[144 * 160], dst[144 * 4 * 160 * 4];

int main(void) {
    const FilterInfo *info = filter_info();
    const FilterApi *api = filter_api();
    CHECK(filter_api_version() == FILTER_API_VERSION && info->apiVersion == FILTER_API_VERSION, "API の版");
    CHECK(info->structSize == sizeof(FilterInfo) && api->structSize == sizeof(FilterApi), "表の大きさ");
    CHECK(info->systems != 0 && info->scales != 0, "画面の種類と倍率がある（0 だと読み込まれない・使われない）");

    FilterOpen o = { sizeof o, 1, FILTER_SYS_DMG, 160, 144, 4 };
    FilterSession *s = 0, *s2 = 0, *s3 = 0;
    CHECK(api->open(&o, &s) == FILTER_OK && s, "open");
    CHECK(api->open(&o, &s2) == FILTER_OK && s2 && s2 != s, "2 画面目も open できる（通信プレイ）");
    CHECK(api->open(&o, &s3) == FILTER_E_NOMEM, "3 つ目は断る");

    for (int i = 0; i < 160 * 144; i++) src[i] = 0xFF808080u;   /* 上のバイトが汚れていても */
    memset(dst, 0xEE, sizeof dst);
    FilterFrame f = { sizeof f, src, 160, dst, 640, 0 };
    CHECK(api->apply(s, &f) == FILTER_OK, "apply");
    int all = 1;
    for (size_t i = 0; i < sizeof dst / sizeof dst[0]; i++) all &= (dst[i] >> 24) == 0;
    CHECK(all, "全部の画素を書き、上の 1 バイトは 0");
    CHECK(dst[0] == 0x808080 && dst[3 * 640] == 0x404040, "横じま：ドットの下の行が暗い");

    f.dstStride = 100;
    CHECK(api->apply(s, &f) == FILTER_E_PARAM, "おかしな値は断る");
    o.scale = 9;
    CHECK(api->open(&o, &s3) == FILTER_E_PARAM, "使えない倍率は断る");

    api->close(s); api->close(s2);
    printf("filter_template_test: %d OK, %d NG\n", npass, nfail);
    return nfail != 0;
}
