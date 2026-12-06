/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
 * etc_Plug-in: MusashiGB の公式プラグイン集 / official plugins for MusashiGB */
/*
 * filter_template.c -- 画面フィルタープラグインの雛形（画面フィルタープラグインの口 v1、filter_plugin.h）
 *                      template for a screen filter plugin (filter plugin API v1)
 *
 * このままビルドすると、MusashiGB 0.8.6 以降の「表示 > フィルター」に
 * 「見本：くっきり」「見本：横じま」の2つが出る DLL ができます。
 * 「TODO」の所（1 ドットを k×k に描く部分）を、自分のフィルターに書き換えてください。
 *
 * As built, this DLL shows up in MusashiGB 0.8.6+ under View > Filter as two entries.
 * Replace the parts marked TODO (how one pixel becomes a k x k block) with your filter.
 *
 * 使い方 / how to use
 *   1. このフォルダをコピーし、ファイル名を filter_<名前>.c にする（DLL 名は必ず filter_ で始め、全部小文字）。
 *   2. 「1. 名前とできること」を書き換える。
 *   3. 「2. 1 フレームを描く」の TODO を書く。
 *   4. filter_template_test.c を通す。
 *   5. build.sh（または build_msvc.bat / build_mingw.bat）でビルドし、plugins に置く。
 *   くわしくは docs/filter_plugin_guide.md を読んでください。
 *
 * 守ること（本体との約束。くわしくは filter_plugin.h）
 *   - 計算だけをする。ファイル・ネット・スレッド・OS の機能は使わない。
 *   - 色は本体がパレット・色補正をかけ終わっている。フィルターは色補正をしない。
 *   - dst の全部の画素を書く。上の 1 バイトは 0 にする。
 *   - 失敗したら負の値（FILTER_E_*）を返す。本体はそのプレイ中「なし」に戻す。
 *   - 通信プレイでは 2 画面ぶん open される。セッションは 2 つ以上持てるようにする。
 */
#include "filter_plugin.h"

/* ================================================================ 1. 名前とできること */

#define T_NAME     "見本"                 /* メニュー・プラグイン情報に出る名前（UTF-8） */
#define T_VERSION  "0.1"                  /* このプラグインの版 */
#define T_VARIANTS "くっきり\n横じま"      /* 種類（'\n' 区切り）。1 つだけなら "" */
#define T_CAPS     0u                     /* FILTER_CAP_HISTORY / NO_GHOST / SMOOTH。前のフレームを使わないなら 0 */
#define T_SYSTEMS  (FILTER_SYS_BIT(FILTER_SYS_DMG) | FILTER_SYS_BIT(FILTER_SYS_CGB) | FILTER_SYS_BIT(FILTER_SYS_SGB))
#define T_SCALES   0x1FCu                 /* 使える倍率：bit k = k 倍。0x1FC は 2〜8 倍 */
#define T_NVARIANT 2u

/* ================================================================ セッション（画面ごとの状態） */

#define NSESS 2   /* 通信プレイの 2 画面 */
struct FilterSession {
    int      used;
    uint32_t variant, w, h, k;
    /* 前のフレームを使うフィルター（にじみなど）は、ここに画面を覚える（T_CAPS に FILTER_CAP_HISTORY） */
};
static struct FilterSession g_s[NSESS];

static int f_open(const FilterOpen *o, FilterSession **out) {
    if (!o || !out || o->structSize < sizeof(FilterOpen)) return FILTER_E_PARAM;
    if (o->variant >= T_NVARIANT || o->scale < 1 || o->scale > 8 || !((T_SCALES >> o->scale) & 1)) return FILTER_E_PARAM;
    if (!((T_SYSTEMS >> o->system) & 1)) return FILTER_E_UNSUPPORTED;
    if (!o->width || !o->height || o->width > 256 || o->height > 224) return FILTER_E_PARAM;
    for (int i = 0; i < NSESS; i++) if (!g_s[i].used) {
        FilterSession *s = &g_s[i];
        s->used = 1; s->variant = o->variant; s->w = o->width; s->h = o->height; s->k = o->scale;
        *out = s; return FILTER_OK;
    }
    return FILTER_E_NOMEM;
}
static void f_close(FilterSession *s) { if (s) s->used = 0; }
static void f_reset(FilterSession *s) { (void)s; /* 前のフレームを覚えていれば、ここで忘れる */ }

/* ================================================================ 2. 1 フレームを描く */

static uint32_t half(uint32_t c) { return (c & 0xFEFEFEu) >> 1; }   /* 明るさ半分 */

static int f_apply(FilterSession *s, const FilterFrame *f) {
    if (!s || !s->used || !f || f->structSize < sizeof(FilterFrame) || !f->src || !f->dst ||
        f->srcStride < s->w || f->dstStride < s->w * s->k) return FILTER_E_PARAM;
    uint32_t k = s->k;
    for (uint32_t y = 0; y < s->h; y++)
        for (uint32_t x = 0; x < s->w; x++) {
            uint32_t c = f->src[y * f->srcStride + x] & 0xFFFFFFu;   /* 上の 1 バイトは使わない */
            uint32_t *row = f->dst + (size_t)y * k * f->dstStride + (size_t)x * k;
            for (uint32_t j = 0; j < k; j++, row += f->dstStride)
                for (uint32_t i = 0; i < k; i++) {
                    /* TODO：1 ドット（色 c）の中の (i, j) の画素を決める。ここを書き換える */
                    uint32_t v = c;
                    if (s->variant == 1 && j == k - 1) v = half(c);   /* 横じま：各ドットのいちばん下の行を暗く */
                    row[i] = v;
                }
        }
    return FILTER_OK;
}

/* ================================================================ 3. 本体に見せる表（ここは変えなくてよい） */

static const FilterInfo g_info = {
    FILTER_API_VERSION, sizeof(FilterInfo), T_NAME, T_VERSION, T_CAPS, T_SYSTEMS, T_SCALES, T_VARIANTS,
};
static const FilterApi g_api = { FILTER_API_VERSION, sizeof(FilterApi), f_open, f_close, f_apply, f_reset };

FILTER_EXPORT uint32_t filter_api_version(void) { return FILTER_API_VERSION; }
FILTER_EXPORT const FilterInfo *filter_info(void) { return &g_info; }
FILTER_EXPORT const FilterApi *filter_api(void) { return &g_api; }

#ifdef _WIN32
/* C ランタイムなしで作るので、DLL の入口は自分で用意する */
int __stdcall _DllMainCRTStartup(void *h, unsigned long r, void *p) { (void)h; (void)r; (void)p; return 1; }
#endif
