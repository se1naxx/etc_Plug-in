/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
 * etc_Plug-in: MusashiGB の公式プラグイン集 / official plugins for MusashiGB */
/* chibi_plugin.c — チビ（GBxCart RW v1.3 用の吸い出し機プラグイン）。設計は DESIGN.md
 *
 * 段階1〜3：つなぐ、ROM とセーブを読む、GB メモリの地図を読む。どれも読むだけ。
 * カートに送るのは、MBC の切り替えと、GB メモリの窓の命令（読むためのもの）だけ。
 * 書き込み（セーブの書き戻し、フラッシュ、地図）はまだ作っていない。
 */
#include "dumper_plugin.h"
#include "chibi_gbx.h"
#include "cdj_port.h"

/* ------------------------------------------------------------------ ログの文 */

typedef struct Str { char *b; uint32_t cap, n; } Str;
static void s_init(Str *s, char *b, uint32_t cap) { s->b = b; s->cap = cap; s->n = 0; b[0] = 0; }
static void s_s(Str *s, const char *t) { while (*t && s->n + 1 < s->cap) s->b[s->n++] = *t++; s->b[s->n] = 0; }
static void s_u(Str *s, uint32_t v) {
    char t[11]; int i = 10; t[i] = 0;
    do { t[--i] = (char)('0' + v % 10); v /= 10; } while (v);
    s_s(s, t + i);
}
static void s_x2(Str *s, uint8_t v) {
    static const char hx[] = "0123456789ABCDEF";
    char t[3] = { hx[v >> 4], hx[v & 15], 0 };
    s_s(s, t);
}
static void log1(const DumperHost *h, const char *t) { if (h && h->log) h->log(h->user, t); }

/* ------------------------------------------------------------------ セッション */

struct DumperSession {
    CdjPort *port;
    GbxIo io;
    GbxInfo info;
};
static DumperSession S;
static int sOpen;

static int io_write(void *c, const uint8_t *b, uint32_t n) { return cdj_port_write(c, b, n); }
static int io_read(void *c, uint8_t *b, uint32_t cap, uint32_t w) { return cdj_port_read(c, b, cap, w); }
static uint64_t io_now(void *c) { return cdj_port_now_ms(c); }

static int map_err(int r) {
    if (r == GBX_E_TIMEOUT) return DUMPER_E_TIMEOUT;
    return DUMPER_E_DEVICE;
}
static int fail(const DumperHost *h, int r, const char *what) {
    char b[160]; Str s; s_init(&s, b, sizeof b);
    s_s(&s, "チビ："); s_s(&s, what);
    s_s(&s, r == GBX_E_TIMEOUT ? "（GBxCart RW が答えません）" : "（GBxCart RW との通信に失敗しました）");
    log1(h, b);
    return map_err(r);
}

static int c_open(const DumperHost *h, const char *port, DumperSession **out) {
    char err[128], b[160];
    Str s;
    *out = 0;
    if (sOpen) { log1(h, "チビ：すでに開いています"); return DUMPER_E_DEVICE; }
    if (!port || !port[0]) { log1(h, "チビ：COM ポートを選んでください"); return DUMPER_E_NO_DEVICE; }
    S.port = cdj_port_open(port, GBX_BAUD, err, sizeof err);
    if (!S.port) {
        s_init(&s, b, sizeof b); s_s(&s, "チビ：ポート "); s_s(&s, port); s_s(&s, " を開けません："); s_s(&s, err);
        log1(h, b);
        return DUMPER_E_NO_DEVICE;
    }
    S.io.ctx = S.port; S.io.write = io_write; S.io.read = io_read; S.io.now = io_now;
    /* 送るのは版の問い合わせだけ */
    int r = gbx_query(&S.io, &S.info);
    if (r) {
        cdj_port_close(S.port); S.port = 0;
        s_init(&s, b, sizeof b); s_s(&s, "チビ：ポート "); s_s(&s, port);
        s_s(&s, " の機械が GBxCart RW として答えません");
        log1(h, b);
        return r == GBX_E_TIMEOUT ? DUMPER_E_NO_DEVICE : DUMPER_E_DEVICE;
    }
    s_init(&s, b, sizeof b);
    s_s(&s, "チビ：GBxCart RW");
    if (S.info.pcb == 4) s_s(&s, " v1.3"); else { s_s(&s, "（基板 "); s_u(&s, S.info.pcb); s_s(&s, "）"); }
    s_s(&s, " / Firmware ");
    if (S.info.cfwId) { char c[2] = { S.info.cfwId, 0 }; s_s(&s, c); s_u(&s, S.info.fwVer); }
    else { s_s(&s, "R"); s_u(&s, S.info.ofw); }
    log1(h, b);
    if (!gbx_info_supported(&S.info)) {
        cdj_port_close(S.port); S.port = 0;
        log1(h, "チビ：この版にはまだ対応していません（対応は v1.3 の L1 ファームだけです）");
        return DUMPER_E_UNSUPPORTED;
    }
    sOpen = 1;
    *out = &S;
    return DUMPER_OK;
}

static void c_close(DumperSession *s) {
    if (s != &S || !sOpen) return;
    cdj_port_close(S.port);
    S.port = 0; sOpen = 0;
}

/* ------------------------------------------------------------------ カート */

static int wr(uint32_t a, uint8_t v) { return gbx_cart_write(&S.io, a, v); }

/* GB メモリの窓に命令を1つ送る（窓の番号と、追加の値の並び） */
static int gbm_win(uint8_t cmd, const uint8_t *vals, uint32_t nv) {
    int r = wr(0x0120, cmd);
    for (uint32_t i = 0; !r && i < nv; i++) r = wr(0x0121 + i, vals[i]);
    return r ? r : wr(0x013F, 0xA5);
}
static int gbm_flash_cmd(uint16_t addr, uint8_t data) {
    /* フラッシュの番地（上・下）と値は 0x0125〜0x0127 に置く（0x0121〜0x0124 は書かない） */
    int r = wr(0x0120, 0x0F);
    if (!r) r = wr(0x0125, (uint8_t)(addr >> 8));
    if (!r) r = wr(0x0126, (uint8_t)addr);
    if (!r) r = wr(0x0127, data);
    return r ? r : wr(0x013F, 0xA5);
}
static int gbm_open_window(void) {
    static const uint8_t key[2] = { 0xAA, 0x55 };
    int r = gbm_win(0x09, key, 2);
    return r ? r : gbm_win(0x11, 0, 0);
}
/* ROM 全体が見える形にして、フラッシュを読み出しの状態に戻す */
static int gbm_enable_full(void) {
    int r = gbm_open_window();
    if (!r) r = gbm_win(0x04, 0, 0);
    if (!r) r = gbm_flash_cmd(0x0000, 0xF0);
    if (!r) r = gbm_win(0x08, 0, 0);
    return r;
}

/* フラッシュの ID が GB メモリ（C2 89）なら 1。市販のカートに送っても害のない書き込みだけを使う */
static int probe_gbmem(int *isGbm) {
    uint8_t before[2], id[2];
    int r;
    *isGbm = 0;
    if ((r = gbx_rom_read(&S.io, 0, before, 2))) return r;
    if ((r = gbm_open_window())) return r;
    if ((r = wr(0x2100, 0x01))) return r;
    if ((r = gbm_flash_cmd(0x5555, 0xAA))) return r;
    if ((r = gbm_flash_cmd(0x2AAA, 0x55))) return r;
    if ((r = gbm_flash_cmd(0x5555, 0x90))) return r;
    if ((r = gbx_rom_read(&S.io, 0, id, 2))) return r;
    /* 元に戻す：フラッシュを読み出しに、窓を閉じる、RAM を閉じる */
    if ((r = gbm_flash_cmd(0x0000, 0xF0))) return r;
    if ((r = gbm_win(0x08, 0, 0))) return r;
    if ((r = wr(0x2100, 0x01))) return r;
    if ((r = wr(0x0000, 0x00))) return r;
    *isGbm = id[0] == 0xC2 && id[1] == 0x89 && (before[0] != id[0] || before[1] != id[1]);
    return GBX_OK;
}

static int header_ok(const uint8_t *hdr) {   /* hdr はカートの 0x100 から */
    uint8_t x = 0;
    for (uint32_t i = 0x34; i <= 0x4C; i++) x = (uint8_t)(x - hdr[i] - 1);
    return x == hdr[0x4D];
}

/* 準備：ゲームボーイのモード、ヘッダーを読む、チェックサムを確かめる */
static int prepare(const DumperHost *h, uint8_t *hdr, int *isGbm) {
    char b[160]; Str s;
    int r = gbx_mode_dmg(&S.io);
    if (r) return fail(h, r, "ゲームボーイのモードにできません");
    if ((r = probe_gbmem(isGbm))) return fail(h, r, "カートを調べられません");
    if (*isGbm && (r = gbm_enable_full())) return fail(h, r, "GB メモリを読む準備ができません");
    if ((r = gbx_rom_read(&S.io, 0x100, hdr, 0x50))) return fail(h, r, "ヘッダーを読めません");
    s_init(&s, b, sizeof b);
    s_s(&s, "チビ：");
    s_s(&s, *isGbm ? "GB メモリカートリッジ" : "カート");
    s_s(&s, "、タイトル「");
    for (uint32_t i = 0x34; i < 0x44 && hdr[i]; i++) {
        char c[2] = { (hdr[i] >= 0x20 && hdr[i] < 0x7F) ? (char)hdr[i] : '?', 0 };
        s_s(&s, c);
    }
    s_s(&s, "」、種類 "); s_x2(&s, hdr[0x47]);
    s_s(&s, header_ok(hdr) ? "、ヘッダー検査 OK" : "、ヘッダー検査 NG");
    log1(h, b);
    if (!header_ok(hdr)) {
        log1(h, "チビ：ヘッダーのチェックサムが合いません。カートの差し込みと端子を確かめてください");
        return DUMPER_E_NO_CART;
    }
    return DUMPER_OK;
}

typedef enum { MBC_NONE, MBC_1, MBC_2, MBC_3, MBC_5, MBC_UNKNOWN } Mbc;
static Mbc mbc_of(uint8_t t) {
    switch (t) {
    case 0x00: case 0x08: case 0x09: return MBC_NONE;
    case 0x01: case 0x02: case 0x03: return MBC_1;
    case 0x05: case 0x06: return MBC_2;
    case 0x0F: case 0x10: case 0x11: case 0x12: case 0x13: return MBC_3;
    case 0x19: case 0x1A: case 0x1B: case 0x1C: case 0x1D: case 0x1E: return MBC_5;
    default: return MBC_UNKNOWN;
    }
}

static int read_bank(const DumperHost *h, uint32_t addr, uint8_t *dst, uint32_t done, uint32_t total) {
    for (uint32_t o = 0; o < 0x4000; o += 0x1000) {
        if (h && h->cancelled && h->cancelled(h->user)) return DUMPER_E_CANCELLED;
        int r = gbx_rom_read(&S.io, addr + o, dst + o, 0x1000);
        if (r) return fail(h, r, "ROM を読めません");
        if (h && h->progress) h->progress(h->user, done + o + 0x1000, total);
    }
    return DUMPER_OK;
}

static int c_dumpRom(DumperSession *s, const DumperHost *h, const DumperCart *cart,
                     uint8_t *buf, uint32_t cap, uint32_t *size) {
    uint8_t hdr[0x50];
    int isGbm, r;
    (void)cart;
    *size = 0;
    if (s != &S || !sOpen) return DUMPER_E_NO_DEVICE;
    if ((r = prepare(h, hdr, &isGbm))) return r;

    uint32_t banks;
    Mbc m = MBC_5;
    if (isGbm) banks = 64;   /* 1MB をまるごと（メニューもゲームも） */
    else {
        m = mbc_of(hdr[0x47]);
        if (m == MBC_UNKNOWN) {
            char b[96]; Str t; s_init(&t, b, sizeof b);
            s_s(&t, "チビ：この種類のカート（"); s_x2(&t, hdr[0x47]); s_s(&t, "）にはまだ対応していません");
            log1(h, b);
            return DUMPER_E_UNSUPPORTED;
        }
        if (hdr[0x48] > 8) { log1(h, "チビ：ROM の大きさの値が読めません"); return DUMPER_E_NO_CART; }
        banks = 2u << hdr[0x48];
        if (m == MBC_NONE) banks = 2;
    }
    uint32_t total = banks * 0x4000u;
    if (cap < total) { *size = total; return DUMPER_E_TOO_SMALL; }

    if ((r = read_bank(h, 0x0000, buf, 0, total))) return r;
    for (uint32_t b = 1; b < banks; b++) {
        uint32_t from = 0x4000;
        int e = 0;
        switch (isGbm ? MBC_5 : m) {
        case MBC_NONE: break;
        case MBC_1:
            if ((b & 0x1F) == 0) {   /* 0x20・0x40・0x60 は 0x0000 側に出す */
                e = wr(0x6000, 1); if (!e) e = wr(0x4000, (uint8_t)(b >> 5));
                from = 0x0000;
            } else {
                e = wr(0x6000, 0); if (!e) e = wr(0x4000, (uint8_t)((b >> 5) & 3));
                if (!e) e = wr(0x2000, (uint8_t)(b & 0x1F));
            }
            break;
        case MBC_2: e = wr(0x2100, (uint8_t)(b & 0x0F)); break;
        case MBC_3: e = wr(0x2000, (uint8_t)(b & 0x7F)); break;
        default:
            if (isGbm) e = wr(0x2000, (uint8_t)b);
            else { e = wr(0x3000, (uint8_t)(b >> 8)); if (!e) e = wr(0x2000, (uint8_t)b); }
            break;
        }
        if (e) return fail(h, e, "バンクを切り替えられません");
        if ((r = read_bank(h, from, buf + b * 0x4000u, b * 0x4000u, total))) return r;
    }
    if (m == MBC_1 && !isGbm) wr(0x6000, 0);
    *size = total;
    return DUMPER_OK;
}

static uint32_t ram_size_of(uint8_t v) {
    switch (v) { case 2: return 0x2000; case 3: return 0x8000; case 4: return 0x20000; case 5: return 0x10000; default: return 0; }
}

static int c_dumpSave(DumperSession *s, const DumperHost *h, const DumperCart *cart,
                      uint8_t *buf, uint32_t cap, uint32_t *size) {
    uint8_t hdr[0x50];
    int isGbm, r;
    *size = 0;
    if (s != &S || !sOpen) return DUMPER_E_NO_DEVICE;
    if ((r = prepare(h, hdr, &isGbm))) return r;
    if (isGbm) { log1(h, "チビ：GB メモリのセーブの吸い出しは、まだ作っていません"); return DUMPER_E_UNSUPPORTED; }
    /* 本体が渡したヘッダーと、挿さっているカートが同じかを確かめる */
    if (cart && cart->header && cart->headerSize >= 0x150) {
        for (uint32_t i = 0x34; i <= 0x4F; i++)
            if (cart->header[0x100 + i] != hdr[i]) {
                log1(h, "チビ：挿さっているカートが、読み込んでいるゲームと違います");
                return DUMPER_E_NO_CART;
            }
    }
    Mbc m = mbc_of(hdr[0x47]);
    uint32_t want = (m == MBC_2) ? 0x200 : ram_size_of(hdr[0x49]);
    if (cart && cart->saveSize) want = cart->saveSize;
    if (m == MBC_UNKNOWN || m == MBC_NONE) {
        log1(h, "チビ：この種類のカートのセーブは、まだ読めません");
        return DUMPER_E_UNSUPPORTED;
    }
    if (want == 0) { log1(h, "チビ：このカートにはセーブがありません"); return DUMPER_E_NO_SAVE; }
    if (cap < want) { *size = want; return DUMPER_E_TOO_SMALL; }

    int e = wr(0x0000, 0x0A);
    if (!e && m == MBC_1) e = wr(0x6000, 1);
    for (uint32_t o = 0; !e && o < want; o += 0x2000) {
        if (h && h->cancelled && h->cancelled(h->user)) { e = -100; break; }
        uint32_t n = want - o < 0x2000 ? want - o : 0x2000;
        if (m != MBC_2) e = wr(0x4000, (uint8_t)(o / 0x2000));
        if (!e) e = gbx_ram_read(&S.io, 0, buf + o, n);
        if (!e && h && h->progress) h->progress(h->user, o + n, want);
    }
    /* RAM を閉じる（失敗していても閉じに行く） */
    wr(0x0000, 0x00);
    if (m == MBC_1) wr(0x6000, 0);
    if (e == -100) return DUMPER_E_CANCELLED;
    if (e) return fail(h, e, "セーブを読めません");
    *size = want;
    return DUMPER_OK;
}

/* GB メモリの隠れた地図（256 バイト）を読む。読むだけ */
static int c_dumpMap(DumperSession *s, const DumperHost *h, const DumperCart *cart,
                     uint8_t *buf, uint32_t cap, uint32_t *size) {
    uint8_t hdr[0x50], rom[0x100];
    int isGbm, r;
    (void)cart;
    *size = 0;
    if (s != &S || !sOpen) return DUMPER_E_NO_DEVICE;
    if (cap < 0x100) { *size = 0x100; return DUMPER_E_TOO_SMALL; }
    if ((r = prepare(h, hdr, &isGbm))) return r;
    if (!isGbm) { log1(h, "チビ：GB メモリカートリッジではないので、地図はありません"); return DUMPER_E_UNSUPPORTED; }

    for (int tries = 0; tries < 5; tries++) {
        int e = gbx_rom_read(&S.io, 0, rom, 0x100);
        if (!e) e = gbm_open_window();
        if (!e) e = wr(0x2100, 0x01);
        for (int k = 0; !e && k < 2; k++) {
            e = gbm_flash_cmd(0x5555, 0xAA);
            if (!e) e = gbm_flash_cmd(0x2AAA, 0x55);
            if (!e) e = gbm_flash_cmd(0x5555, 0x77);
        }
        if (!e) e = wr(0x2100, 0x00);
        if (!e) e = gbx_rom_read(&S.io, 0, buf, 0x100);
        /* 読み出しの状態に戻す */
        if (!e) e = gbm_enable_full();
        if (e) return fail(h, e, "地図を読めません");
        int same = 1;
        for (uint32_t i = 0; i < 0x100; i++) if (buf[i] != rom[i]) { same = 0; break; }
        if (!same) {
            log1(h, "チビ：GB メモリの地図を読みました");
            *size = 0x100;
            return DUMPER_OK;
        }
    }
    log1(h, "チビ：地図を読む形に切り替わりませんでした（5 回試しました）");
    return DUMPER_E_DEVICE;
}

/* ------------------------------------------------------------------ 口 */

static const DumperInfo kInfo = {
    DUMPER_API_VERSION, sizeof(DumperInfo),
    "チビ（GBxCart RW v1.3）", "0.1.0",
    DUMPER_CAP_ROM | DUMPER_CAP_SAVE | DUMPER_CAP_PORT | DUMPER_CAP_MAP,
    "gb,gbc",
};

static const DumperApi kApi = {
    DUMPER_API_VERSION, sizeof(DumperApi),
    c_open, c_close, c_dumpRom, c_dumpSave,
    0,   /* dumpClock：まだ */
    0,   /* restoreSave：まだ（段階2の最後に別に確かめる） */
    0,   /* writeFlash：段階4（別に決める） */
    c_dumpMap,
    0,   /* writeMap：段階4（別に決める） */
};

DUMPER_EXPORT uint32_t dumper_api_version(void) { return DUMPER_API_VERSION; }
DUMPER_EXPORT const DumperInfo *dumper_info(void) { return &kInfo; }
DUMPER_EXPORT const DumperApi *dumper_api(void) { return &kApi; }
