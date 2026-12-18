/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
 * etc_Plug-in: MusashiGB の公式プラグイン集 / official plugins for MusashiGB */
/* cdj_plugin.c — dumper_musashi（MusashiDumper、ムサシダンパー）：吸い出し機プラグインの口 v1 の実装
 *
 * 口（dumper_plugin.h）と、通信（cdj_proto.c：古いファームウェア、cdj_mrp1.c：MusashiRipper）と、
 * COM ポート（cdj_port_*.c）をつなぐ。
 * セッションは同時に1つだけ（口の約束）なので、静的に1つ持つ。メモリの確保はしない。
 *
 * 相手の見分け方（MusashiRipper 仕様書 v0.1「古いファームウェアとの見分け方」）：
 *   1. 1,000,000 baud で開き、MRP1 の HELLO を 250 ms ごとに最長 3 秒送る。
 *   2. 答えがあれば MusashiRipper。
 *   3. なければ 500,000 baud にして Arduino をもう一度リセットし（届いたゴミで古いファームウェアの
 *      受け取りが途中のままにならないように）、起動を待ってから古いやり取りで続ける。
 */
#include "cdj_proto.h"
#include "cdj_port.h"
#include "cdj_mrp1.h"

#define CDJ_PLUGIN_VERSION "2.1"
#define BAUD_MRP1   MRP1_BAUD   /* 500,000（1,000,000 は CH340 で落ちた） */
#define BAUD_LEGACY 500000u

struct DumperSession {
    CdjSess    cs;
    Mrp1Client mc;
    CdjPort   *port;
    int        inUse;
    int        mrp1;     /* 1 = MusashiRipper、0 = 古いファームウェア */
};
static struct DumperSession g;

static void hlog(const DumperHost *h, const char *m) { if (h && h->log) h->log(h->user, m); }
static int open_cancelled(void *u) { const DumperHost *h = u; return h && h->cancelled && h->cancelled(h->user); }

static int sess_ok(DumperSession *s, const DumperHost *h) {
    if (s != &g || !g.inUse) { hlog(h, "吸い出し機が開かれていません"); return 0; }
    g.cs.h = h;
    return 1;
}

/* ポートを開くと Arduino がリセットされ、しばらく書き込み用プログラム（ブートローダー）が動く。
   ブートローダーは、何か届くたびに待ち直すので、そのあいだは何も送らずに待つ。中止できたら 1。 */
static int quiet_wait(CdjPort *p, const DumperHost *h) {
    uint64_t until = cdj_port_now_ms(p) + cdj_timeouts.openDelay;
    while (cdj_port_now_ms(p) < until) {
        if (h && h->cancelled && h->cancelled(h->user)) return 1;
        cdj_port_sleep_ms(50);
    }
    return 0;
}

static int api_open(const DumperHost *h, const char *port, DumperSession **out) {
    char m[512]; CdjStr b;
    if (!out) return DUMPER_E_DEVICE;
    *out = 0;
    if (g.inUse) { hlog(h, "吸い出し機はすでに開かれています（同時に開けるのは1つだけです）"); return DUMPER_E_DEVICE; }
    if (!port || !port[0]) { hlog(h, "COM ポートが指定されていません"); return DUMPER_E_NO_DEVICE; }
    char why[256];
    CdjPort *p = cdj_port_open(port, BAUD_MRP1, why, sizeof why);
    if (!p) {
        cdj_str_init(&b, m, sizeof m);
        cdj_str_s(&b, "COM ポート "); cdj_str_s(&b, port); cdj_str_s(&b, " を開けませんでした: "); cdj_str_s(&b, why);
        hlog(h, m);
        return DUMPER_E_NO_DEVICE;
    }
    CdjIo io = { p, cdj_port_write, cdj_port_read, cdj_port_now_ms };
    cdj_sess_init(&g.cs, &io);
    g.cs.h = h;
    g.port = p;
    /* 1. MusashiRipper か。まず黙って起動を待つ（1.3 は、すぐ HELLO を送り直し続けたので、
          Arduino Mega のブートローダーが終わらず、MusashiRipper が起動できなかった） */
    if (quiet_wait(p, h)) {
        cdj_port_close(p); g.port = 0;
        hlog(h, "吸い出しを中止しました");
        return DUMPER_E_CANCELLED;
    }
    Mrp1Io mio = { p, cdj_port_write, cdj_port_read, cdj_port_now_ms };
    mrp1c_init(&g.mc, &mio);
    Mrp1Hooks k = { (void *)h, 0, open_cancelled };
    int hr = mrp1c_hello(&g.mc, &k);
    if (hr == MRP1C_E_CANCELLED) {
        cdj_port_close(p); g.port = 0;
        hlog(h, "吸い出しを中止しました");
        return DUMPER_E_CANCELLED;
    }
    if (hr == 0) {
        cdj_str_init(&b, m, sizeof m);
        cdj_str_s(&b, "機器を認識しました: "); cdj_str_s(&b, g.mc.info.name); cdj_str_s(&b, " ");
        cdj_str_u(&b, g.mc.info.fwMajor); cdj_str_s(&b, "."); cdj_str_u(&b, g.mc.info.fwMinor); cdj_str_s(&b, ".");
        cdj_str_u(&b, g.mc.info.fwPatch); cdj_str_s(&b, "（MRP1）");
        hlog(h, m);
        if (!(g.mc.info.systems & (1u << MRP1_SYS_GB))) {
            hlog(h, "この吸い出し機のファームウェアは、ゲームボーイに対応していません");
            cdj_port_close(p); g.port = 0;
            return DUMPER_E_UNSUPPORTED;
        }
        g.mrp1 = 1;
        g.inUse = 1;
        *out = &g;
        return DUMPER_OK;
    }
    /* 2. 古いファームウェア：速さを変えてリセットし直し、起動を待つ */
    g.mrp1 = 0;
    if (cdj_port_reset(p, BAUD_LEGACY) != 0) {
        cdj_port_close(p); g.port = 0;
        hlog(h, "COM ポートの速さを変えられませんでした（500000 baud）");
        return DUMPER_E_NO_DEVICE;
    }
    /* Arduino はリセットする。待つ（中止できる）。 */
    if (quiet_wait(p, h)) {
        cdj_port_close(p); g.port = 0;
        hlog(h, "吸い出しを中止しました");
        return DUMPER_E_CANCELLED;
    }
    g.inUse = 1;
    *out = &g;
    return DUMPER_OK;
}

static void api_close(DumperSession *s) {
    if (s != &g || !g.inUse) return;
    cdj_port_close(g.port);
    g.port = 0; g.cs.h = 0; g.inUse = 0;
}

/* カートの情報を確かめる。gb / gbc 以外は、機械に何も送らずに UNSUPPORTED。
 * header が 0x150 バイトに足りなければ、ヘッダーなしとして扱う（MBC6/MBC7 の特別扱いができなくなるだけ）。 */
static int cart_check(const DumperCart *c, const DumperHost *h, int needSave, const uint8_t **hdr, uint32_t *saveSize) {
    if (hdr) *hdr = 0;
    if (saveSize) *saveSize = 0;
    if (!c || c->structSize < offsetof(DumperCart, system) + sizeof(c->system) || !c->system) {
        hlog(h, "カートの情報（DumperCart）が渡されていません"); return DUMPER_E_DEVICE;
    }
    const char *sys = c->system;
    int gb = (sys[0] == 'g' && sys[1] == 'b' && sys[2] == 0) || (sys[0] == 'g' && sys[1] == 'b' && sys[2] == 'c' && sys[3] == 0);
    if (!gb) {
        char m[160]; CdjStr b; cdj_str_init(&b, m, sizeof m);
        cdj_str_s(&b, "MusashiDumper は、この機種（"); cdj_str_n(&b, sys, 32); cdj_str_s(&b, "）にまだ対応していません");
        hlog(h, m); return DUMPER_E_UNSUPPORTED;
    }
    if (needSave) {
        if (c->structSize < offsetof(DumperCart, saveSize) + sizeof(c->saveSize)) {
            hlog(h, "カートの情報（DumperCart）が古い形です"); return DUMPER_E_DEVICE;
        }
        if (hdr && c->header && c->headerSize >= 0x150) *hdr = c->header;
        if (saveSize) *saveSize = c->saveSize;
    }
    return 0;
}

static int api_dump_rom(DumperSession *s, const DumperHost *h, const DumperCart *cart, uint8_t *buf, uint32_t cap, uint32_t *size) {
    if (!size || !buf) return DUMPER_E_DEVICE;
    *size = 0;
    if (!sess_ok(s, h)) return DUMPER_E_NO_DEVICE;
    int rc = cart_check(cart, h, 0, 0, 0); if (rc) return rc;
    rc = g.mrp1 ? mr_dump_rom(&g.mc, h, buf, cap, size) : cdj_dump_rom(&g.cs, buf, cap, size);
    if (rc == 0) {   /* 端子の汚れで線が 1 本届かないと、半分が写しの ROM になる。気づけるように知らせる */
        char m[400];
        if (cdj_rom_line_text(cdj_rom_line_check(buf, *size), m, sizeof m) && h && h->log) h->log(h->user, m);
    }
    return rc;
}

static int api_dump_save(DumperSession *s, const DumperHost *h, const DumperCart *cart,
                         uint8_t *buf, uint32_t cap, uint32_t *size) {
    if (!size || !buf) return DUMPER_E_DEVICE;
    *size = 0;
    if (!sess_ok(s, h)) return DUMPER_E_NO_DEVICE;
    const uint8_t *hdr; uint32_t expected;
    int rc = cart_check(cart, h, 1, &hdr, &expected); if (rc) return rc;
    if (g.mrp1) return mr_dump_save(&g.mc, h, buf, cap, size);
    return cdj_dump_save(&g.cs, hdr, expected, buf, cap, size);
}

/* 時計：ゲームボーイの MBC3 の 5 バイト（秒・分・時・日下位・日上位＋制御）、HuC3 の 256 ニブル、TAMA5 の 72 バイト */
static int api_dump_clock(DumperSession *s, const DumperHost *h, const DumperCart *cart,
                          uint8_t *buf, uint32_t cap, uint32_t *size) {
    if (!size || !buf) return DUMPER_E_DEVICE;
    *size = 0;
    if (!sess_ok(s, h)) return DUMPER_E_NO_DEVICE;
    int rc = cart_check(cart, h, 0, 0, 0); if (rc) return rc;
    if (g.mrp1) return mr_dump_clock(&g.mc, h, buf, cap, size);   /* 大きさは機種ごと（MBC3 は 5、HuC3 は 256） */
    if (cap < 5) { *size = 5; hlog(h, "時計を受け取る場所が足りません（5 バイト必要）"); return DUMPER_E_TOO_SMALL; }
    uint8_t rtc[5];
    rc = cdj_dump_rtc(&g.cs, rtc);
    if (rc) return rc;
    for (int i = 0; i < 5; i++) buf[i] = rtc[i];
    *size = 5;
    return 0;
}

static int api_restore(DumperSession *s, const DumperHost *h, const DumperCart *cart,
                       const uint8_t *data, uint32_t size, uint32_t *written) {
    if (!written) return DUMPER_E_DEVICE;
    *written = 0;
    if (!sess_ok(s, h)) return DUMPER_E_NO_DEVICE;
    const uint8_t *hdr;
    int rc = cart_check(cart, h, 1, &hdr, 0); if (rc) return rc;
    if (g.mrp1) return mr_restore(&g.mc, h, data, size, written);
    return cdj_restore(&g.cs, hdr, data, size, written);
}

static int api_write_flash(DumperSession *s, const DumperHost *h, const DumperCart *cart,
                           uint32_t start, const uint8_t *data, uint32_t size, uint32_t *written) {
    if (!written) return DUMPER_E_DEVICE;
    *written = 0;
    if (!sess_ok(s, h)) return DUMPER_E_NO_DEVICE;
    int rc = cart_check(cart, h, 0, 0, 0); if (rc) return rc;
    if (!g.mrp1) { hlog(h, "古いファームウェアでは、フラッシュに書けません（MusashiRipper が必要）"); return DUMPER_E_UNSUPPORTED; }
    return mr_write_flash(&g.mc, h, start, data, size, written);
}

static int api_dump_map(DumperSession *s, const DumperHost *h, const DumperCart *cart, uint8_t *buf, uint32_t cap, uint32_t *size) {
    if (!size || !buf) return DUMPER_E_DEVICE;
    *size = 0;
    if (!sess_ok(s, h)) return DUMPER_E_NO_DEVICE;
    int rc = cart_check(cart, h, 0, 0, 0); if (rc) return rc;
    if (!g.mrp1) { hlog(h, "古いファームウェアでは、隠れた地図を読めません（MusashiRipper が必要）"); return DUMPER_E_UNSUPPORTED; }
    return mr_dump_map(&g.mc, h, buf, cap, size);
}

static int api_write_map(DumperSession *s, const DumperHost *h, const DumperCart *cart, const uint8_t *data, uint32_t size, uint32_t *written) {
    if (!written) return DUMPER_E_DEVICE;
    *written = 0;
    if (!sess_ok(s, h)) return DUMPER_E_NO_DEVICE;
    int rc = cart_check(cart, h, 0, 0, 0); if (rc) return rc;
    if (!g.mrp1) { hlog(h, "古いファームウェアでは、地図に書けません（MusashiRipper が必要）"); return DUMPER_E_UNSUPPORTED; }
    return mr_write_map(&g.mc, h, data, size, written);
}

static const DumperInfo kInfo = {
    DUMPER_API_VERSION, sizeof(DumperInfo),
    "MusashiDumper", CDJ_PLUGIN_VERSION,
    DUMPER_CAP_ROM | DUMPER_CAP_SAVE | DUMPER_CAP_CLOCK | DUMPER_CAP_RESTORE | DUMPER_CAP_PORT | DUMPER_CAP_FLASH | DUMPER_CAP_MAP | DUMPER_CAP_MAPW,
    "gb,gbc"
};

static const DumperApi kApi = {
    DUMPER_API_VERSION, sizeof(DumperApi),
    api_open, api_close, api_dump_rom, api_dump_save, api_dump_clock, api_restore, api_write_flash, api_dump_map, api_write_map,
    0   /* rewriteAll: not on this dumper */
};

DUMPER_EXPORT uint32_t dumper_api_version(void) { return DUMPER_API_VERSION; }
DUMPER_EXPORT const DumperInfo *dumper_info(void) { return &kInfo; }
DUMPER_EXPORT const DumperApi *dumper_api(void) { return &kApi; }
