/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
 * etc_Plug-in: MusashiGB の公式プラグイン集 / official plugins for MusashiGB */
/*
 * dumper_template_test.c -- 吸い出し機プラグインを MusashiGB なしで試すための小さな台
 *                           a tiny harness to try a dumper plugin without MusashiGB
 *
 *   cc -I../../include -o dumper_template_test dumper_template_test.c && ./dumper_template_test
 *
 * 本体の役（progress・log・cancelled の3つの道具と、カートの情報）をまねて、口の関数を呼びます。
 * 自分の吸い出し機では、機械の代わりに「決まった答えを返す偽の機械」を用意して、
 * 成功・失敗・時間切れ・中止を確かめてください（見本：plugins/dumper_musashi/cdj_test.c）。
 */
#include <stdio.h>
#include <string.h>
#include "dumper_template.c"   /* プラグインそのものを、テストに一緒に入れる */

static int npass, nfail;
#define CHECK(c, msg) do { if (c) npass++; else { nfail++; printf("NG: %s\n", msg); } } while (0)

static char lastLog[512];
static void p_cb(void *u, uint32_t a, uint32_t t) { (void)u; (void)a; (void)t; }
static void l_cb(void *u, const char *m) { (void)u; snprintf(lastLog, sizeof lastLog, "%s", m); printf("  log: %s\n", m); }
static int c_cb(void *u) { (void)u; return 0; }

int main(void) {
    const DumperInfo *info = dumper_info();
    const DumperApi *api = dumper_api();
    DumperHost h = { 0, p_cb, l_cb, c_cb };

    /* 口の形：本体はこの3つで、版の違う DLL や形の合わない DLL を見分ける */
    CHECK(dumper_api_version() == DUMPER_API_VERSION, "api version");
    CHECK(info->apiVersion == DUMPER_API_VERSION && info->structSize == sizeof(DumperInfo), "info header");
    CHECK(DUMPER_INFO_HAS(info, systems) && info->systems && info->systems[0], "systems is set");
    CHECK(api->apiVersion == DUMPER_API_VERSION && api->structSize == sizeof(DumperApi), "api header");
    CHECK(DUMPER_HAS(api, open) && DUMPER_HAS(api, close) && DUMPER_HAS(api, dumpRom), "open/close/dumpRom present");
    /* caps と表が合っているか（ボタンを出したのに関数がない、を防ぐ） */
    CHECK(!(info->caps & DUMPER_CAP_SAVE) || DUMPER_HAS(api, dumpSave), "SAVE cap has dumpSave");
    CHECK(!(info->caps & DUMPER_CAP_CLOCK) || DUMPER_HAS(api, dumpClock), "CLOCK cap has dumpClock");
    CHECK(!(info->caps & DUMPER_CAP_RESTORE) || DUMPER_HAS(api, restoreSave), "RESTORE cap has restoreSave");

    /* 開く：雛形のままなら「見つかりません」で、理由が1行ログに出る */
    DumperSession *s = (DumperSession *)1;
    lastLog[0] = 0;
    int rc = api->open(&h, "COM3", &s);
    CHECK(rc == DUMPER_E_NO_DEVICE && s == NULL, "template open reports no device");
    CHECK(lastLog[0] != 0, "a reason was logged before failing");
    api->close(NULL);   /* NULL を閉じても落ちない */

    /* 開いていないセッションへの操作は断る */
    uint8_t buf[64]; uint32_t n = 99;
    DumperCart gb = { sizeof(DumperCart), "gb", NULL, 0, 0 };
    CHECK(api->dumpRom(NULL, &h, &gb, buf, sizeof buf, &n) == DUMPER_E_NO_DEVICE && n == 0, "closed session refused");

    /* 機種の確認（開いた状態をまねる） */
    g.inUse = 1;
    DumperCart md = { sizeof(DumperCart), "md", NULL, 0, 0 };
    CHECK(api->dumpRom(&g, &h, &md, buf, sizeof buf, &n) == DUMPER_E_UNSUPPORTED, "other system refused");
    CHECK(api->dumpRom(&g, &h, NULL, buf, sizeof buf, &n) == DUMPER_E_DEVICE, "missing cart refused");
    DumperCart nosave = { sizeof(DumperCart), "gb", NULL, 0, 0 };
    CHECK(api->dumpSave(&g, &h, &nosave, buf, sizeof buf, &n) == DUMPER_E_NO_SAVE, "no save refused");
    api->close(&g);
    CHECK(g.inUse == 0, "close releases the session");

    printf("dumper_template_test: %d OK, %d NG\n", npass, nfail);
    return nfail ? 1 : 0;
}
