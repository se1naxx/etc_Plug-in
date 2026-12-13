/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
 * etc_Plug-in: MusashiGB の公式プラグイン集 / official plugins for MusashiGB */
/* cdj_mrp1_test.c — プラグインと MusashiRipper のファームウェアを、偽のカートでつないで試す（Linux / macOS）
 *
 * 別のスレッドで MusashiRipper のファームウェア（通信層＋カート層）を本当に動かし、socketpair で話させる。
 * ファームウェアと偽のカートは、MusashiRipper リポジトリ（MR=…）のものをそのまま使う。
 *   cc -std=c11 -pthread -I../include -I. -I$MR/firmware/src -o /tmp/cdj_mrp1_test cdj_mrp1_test.c \
 *      cdj_plugin.c cdj_proto.c cdj_mrp1.c mrp1_client.c cdj_port_test.c \
 *      $MR/firmware/src/mrp1.c $MR/firmware/src/gb.c $MR/test/fake_cart.c
 */
#define _POSIX_C_SOURCE 200809L
#include "cdj_proto.h"
#include "cdj_port.h"
#include "mrp1_client.h"
#include "mrp1.h"
#include "fake_cart.h"
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

DUMPER_EXPORT const DumperApi *dumper_api(void);
DUMPER_EXPORT const DumperInfo *dumper_info(void);
extern int cdj_test_port_opens, cdj_test_port_resets;
extern uint32_t cdj_test_baud, cdj_test_dev_baud;

static int npass, nfail;
#define CHECK(c, ...) do { if (c) npass++; else { nfail++; printf("  NG %s:%d: ", __func__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static uint32_t real_ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (uint32_t)(t.tv_sec * 1000 + t.tv_nsec / 1000000); }

/* ---- 吸い出し機（別スレッド）：MusashiRipper のファームウェア ---- */
/* bootMs：Arduino Mega の書き込み用プログラム（ブートローダー）の真似。ポートを開くとリセットされ、
   bootMs のあいだ何も届かなければ MusashiRipper が起動する。そのあいだに 1 バイトでも届くと、
   ブートローダーは待ち直す（届き続けると、いつまでも起動しない）。 */
typedef struct { int fd; volatile int stop; uint32_t bootMs; pthread_t th; } Dev;

static void *dev_main(void *arg) {
    Dev *d = arg;
    uint32_t t0 = real_ms();
    uint32_t lastRx = 0;
    int inBoot = d->bootMs > 0;
    mrp1_init();
    for (;;) {
        struct pollfd pf = { d->fd, POLLIN, 0 };
        int r = poll(&pf, 1, 10);
        fk_now_ms = real_ms() - t0;
        if (inBoot && fk_now_ms - lastRx >= d->bootMs) inBoot = 0;   /* 静かだったので起動した */
        if (r > 0) {
            uint8_t b[4096];
            ssize_t n = read(d->fd, b, sizeof b);
            if (n <= 0) break;                         /* プラグインがポートを閉じた */
            if (inBoot) { lastRx = fk_now_ms; continue; }   /* ブートローダー：聞かずに、待ち直す */
            for (ssize_t i = 0; i < n; i++) mrp1_feed(b[i], fk_now_ms);
        }
        mrp1_tick(fk_now_ms);
        if (fk_uart_len) {
            uint32_t off = 0;
            while (off < fk_uart_len) { ssize_t w = write(d->fd, fk_uart + off, fk_uart_len - off); if (w <= 0) break; off += (uint32_t)w; }
            fk_uart_len = 0;
        }
    }
    close(d->fd);
    return 0;
}

/* ---- 本体の代わり ---- */
typedef struct { char logs[128][512]; int nlogs; uint32_t lastDone, lastTotal; uint32_t cancelAfter; int nprog; } Rec;
static void h_progress(void *u, uint32_t d, uint32_t t) { Rec *r = u; r->lastDone = d; r->lastTotal = t; r->nprog++; }
static void h_log(void *u, const char *m) { Rec *r = u; if (r->nlogs < 128) snprintf(r->logs[r->nlogs++], 512, "%s", m); }
static int h_cancelled(void *u) { Rec *r = u; return r->cancelAfter && (uint32_t)r->nprog >= r->cancelAfter; }
static int any_log(Rec *r, const char *s) { for (int i = 0; i < r->nlogs; i++) if (strstr(r->logs[i], s)) return 1; return 0; }
static const char *last_log(Rec *r) { return r->nlogs ? r->logs[r->nlogs - 1] : ""; }

typedef struct { Dev d; Rec r; DumperHost h; DumperSession *s; const DumperApi *api; int openRc; } Ctx;

static void start(Ctx *c, uint32_t bootMs) {
    memset(c, 0, sizeof *c);
    c->api = dumper_api();
    c->h = (DumperHost){ &c->r, h_progress, h_log, h_cancelled };
    int sv[2]; socketpair(AF_UNIX, SOCK_STREAM, 0, sv);
    c->d.fd = sv[1]; c->d.bootMs = bootMs;
    fk_uart_len = 0; fk_drop_replies = 0;
    pthread_create(&c->d.th, NULL, dev_main, &c->d);
    char port[32]; snprintf(port, sizeof port, "fd:%d", sv[0]);
    cdj_test_dev_baud = 500000;    /* MusashiRipper は 500,000 baud */
    c->openRc = c->api->open(&c->h, port, &c->s);
}
static void end(Ctx *c) { c->api->close(c->s); pthread_join(c->d.th, NULL); }

static uint8_t buf[8u << 20];

static DumperCart cart(const char *sys, uint32_t saveSize) {
    DumperCart k = { sizeof(DumperCart), sys, fk.rom, 0x150, saveSize }; return k;
}

/* ---------------------------------------------------------------- テスト */

static void t_open(void) {
    fk_make_rom(FK_MBC5, 0x1B, 0x05, 0x02, "POKEMON");
    int resets = cdj_test_port_resets;
    Ctx c; start(&c, 300);   /* 起動に 0.3 秒 */
    CHECK(c.openRc == 0, "開ける（%d）%s", c.openRc, last_log(&c.r));
    CHECK(any_log(&c.r, "MusashiRipper 1.1.0（MRP1）"), "認識のログ：%s", last_log(&c.r));
    CHECK(cdj_test_baud == 500000 && cdj_test_port_resets == resets, "500,000 baud のまま、リセットし直さない");
    CHECK(strcmp(dumper_info()->version, "2.1") == 0, "プラグインは 2.1");
    end(&c);
}

static void t_rom_save_clock(void) {
    fk_make_rom(FK_MBC30, 0x10, 0x06, 0x05, "CRYSTAL");
    uint8_t live[5] = { 9, 29, 1, 0x01, 0x01 };
    memcpy(fk.rtcLive, live, 5);
    Ctx c; start(&c, 0);
    DumperCart k = cart("gbc", 32768);   /* 本体はヘッダーから 32 KB と思っている（MBC30 は 64 KB） */
    uint32_t n = 0;
    int rc = c.api->dumpRom(c.s, &c.h, &k, buf, sizeof buf, &n);
    CHECK(rc == 0 && n == fk.romSize && memcmp(buf, fk.rom, n) == 0, "ROM 2 MB（%d、%u）%s", rc, n, last_log(&c.r));
    CHECK(c.r.lastDone == fk.romSize && c.r.lastTotal == fk.romSize, "進み具合が 100%% に届く");
    rc = c.api->dumpSave(c.s, &c.h, &k, buf, sizeof buf, &n);
    CHECK(rc == 0 && n == 65536 && memcmp(buf, fk.ram, 65536) == 0, "セーブ 64 KB（本当の大きさで返す）（%d、%u）", rc, n);
    uint8_t clk[8];
    rc = c.api->dumpClock(c.s, &c.h, &k, clk, sizeof clk, &n);
    CHECK(rc == 0 && n == 5 && memcmp(clk, live, 5) == 0, "時計 5 バイト（%d）", rc);
    CHECK(any_log(&c.r, "カート：CRYSTAL（MBC30）ROM 2048 KB・セーブ 65536 バイト・時計あり"), "カートの 1 行をログに出す");
    rc = c.api->dumpRom(c.s, &c.h, &k, buf, 1000, &n);
    CHECK(rc == DUMPER_E_TOO_SMALL && n == fk.romSize, "場所が足りない（%d、%u）", rc, n);
    end(&c);
}

/* HuC3（ロボポン）の時計：256 ニブル。場所が 5 バイトしかなければ、要る大きさ（256）を返す */
static void t_huc3_clock(void) {
    fk_make_rom(FK_HUC3, 0xFE, 0x05, 0x03, "ROBOPON");
    for (int i = 0; i < 256; i++) fk.h3Nib[i] = (uint8_t)(i & 0x0F);
    fk.h3Min = 0x123; fk.h3Day = 0x045;
    Ctx c; start(&c, 0);
    DumperCart k = cart("gbc", 32768);
    uint32_t n = 0; static uint8_t clk[300];
    int rc = c.api->dumpClock(c.s, &c.h, &k, clk, 5, &n);
    CHECK(rc == DUMPER_E_TOO_SMALL && n == 256, "HuC3：5 バイトでは足りないと、256 を返す（%d、%u）", rc, n);
    rc = c.api->dumpClock(c.s, &c.h, &k, clk, sizeof clk, &n);
    CHECK(rc == 0 && n == 256 && memcmp(clk + 6, fk.h3Nib + 6, 250) == 0, "HuC3：時計 256 ニブル（%d、%u）%s", rc, n, last_log(&c.r));
    CHECK(clk[0] == 3 && clk[1] == 2 && clk[2] == 1 && clk[3] == 5 && clk[4] == 4 && clk[5] == 0, "HuC3：先頭 6 ニブルは今の時刻");
    CHECK(any_log(&c.r, "（HuC3）") && any_log(&c.r, "時計あり"), "HuC3：カートの 1 行に「時計あり」");
    CHECK(!any_log(&c.r, "受け取る場所が足りません"), "HuC3：聞き直しのときはログを出さない");
    fk.h3Dead = 1;
    rc = c.api->dumpClock(c.s, &c.h, &k, clk, sizeof clk, &n);
    CHECK(rc != 0 && any_log(&c.r, "時計が答えません"), "HuC3：時計が答えないときの言葉（%d）", rc);
    fk.h3Dead = 0;
    CHECK(fk.h3TimeWrites == 0 && fk.ramWrites == 0, "HuC3：時計もセーブも変えない");
    end(&c);
}

/* TAMA5（たまごっち）の時計：64 ニブル ＋ 8 バイト（0） */
static void t_tama5_clock(void) {
    fk_make_rom(FK_TAMA5, 0xFD, 0x04, 0x00, "GB TAMAGOTCHI 3");
    for (int pg = 0; pg < 4; pg++) for (int r = 0; r < 16; r++) fk.t5Pages[pg][r] = (uint8_t)((pg + r) & 0x0F);
    Ctx c; start(&c, 0);
    DumperCart k = cart("gb", 32);
    uint32_t n = 0; static uint8_t clk[300];
    int rc = c.api->dumpClock(c.s, &c.h, &k, clk, 5, &n);
    CHECK(rc == DUMPER_E_TOO_SMALL && n == 72, "TAMA5：5 バイトでは足りないと、72 を返す（%d、%u）", rc, n);
    memset(clk, 0xEE, sizeof clk);
    rc = c.api->dumpClock(c.s, &c.h, &k, clk, sizeof clk, &n);
    int same = 1;
    for (int pg = 0; pg < 4; pg++) for (int r = 0; r < 16; r++) if (clk[pg * 16 + r] != (r < 13 ? fk.t5Pages[pg][r] : 0)) same = 0;
    for (int i = 64; i < 72; i++) if (clk[i] != 0) same = 0;
    CHECK(rc == 0 && n == 72 && same, "TAMA5：4 ページと 8 バイトの 0（%d、%u）%s", rc, n, last_log(&c.r));
    CHECK(any_log(&c.r, "（TAMA5）") && any_log(&c.r, "時計あり"), "TAMA5：カートの 1 行に「時計あり」");
    CHECK(fk.t5RamWrites == 0 && fk.t5RtcCmds == 0, "TAMA5：内部 RAM にも時計にも書かない");
    end(&c);
}

/* 読めないカート：読んだヘッダーと見当をログに出す */
static void t_bad_header(void) {
    fk_make_rom(FK_MBC5, 0x19, 0x02, 0x00, "BLANK");
    memset(fk.rom, 0xFF, fk.romSize);
    Ctx c; start(&c, 0);
    DumperCart k = cart("gb", 0);
    uint32_t n = 0;
    int rc = c.api->dumpRom(c.s, &c.h, &k, buf, sizeof buf, &n);
    CHECK(rc != 0 && any_log(&c.r, "読んだヘッダー") && any_log(&c.r, "全部 0xFF"), "空っぽのカート：ヘッダーと見当をログに出す（%d）%s", rc, last_log(&c.r));
    end(&c);
}

/* GB メモリ（G-MMC1）：フラッシュ 1 MB とセーブ 128 KB。書き戻しは断る */
static void t_gbmem(void) {
    fk_make_rom(FK_GBMEM, 0x19, 0x05, 0x00, "NP M-MENU  MENU");
    Ctx c; start(&c, 0);
    DumperCart k = cart("gbc", 0);
    uint32_t n = 0;
    int rc = c.api->dumpRom(c.s, &c.h, &k, buf, sizeof buf, &n);
    CHECK(rc == 0 && n == 0x100000 && memcmp(buf, fk.rom, n) == 0, "GB メモリ：フラッシュ 1 MB（%d、%u）%s", rc, n, last_log(&c.r));
    CHECK(any_log(&c.r, "（GB メモリ・G-MMC1）ROM 1024 KB・セーブ 131072 バイト"), "GB メモリ：カートの 1 行");
    CHECK(any_log(&c.r, "隠れた地図（256 バイト、0x7F = 00 で正しい形）") && any_log(&c.r, "00: A8 00 00 "), "GB メモリ：ROM のあとに隠れた地図をログに出す");
    CHECK(fk.gbFlashBad == 5 && fk.gbMapErase == 0 && fk.gbUnprot == 0 && fk.gbMapWrites == 0 && fk.gbTriggers == 0,
          "GB メモリ：書く・消す・保護を外す命令は出さない（偽カートが知らない命令は、観測 2・4・WP の前置きのあとの命令の 5 回だけ：%d）", fk.gbFlashBad);
    CHECK(any_log(&c.r, "フラッシュの ID（読めた値）：メーカー C2 品番 89") && any_log(&c.r, "0:01/01 1:00/00") && any_log(&c.r, "ブロック 0（メニュー）は保護されている"), "GB メモリ：ID と保護をログに出す（値と読み方を分ける）");
    CHECK(any_log(&c.r, "保護の読み比べ（読むだけ") && any_log(&c.r, "00000: C2 89 01") && any_log(&c.r, "24000: C2 89 00"),
          "GB メモリ：保護の読み比べを 16 か所、場所ごとにログに出す");
    CHECK(any_log(&c.r, "地図の命令の観測（読むだけ") && any_log(&c.r, "段 1 地図を読む命令") && any_log(&c.r, "段 2 地図の前置き") && any_log(&c.r, "戻したあとは、ふだんと同じ読み方に戻った"),
          "GB メモリ：地図の命令の観測（4 段）をログに出す");
    CHECK(any_log(&c.r, "前置きのあとの ID 読み") && any_log(&c.r, "前と後の ID 読みは同じ（保護は変わっていない）"),
          "GB メモリ：前置きのあとの ID 読み（版 2）もログに出す");
    CHECK(any_log(&c.r, "命令を送るバンクを変えた ID 読み") && any_log(&c.r, "バンク 2 では ID 読みに入らなかった") && any_log(&c.r, "バンク 1 の 2 回の ID 読みは同じ"),
          "GB メモリ：バンクを変えた ID 読み（版 3）もログに出す");
    CHECK(any_log(&c.r, "前置きの並びを変えたあとの ID 読み") && any_log(&c.r, "最後の対照の ID 読みは最初と同じ"),
          "GB メモリ：前置きの並びを変えた ID 読み（版 4）もログに出す");
    CHECK(any_log(&c.r, "窓の中身（読むだけ") && any_log(&c.r, "前 0120： 21") && any_log(&c.r, "前と後の窓は同じ"),
          "GB メモリ：窓の中身（版 5）もログに出す");
    CHECK(any_log(&c.r, "/WP の観測（窓の手順 0A・02 を送ったあと") && any_log(&c.r, "電源を入れ直してください") && fk.gbWpCmds == 2,
          "GB メモリ：/WP の観測をログに出す（このテスト用の DLL、1 回だけ）");
    CHECK(!any_log(&c.r, "EE のところは"), "GB メモリ：ふつうのチップでは EE は出ない");
    {
        uint8_t mp[300]; uint32_t mn = 0;
        CHECK(c.api->dumpMap(c.s, &c.h, &k, mp, sizeof mp, &mn) == 0 && mn == 256 && memcmp(mp, fk.gbMap, 256) == 0, "GB メモリ：dumpMap で地図 256 バイトを返す");
        CHECK(c.api->dumpMap(c.s, &c.h, &k, mp, 100, &mn) == DUMPER_E_TOO_SMALL && mn == 256, "GB メモリ：場所が足りなければ TOO_SMALL（256）");
        CHECK(fk.gbFlashBad == 5 && fk.gbMapErase == 0 && fk.gbUnprot == 0, "GB メモリ：dumpMap で書く・消す命令は出さない（増えない）");
    }
    rc = c.api->dumpSave(c.s, &c.h, &k, buf, sizeof buf, &n);
    CHECK(rc == 0 && n == 0x20000 && memcmp(buf, fk.ram, n) == 0, "GB メモリ：セーブ 128 KB（%d、%u）", rc, n);
    uint32_t w = 0;
    rc = c.api->restoreSave(c.s, &c.h, &k, buf, 0x20000, &w);
    CHECK(rc != 0 && w == 0 && any_log(&c.r, "書き戻しには、まだ対応していません"), "GB メモリ：書き戻しは断る（%d）", rc);
    CHECK(fk.gbBadCmds == 0 && fk.ramWrites == 0, "GB メモリ：書く命令を一度も出さない");
    CHECK(fk.gbWpCmds == 2, "GB メモリ：窓の /WP の手順は、起動 1 回で 1 回だけ（%d）", fk.gbWpCmds);
    end(&c);
}

/* GB メモリ：空きブロックに書く（W1）。DLL とファームの二重の確認 */
static void t_write_flash(void) {
    static uint8_t data[0x8000], img[0x100000];
    for (int i = 0; i < 0x8000; i++) data[i] = (uint8_t)(i * 5 + 3);
    uint32_t w = 0; int rc;

    fk_make_rom(FK_GBMEM, 0x19, 0x05, 0x00, "NP M-MENU  MENU");
    memset(fk.rom + 0x60000, 0xFF, 0xA0000);
    memcpy(img, fk.rom, 0x100000);
    Ctx c; start(&c, 0);
    DumperCart k = cart("gbc", 0);
    CHECK(DUMPER_HAS(c.api, writeFlash) && (dumper_info()->caps & DUMPER_CAP_FLASH), "口に writeFlash がある");
    rc = c.api->writeFlash(c.s, &c.h, &k, 0x60000, data, 0x8000, &w);
    CHECK(rc == 0 && w == 0x8000 && memcmp(fk.rom + 0x60000, data, 0x8000) == 0, "32 KB を書く（%d、%u）%s", rc, w, last_log(&c.r));
    memcpy(img + 0x60000, data, 0x8000);
    CHECK(memcmp(img, fk.rom, 0x100000) == 0, "ほかの場所は変わらない");
    CHECK(any_log(&c.r, "フラッシュに書きました（32768 バイト、読み戻しの照合も一致）"), "書けたことをログに出す");
    CHECK(c.r.lastDone == 0x8000 && c.r.lastTotal == 0x8000, "進み具合が 100%% に届く");

    /* DLL が範囲の外を断る（ファームまで届かない） */
    uint32_t trig = fk.gbTriggers;
    rc = c.api->writeFlash(c.s, &c.h, &k, 0x40000, data, 0x80, &w);
    CHECK(rc == DUMPER_E_UNSUPPORTED && w == 0 && fk.gbTriggers == trig && any_log(&c.r, "空きブロック（ブロック 3〜7、128 バイト単位）の外"), "ブロック 2 は DLL が断る");
    rc = c.api->writeFlash(c.s, &c.h, &k, 0x70001, data, 0x80, &w);
    CHECK(rc == DUMPER_E_UNSUPPORTED && fk.gbTriggers == trig, "128 の倍数でない番地は DLL が断る");
    rc = c.api->writeFlash(c.s, &c.h, &k, 0xFFF80, data, 0x100, &w);
    CHECK(rc == DUMPER_E_UNSUPPORTED && fk.gbTriggers == trig, "1 MB を超えるのは DLL が断る");
    /* 同じ中身：書かずに成功 */
    rc = c.api->writeFlash(c.s, &c.h, &k, 0x60000, data, 0x80, &w);
    CHECK(rc == 0 && w == 0x80 && fk.gbTriggers == trig, "同じ中身なら書かずに済む（%d）", rc);
    /* 空きでも同じでもないところ：ファームが断る */
    static uint8_t other[0x80]; memset(other, 0x5A, sizeof other);
    rc = c.api->writeFlash(c.s, &c.h, &k, 0x60000, other, 0x80, &w);
    CHECK(rc == DUMPER_E_DEVICE && w == 0 && any_log(&c.r, "書こうとした中身と同じでもありませんでした"), "空きでないところには書かない（%d）", rc);
    /* 読み戻しが合わない：その場で止める */
    fk.gbProgFail = 1;
    rc = c.api->writeFlash(c.s, &c.h, &k, 0x70000, data, 0x8000, &w);
    CHECK(rc == DUMPER_E_DEVICE && w == 0 && fk.gbTriggers == trig + 1 && any_log(&c.r, "読み戻しが合いませんでした"), "照合が合わなければ止める（%d、%u）", rc, fk.gbTriggers - trig);
    fk.gbProgFail = 0;
    CHECK(any_log(&c.r, "止まったページ：0x70000"), "止まったページの番地をログに出す：%s", last_log(&c.r));
    CHECK(fk.gbBadCmds == 0 && fk.gbFlashBad == 0 && fk.gbProgLow == 0 && fk.gbProtHit == 0, "保護を外す・消す命令は出さず、ブロック 3 より前には書かない");
    /* 窓のしるしがない：ファームが断る */
    fk.gbNoSig = 1;
    rc = c.api->writeFlash(c.s, &c.h, &k, 0x80000, data, 0x80, &w);
    CHECK(rc == DUMPER_E_UNSUPPORTED && any_log(&c.r, "ファームが「書いてよいカートではない」と断りました"), "しるしがなければファームが断る（%d）", rc);
    fk.gbNoSig = 0;
    end(&c);

    /* 市販のカート：DLL が断る */
    fk_make_rom(FK_MBC1, 0x01, 0x00, 0x00, "TETRIS");
    memcpy(img, fk.rom, fk.romSize);
    start(&c, 0); k = cart("gb", 0);
    rc = c.api->writeFlash(c.s, &c.h, &k, 0x60000, data, 0x80, &w);
    CHECK(rc == DUMPER_E_UNSUPPORTED && w == 0 && memcmp(img, fk.rom, fk.romSize) == 0 && any_log(&c.r, "書けるのは GB メモリカートリッジだけ"), "市販のカートには書かない（%d）", rc);
    { uint8_t mp[256]; uint32_t mn = 1; CHECK(c.api->dumpMap(c.s, &c.h, &k, mp, sizeof mp, &mn) == DUMPER_E_UNSUPPORTED && mn == 0, "市販のカートには地図はない"); }
    end(&c);
}

/* GB メモリ：地図の FF の項目に足す（W2、仮想空間）。DLL とファームの二重の確認 */
static void t_write_map(void) {
    static const uint8_t ten[10] = { 0x01, 0x00, 0x30, 0x40, 0x00, 0x03, 0x24, 0x09, 0x10, 0x58 };
    uint8_t want[128], before[256]; uint32_t w = 0; int rc;
    fk_make_rom(FK_GBMEM, 0x19, 0x05, 0x00, "NP M-MENU  MENU");
    fk.gbTrigAny = 1;
    memset(fk.gbMap, 0xFF, 256);
    fk.gbMap[0] = 0xA8; fk.gbMap[3] = 0x2C; fk.gbMap[4] = 0x04; fk.gbMap[1] = fk.gbMap[2] = fk.gbMap[5] = 0;
    memcpy(fk.gbMap + 0x6E, ten, 10); fk.gbMap[0x7E] = fk.gbMap[0x7F] = 0;
    memcpy(want, fk.gbMap, 128); want[6] = 0x00; want[7] = 0x0C; want[8] = 0x00;
    Ctx c; start(&c, 0);
    DumperCart k = cart("gbc", 0);
    CHECK(DUMPER_HAS(c.api, writeMap) && (dumper_info()->caps & DUMPER_CAP_MAPW), "口に writeMap がある");
    rc = c.api->writeMap(c.s, &c.h, &k, want, 128, &w);
    CHECK(rc == 0 && w == 128 && memcmp(fk.gbMap, want, 128) == 0 && any_log(&c.r, "地図に書きました（128 バイト、読み戻しの照合も一致）"), "項目 2 を足す（%d）%s", rc, last_log(&c.r));
    CHECK(any_log(&c.r, "項目 2 の読み戻し：00 0C 00 （3 バイトとも思った値）") && any_log(&c.r, "合図のあと待った回数"), "書けたときも、項目の読み戻しと待った様子を出す");
    CHECK(fk.gbMapErase == 0 && fk.gbUnprot == 0 && fk.gbBadCmds == 0 && fk.gbTriggers == 0, "消す・保護を外す・本体を書く命令は出さない");
    rc = c.api->writeMap(c.s, &c.h, &k, want, 128, &w);
    CHECK(rc == 0 && w == 128 && fk.gbMapWrites == 1 && any_log(&c.r, "地図はもう同じです"), "同じ地図なら書かずに済む（%d）", rc);
    /* DLL が断る（ファームまで届かない） */
    int g60 = fk.gb60;
    { uint8_t bad1[128]; memcpy(bad1, want, 128); bad1[4] = 0x08; memcpy(before, fk.gbMap, 256);
      rc = c.api->writeMap(c.s, &c.h, &k, bad1, 128, &w);
      CHECK(rc == DUMPER_E_UNSUPPORTED && w == 0 && fk.gb60 == g60 && memcmp(before, fk.gbMap, 256) == 0 && any_log(&c.r, "今は FF の項目（1〜7）だけ"), "カービィの項目を変えるなら DLL が断る（%d）", rc); }
    { uint8_t bad2[128]; memcpy(bad2, want, 128); bad2[0x70] = 0x20;
      rc = c.api->writeMap(c.s, &c.h, &k, bad2, 128, &w);
      CHECK(rc == DUMPER_E_UNSUPPORTED && fk.gb60 == g60, "10 バイトを変えるなら DLL が断る"); }
    rc = c.api->writeMap(c.s, &c.h, &k, want, 64, &w);
    CHECK(rc == DUMPER_E_UNSUPPORTED && fk.gb60 == g60, "128 バイトでなければ断る");
    /* 照合が合わない：止める */
    { uint8_t w3[128]; memcpy(w3, want, 128); w3[9] = 0x2C; w3[10] = 0x10; w3[11] = 0x00;
      fk.gbMapFail = 1; memcpy(before, fk.gbMap, 256);
      rc = c.api->writeMap(c.s, &c.h, &k, w3, 128, &w);
      CHECK(rc == DUMPER_E_DEVICE && w == 0 && memcmp(before, fk.gbMap, 256) == 0 && any_log(&c.r, "地図の読み戻しが合いませんでした"), "照合が合わなければ止める（%d）", rc);
      CHECK(any_log(&c.r, "項目 3 の読み戻し：FF FF FF （3 バイトとも FF のまま：書き込みが効かなかった形）") && any_log(&c.r, "合図のあと待った回数"),
            "効かなかったとき、項目の読み戻し 3 バイトと待った様子をその場でログに出す");
      CHECK(any_log(&c.r, "命令の直前の読み（007F・0104）：") && any_log(&c.r, "。F0 を送った回数 "), "命令の直前の読み・0104・F0 の回数もログに出す");
      fk.gbMapFail = 0; }
    /* 一部だけ変わるチップ：その場で「一部だけ」と分かる */
    { uint8_t w4[128]; memcpy(w4, want, 128); w4[12] = 0x2C; w4[13] = 0x14; w4[14] = 0x00;
      fk.gbMapOnly = 13 + 1;
      rc = c.api->writeMap(c.s, &c.h, &k, w4, 128, &w);
      CHECK(rc == DUMPER_E_DEVICE && any_log(&c.r, "項目 4 の読み戻し：FF 14 FF （一部だけ変わった形）"), "一部だけ変わった形をその場でログに出す（%d）%s", rc, last_log(&c.r));
      fk.gbMapOnly = 0; }
    end(&c);
    /* 市販のカート：DLL が断る */
    fk_make_rom(FK_MBC1, 0x01, 0x00, 0x00, "TETRIS");
    start(&c, 0); k = cart("gb", 0);
    rc = c.api->writeMap(c.s, &c.h, &k, want, 128, &w);
    CHECK(rc == DUMPER_E_UNSUPPORTED && w == 0 && any_log(&c.r, "隠れた地図があるのは GB メモリカートリッジだけ"), "市販のカートには書かない（%d）", rc);
    end(&c);
}

static void t_restore(void) {
    static uint8_t data[65536 + 48];
    fk_make_rom(FK_MBC30, 0x10, 0x06, 0x05, "CRYSTAL");
    Ctx c; start(&c, 0);
    DumperCart k = cart("gbc", 65536);
    for (int i = 0; i < 65536 + 48; i++) data[i] = (uint8_t)(i * 13 + 1);
    uint32_t w = 0;
    int rc = c.api->restoreSave(c.s, &c.h, &k, data, 65536, &w);
    CHECK(rc == 0 && w == 65536 && memcmp(fk.ram, data, 65536) == 0, "書き戻し 64 KB（%d）%s", rc, last_log(&c.r));
    data[0] ^= 0xFF;
    rc = c.api->restoreSave(c.s, &c.h, &k, data, 65536 + 48, &w);
    CHECK(rc == 0 && w == 65536 && fk.ram[0] == data[0], "時計つき .sav は先頭 64 KB を書く（%d、%u）", rc, w);
    CHECK(any_log(&c.r, "先頭 65536 バイト"), "そのことをログで伝える");
    rc = c.api->restoreSave(c.s, &c.h, &k, data, 1000, &w);
    CHECK(rc == DUMPER_E_DEVICE && w == 0 && any_log(&c.r, "大きさが合いません"), "大きさ違いは書かない（%d）", rc);
    fk.stuckBit = 0;
    rc = c.api->restoreSave(c.s, &c.h, &k, data, 65536, &w);
    CHECK(rc == DUMPER_E_DEVICE && any_log(&c.r, "照合"), "照合の違いは失敗にする（%d）%s", rc, last_log(&c.r));
    fk.stuckBit = -1;
    end(&c);

    /* MBC7：512 バイトの .sav でも、カートの 256 バイトを書く */
    fk_make_rom(FK_MBC7, 0x22, 0x05, 0x00, "KIRBY");
    start(&c, 0);
    k = cart("gbc", 256);
    for (int i = 0; i < 512; i++) data[i] = (uint8_t)(255 - i);
    rc = c.api->restoreSave(c.s, &c.h, &k, data, 512, &w);
    CHECK(rc == 0 && w == 256, "MBC7：先頭 256 バイト（%d、%u）", rc, w);
    uint32_t n = 0;
    rc = c.api->dumpSave(c.s, &c.h, &k, buf, sizeof buf, &n);
    CHECK(rc == 0 && n == 256 && memcmp(buf, data, 256) == 0, "MBC7：書いたものが読める");
    end(&c);
}

/* 書き戻しにまだ対応していない基板：先に断って、カートには何も書かない */
/* HuC3：セーブの書き戻し（.sav の後ろの時計 264 バイトは書かない） */
static void t_huc3_restore(void) {
    static uint8_t data[32768 + 264];
    for (int i = 0; i < 32768 + 264; i++) data[i] = (uint8_t)(i * 11 + 7);
    fk_make_rom(FK_HUC3, 0xFE, 0x05, 0x03, "ROBOPON SUN");
    uint8_t nib[256]; memcpy(nib, fk.h3Nib, 256);
    Ctx c; start(&c, 0);
    DumperCart k = cart("gb", 32768);
    uint32_t w = 0;
    int rc = c.api->restoreSave(c.s, &c.h, &k, data, 32768 + 264, &w);
    CHECK(rc == 0 && w == 32768 && memcmp(fk.ram, data, 32768) == 0, "HuC3：時計つき .sav の先頭 32 KB を書き戻す（%d、%u）%s", rc, w, last_log(&c.r));
    CHECK(memcmp(nib, fk.h3Nib, 256) == 0 && fk.h3TimeWrites == 0 && fk.irSelects == 0, "HuC3：時計と赤外線には触らない");
    CHECK(any_log(&c.r, "カートの時計には触っていません"), "HuC3：時計は書かないとログで伝える");
    uint32_t n = 0;
    rc = c.api->dumpSave(c.s, &c.h, &k, buf, sizeof buf, &n);
    CHECK(rc == 0 && memcmp(buf, data, 32768) == 0, "HuC3：吸い出すと書いたとおり");
    rc = c.api->restoreSave(c.s, &c.h, &k, data, 32768 + 100, &w);
    CHECK(rc == DUMPER_E_DEVICE && any_log(&c.r, "大きさが合いません"), "HuC3：大きさが違う .sav は断る");
    end(&c);
}

static void t_no_restore(void) {
    static uint8_t data[32768];
    static const struct { int kind; uint8_t type; const char *name; } nr[] = {
        { FK_HUC1, 0xFF, "HuC1" }, { FK_MMM01, 0x0D, "MMM01" },
    };
    for (unsigned i = 0; i < sizeof nr / sizeof nr[0]; i++) {
        fk_make_rom(nr[i].kind, nr[i].type, 0x05, 0x03, "NORESTORE");
        Ctx c; start(&c, 0);
        DumperCart k = cart("gbc", 32768);
        uint32_t w = 99;
        uint32_t before = fk.ramWrites;
        int rc = c.api->restoreSave(c.s, &c.h, &k, data, 32768, &w);
        CHECK(rc == DUMPER_E_UNSUPPORTED && w == 0 && fk.ramWrites == before, "%s：書き戻しは断る（%d）", nr[i].name, rc);
        CHECK(any_log(&c.r, "まだ対応していません") && any_log(&c.r, nr[i].name), "%s：理由をログで伝える：%s", nr[i].name, last_log(&c.r));
        uint32_t n = 0;
        rc = c.api->dumpSave(c.s, &c.h, &k, buf, sizeof buf, &n);
        CHECK(rc == 0 && n == 32768, "%s：吸い出しはできる（%d）", nr[i].name, rc);
        end(&c);
    }
}

/* カラー対応のカート：0x0143 のカラーの印をタイトルに入れない（2026-12-11、実機で「POKEMON CARD GB?」と出た） */
static void t_title(void) {
    fk_make_rom(FK_HUC1, 0xFF, 0x05, 0x03, "POKEMON CARD GB");
    fk.rom[0x143] = 0x80; fk_fix_header(fk.rom + 0x100);
    Ctx c; start(&c, 0);
    DumperCart k = cart("gbc", 32768);
    uint32_t n = 0;
    c.api->dumpSave(c.s, &c.h, &k, buf, sizeof buf, &n);
    CHECK(any_log(&c.r, "カート：POKEMON CARD GB（HuC1）"), "カラーの印をタイトルに入れない：%s", c.r.nlogs ? c.r.logs[c.r.nlogs > 1 ? c.r.nlogs - 2 : 0] : "");
    end(&c);
}

static void t_errors(void) {
    fk_make_rom(FK_NONE, 0x00, 0x00, 0x00, "TETRIS");
    Ctx c; start(&c, 0);
    DumperCart k = cart("gb", 0);
    uint32_t n = 0; uint8_t b[16];
    CHECK(c.api->dumpSave(c.s, &c.h, &k, buf, sizeof buf, &n) == DUMPER_E_NO_SAVE, "セーブなし");
    CHECK(c.api->dumpClock(c.s, &c.h, &k, b, sizeof b, &n) == DUMPER_E_UNSUPPORTED, "時計なし");
    fk.present = 0;
    int rc = c.api->dumpRom(c.s, &c.h, &k, buf, sizeof buf, &n);
    CHECK(rc == DUMPER_E_NO_CART && any_log(&c.r, "カートが読めません"), "カートがない（%d）%s", rc, last_log(&c.r));
    fk.present = 1;
    DumperCart md = cart("md", 0);
    CHECK(c.api->dumpRom(c.s, &c.h, &md, buf, sizeof buf, &n) == DUMPER_E_UNSUPPORTED, "メガドライブはまだ");
    end(&c);

    fk_make_rom(FK_NONE, 0xFC, 0x05, 0x04, "CAMERA");   /* ポケットカメラ：まだ */
    start(&c, 0);
    rc = c.api->dumpRom(c.s, &c.h, &k, buf, sizeof buf, &n);
    CHECK(rc == DUMPER_E_UNSUPPORTED && any_log(&c.r, "0xFC"), "カメラはまだ（%d）%s", rc, last_log(&c.r));
    end(&c);
}

static void t_cancel(void) {
    fk_make_rom(FK_MBC5, 0x1B, 0x06, 0x02, "BIG");
    Ctx c; start(&c, 0);
    DumperCart k = cart("gb", 8192);
    uint32_t n = 0;
    c.r.cancelAfter = 5;
    int rc = c.api->dumpRom(c.s, &c.h, &k, buf, sizeof buf, &n);
    CHECK(rc == DUMPER_E_CANCELLED && n == 0, "途中で中止（%d）", rc);
    c.r.cancelAfter = 0;
    rc = c.api->dumpSave(c.s, &c.h, &k, buf, sizeof buf, &n);
    CHECK(rc == 0 && n == 8192 && memcmp(buf, fk.ram, 8192) == 0, "中止のあとも続けて使える（%d）", rc);
    end(&c);
}

static void t_legacy_fallback(void) {
    /* MusashiRipper でない（何も答えない）相手：500,000 baud にしてリセットし直す */
    mrp1c_timeouts.hello = 200;
    cdj_timeouts.openDelay = 50;
    int sv[2]; socketpair(AF_UNIX, SOCK_STREAM, 0, sv);
    char port[32]; snprintf(port, sizeof port, "fd:%d", sv[0]);
    cdj_test_dev_baud = 500000;
    Rec r; memset(&r, 0, sizeof r);
    DumperHost h = { &r, h_progress, h_log, h_cancelled };
    DumperSession *s = 0;
    int resets = cdj_test_port_resets;
    int rc = dumper_api()->open(&h, port, &s);
    CHECK(rc == 0 && cdj_test_baud == 500000 && cdj_test_port_resets == resets + 1, "古いファームウェアとして開く（%d）", rc);
    dumper_api()->close(s);
    close(sv[1]);
    mrp1c_timeouts.hello = 3000;
}

int main(void) {
    signal(SIGPIPE, SIG_IGN);
    printf("プラグイン × MusashiRipper のテスト\n");
    cdj_timeouts.openDelay = 500;   /* テストのブートローダーは 0.3 秒。本物は 2 秒（cdj_proto.c） */
    t_open();
    t_rom_save_clock();
    t_huc3_clock();
    t_tama5_clock();
    t_bad_header();
    t_gbmem();
    t_write_flash();
    t_write_map();
    t_restore();
    t_huc3_restore();
    t_no_restore();
    t_title();
    t_errors();
    t_cancel();
    t_legacy_fallback();
    printf("cdj_mrp1_test: %d OK, %d NG\n", npass, nfail);
    return nfail ? 1 : 0;
}
