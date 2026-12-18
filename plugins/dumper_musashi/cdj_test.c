/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
 * etc_Plug-in: MusashiGB の公式プラグイン集 / official plugins for MusashiGB */
/* cdj_test.c — dumper_musashi のテスト（Linux / macOS）
 *
 * 偽の CheapDumperJP（別スレッド）と socketpair で話させ、口（dumper_api() の表）を
 * 通して全部の動きを確かめる。場面と期待値は MusashiGB 0.8.2 の dumpproto_test.go と同じ。
 * 加えて、口にしたことで増えた場面（1回開いたまま3つのセッション、TOO_SMALL、
 * 開く・閉じるの約束）を確かめる。実機も ROM も要らない。
 *
 *   cc -std=c11 -pthread -o /tmp/cdj_test cdj_test.c cdj_plugin.c cdj_proto.c cdj_port_test.c
 */
#define _POSIX_C_SOURCE 200809L
#include "cdj_proto.h"
#include "cdj_port.h"
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

DUMPER_EXPORT uint32_t dumper_api_version(void);
DUMPER_EXPORT const DumperInfo *dumper_info(void);
DUMPER_EXPORT const DumperApi *dumper_api(void);
extern int cdj_test_port_opens, cdj_test_port_resets;
extern uint32_t cdj_test_baud, cdj_test_dev_baud;
#include "mrp1_client.h"

#define ROM_BUF (8u * 1024u * 1024u)
#define SAVE_BUF 0x108000u

static int npass, nfail;
#define CHECK(c, ...) do { if (c) npass++; else { nfail++; printf("  NG %s:%d: ", __func__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* ------------------------------------------------------------------ 偽の機械 */

typedef struct Dev {
    int fd;
    /* 振る舞い */
    int silentAlways, junkFirst;
    const char *identifyErr;
    int oldFirmware;                    /* START_DUMP の種類を見ずに rom を送る */
    const uint8_t *rom; uint32_t romLen;
    uint8_t *cart; uint32_t cartLen;    /* セーブの中身（吸い出し・書き戻しの両方） */
    uint32_t chunk;                     /* DATA の大きさ */
    int progressTotal;                  /* >0 なら START のあとに PROGRESS(0, これ) */
    uint32_t streamLimit;               /* >0 なら最初のこれだけ送って COMPLETE */
    const char *startErr;               /* START_DUMP に ERROR で答える */
    int corruptFirst, silentAfterStart;
    const uint8_t *rtc; uint32_t rtcLen;
    /* 書き戻しの台本（dumpproto_test.go の restoreScript と同じ） */
    const char *rStartErr; int rSizeMismatchDevice; int rFailDataAt; const char *rFailDataMsg; const char *rEndErr;
    int rStartSilent, rSilentDataAt;   /* START に返事しない／この番目の DATA から黙る */
    uint8_t *stage;
    /* 記録 */
    int identifies, startDumps, aborts, rStarts, rTotal, nData, badStart;
    int offsets[256], chunkLens[256];
    uint8_t lastType;
    pthread_t th;
} Dev;

static int dev_read_all(int fd, uint8_t *b, uint32_t n) {
    while (n) { ssize_t r = read(fd, b, n); if (r <= 0) return -1; b += r; n -= (uint32_t)r; }
    return 0;
}
static int dev_read_packet(Dev *d, uint8_t *typ, uint8_t *pay, uint32_t *len) {
    uint8_t h[4], cs;
    do { if (dev_read_all(d->fd, h, 1)) return -1; } while (h[0] != 0xAA);
    if (dev_read_all(d->fd, h + 1, 3)) return -1;
    *typ = h[1]; *len = (uint32_t)h[2] << 8 | h[3];
    if (*len && dev_read_all(d->fd, pay, *len)) return -1;
    if (dev_read_all(d->fd, &cs, 1)) return -1;
    uint8_t x = 0; for (uint32_t i = 0; i < *len; i++) x ^= pay[i];
    if (x != cs) { fprintf(stderr, "fake: bad checksum from host\n"); return -1; }
    return 0;
}
static int dev_send(Dev *d, uint8_t typ, const void *p, uint32_t n) {
    uint8_t *b = malloc(n + 5), x = 0;
    b[0] = 0xAA; b[1] = typ; b[2] = (uint8_t)(n >> 8); b[3] = (uint8_t)n;
    for (uint32_t i = 0; i < n; i++) { b[4 + i] = ((const uint8_t *)p)[i]; x ^= b[4 + i]; }
    b[4 + n] = x;
    const uint8_t *q = b; uint32_t left = n + 5; int rc = 0;
    while (left) { ssize_t w = write(d->fd, q, left); if (w <= 0) { rc = -1; break; } q += w; left -= (uint32_t)w; }
    free(b);
    return rc;
}
static int dev_sends(Dev *d, uint8_t typ, const char *s) { return dev_send(d, typ, s, (uint32_t)strlen(s)); }
static int dev_progress(Dev *d, uint32_t a, uint32_t t) {
    uint8_t p[8] = { (uint8_t)(a >> 24), (uint8_t)(a >> 16), (uint8_t)(a >> 8), (uint8_t)a,
                     (uint8_t)(t >> 24), (uint8_t)(t >> 16), (uint8_t)(t >> 8), (uint8_t)t };
    return dev_send(d, 0x24, p, 8);
}
static uint32_t rbe32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }

static void *dev_main(void *arg) {
    Dev *d = arg;
    static __thread uint8_t pay[65536];
    uint8_t typ; uint32_t len;
    uint32_t received = 0, total = 0; int dataCount = 0, failUsed = 0, smSent = 0;
    if (d->junkFirst) { uint8_t j[7] = { 0x00, 0xFF, 0x13, 0x37, 0x42, 0x00, 0x11 }; if (write(d->fd, j, sizeof j) < 0) goto out; }
    while (dev_read_packet(d, &typ, pay, &len) == 0) {
        if (typ == 0x12) { d->aborts++; continue; }
        if (typ == 0x10) {
            d->identifies++;
            if (len != 0) d->badStart++;
            if (d->silentAlways) continue;
            if (d->identifyErr) { dev_sends(d, 0x22, d->identifyErr); continue; }
            dev_sends(d, 0x25, "OSCR_JULES_V1");
            continue;
        }
        if (typ == 0x11) {   /* START_DUMP */
            d->startDumps++;
            if (len != 17 || pay[0] != 0x03) { d->badStart++; continue; }
            for (int i = 2; i < 17; i++) if (pay[i]) d->badStart++;
            d->lastType = pay[1];
            if (d->silentAfterStart) continue;
            if (d->startErr) { dev_sends(d, 0x22, d->startErr); continue; }
            const uint8_t *src; uint32_t n;
            if (d->oldFirmware || pay[1] == 0x01) { src = d->rom; n = d->romLen; }
            else if (pay[1] == 0x02) { src = d->cart; n = d->cartLen; }
            else { src = d->rtc; n = d->rtcLen; }
            if (d->streamLimit && d->streamLimit < n) n = d->streamLimit;
            if (d->progressTotal > 0 && dev_progress(d, 0, (uint32_t)d->progressTotal)) goto out;
            if (d->corruptFirst) {
                uint8_t bad[7] = { 0xAA, 0x21, 0x00, 0x02, 0xDE, 0xAD, (uint8_t)((0xDE ^ 0xAD) ^ 0xFF) };
                if (write(d->fd, bad, sizeof bad) < 0) goto out;
            }
            uint32_t ch = d->chunk ? d->chunk : 512;
            int aborted = 0;
            for (uint32_t off = 0; off < n && !aborted; off += ch) {
                /* 本物と同じく、送る合間に ABORT が来ていないか見る */
                struct pollfd pf = { d->fd, POLLIN, 0 };
                if (poll(&pf, 1, 0) > 0) {
                    uint8_t t2; uint32_t l2; static __thread uint8_t p2[64];
                    if (dev_read_packet(d, &t2, p2, &l2)) goto out;
                    if (t2 == 0x12) { d->aborts++; aborted = 1; break; }
                }
                uint32_t e = off + ch > n ? n : off + ch;
                if (dev_send(d, 0x21, src + off, e - off)) goto out;
            }
            if (!aborted && dev_send(d, 0x23, NULL, 0)) goto out;
            continue;
        }
        if (typ != 0x13 || len < 2 || pay[0] != 0x03) { dev_sends(d, 0x22, "Bad restore packet"); continue; }
        switch (pay[1]) {   /* SEND_DATA（書き戻し） */
        case 0x00:
            if (len != 7 || pay[2] != 0x02) { dev_sends(d, 0x22, "Bad restore START"); break; }
            total = rbe32(pay + 3); d->rStarts++; d->rTotal = (int)total; received = 0; dataCount = 0;
            if (d->rStartSilent) break;
            if (d->rStartErr) { dev_sends(d, 0x22, d->rStartErr); break; }
            if (d->rSizeMismatchDevice > 0 && !smSent) {
                char m[96]; smSent = 1;
                snprintf(m, sizeof m, "Size mismatch: host %u device %d", total, d->rSizeMismatchDevice);
                dev_sends(d, 0x22, m); break;
            }
            dev_sends(d, 0x20, "Starting GB save restore...");
            dev_progress(d, 0, total);
            break;
        case 0x01: {
            if (len < 6) { dev_sends(d, 0x22, "Bad restore packet"); break; }
            uint32_t off = rbe32(pay + 2), n = len - 6;
            dataCount++;
            if (d->nData < 256) { d->offsets[d->nData] = (int)off; d->chunkLens[d->nData] = (int)n; d->nData++; }
            if (d->rSilentDataAt > 0 && dataCount >= d->rSilentDataAt) break;
            if (d->rFailDataAt > 0 && !failUsed && dataCount == d->rFailDataAt) {
                failUsed = 1; received = total = 0; dev_sends(d, 0x22, d->rFailDataMsg); break;
            }
            if (off != received) { dev_sends(d, 0x22, "Offset mismatch"); received = total = 0; break; }
            if (received + n > total) { dev_sends(d, 0x22, "Restore overflow"); received = total = 0; break; }
            memcpy(d->stage + received, pay + 6, n);
            received += n;
            dev_progress(d, received, total);
            break;
        }
        case 0x02:
            if (len != 2) { dev_sends(d, 0x22, "Bad restore packet"); break; }
            if (received != total) { dev_sends(d, 0x22, "Incomplete restore"); break; }
            if (d->rEndErr) { dev_sends(d, 0x22, d->rEndErr); break; }
            memcpy(d->cart, d->stage, total);   /* カートに書けた */
            d->cartLen = total;
            dev_sends(d, 0x20, "Save restore finished");
            dev_send(d, 0x23, NULL, 0);
            break;
        default:
            dev_sends(d, 0x22, "Unknown restore phase");
        }
    }
out:
    /* 本体が閉じたあとでも、届いていた分（ABORT など）は読んで数える */
    while (dev_read_packet(d, &typ, pay, &len) == 0) if (typ == 0x12) d->aborts++;
    close(d->fd);
    return NULL;
}

static Dev *dev_new(void) {
    Dev *d = calloc(1, sizeof *d);
    d->cart = calloc(1, 0x110000);
    d->stage = calloc(1, 0x110000);
    return d;
}
static void dev_free(Dev *d) { free(d->cart); free(d->stage); free(d); }

/* ------------------------------------------------------------------ 本体の代わり */

typedef struct HostRec {
    char logs[64][1024]; int nlogs;
    uint32_t lastDone, lastTotal; int nprog;
    uint64_t cancelAt;
} HostRec;
static void h_progress(void *u, uint32_t done, uint32_t total) { HostRec *r = u; r->lastDone = done; r->lastTotal = total; r->nprog++; }
static void h_log(void *u, const char *m) { HostRec *r = u; if (r->nlogs < 64) snprintf(r->logs[r->nlogs++], 1024, "%s", m); }
static int h_cancelled(void *u) { HostRec *r = u; return r->cancelAt && cdj_port_now_ms(NULL) >= r->cancelAt; }
static const char *last_log(HostRec *r) { return r->nlogs ? r->logs[r->nlogs - 1] : ""; }
static int any_log(HostRec *r, const char *s) { for (int i = 0; i < r->nlogs; i++) if (strstr(r->logs[i], s)) return 1; return 0; }

typedef struct Ctx { Dev *d; HostRec r; DumperHost h; DumperSession *s; const DumperApi *api; int openRc; } Ctx;

static void set_fast_timeouts(void) {
    cdj_timeouts = (CdjTimeouts){ 0, 500, 500, 5000, 5000 };
    mrp1c_timeouts.hello = 60; mrp1c_timeouts.helloEvery = 20;   /* 古いファームウェアの相手：MRP1 の HELLO はすぐあきらめる */
}

static void ctx_start(Ctx *c, Dev *d) {
    memset(c, 0, sizeof *c);
    c->d = d; c->api = dumper_api();
    c->h = (DumperHost){ &c->r, h_progress, h_log, h_cancelled };
    int sv[2]; socketpair(AF_UNIX, SOCK_STREAM, 0, sv);
    d->fd = sv[1];
    pthread_create(&d->th, NULL, dev_main, d);
    char port[32]; snprintf(port, sizeof port, "fd:%d", sv[0]);
    cdj_test_dev_baud = 500000;   /* 偽の機械は古いファームウェア（500,000 baud） */
    int resets = cdj_test_port_resets;
    c->openRc = c->api->open(&c->h, port, &c->s);
    if (c->openRc == 0) CHECK(cdj_test_baud == 500000 && cdj_test_port_resets == resets + 1, "古いファームウェア：500000 baud でリセットし直した");
}
static void ctx_end(Ctx *c) {
    c->api->close(c->s);
    pthread_join(c->d->th, NULL);
}

/* ------------------------------------------------------------------ 道具 */

static DumperCart cart_rom(void) { DumperCart c = { sizeof(DumperCart), "gb", NULL, 0, 0 }; return c; }
static DumperCart cr;   /* ROM の吸い出しに渡す（header なし） */
static DumperCart cart_of(const uint8_t *hdr, uint32_t saveSize) { DumperCart c = { sizeof(DumperCart), "gbc", hdr, hdr ? 0x150 : 0, saveSize }; return c; }

static uint8_t g_rom[32 * 1024];
static void make_rom(void) {
    for (uint32_t i = 0; i < sizeof g_rom; i++) g_rom[i] = (uint8_t)(i * 7 + 3);
    memcpy(g_rom + 0x134, "TESTGAME\0\0\0\0\0\0\0\0", 16);
    g_rom[0x147] = 0x00; g_rom[0x148] = 0x00; g_rom[0x149] = 0x00;
}
static void make_hdr(uint8_t *h, uint8_t type, uint8_t romCode, uint8_t ramCode) {
    memset(h, 0, 0x150); h[0x147] = type; h[0x148] = romCode; h[0x149] = ramCode;
}

/* ------------------------------------------------------------------ 口そのもの */

static void test_exports(void) {
    const DumperInfo *i = dumper_info(); const DumperApi *a = dumper_api();
    CHECK(dumper_api_version() == 1, "api version");
    CHECK(i->apiVersion == 1 && i->structSize == sizeof(DumperInfo), "info header");
    CHECK(strcmp(i->name, "MusashiDumper") == 0, "name %s", i->name);
    CHECK(i->caps == (DUMPER_CAP_ROM | DUMPER_CAP_SAVE | DUMPER_CAP_CLOCK | DUMPER_CAP_RESTORE | DUMPER_CAP_PORT | DUMPER_CAP_FLASH | DUMPER_CAP_MAP | DUMPER_CAP_MAPW), "caps %x", i->caps);
    CHECK(a->apiVersion == 1 && a->structSize == sizeof(DumperApi), "api header");
    CHECK(DUMPER_INFO_HAS(i, systems) && strcmp(i->systems, "gb,gbc") == 0, "systems");
    CHECK(DUMPER_HAS(a, open) && DUMPER_HAS(a, close) && DUMPER_HAS(a, dumpRom) && DUMPER_HAS(a, dumpSave) &&
          DUMPER_HAS(a, dumpClock) && DUMPER_HAS(a, restoreSave) && DUMPER_HAS(a, writeFlash) && DUMPER_HAS(a, dumpMap) && DUMPER_HAS(a, writeMap), "all functions present");
    CHECK(offsetof(DumperApi, dumpMap) == 64 && offsetof(DumperApi, writeMap) == 72 && offsetof(DumperApi, rewriteAll) == 80 &&
          sizeof(DumperApi) == 88, "dumpMap は offset 64、writeMap は 72、rewriteAll は 80、大きさ 88");
    CHECK(!DUMPER_HAS(a, rewriteAll), "この吸い出し機は rewriteAll を持たない（0）");
}

static void test_open_rules(void) {
    HostRec r = { 0 }; DumperHost h = { &r, h_progress, h_log, h_cancelled };
    const DumperApi *a = dumper_api(); DumperSession *s = (DumperSession *)1;
    CHECK(a->open(&h, NULL, &s) == DUMPER_E_NO_DEVICE && s == NULL, "NULL port");
    CHECK(a->open(&h, "nope", &s) == DUMPER_E_NO_DEVICE && strstr(last_log(&r), "nope"), "bad port: %s", last_log(&r));
    uint32_t n = 99; uint8_t b[4];
    CHECK(a->dumpRom(NULL, &h, NULL, b, 4, &n) == DUMPER_E_NO_DEVICE && n == 0, "op on closed session");
    a->close(NULL);   /* NULL を閉じても落ちない */

    /* 2回目の open は断る */
    int sv[2]; socketpair(AF_UNIX, SOCK_STREAM, 0, sv);
    char port[32]; snprintf(port, sizeof port, "fd:%d", sv[0]);
    set_fast_timeouts();
    CHECK(a->open(&h, port, &s) == DUMPER_OK && s, "first open");
    DumperSession *s2 = (DumperSession *)1;
    CHECK(a->open(&h, port, &s2) == DUMPER_E_DEVICE && s2 == NULL, "second open refused");
    a->close(s);
    a->close(s);   /* 2回閉じても落ちない */
    close(sv[1]);

    /* 開いたあとの待ち（Arduino のリセット）は中止できる */
    socketpair(AF_UNIX, SOCK_STREAM, 0, sv);
    snprintf(port, sizeof port, "fd:%d", sv[0]);
    cdj_timeouts.openDelay = 3000;
    r.cancelAt = cdj_port_now_ms(NULL) + 100;
    uint64_t t0 = cdj_port_now_ms(NULL);
    CHECK(a->open(&h, port, &s) == DUMPER_E_CANCELLED && s == NULL, "open cancelled during delay");
    CHECK(cdj_port_now_ms(NULL) - t0 < 1000, "cancel was quick");
    close(sv[1]);
    set_fast_timeouts();
    r.cancelAt = 0;
    /* 待ちのあとは開ける（ポートが閉じられている） */
    socketpair(AF_UNIX, SOCK_STREAM, 0, sv);
    snprintf(port, sizeof port, "fd:%d", sv[0]);
    CHECK(a->open(&h, port, &s) == DUMPER_OK, "open after cancelled open");
    a->close(s); close(sv[1]);
}

/* ------------------------------------------------------------------ ROM（TestRunDumpSession など） */

static void test_rom_ok(void) {
    for (int corrupt = 0; corrupt < 2; corrupt++) {
        Dev *d = dev_new(); d->rom = g_rom; d->romLen = sizeof g_rom; d->corruptFirst = corrupt; d->junkFirst = corrupt;
        Ctx c; ctx_start(&c, d);
        static uint8_t buf[ROM_BUF]; uint32_t n = 0;
        int rc = c.api->dumpRom(c.s, &c.h, &cr, buf, sizeof buf, &n);
        ctx_end(&c);
        CHECK(c.openRc == 0 && rc == 0, "corrupt=%d rc=%d log=%s", corrupt, rc, last_log(&c.r));
        CHECK(n == sizeof g_rom && memcmp(buf, g_rom, n) == 0, "corrupt=%d ROM bytes (%u)", corrupt, n);
        CHECK(c.r.lastDone == sizeof g_rom, "progress reached 100%%");
        CHECK(c.r.nlogs > 0 && strstr(c.r.logs[0], "OSCR_JULES_V1"), "handshake log");
        CHECK(d->lastType == 0x01 && d->badStart == 0, "START_DUMP is ROM, 17 bytes");
        dev_free(d);
    }
}

static void test_rom_identify_error(void) {
    Dev *d = dev_new(); d->identifyErr = "NO CART";
    Ctx c; ctx_start(&c, d);
    uint8_t buf[16]; uint32_t n;
    int rc = c.api->dumpRom(c.s, &c.h, &cr, buf, sizeof buf, &n);
    ctx_end(&c);
    CHECK(rc == DUMPER_E_DEVICE && strstr(last_log(&c.r), "NO CART"), "rc=%d %s", rc, last_log(&c.r));
    dev_free(d);
}

static void test_rom_cancel(void) {
    Dev *d = dev_new(); d->silentAfterStart = 1;
    cdj_timeouts.stall = 1000; cdj_timeouts.overall = 5000;
    Ctx c; ctx_start(&c, d);
    c.r.cancelAt = cdj_port_now_ms(NULL) + 200;
    uint64_t t0 = cdj_port_now_ms(NULL);
    uint8_t buf[16]; uint32_t n;
    int rc = c.api->dumpRom(c.s, &c.h, &cr, buf, sizeof buf, &n);
    uint64_t dt = cdj_port_now_ms(NULL) - t0;
    ctx_end(&c);
    CHECK(rc == DUMPER_E_CANCELLED, "rc=%d", rc);
    CHECK(dt < 3000, "cancel took %llu ms", (unsigned long long)dt);
    CHECK(d->aborts == 1, "ABORT sent to device (%d)", d->aborts);
    set_fast_timeouts();
    dev_free(d);
}

static void test_rom_short(int withProgress) {
    Dev *d = dev_new(); d->rom = g_rom; d->romLen = sizeof g_rom; d->streamLimit = 16 * 1024;
    if (withProgress) d->progressTotal = sizeof g_rom;
    Ctx c; ctx_start(&c, d);
    static uint8_t buf[64 * 1024]; uint32_t n;
    int rc = c.api->dumpRom(c.s, &c.h, &cr, buf, sizeof buf, &n);
    ctx_end(&c);
    CHECK(rc == DUMPER_E_DEVICE && strstr(last_log(&c.r), "サイズが合いません"), "progress=%d rc=%d %s", withProgress, rc, last_log(&c.r));
    dev_free(d);
}

static void test_rom_handshake_timeout(void) {
    Dev *d = dev_new(); d->silentAlways = 1;
    cdj_timeouts.handshake = 300;
    Ctx c; ctx_start(&c, d);
    uint8_t buf[16]; uint32_t n;
    int rc = c.api->dumpRom(c.s, &c.h, &cr, buf, sizeof buf, &n);
    ctx_end(&c);
    CHECK(rc == DUMPER_E_NO_DEVICE && strstr(last_log(&c.r), "HANDSHAKE"), "rc=%d %s", rc, last_log(&c.r));
    set_fast_timeouts();
    dev_free(d);
}

static void test_rom_stall_and_overall(void) {
    Dev *d = dev_new(); d->silentAfterStart = 1;
    cdj_timeouts.stall = 300;
    Ctx c; ctx_start(&c, d);
    uint8_t buf[16]; uint32_t n;
    int rc = c.api->dumpRom(c.s, &c.h, &cr, buf, sizeof buf, &n);
    ctx_end(&c);
    CHECK(rc == DUMPER_E_TIMEOUT && strstr(last_log(&c.r), "秒ありません"), "stall rc=%d %s", rc, last_log(&c.r));
    dev_free(d);

    d = dev_new(); d->silentAfterStart = 1;
    cdj_timeouts.stall = 2000; cdj_timeouts.overall = 300;
    ctx_start(&c, d);
    rc = c.api->dumpRom(c.s, &c.h, &cr, buf, sizeof buf, &n);
    ctx_end(&c);
    CHECK(rc == DUMPER_E_TIMEOUT && strstr(last_log(&c.r), "吸い出しがタイムアウトしました"), "overall rc=%d %s", rc, last_log(&c.r));
    set_fast_timeouts();
    dev_free(d);
}

static void test_rom_too_small(void) {
    Dev *d = dev_new(); d->rom = g_rom; d->romLen = sizeof g_rom;
    Ctx c; ctx_start(&c, d);
    static uint8_t buf[16 * 1024]; uint32_t n = 0;
    int rc = c.api->dumpRom(c.s, &c.h, &cr, buf, sizeof buf, &n);
    ctx_end(&c);
    CHECK(rc == DUMPER_E_TOO_SMALL && n == sizeof g_rom, "rc=%d need=%u", rc, n);
    CHECK(d->aborts == 1, "ABORT sent (%d)", d->aborts);
    dev_free(d);
}

/* ------------------------------------------------------------------ セーブ（TestRunSaveDumpSession など） */

static int save_run(Dev *d, const uint8_t *hdr, uint32_t expected, uint8_t *buf, uint32_t cap, uint32_t *n, HostRec *out) {
    Ctx c; ctx_start(&c, d);
    int rc = c.api->dumpSave(c.s, &c.h, &(DumperCart){ sizeof(DumperCart), "gb", hdr, hdr ? 0x150 : 0, expected }, buf, cap, n);
    ctx_end(&c);
    if (out) *out = c.r;
    return rc;
}
static uint8_t g_buf[SAVE_BUF];

static void test_save_cases(void) {
    static HostRec r; uint32_t n; int rc; uint8_t hdr[0x150];
    /* 8 KB、PROGRESS あり / なし */
    for (int prog = 0; prog < 2; prog++) {
        Dev *d = dev_new(); d->cartLen = 0x2000; d->chunk = 64; d->progressTotal = prog ? 0x2000 : 0;
        for (uint32_t i = 0; i < d->cartLen; i++) d->cart[i] = prog ? (uint8_t)i : 0x5A;
        rc = save_run(d, NULL, 0x2000, g_buf, sizeof g_buf, &n, &r);
        CHECK(rc == 0 && n == 0x2000 && memcmp(g_buf, d->cart, n) == 0, "8KB prog=%d rc=%d n=%u", prog, rc, n);
        CHECK(r.lastDone == 0x2000, "progress 100%% prog=%d", prog);
        CHECK(d->lastType == 0x02 && d->badStart == 0, "START_DUMP is RAM");
        dev_free(d);
    }
    /* 古いファーム：ROM を送る → 大きさが合わない＋ファームの案内 */
    Dev *d = dev_new(); d->oldFirmware = 1; d->rom = g_rom; d->romLen = sizeof g_rom;
    rc = save_run(d, NULL, 0x2000, g_buf, sizeof g_buf, &n, &r);
    CHECK(rc == DUMPER_E_DEVICE && strstr(last_log(&r), "サイズが合いません") && strstr(last_log(&r), "ファームウェア"), "old fw: %d %s", rc, last_log(&r));
    dev_free(d);
    /* 短い */
    d = dev_new(); d->cartLen = 0x1000; d->progressTotal = 0x2000; d->chunk = 64;
    rc = save_run(d, NULL, 0x2000, g_buf, sizeof g_buf, &n, &r);
    CHECK(rc == DUMPER_E_DEVICE && strstr(last_log(&r), "サイズが合いません"), "short: %d %s", rc, last_log(&r));
    dev_free(d);
    /* SRAM なし */
    d = dev_new(); d->startErr = "Cart has no SRAM";
    rc = save_run(d, NULL, 0x2000, g_buf, sizeof g_buf, &n, &r);
    CHECK(rc == DUMPER_E_NO_SAVE && strstr(last_log(&r), "SRAM"), "no SRAM: %d %s", rc, last_log(&r));
    dev_free(d);
    /* expected 0：機械には何も送らない */
    d = dev_new();
    rc = save_run(d, NULL, 0, g_buf, sizeof g_buf, &n, &r);
    CHECK(rc == DUMPER_E_NO_SAVE && d->identifies == 0, "expected 0: %d identifies=%d", rc, d->identifies);
    dev_free(d);
    /* MBC7、PROGRESS 256 */
    make_hdr(hdr, 0x22, 0x00, 0x00);
    d = dev_new(); d->cartLen = 256; d->progressTotal = 256; d->chunk = 64; memset(d->cart, 0xA5, 256);
    rc = save_run(d, hdr, 512, g_buf, sizeof g_buf, &n, &r);
    CHECK(rc == 0 && n == 256 && memcmp(g_buf, d->cart, 256) == 0, "MBC7 progress 256: %d n=%u %s", rc, n, last_log(&r));
    dev_free(d);
    /* MBC7、PROGRESS なしで 256（コロコロカービィの実機） */
    d = dev_new(); d->cartLen = 256; d->chunk = 64; memset(d->cart, 0xA5, 256);
    rc = save_run(d, hdr, 512, g_buf, sizeof g_buf, &n, &r);
    CHECK(rc == 0 && n == 256, "MBC7 no progress 256: %d n=%u %s", rc, n, last_log(&r));
    dev_free(d);
    /* MBC6：0x108000 */
    make_hdr(hdr, 0x20, 0x05, 0x03);
    d = dev_new(); d->cartLen = 0x108000; d->progressTotal = 0x108000; d->chunk = 512;
    for (uint32_t i = 0; i < d->cartLen; i++) d->cart[i] = (uint8_t)i;
    rc = save_run(d, hdr, 0x108000, g_buf, sizeof g_buf, &n, &r);
    CHECK(rc == 0 && n == 0x108000 && memcmp(g_buf, d->cart, n) == 0, "MBC6: %d n=%u %s", rc, n, last_log(&r));
    dev_free(d);
    /* MBC6：本体が SRAM の 32 KB しか言わなくても、機械の PROGRESS 0x108000 を採る */
    d = dev_new(); d->cartLen = 0x108000; d->progressTotal = 0x108000; d->chunk = 512;
    rc = save_run(d, hdr, 0x8000, g_buf, sizeof g_buf, &n, &r);
    CHECK(rc == 0 && n == 0x108000, "MBC6 adopt from 32KB: %d n=%u %s", rc, n, last_log(&r));
    dev_free(d);
    /* 古いファームが PROGRESS で ROM の大きさを言う → すぐ失敗 */
    make_hdr(hdr, 0x03, 0x00, 0x02);
    d = dev_new(); d->oldFirmware = 1; d->rom = g_rom; d->romLen = sizeof g_rom; d->progressTotal = 32 * 1024;
    rc = save_run(d, hdr, 0x2000, g_buf, sizeof g_buf, &n, &r);
    CHECK(rc == DUMPER_E_DEVICE && strstr(last_log(&r), "ROMを送っています") && strstr(last_log(&r), "ファームウェア"), "ROM via PROGRESS: %d %s", rc, last_log(&r));
    dev_free(d);
    /* 大きな ROM を送る古いファーム：受け取る場所が足りなくても、ファームの案内で終わる */
    static uint8_t big[64 * 1024];
    d = dev_new(); d->oldFirmware = 1; d->rom = big; d->romLen = sizeof big;
    rc = save_run(d, NULL, 0x2000, g_buf, 0x4000, &n, &r);
    CHECK(rc == DUMPER_E_DEVICE && strstr(last_log(&r), "ファームウェア"), "overflow in save mode: %d %s", rc, last_log(&r));
    dev_free(d);
}

/* ------------------------------------------------------------------ 時計 */

static void test_rtc(void) {
    uint8_t want[5] = { 45, 59, 23, 0x2C, 0x01 }, got[5] = { 0 };
    Dev *d = dev_new(); d->rtc = want; d->rtcLen = 5;
    Ctx c; ctx_start(&c, d);
    uint32_t gn = 0;
    int rc = c.api->dumpClock(c.s, &c.h, &cr, got, 5, &gn);
    ctx_end(&c);
    CHECK(rc == 0 && gn == 5 && memcmp(got, want, 5) == 0 && d->lastType == 0x03, "rtc rc=%d", rc);
    dev_free(d);

    d = dev_new(); d->startErr = "No RTC";
    ctx_start(&c, d);
    rc = c.api->dumpClock(c.s, &c.h, &cr, got, 5, &gn);
    ctx_end(&c);
    CHECK(rc < 0 && strstr(last_log(&c.r), "No RTC"), "rtc error rc=%d %s", rc, last_log(&c.r));
    dev_free(d);
}

/* ------------------------------------------------------------------ 書き戻し（TestRunSaveRestoreSession など） */

static int restore_run(Dev *d, const uint8_t *hdr, const uint8_t *data, uint32_t size, uint32_t *written, HostRec *out) {
    Ctx c; ctx_start(&c, d);
    int rc = c.api->restoreSave(c.s, &c.h, &(DumperCart){ sizeof(DumperCart), "gb", hdr, hdr ? 0x150 : 0, size }, data, size, written);
    ctx_end(&c);
    if (out) *out = c.r;
    if (rc == 0 && (c.r.lastDone != *written || c.r.nlogs == 0 || !strstr(c.r.logs[0], "OSCR_JULES_V1"))) return 1000;
    return rc;
}

static void test_restore_cases(void) {
    static HostRec r; uint8_t hdr[0x150]; static uint8_t save[0x2000]; uint32_t w; int rc;
    make_hdr(hdr, 0x03, 0x00, 0x02);
    for (uint32_t i = 0; i < sizeof save; i++) save[i] = (uint8_t)i;

    Dev *d = dev_new();
    rc = restore_run(d, hdr, save, 0x2000, &w, &r);
    int ok = rc == 0 && w == 0x2000 && d->rStarts == 1 && d->nData == 8;
    for (int i = 0; ok && i < 8; i++) ok = d->offsets[i] == i * 1024 && d->chunkLens[i] == 1024;
    CHECK(ok && memcmp(d->cart, save, 0x2000) == 0, "8KB restore rc=%d w=%u starts=%d n=%d %s", rc, w, d->rStarts, d->nData, last_log(&r));
    dev_free(d);

    d = dev_new();
    rc = restore_run(d, hdr, save, 2500, &w, &r);
    CHECK(rc == 0 && w == 2500 && d->nData == 3 && d->offsets[2] == 2048 && d->chunkLens[2] == 452, "odd size rc=%d", rc);
    dev_free(d);

    /* MBC7：本体は 512、機械は 256 → 256 でやり直す */
    uint8_t h7[0x150]; make_hdr(h7, 0x22, 0x00, 0x00);
    d = dev_new(); d->rSizeMismatchDevice = 256;
    rc = restore_run(d, h7, save, 512, &w, &r);
    CHECK(rc == 0 && w == 256 && d->rStarts == 2 && d->rTotal == 256 && d->nData == 1 && d->offsets[0] == 0, "MBC7 retry rc=%d w=%u starts=%d", rc, w, d->rStarts);
    CHECK(any_log(&r, "MBC7 の EEPROM サイズは 256 バイトでした"), "MBC7 retry log");
    dev_free(d);

    /* MBC7 以外の大きさ違い：やり直さない */
    d = dev_new(); d->rSizeMismatchDevice = 0x1000;
    rc = restore_run(d, hdr, save, 0x2000, &w, &r);
    CHECK(rc == DUMPER_E_DEVICE && strstr(last_log(&r), "サイズが合いません") && d->rStarts == 1, "other mismatch rc=%d starts=%d", rc, d->rStarts);
    dev_free(d);

    /* Offset mismatch：START からやり直す（1つの塊だけ送り直さない） */
    d = dev_new(); d->rFailDataAt = 2; d->rFailDataMsg = "Offset mismatch";
    rc = restore_run(d, hdr, save, 0x2000, &w, &r);
    int want[] = { 0, 1024, 0, 1024, 2048, 3072, 4096, 5120, 6144, 7168 };
    ok = rc == 0 && w == 0x2000 && d->rStarts == 2 && d->nData == 10;
    for (int i = 0; ok && i < 10; i++) ok = d->offsets[i] == want[i];
    CHECK(ok, "offset mismatch restart rc=%d starts=%d n=%d", rc, d->rStarts, d->nData);
    dev_free(d);

    /* やり直せる失敗が続く：3回でやめる（START に毎回 "No restore session"） */
    d = dev_new(); d->rStartErr = "No restore session";
    rc = restore_run(d, hdr, save, 0x2000, &w, &r);
    CHECK(rc == DUMPER_E_DEVICE && d->rStarts == 3, "retriable 3 times then stop rc=%d starts=%d", rc, d->rStarts);
    dev_free(d);

    /* 書き戻し非対応のファームウェア：START に返事なし → ヒント付き、DATA は1つも送らない */
    cdj_timeouts.stall = 300;
    d = dev_new(); d->rStartSilent = 1;
    rc = restore_run(d, hdr, save, 0x2000, &w, &r);
    CHECK(rc == DUMPER_E_TIMEOUT && w == 0 && d->nData == 0 && d->rStarts == 1 &&
          strstr(last_log(&r), "秒ありません") && strstr(last_log(&r), "書き戻しに対応していない可能性"),
          "silent START rc=%d n=%d starts=%d %s", rc, d->nData, d->rStarts, last_log(&r));
    dev_free(d);

    /* 途中で黙る：ヒントは出さない（書き始めたあとなので） */
    d = dev_new(); d->rSilentDataAt = 3;
    rc = restore_run(d, hdr, save, 0x2000, &w, &r);
    CHECK(rc == DUMPER_E_TIMEOUT && strstr(last_log(&r), "秒ありません") && !strstr(last_log(&r), "対応していない"),
          "mid stall rc=%d %s", rc, last_log(&r));
    dev_free(d);
    set_fast_timeouts();

    d = dev_new(); d->rEndErr = "Verify failed: 3 errors";
    rc = restore_run(d, hdr, save, 0x2000, &w, &r);
    CHECK(rc == DUMPER_E_DEVICE && strstr(last_log(&r), "Verify failed"), "verify failed rc=%d", rc);
    dev_free(d);

    d = dev_new(); d->rStartErr = "Cart has no SRAM";
    rc = restore_run(d, hdr, save, 0x2000, &w, &r);
    CHECK(rc == DUMPER_E_NO_SAVE && strstr(last_log(&r), "Cart has no SRAM"), "no SRAM rc=%d", rc);
    dev_free(d);

    uint8_t h6[0x150]; make_hdr(h6, 0x20, 0x05, 0x03);
    d = dev_new();
    rc = restore_run(d, h6, save, 0x2000, &w, &r);
    CHECK(rc == DUMPER_E_UNSUPPORTED && strstr(last_log(&r), "MBC6") && d->identifies == 0, "MBC6 rc=%d", rc);
    dev_free(d);

    d = dev_new();
    rc = restore_run(d, hdr, save, 0, &w, &r);
    CHECK(rc == DUMPER_E_DEVICE && d->identifies == 0, "empty rc=%d", rc);
    dev_free(d);
}

/* ------------------------------------------------------------------ 本体と同じ流れ：1回開いて「退避 → 書き戻し → 確認」 */

static void test_host_restore_flow(int mbc7) {
    uint8_t hdr[0x150]; static uint8_t sav[0x2000], bak[SAVE_BUF], ver[SAVE_BUF];
    uint32_t cartSize = mbc7 ? 256 : 0x2000, expected = mbc7 ? 512 : 0x2000;
    make_hdr(hdr, mbc7 ? 0x22 : 0x03, 0x00, mbc7 ? 0x00 : 0x02);
    Dev *d = dev_new(); d->cartLen = cartSize; d->chunk = 64;
    if (mbc7) d->rSizeMismatchDevice = 256;
    for (uint32_t i = 0; i < cartSize; i++) d->cart[i] = 0x11;
    for (uint32_t i = 0; i < expected; i++) sav[i] = (uint8_t)(i * 3);
    int opens0 = cdj_test_port_opens;
    Ctx c; ctx_start(&c, d);
    uint32_t nb = 0, w = 0, nv = 0;
    DumperCart ct = cart_of(hdr, expected);
    int rc1 = c.api->dumpSave(c.s, &c.h, &ct, bak, sizeof bak, &nb);
    int rc2 = c.api->restoreSave(c.s, &c.h, &ct, sav, expected, &w);
    int rc3 = c.api->dumpSave(c.s, &c.h, &ct, ver, sizeof ver, &nv);
    uint32_t wf = 1;
    int rc4 = c.api->writeFlash(c.s, &c.h, &ct, 0x60000, sav, 0x80, &wf);
    ctx_end(&c);
    CHECK(rc4 == DUMPER_E_UNSUPPORTED && wf == 0, "mbc7=%d 古いファームではフラッシュに書かない rc=%d", mbc7, rc4);
    CHECK(rc1 == 0 && nb == cartSize && bak[0] == 0x11, "mbc7=%d backup rc=%d n=%u", mbc7, rc1, nb);
    CHECK(rc2 == 0 && w == cartSize, "mbc7=%d restore rc=%d written=%u %s", mbc7, rc2, w, last_log(&c.r));
    CHECK(rc3 == 0 && nv == w && memcmp(ver, sav, w) == 0, "mbc7=%d verify rc=%d n=%u", mbc7, rc3, nv);
    CHECK(cdj_test_port_opens - opens0 == 1 && d->identifies == 3, "one open, three sessions (opens=%d identifies=%d)", cdj_test_port_opens - opens0, d->identifies);
    dev_free(d);
}

/* 本体と同じ流れ：MBC3+TIMER は セーブ → 時計 を同じポートで */
static void test_host_save_rtc_flow(void) {
    uint8_t hdr[0x150], rtc[5] = { 1, 2, 3, 4, 0x81 }, got[5]; static uint8_t buf[0x8000];
    make_hdr(hdr, 0x10, 0x05, 0x03);
    Dev *d = dev_new(); d->cartLen = 0x8000; d->chunk = 64; d->rtc = rtc; d->rtcLen = 5;
    memset(d->cart, 0x77, 0x8000);
    Ctx c; ctx_start(&c, d);
    uint32_t n = 0;
    DumperCart ct = cart_of(hdr, 0x8000); uint32_t gn = 0;
    int rc1 = c.api->dumpSave(c.s, &c.h, &ct, buf, sizeof buf, &n);
    int rc2 = c.api->dumpClock(c.s, &c.h, &ct, got, sizeof got, &gn);
    ctx_end(&c);
    CHECK(rc1 == 0 && n == 0x8000 && rc2 == 0 && gn == 5 && memcmp(got, rtc, 5) == 0 && d->identifies == 2, "save+rtc rc=%d/%d", rc1, rc2);
    dev_free(d);
}

/* 第4版で増えた約束：機種・カートの情報 */
static void test_cart_rules(void) {
    /* 対応しない機種は、機械に何も送らずに UNSUPPORTED */
    Dev *d = dev_new(); d->rom = g_rom; d->romLen = sizeof g_rom;
    Ctx c; ctx_start(&c, d);
    uint8_t buf[64], hdr[0x150]; uint32_t n = 9, w = 9;
    DumperCart md = { sizeof(DumperCart), "md", NULL, 0, 0 };
    int r1 = c.api->dumpRom(c.s, &c.h, &md, buf, sizeof buf, &n);
    int r2 = c.api->dumpSave(c.s, &c.h, &md, buf, sizeof buf, &n);
    int r3 = c.api->dumpClock(c.s, &c.h, &md, buf, sizeof buf, &n);
    int r4 = c.api->restoreSave(c.s, &c.h, &md, buf, 16, &w);
    DumperCart gba = { sizeof(DumperCart), "gba", NULL, 0, 0 }, gbx = { sizeof(DumperCart), "gbcx", NULL, 0, 0 };
    int r5 = c.api->dumpRom(c.s, &c.h, &gba, buf, sizeof buf, &n);
    int r6 = c.api->dumpRom(c.s, &c.h, &gbx, buf, sizeof buf, &n);
    /* カートの情報がない・古い */
    int r7 = c.api->dumpRom(c.s, &c.h, NULL, buf, sizeof buf, &n);
    DumperCart tiny = { 4, "gb", NULL, 0, 0 };
    int r8 = c.api->dumpRom(c.s, &c.h, &tiny, buf, sizeof buf, &n);
    DumperCart old = { (uint32_t)offsetof(DumperCart, saveSize), "gb", NULL, 0, 0 };
    int r9 = c.api->dumpSave(c.s, &c.h, &old, buf, sizeof buf, &n);
    /* 時計の受け取り場所が足りない：機械に送る前に TOO_SMALL と 5 */
    uint32_t need = 0;
    int r10 = c.api->dumpClock(c.s, &c.h, &cr, buf, 4, &need);
    ctx_end(&c);
    CHECK(r1 == DUMPER_E_UNSUPPORTED && r2 == DUMPER_E_UNSUPPORTED && r3 == DUMPER_E_UNSUPPORTED && r4 == DUMPER_E_UNSUPPORTED,
          "md unsupported %d %d %d %d", r1, r2, r3, r4);
    CHECK(r5 == DUMPER_E_UNSUPPORTED && r6 == DUMPER_E_UNSUPPORTED, "gba / gbcx unsupported %d %d", r5, r6);
    CHECK(strstr(c.r.logs[1], "md") != NULL, "log names the system: %s", c.r.logs[1]);
    CHECK(r7 == DUMPER_E_DEVICE && r8 == DUMPER_E_DEVICE && r9 == DUMPER_E_DEVICE, "missing/old cart %d %d %d", r7, r8, r9);
    CHECK(r10 == DUMPER_E_TOO_SMALL && need == 5, "clock cap %d need=%u", r10, need);
    CHECK(d->identifies == 0, "nothing sent to the device (%d)", d->identifies);
    dev_free(d);

    /* header が 0x150 に足りない MBC7：ヘッダーなしとして扱う（256 は受け取れない＝大きさ違いで失敗） */
    make_hdr(hdr, 0x22, 0x00, 0x00);
    d = dev_new(); d->cartLen = 256; d->chunk = 64;
    ctx_start(&c, d);
    DumperCart shortHdr = { sizeof(DumperCart), "gb", hdr, 0x100, 512 };
    int r11 = c.api->dumpSave(c.s, &c.h, &shortHdr, g_buf, sizeof g_buf, &n);
    DumperCart fullHdr = { sizeof(DumperCart), "gb", hdr, 0x150, 512 };
    int r12 = c.api->dumpSave(c.s, &c.h, &fullHdr, g_buf, sizeof g_buf, &n);
    ctx_end(&c);
    CHECK(r11 == DUMPER_E_DEVICE, "short header ignored (MBC7 not recognised) %d", r11);
    CHECK(r12 == 0 && n == 256, "full header MBC7 ok %d n=%u", r12, n);
    dev_free(d);
}

/* ROM の線の見張り：A12 が届かない ROM、D3 が 0 に張り付いた ROM、ふつうの ROM */
static void test_rom_line_check(void) {
    static uint8_t r[0x40000];
    uint32_t x = 12345;
    for (uint32_t i = 0; i < sizeof r; i++) { x = x * 1103515245u + 12345u; r[i] = (uint8_t)(x >> 16); }
    CHECK(cdj_rom_line_check(r, sizeof r) == 0, "ordinary ROM: no warning");
    CHECK(cdj_rom_line_check(r, 0x4000) == 0, "under 32 KB: not checked");
    static uint8_t a12[0x40000];
    for (uint32_t i = 0; i < sizeof a12; i++) a12[i] = r[i & ~0x1000u];
    uint32_t bad = cdj_rom_line_check(a12, sizeof a12);
    CHECK(bad == (1u << 12), "A12 not reaching the cart is found (%08x)", bad);
    char m[400];
    CHECK(cdj_rom_line_text(bad, m, sizeof m) && strstr(m, "A12"), "warning names A12: %s", m);
    static uint8_t d3[0x40000];
    for (uint32_t i = 0; i < sizeof d3; i++) d3[i] = (uint8_t)(r[i] & ~0x08u);
    bad = cdj_rom_line_check(d3, sizeof d3);
    CHECK(bad == (1u << 19), "D3 stuck at 0 is found (%08x)", bad);
    CHECK(cdj_rom_line_text(0, m, sizeof m) == 0, "no text when nothing is wrong");
    /* 2 本のゲームの写し（A14 以上）は見ない：小さいゲームを大きい ROM に 2 回入れたものはよくある */
    static uint8_t dup[0x40000];
    for (uint32_t i = 0; i < sizeof dup; i++) dup[i] = r[i & 0x1FFFFu];
    CHECK(cdj_rom_line_check(dup, sizeof dup) == 0, "mirrored halves above A14 are not flagged");
}

int main(void) {
    signal(SIGPIPE, SIG_IGN);
    make_rom();
    cr = cart_rom();
    set_fast_timeouts();
    test_exports();
    test_open_rules();
    test_rom_ok();
    test_rom_identify_error();
    test_rom_cancel();
    test_rom_short(0);
    test_rom_short(1);
    test_rom_handshake_timeout();
    test_rom_stall_and_overall();
    test_rom_too_small();
    test_save_cases();
    test_rtc();
    test_restore_cases();
    test_host_restore_flow(0);
    test_host_restore_flow(1);
    test_host_save_rtc_flow();
    test_cart_rules();
    test_rom_line_check();
    printf("cdj_test: %d OK, %d NG\n", npass, nfail);
    return nfail ? 1 : 0;
}
