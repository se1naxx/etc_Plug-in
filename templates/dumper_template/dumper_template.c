/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
 * etc_Plug-in: MusashiGB の公式プラグイン集 / official plugins for MusashiGB */
/*
 * dumper_template.c -- 吸い出し機プラグインの雛形（吸い出し機プラグインの口 v1、dumper_plugin.h）
 *                      template for a cartridge dumper plugin (dumper plugin API v1)
 *
 * このままビルドすると、MusashiGB に読み込まれ、メニューに出る DLL ができます。
 * ただし機械とは話さないので、開こうとすると「機械が見つかりません」で終わります。
 * 「TODO」の所（機械と話す部分）を、自分の吸い出し機に合わせて書いてください。
 *
 * As built, this DLL loads and appears in MusashiGB's menu, but it talks to no device:
 * opening it ends with "no device". Fill in the parts marked TODO for your dumper.
 *
 * 使い方 / how to use
 *   1. このフォルダをコピーし、ファイル名を dumper_<名前>.c にする（DLL 名は必ず dumper_ で始める）。
 *   2. 「1. 名前とできること」を書き換える。
 *   3. 「2. 機械と話す部分」の TODO を書く。
 *   4. dumper_template_test.c を自分の機械に合わせて直し、通す。
 *   5. build.sh（または build_msvc.bat / build_mingw.bat）でビルドし、plugins に置く。
 *   くわしくは docs/dumper_plugin_guide.md を読んでください。
 *
 * 守ること（本体との約束。くわしくは dumper_plugin.h）
 *   - DLL は「機械と話して、生のバイトを返す」だけ。ファイルの読み書き・セーブの退避や
 *     確認・ヘッダーの確認は、本体がする。DLL はしない。
 *   - 時間切れは DLL が持つ。機械が黙っても、決まった時間で必ず戻る。
 *   - 失敗するときは、理由を host->log で1行送ってから、負の値（DUMPER_E_*）を返す。
 *   - 時々 host->cancelled を見て、1 なら機械を止めて DUMPER_E_CANCELLED で戻る。
 *   - データは本体が用意した buf に書く。足りなければ *size に要る大きさを入れて DUMPER_E_TOO_SMALL。
 *   - 同時に開くのは1つだけ。だから状態は静的に1つ持てばよい（メモリの確保は要らない）。
 */
#include "dumper_plugin.h"

/* ================================================================ 1. 名前とできること */

#define T_NAME    "TemplateDumper"   /* メニューに出る名前（UTF-8） */
#define T_VERSION "0.1"              /* このプラグインの版 */
#define T_SYSTEMS "gb,gbc"           /* 対応する機種（ゲーム機のプラグインと同じ名前、カンマ区切り） */
/* できること。作っていない機能は外す（メニューにボタンが出なくなる）。
 * COM ポートなどの選択が要らない機械なら DUMPER_CAP_PORT を外す（本体はポートの欄を出さず、port に NULL を渡す）。 */
#define T_CAPS    (DUMPER_CAP_ROM | DUMPER_CAP_SAVE | DUMPER_CAP_PORT)

#define T_TIMEOUT_MS 15000u          /* 機械が黙っていてよい最長の時間 */

/* ================================================================ 小さな道具（libc を使わない） */

static void hlog(const DumperHost *h, const char *m) { if (h && h->log) h->log(h->user, m); }
static void hprog(const DumperHost *h, uint32_t done, uint32_t total) { if (h && h->progress) h->progress(h->user, done, total); }
static int hcancel(const DumperHost *h) { return h && h->cancelled && h->cancelled(h->user); }

/* list（"gb,gbc" のようなカンマ区切り）に s がちょうど入っているか */
static int in_list(const char *list, const char *s) {
    while (*list) {
        const char *a = s, *b = list;
        while (*a && *b && *b != ',' && *a == *b) { a++; b++; }
        if (*a == 0 && (*b == 0 || *b == ',')) return 1;
        while (*list && *list != ',') list++;
        if (*list == ',') list++;
    }
    return 0;
}

/* 本体が渡すカートの情報を確かめる。対応しない機種なら、機械に何も送らずに断る。 */
static int cart_ok(const DumperCart *c, const DumperHost *h) {
    if (!c || c->structSize < offsetof(DumperCart, system) + sizeof(c->system) || !c->system) {
        hlog(h, T_NAME ": カートの情報が渡されていません"); return DUMPER_E_DEVICE;
    }
    if (!in_list(T_SYSTEMS, c->system)) { hlog(h, T_NAME ": この機種には対応していません"); return DUMPER_E_UNSUPPORTED; }
    return 0;
}
/* ヘッダー（読み込んでいるゲームの ROM の先頭）。足りなければ NULL。gb/gbc は 0x150 バイト。 */
static const uint8_t *cart_header(const DumperCart *c, uint32_t need) {
    if (c->structSize < offsetof(DumperCart, saveSize)) return 0;
    return (c->header && c->headerSize >= need) ? c->header : 0;
}
static uint32_t cart_save_size(const DumperCart *c) {
    return c->structSize >= offsetof(DumperCart, saveSize) + sizeof(c->saveSize) ? c->saveSize : 0;
}

/* ================================================================ 2. 機械と話す部分（TODO） */

/* 開いている機械の状態。同時に開くのは1つだけなので、静的に1つ持つ。 */
struct DumperSession {
    int inUse;
    /* TODO: ポートのハンドルなど、機械と話すのに要るものを置く */
};
static struct DumperSession g;

/* TODO: 機械を開く。開けたら 0、だめなら DUMPER_E_*（理由を log してから）。
 *   Windows の COM ポートなら CreateFileW("\\\\.\\COM3") → SetCommState → SetCommTimeouts。
 *   見本：plugins/dumper_musashi/cdj_port_win32.c */
static int dev_open(const DumperHost *h, const char *port) {
    (void)port;
    hlog(h, T_NAME ": 吸い出し機が見つかりません（雛形のままです。dev_open を書いてください）");
    return DUMPER_E_NO_DEVICE;
}
/* TODO: 機械を閉じる。必ず戻ること。 */
static void dev_close(void) {}

/* TODO: ROM を読む。buf に書き、*size に大きさを入れて 0。
 *   - 長くかかる処理の中では、時々 hprog() で進み具合を出し、hcancel() を見る。
 *   - 機械が T_TIMEOUT_MS より長く黙ったら、DUMPER_E_TIMEOUT で戻る。
 *   - buf が足りなければ *size に要る大きさを入れて DUMPER_E_TOO_SMALL。 */
static int dev_read_rom(const DumperHost *h, uint8_t *buf, uint32_t cap, uint32_t *size) {
    (void)buf; (void)cap; (void)size;
    /* 形の見本：
     *   for (;;) {
     *       if (hcancel(h)) { 機械に中止を伝える; hlog(h, "中止しました"); return DUMPER_E_CANCELLED; }
     *       機械から最大 50 ms 待って読む;
     *       何も来ないまま T_TIMEOUT_MS たったら { hlog(h, "応答がありません"); return DUMPER_E_TIMEOUT; }
     *       受け取った分を buf に足す（cap を超えるなら DUMPER_E_TOO_SMALL）;
     *       hprog(h, 受け取った量, 全体);
     *       終わりの合図なら { *size = 受け取った量; return 0; }
     *   }
     */
    (void)hprog; (void)hcancel;   /* 書き始めたら消してよい */
    hlog(h, T_NAME ": ROM の吸い出しはまだ作られていません");
    return DUMPER_E_UNSUPPORTED;
}

/* TODO: セーブを読む。expected は本体がヘッダーから出した大きさ（目安）。
 *   本当の大きさが違う種類（gb の MBC7 など）は、そちらを *size に返してよい（最後の判断は本体）。 */
static int dev_read_save(const DumperHost *h, const uint8_t *hdr, uint32_t expected,
                         uint8_t *buf, uint32_t cap, uint32_t *size) {
    (void)hdr; (void)expected; (void)buf; (void)cap; (void)size;
    hlog(h, T_NAME ": セーブの吸い出しはまだ作られていません");
    return DUMPER_E_UNSUPPORTED;
}

/* ================================================================ 3. 口の関数（ふつうは変えなくてよい） */

static int t_open(const DumperHost *h, const char *port, DumperSession **out) {
    if (!out) return DUMPER_E_DEVICE;
    *out = 0;
    if (g.inUse) { hlog(h, T_NAME ": すでに開かれています"); return DUMPER_E_DEVICE; }
    if ((T_CAPS & DUMPER_CAP_PORT) && (!port || !port[0])) { hlog(h, T_NAME ": ポートが指定されていません"); return DUMPER_E_NO_DEVICE; }
    int rc = dev_open(h, port);
    if (rc) return rc;
    g.inUse = 1;
    *out = &g;
    return DUMPER_OK;
}

static void t_close(DumperSession *s) {
    if (s != &g || !g.inUse) return;
    dev_close();
    g.inUse = 0;
}

static int t_dump_rom(DumperSession *s, const DumperHost *h, const DumperCart *cart,
                      uint8_t *buf, uint32_t cap, uint32_t *size) {
    if (!size || !buf) return DUMPER_E_DEVICE;
    *size = 0;
    if (s != &g || !g.inUse) { hlog(h, T_NAME ": 開かれていません"); return DUMPER_E_NO_DEVICE; }
    int rc = cart_ok(cart, h); if (rc) return rc;
    return dev_read_rom(h, buf, cap, size);
}

static int t_dump_save(DumperSession *s, const DumperHost *h, const DumperCart *cart,
                       uint8_t *buf, uint32_t cap, uint32_t *size) {
    if (!size || !buf) return DUMPER_E_DEVICE;
    *size = 0;
    if (s != &g || !g.inUse) { hlog(h, T_NAME ": 開かれていません"); return DUMPER_E_NO_DEVICE; }
    int rc = cart_ok(cart, h); if (rc) return rc;
    uint32_t expected = cart_save_size(cart);
    if (expected == 0) { hlog(h, T_NAME ": このゲームにはセーブがありません"); return DUMPER_E_NO_SAVE; }
    return dev_read_save(h, cart_header(cart, 0x150), expected, buf, cap, size);
}

static const DumperInfo kInfo = {
    DUMPER_API_VERSION, sizeof(DumperInfo), T_NAME, T_VERSION, T_CAPS, T_SYSTEMS
};

/* 表。作っていない関数は 0（NULL）にする。本体は DUMPER_HAS で確かめてから呼ぶ。
 * 時計（dumpClock）や書き戻し（restoreSave）を作ったら、ここに入れて T_CAPS にも足す。 */
static const DumperApi kApi = {
    DUMPER_API_VERSION, sizeof(DumperApi),
    t_open, t_close, t_dump_rom, t_dump_save,
    0 /* dumpClock */, 0 /* restoreSave */
};

DUMPER_EXPORT uint32_t dumper_api_version(void) { return DUMPER_API_VERSION; }
DUMPER_EXPORT const DumperInfo *dumper_info(void) { return &kInfo; }
DUMPER_EXPORT const DumperApi *dumper_api(void) { return &kApi; }

#ifdef _WIN32
/* C ランタイムを使わない DLL のための入口。 */
int __stdcall _DllMainCRTStartup(void *a, uint32_t b, void *c);
int __stdcall _DllMainCRTStartup(void *a, uint32_t b, void *c) { (void)a; (void)b; (void)c; return 1; }
#endif
