/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
 * etc_Plug-in: MusashiGB の公式プラグイン集 / official plugins for MusashiGB */
/* chibi_plugin.c — チビ（GBxCart RW v1.3 用の吸い出し機プラグイン）。設計は DESIGN.md
 *
 * 段階1〜3：つなぐ、ROM とセーブを読む、GB メモリの地図を読む。
 * 段階4の一部：GB メモリの空きブロックに書く（W1、writeFlash）。消さない。今 FF の所にだけ書く。
 * まだないもの：セーブの書き戻し、地図への書き込み（W2）。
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

/* 返事を待たない命令が続くときは、命令と命令の間を少し空ける。
 * GBxCart RW v1.3 のマイコン（ATmega8515）は受け取りの箱が小さく、続けて速く送るとこぼすことがある。
 * 読む命令（返事を待つもの）のあとは隙間が自然にできるので、空けない（吸い出しが遅くならないように）。 */
static int lastWasWrite;
static int io_write(void *c, const uint8_t *b, uint32_t n) {
    if (lastWasWrite) cdj_port_sleep_ms(1);
    lastWasWrite = 1;
    return cdj_port_write(c, b, n);
}
static int io_read(void *c, uint8_t *b, uint32_t cap, uint32_t w) { lastWasWrite = 0; return cdj_port_read(c, b, cap, w); }
static uint64_t io_now(void *c) { return cdj_port_now_ms(c); }

static int map_err(int r) {
    if (r == GBX_E_TIMEOUT) return DUMPER_E_TIMEOUT;
    return DUMPER_E_DEVICE;
}
static int fail(const DumperHost *h, int r, const char *what) {
    char b[256]; Str s; s_init(&s, b, sizeof b);
    s_s(&s, "チビ："); s_s(&s, what);
    s_s(&s, r == GBX_E_TIMEOUT ? "（GBxCart RW が答えません）" : "（GBxCart RW との通信に失敗しました）");
    log1(h, b);
    if (r == GBX_E_TIMEOUT && gbx_stat.lastWant) {   /* どこで足りなかったか（中身は書かない） */
        char d[160]; Str t; s_init(&t, d, sizeof d);
        s_s(&t, "チビ：くわしく：番地 0x"); s_x2(&t, (uint8_t)(gbx_stat.lastAddr >> 8)); s_x2(&t, (uint8_t)gbx_stat.lastAddr);
        s_s(&t, "、"); s_u(&t, gbx_stat.lastWant); s_s(&t, " バイトのうち "); s_u(&t, gbx_stat.lastGot);
        s_s(&t, " バイト届いた、立て直し "); s_u(&t, gbx_stat.retries); s_s(&t, " 回");
        log1(h, d);
    }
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

/* 特殊な MBC（0x0000〜0x1FFF の書き込みで状態が変わるもの）。GB メモリの問い合わせを送らない */
static int is_special(uint8_t t) {
    return (t >= 0x0B && t <= 0x0D) || t == 0x20 || t == 0x22 || t >= 0xFC;
}

static int header_ok(const uint8_t *hdr) {   /* hdr はカートの 0x100 から */
    uint8_t x = 0;
    for (uint32_t i = 0x34; i <= 0x4C; i++) x = (uint8_t)(x - hdr[i] - 1);
    return x == hdr[0x4D];
}

/* 準備：ゲームボーイのモード、ヘッダーを読む、チェックサムを確かめる */
static int prepare(const DumperHost *h, uint8_t *hdr, int *isGbm) {
    char b[160]; Str s;
    gbx_stat_reset();
    int r = gbx_mode_dmg(&S.io);
    if (r) return fail(h, r, "ゲームボーイのモードにできません");
    *isGbm = 0;
    if ((r = gbx_rom_read(&S.io, 0x100, hdr, 0x50))) return fail(h, r, "ヘッダーを読めません");
    /* 0x0000〜0x1FFF への書き込みに特別な意味がある MBC（MMM01 など）には、GB メモリの問い合わせを送らない */
    if (!is_special(hdr[0x47])) {
        if ((r = probe_gbmem(isGbm))) return fail(h, r, "カートを調べられません");
        /* 問い合わせで MBC の状態が変わっていてもよいように、リセットしてから読み直す */
        if ((r = gbx_mbc_reset(&S.io))) return fail(h, r, "カートをリセットできません");
        if (*isGbm && (r = gbm_enable_full())) return fail(h, r, "GB メモリを読む準備ができません");
        if ((r = gbx_rom_read(&S.io, 0x100, hdr, 0x50))) return fail(h, r, "ヘッダーを読めません");
    }
    s_init(&s, b, sizeof b);
    s_s(&s, "チビ：");
    s_s(&s, *isGbm ? "GB メモリカートリッジ" : "カート");
    s_s(&s, "、タイトル「");
    /* 0x143 はカラー対応の印（0x80 以上）のことがあるので、そのときはタイトルに入れない */
    uint32_t tEnd = (hdr[0x43] & 0x80) ? 0x43 : 0x44;
    for (uint32_t i = 0x34; i < tEnd && hdr[i]; i++) {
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

typedef enum { MBC_NONE, MBC_1, MBC_1M, MBC_2, MBC_3, MBC_5, MBC_MMM01, MBC_HUC1, MBC_HUC3, MBC_7, MBC_TAMA5, MBC_UNKNOWN } Mbc;
static Mbc mbc_of(uint8_t t) {
    switch (t) {
    case 0x00: case 0x08: case 0x09: return MBC_NONE;
    case 0x01: case 0x02: case 0x03: return MBC_1;
    case 0x05: case 0x06: return MBC_2;
    case 0x0B: case 0x0C: case 0x0D: return MBC_MMM01;
    case 0xFF: return MBC_HUC1;
    case 0x22: return MBC_7;
    case 0xFE: return MBC_HUC3;
    case 0xFD: return MBC_TAMA5;
    case 0x0F: case 0x10: case 0x11: case 0x12: case 0x13: return MBC_3;
    case 0x19: case 0x1A: case 0x1B: case 0x1C: case 0x1D: case 0x1E: return MBC_5;
    default: return MBC_UNKNOWN;
    }
}

/* 詰め合わせの MBC1（MBC1M）かどうか。1MB の MBC1 で、0x0000 側に 0x10 番のバンクが出る形にして、
 * そこのロゴの欄（0x0104〜0x0133）が 0 番のバンクと同じなら MBC1M。
 * ふつうの MBC1 ではそこは 0x20 番のバンクで、ロゴは入っていない。ロゴの絵そのものは持たない。 */
static int probe_mbc1m(const uint8_t *hdr, int *isM) {
    uint8_t logo[0x30];
    int r = wr(0x6000, 1);
    if (!r) r = wr(0x4000, 1);
    if (!r) r = gbx_rom_read(&S.io, 0x0104, logo, sizeof logo);
    int r2 = wr(0x4000, 0);
    int r3 = wr(0x6000, 0);
    if (r || (r = r2) || (r = r3)) return r;
    *isM = 1;
    for (uint32_t i = 0; i < sizeof logo; i++) if (logo[i] != hdr[4 + i]) { *isM = 0; break; }
    return GBX_OK;
}

/* 1 バンク（16KB）を、番地を一度決めてから続けて読む（決め直しの命令を減らす） */
static int read_bank(const DumperHost *h, uint32_t addr, uint8_t *dst, uint32_t done, uint32_t total) {
    if (h && h->cancelled && h->cancelled(h->user)) return DUMPER_E_CANCELLED;
    int r = gbx_rom_read(&S.io, addr, dst, 0x4000);
    if (r) return fail(h, r, "ROM を読めません");
    if (h && h->progress) h->progress(h->user, done + 0x4000, total);
    return DUMPER_OK;
}

/* TAMA5（たまごっち 3）。MBC の代わりにマイコンがいて、0xA001 で番号を選び、0xA000 で値を書く。
 * 書き込みは CS の線を出す口（B3）を使う（FlashGBX の Mapper.py・LK_Device.py と同じ形）。
 * 読むための命令だけを使う。マイコンの RAM へ書く命令（0 番）は送らない。 */
static int t5w(uint32_t a, uint8_t v) { return gbx_sram_write(&S.io, a, v); }
static int t5_read_a000(uint8_t *v) {   /* 2 回続けて同じ値になるまで読む */
    uint8_t a, b;
    int r = gbx_ram_read(&S.io, 0, &a, 1);
    for (int n = 0; !r && n < 50; n++) {
        if ((r = gbx_ram_read(&S.io, 0, &b, 1))) break;
        if (a == b) { *v = a; return GBX_OK; }
        a = b;
    }
    return r ? r : GBX_E_BADREPLY;
}
static int t5_enable(void) {
    uint8_t v = 0;
    int r = t5_read_a000(&v);
    for (int lives = 0; !r && (v & 3) != 1; lives++) {
        if (lives > 20) return GBX_E_BADREPLY;
        if ((r = t5w(0xA001, 0x0A))) return r;
        r = t5_read_a000(&v);
    }
    return r;
}
static int t5_rom_bank(uint32_t b) {
    int r = t5w(0xA001, 0x00);
    if (!r) r = t5w(0xA000, (uint8_t)(b & 0x0F));
    if (!r) r = t5w(0xA001, 0x01);
    if (!r) r = t5w(0xA000, (uint8_t)((b >> 4) & 0x0F));
    return r;
}
static void t5_done(void) { gbx_set_var(&S.io, 1, GBX_VAR8_DMG_WRITE_CS, 0); gbx_set_var(&S.io, 1, GBX_VAR8_DMG_READ_CS, 0); }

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
        if (m == MBC_1 && banks == 64) {
            int isM = 0;
            if ((r = probe_mbc1m(hdr, &isM))) return fail(h, r, "カートを調べられません");
            if (isM) { m = MBC_1M; log1(h, "チビ：詰め合わせの MBC1（MBC1M）として読みます"); }
        }
    }
    uint32_t total = banks * 0x4000u;
    if (cap < total) { *size = total; return DUMPER_E_TOO_SMALL; }
    if (m == MBC_TAMA5) {
        int e = t5_enable();
        if (e) { t5_done(); return fail(h, e, "TAMA5 を開けません"); }
    }

    if (m == MBC_MMM01) {
        /* 電源を入れたあとの MMM01 は、メニュー（最後の 32KB）しか見えない。区画を決めてから読む */
        if (banks > 64) { log1(h, "チビ：1MB を超える MMM01 には、まだ対応していません"); return DUMPER_E_UNSUPPORTED; }
        log1(h, "チビ：MMM01 として読みます");
        int e = gbx_mbc_reset(&S.io);
        if (!e) e = wr(0x2000, 0x00);
        if (!e) e = wr(0x6000, 0x00);
        if (!e) e = wr(0x4000, 0x40);
        if (!e) e = wr(0x0000, 0x00);
        if (!e) e = wr(0x0000, 0x40);
        if (!e) e = wr(0x2100, 0x00);
        if (e) return fail(h, e, "MMM01 を読む準備ができません");
    }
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
        case MBC_1M:   /* 上の2ビットは1つ下の線に、下は4ビットだけつながっている */
            e = wr(0x6000, 1); if (!e) e = wr(0x2000, (uint8_t)b);
            if (!e) e = wr(0x4000, (uint8_t)(b >> 4));
            if ((b & 0x0F) == 0) from = 0x0000;
            break;
        case MBC_2: e = wr(0x2100, (uint8_t)(b & 0x0F)); break;
        case MBC_HUC1: case MBC_HUC3: case MBC_7: e = wr(0x2100, (uint8_t)b); break;
        case MBC_TAMA5: e = t5_rom_bank(b); break;
        case MBC_MMM01:
            /* 32 バンク（512KB）ごとに、リセットしてから区画の先頭を決め直す。
             * 一度決めると MMM01 は固定されるので、区画をまたぐときはリセットが要る */
            if ((b & 0x1F) == 0) {
                e = gbx_mbc_reset(&S.io);
                if (!e) e = wr(0x2000, (uint8_t)b);
                if (!e) e = wr(0x6000, 0x00);
                if (!e) e = wr(0x4000, 0x40);
                if (!e) e = wr(0x0000, 0x00);
                if (!e) e = wr(0x0000, 0x40);
                if (!e) e = wr(0x2100, 0x00);
                from = 0x0000;
            } else e = wr(0x2100, (uint8_t)(b & 0x1F));
            break;
        case MBC_3: e = wr(0x2000, (uint8_t)(b & 0x7F)); break;
        default:
            if (isGbm) e = wr(0x2000, (uint8_t)b);
            else { e = wr(0x3000, (uint8_t)(b >> 8)); if (!e) e = wr(0x2000, (uint8_t)b); }
            break;
        }
        if (e) return fail(h, e, "バンクを切り替えられません");
        if ((r = read_bank(h, from, buf + b * 0x4000u, b * 0x4000u, total))) return r;
    }
    if ((m == MBC_1 || m == MBC_1M) && !isGbm) { wr(0x4000, 0); wr(0x6000, 0); }
    if (m == MBC_MMM01) gbx_mbc_reset(&S.io);   /* メニューが見える初めの状態に戻す */
    if (m == MBC_MMM01) {
        /* 確かめ：読んだ最後の 32KB（メニュー）のヘッダーが、電源を入れたときに見えたヘッダーと同じか。
         * 違えば、区画の切り替えがうまくいっていない。形だけをログに出す（中身は出さない） */
        const uint8_t *menu = buf + total - 0x8000 + 0x100;
        int same = 1;
        for (uint32_t i = 0x34; i < 0x50; i++) if (menu[i] != hdr[i]) { same = 0; break; }
        uint32_t half = total / 2, dupHalf = 1;
        for (uint32_t i = 0; i < half; i++) if (buf[i] != buf[half + i]) { dupHalf = 0; break; }
        char d[200]; Str t; s_init(&t, d, sizeof d);
        s_s(&t, "チビ：MMM01 の確かめ：最後の 32KB のヘッダーが電源のときと"); s_s(&t, same ? "同じ" : "違う");
        s_s(&t, "、前半と後半が"); s_s(&t, dupHalf ? "同じ" : "違う");
        s_s(&t, "、ヘッダーの ROM の大きさの値 "); s_x2(&t, hdr[0x48]); s_s(&t, "/"); s_x2(&t, menu[0x48]);
        log1(h, d);
        uint32_t chunks = total / 0x80000u;
        for (uint32_t c = 0; c < chunks; c++) {   /* 512KB ずつ、先頭にヘッダーの形があるか */
            const uint8_t *g = buf + c * 0x80000u + 0x100;
            s_init(&t, d, sizeof d);
            s_s(&t, "チビ：区画 "); s_u(&t, c); s_s(&t, " の先頭：種類 "); s_x2(&t, g[0x47]); s_s(&t, "、大きさの値 "); s_x2(&t, g[0x48]);
            log1(h, d);
        }
        if (!same) {
            log1(h, "チビ：MMM01 の区画の切り替えがうまくいかなかったので、この ROM は渡しません");
            return DUMPER_E_DEVICE;
        }
    }
    if (m == MBC_TAMA5) t5_done();
    if (gbx_stat.retries) {
        char d[120]; Str t; s_init(&t, d, sizeof d);
        s_s(&t, "チビ：途中で "); s_u(&t, gbx_stat.retries); s_s(&t, " 回読み直しました（一度に読む量 ");
        s_u(&t, gbx_stat.chunkMax); s_s(&t, " バイト）");
        log1(h, d);
    }
    *size = total;
    return DUMPER_OK;
}

static uint32_t ram_size_of(uint8_t v) {
    switch (v) { case 2: return 0x2000; case 3: return 0x8000; case 4: return 0x20000; case 5: return 0x10000; default: return 0; }
}

static int starts(const uint8_t *a, const char *t) { while (*t) if (*a++ != (uint8_t)*t++) return 0; return 1; }

/* MBC7（傾きセンサーと EEPROM）。セーブは RAM ではなく EEPROM にある。
 * 大きさはヘッダーに書かれていないので、FlashGBX と同じくタイトルで決める（コロコロカービィは 256 バイト、ほかは 512 バイト）。
 * EEPROM には書かない。読むための命令（B5）だけを使う。 */
static int mbc7_save(const DumperHost *h, const uint8_t *hdr, uint8_t *buf, uint32_t cap, uint32_t *size) {
    uint32_t want = 512;
    if (starts(hdr + 0x34, "KORO2 KIRBY") || starts(hdr + 0x34, "KIRBY TNT")) want = 256;
    if (cap < want) { *size = want; return DUMPER_E_TOO_SMALL; }
    /* FlashGBX がセーブを読む前に送る準備を、同じ順でそろえる（L1 で FlashGBX は正しく読めた）。
     * 状態の値（16 ビットの 5 と 6）、MBC のリセット、モード、CS の設定、フラッシュの確かめ、RAM を開く。
     * 0x4000 への書き込みは MBC7 では RAM 側の選択なので、ROM にも EEPROM にも書かない。 */
    uint8_t id[2];
    int e = gbx_set_var(&S.io, 2, 0x05, 0x80);
    if (!e) e = gbx_set_var(&S.io, 2, 0x06, 0x80);
    if (!e) e = gbx_mbc_reset(&S.io);
    if (!e) e = gbx_mode_dmg_only(&S.io);
    if (!e) e = gbx_set_var(&S.io, 1, GBX_VAR8_DMG_WRITE_CS, 0);
    if (!e) e = gbx_set_var(&S.io, 1, GBX_VAR8_DMG_READ_CS, 0);
    if (!e) e = wr(0x2000, 0x00);
    if (!e) e = wr(0x4000, 0x90);
    if (!e) e = gbx_rom_read(&S.io, 0x4000, id, 2);
    if (!e) e = wr(0x4000, 0xF0);
    if (!e) e = wr(0x4000, 0xFF);
    if (!e) e = wr(0x2000, 0x01);
    if (!e) e = wr(0x4000, 0x00);
    if (!e) e = wr(0x0000, 0x0A);
    if (!e) e = wr(0x4000, 0x40);
    /* 2 回読んで、同じになるまで（最大 4 回）。合わないときは、まちがったセーブを渡さずに止める */
    static uint8_t prev[512];
    int same = 0;
    if (!e) e = gbx_mbc7_eeprom_read(&S.io, prev, want);
    for (int t = 0; !e && t < 3 && !same; t++) {
        e = gbx_mbc7_eeprom_read(&S.io, buf, want);
        if (e) break;
        same = 1;
        for (uint32_t i = 0; i < want; i++) if (buf[i] != prev[i]) { same = 0; break; }
        if (!same) for (uint32_t i = 0; i < want; i++) prev[i] = buf[i];
    }
    wr(0x0000, 0x00);
    wr(0x4000, 0x40);   /* FlashGBX の閉じ方と同じ */
    if (e) return fail(h, e, "MBC7 の EEPROM を読めません");
    if (!same) {
        log1(h, "チビ：MBC7 の EEPROM を読むたびに中身が変わります（読み取りが安定しません）。セーブは渡しません");
        log1(h, "チビ：GBxCart RW の電圧のスイッチが 5V になっているか、カートの端子がきれいかを確かめてください");
        return DUMPER_E_DEVICE;
    }
    if (h && h->progress) h->progress(h->user, want, want);
    *size = want;
    return DUMPER_OK;
}

/* TAMA5 のセーブ：マイコンの RAM 32 バイト。1 バイトずつ、上の 4 ビットと下の 4 ビットを読む（FlashGBX と同じ手順）。
 * 0xA000 へ書く値の 1〜3 ビット目は命令で、ここでは 1（読む）だけを使う。時計は読まない。 */
static int tama5_save(const DumperHost *h, uint8_t *buf, uint32_t cap, uint32_t *size) {
    if (cap < 32) { *size = 32; return DUMPER_E_TOO_SMALL; }
    int e = t5_enable();
    for (uint32_t i = 0; !e && i < 32; i++) {
        uint8_t hi = 0, lo = 0;
        e = t5w(0xA001, 0x06);
        if (!e) e = t5w(0xA000, (uint8_t)((i >> 4) | (1 << 1)));
        if (!e) e = t5w(0xA001, 0x07);
        if (!e) e = t5w(0xA000, (uint8_t)(i & 0x0F));
        if (!e) e = t5w(0xA001, 0x0D);
        if (!e) e = t5_read_a000(&hi);
        if (!e) e = t5w(0xA001, 0x0C);
        if (!e) e = t5_read_a000(&lo);
        buf[i] = (uint8_t)((hi & 0x0F) << 4 | (lo & 0x0F));
        if (!e && h && h->progress) h->progress(h->user, i + 1, 32);
    }
    t5_done();
    if (e) return fail(h, e, "TAMA5 のセーブを読めません");
    *size = 32;
    return DUMPER_OK;
}

static int c_dumpSave(DumperSession *s, const DumperHost *h, const DumperCart *cart,
                      uint8_t *buf, uint32_t cap, uint32_t *size) {
    uint8_t hdr[0x50];
    int isGbm, r;
    *size = 0;
    if (s != &S || !sOpen) return DUMPER_E_NO_DEVICE;
    if ((r = prepare(h, hdr, &isGbm))) return r;
    /* 本体が渡したヘッダーと、挿さっているカートが同じかを確かめる。
     * MMM01 は、電源のときに見えるのはメニューのヘッダーだが、吸い出した ROM の先頭は 1 つ目のゲーム。
     * なので 1 つ目の区画を見える形にして、そこのヘッダーと比べ、終わったらリセットでメニューに戻す */
    uint8_t cmp[0x50];
    for (uint32_t i = 0; i < 0x50; i++) cmp[i] = hdr[i];
    if (mbc_of(hdr[0x47]) == MBC_MMM01 && cart && cart->header && cart->headerSize >= 0x150) {
        int e = gbx_mbc_reset(&S.io);
        if (!e) e = wr(0x2000, 0x00);
        if (!e) e = wr(0x6000, 0x00);
        if (!e) e = wr(0x4000, 0x40);
        if (!e) e = wr(0x0000, 0x00);
        if (!e) e = wr(0x0000, 0x40);
        if (!e) e = gbx_rom_read(&S.io, 0x100, cmp, 0x50);
        int e2 = gbx_mbc_reset(&S.io);
        if (e || e2) return fail(h, e ? e : e2, "MMM01 の 1 つ目のゲームを確かめられません");
    }
    if (cart && cart->header && cart->headerSize >= 0x150) {
        for (uint32_t i = 0x34; i <= 0x4F; i++)
            if (cart->header[0x100 + i] != cmp[i]) {
                log1(h, "チビ：挿さっているカートが、読み込んでいるゲームと違います");
                return DUMPER_E_NO_CART;
            }
    }
    Mbc m = mbc_of(hdr[0x47]);
    /* GB メモリ：全体を見える形（prepare で済み）にすると MBC5 と同じに動く。セーブの RAM は 128KB（8KB × 16）。
     * 読むだけ。FlashGBX の G-MMC1 と同じ大きさと手順 */
    if (isGbm) m = MBC_5;
    if (m == MBC_7) return mbc7_save(h, hdr, buf, cap, size);
    if (m == MBC_TAMA5) {
        int t = tama5_save(h, buf, cap, size);
        if (t == DUMPER_OK) log1(h, "チビ：このカートの時計は、MusashiGB 0.9.0a 以降ならセーブといっしょに写ります。0.9.0 では写らず、遊び始めると時計は 0 から始まります");
        return t;
    }
    uint32_t want = (m == MBC_2) ? 0x200 : ram_size_of(hdr[0x49]);
    if (cart && cart->saveSize) want = cart->saveSize;
    if (isGbm) want = 0x20000;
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
    /* RAM を閉じる（失敗していても閉じに行く）。HuC-1 は 0x0E（赤外線の側）にする（FlashGBX と同じ） */
    wr(0x0000, m == MBC_HUC1 ? 0x0E : 0x00);
    if (m == MBC_1) wr(0x6000, 0);
    if (m == MBC_MMM01) gbx_mbc_reset(&S.io);   /* メニューが見える初めの状態に戻す */
    if (e == -100) return DUMPER_E_CANCELLED;
    if (e) return fail(h, e, "セーブを読めません");
    /* MBC2 の RAM は 4 ビット。上の 4 ビットは線がつながっていない（何が読めるか決まらない）ので 0 にする（FlashGBX と同じ） */
    if (m == MBC_2) for (uint32_t i = 0; i < want; i++) buf[i] &= 0x0F;
    if (m == MBC_HUC3) log1(h, "チビ：このカートの時計は、MusashiGB 0.9.0a 以降ならセーブといっしょに写ります。0.9.0 では写らず、遊び始めると時計は 0 から始まります");
    *size = want;
    return DUMPER_OK;
}

/* GB メモリの隠れた地図（256 バイト）を読む。読むだけ */
/* 地図を読む（準備は済んでいる前提）。*got = 0 は「読む形に切り替わったか分からない」
 * （ROM の頭と同じ中身しか読めなかった）。空のカートでは、消えた地図もこうなる */
static int gbm_read_map_raw(const DumperHost *h, uint8_t *buf, int *got) {
    uint8_t rom[0x100];
    *got = 0;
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
        if (!same) { *got = 1; return DUMPER_OK; }
    }
    return DUMPER_OK;
}

static int c_dumpMap(DumperSession *s, const DumperHost *h, const DumperCart *cart,
                     uint8_t *buf, uint32_t cap, uint32_t *size) {
    uint8_t hdr[0x50];
    int isGbm, got, r;
    (void)cart;
    *size = 0;
    if (s != &S || !sOpen) return DUMPER_E_NO_DEVICE;
    if (cap < 0x100) { *size = 0x100; return DUMPER_E_TOO_SMALL; }
    if ((r = prepare(h, hdr, &isGbm))) return r;
    if (!isGbm) { log1(h, "チビ：GB メモリカートリッジではないので、地図はありません"); return DUMPER_E_UNSUPPORTED; }
    if ((r = gbm_read_map_raw(h, buf, &got))) return r;
    if (!got) { log1(h, "チビ：地図を読む形に切り替わりませんでした（5 回試しました）"); return DUMPER_E_DEVICE; }
    log1(h, "チビ：GB メモリの地図を読みました");
    *size = 0x100;
    return DUMPER_OK;
}

/* ------------------------------------------------------------------ W1：空きブロックに書く */

#define GBM_FREE_START 0x60000u
#define GBM_SIZE       0x100000u
#define GBM_PAGE       128u
#define GBM_DIR_SLOT1  0x1C200u   /* 名前一覧の欄 1（欄 0 はメニュー自身なので書かない） */
#define GBM_DIR_SLOT   0x200u
#define GBM_DIR_END    0x1D000u   /* 欄 7 の終わり */

/* フラッシュの番地のバンクを選び、CPU から見た番地を返す（0x60000 以上なので 0x4000〜0x7FFF 側） */
static int gbm_select(uint32_t faddr, uint32_t *cpu) {
    *cpu = 0x4000u + (faddr & 0x3FFFu);
    return wr(0x2000, (uint8_t)(faddr >> 14));
}

/* 書く前の準備：WE ピン、/WP をはずす（FlashGBX の UnlockForWriting のうち、地図の保護に触る所は使わない） */
static int gbm_unlock_for_write(void) {
    int r = gbx_set_var(&S.io, 1, GBX_VAR8_FLASH_WE_PIN, 0x01);
    if (!r) r = gbx_set_var(&S.io, 1, GBX_VAR8_FLASH_PULSE_RESET, 0);
    if (!r) r = gbx_set_var(&S.io, 1, GBX_VAR8_FLASH_DOUBLE_DIE, 0);
    if (!r) r = gbx_set_var(&S.io, 1, GBX_VAR8_FLASH_CMDS_BANK1, 0);
    if (!r) r = wr(0x2100, 0x01);
    if (!r) r = gbm_open_window();
    if (!r) r = wr(0x0120, 0x0A);
    if (!r) r = wr(0x0125, 0x62);
    if (!r) r = wr(0x0126, 0x04);
    if (!r) r = wr(0x013F, 0xA5);
    if (!r) r = gbm_win(0x02, 0, 0);
    if (!r) r = wr(0x2100, 0x01);
    return r;
}

/* ブロック 0（メニューと名前一覧）にも書ける・消せるようにする準備（FlashGBX の UnlockForWriting まるごと：
 * 上の準備＋前の消去の中断（B0）＋保護を外す（60 → 40、状態の bit7 を待つ）。
 * これがないと、チップを消してもブロック 0 は消えず、書いても入らない（2026-12-19、実カートで止まった原因）。
 * カートのリセットで保護は戻るので、消す・書く直前に毎回やる */
static int gbm_unlock_full(void);

/* 128 バイトを1ページ書いて、終わるのを待つ（FlashGBX の WriteROM_GBMEMORY と同じ順） */
static int gbm_write_page_at(uint32_t cpu, uint8_t bank, const uint8_t *data, uint32_t waitMs);
static int gbm_write_page(uint32_t faddr, const uint8_t *data, uint32_t waitMs) {
    uint32_t cpu;
    int r = gbm_select(faddr, &cpu);
    return r ? r : gbm_write_page_at(cpu, (uint8_t)(faddr >> 14), data, waitMs);
}
static int gbm_write_page_at(uint32_t cpu, uint8_t bank, const uint8_t *data, uint32_t waitMs) {
    int r = gbx_set_var(&S.io, 2, GBX_VAR16_TRANSFER_SIZE, GBM_PAGE);
    if (!r) r = gbx_set_var(&S.io, 4, GBX_VAR32_ADDRESS, cpu);
    if (!r) r = gbm_open_window();
    if (!r) r = wr(0x2100, 0x01);
    if (!r) r = gbm_flash_cmd(0x5555, 0xAA);
    if (!r) r = gbm_flash_cmd(0x2AAA, 0x55);
    if (!r) r = gbm_flash_cmd(0x5555, 0xA0);
    if (!r) r = wr(0x2100, bank);
    if (!r) r = gbm_win(0x10, 0, 0);
    if (!r) r = gbm_win(0x08, 0, 0);
    if (!r) r = gbx_mmsa_write(&S.io, data, GBM_PAGE);
    if (r) return r;
    /* 状態を読む：bit7 が立てば終わり */
    if ((r = wr(cpu + GBM_PAGE - 1, 0xFF))) return r;
    uint64_t end = S.io.now(S.io.ctx) + waitMs;
    for (;;) {
        uint8_t sr;
        if ((r = gbx_rom_read(&S.io, cpu + GBM_PAGE - 1, &sr, 1))) return r;
        if (sr & 0x80) return GBX_OK;
        if (S.io.now(S.io.ctx) > end) return GBX_E_TIMEOUT;
        cdj_port_sleep_ms(1);
    }
}

static int all_ff(const uint8_t *b, uint32_t n) { for (uint32_t i = 0; i < n; i++) if (b[i] != 0xFF) return 0; return 1; }

static int c_writeFlash(DumperSession *s, const DumperHost *h, const DumperCart *cart,
                        uint32_t start, const uint8_t *data, uint32_t size, uint32_t *written) {
    uint8_t hdr[0x50], cur[GBM_PAGE];
    int isGbm, r;
    (void)cart;
    *written = 0;
    if (s != &S || !sOpen) return DUMPER_E_NO_DEVICE;
    /* 書いてよい所は二つだけ：空きブロック（W1）と、メニューの名前一覧の欄 1〜7（W3、512 バイトずつ）。
     * どちらも、書く先が全部 FF（または同じ中身）のときだけ書く（下で確かめる）。メニューの本体には書かない */
    int inFree = start >= GBM_FREE_START && start <= GBM_SIZE && size <= GBM_SIZE - start;
    int inDir = start >= GBM_DIR_SLOT1 && start % GBM_DIR_SLOT == 0 && size % GBM_DIR_SLOT == 0 &&
                start <= GBM_DIR_END && size <= GBM_DIR_END - start;
    if (!data || size == 0 || size % GBM_PAGE || start % GBM_PAGE || !(inFree || inDir)) {
        log1(h, "チビ：書く範囲が、空きブロック（0x60000〜0xFFFFF）とメニューの名前一覧の欄 1〜7（0x1C200〜0x1CFFF、512 バイト単位）の外です。何も書きません");
        return DUMPER_E_UNSUPPORTED;
    }
    if ((r = prepare(h, hdr, &isGbm))) return r;
    if (!isGbm) { log1(h, "チビ：GB メモリカートリッジではないので書きません"); return DUMPER_E_UNSUPPORTED; }

    /* 先に全部を読んで、FF 以外があれば何も書かない（消さない約束）。
     * もう同じ中身が入っているページと、書く中身が全部 FF のページは書かない（skip に印） */
    static uint8_t skip[(GBM_SIZE - GBM_FREE_START) / GBM_PAGE / 8];
    for (uint32_t i = 0; i < sizeof skip; i++) skip[i] = 0;
    for (uint32_t o = 0; o < size; o += GBM_PAGE) {
        uint32_t cpu, pg = o / GBM_PAGE;
        if ((r = gbm_select(start + o, &cpu)) || (r = gbx_rom_read(&S.io, cpu, cur, GBM_PAGE)))
            return fail(h, r, "書く前の確かめができません");
        int same = 1;
        for (uint32_t i = 0; i < GBM_PAGE; i++) if (cur[i] != data[o + i]) { same = 0; break; }
        if (same || all_ff(data + o, GBM_PAGE)) { skip[pg >> 3] |= (uint8_t)(1u << (pg & 7)); if (same) continue; }
        if (!all_ff(cur, GBM_PAGE)) {
            char b[128]; Str t; s_init(&t, b, sizeof b);
            s_s(&t, "チビ：書く場所が空いていません（0x"); s_x2(&t, (uint8_t)((start + o) >> 16));
            s_x2(&t, (uint8_t)((start + o) >> 8)); s_x2(&t, (uint8_t)(start + o)); s_s(&t, "）。何も書きません");
            log1(h, b);
            return DUMPER_E_UNSUPPORTED;
        }
    }

    /* 名前一覧の欄（ブロック 0）に書くときは、ブロック 0 の保護も外す */
    if ((r = start < 0x20000u ? gbm_unlock_full() : gbm_unlock_for_write())) return fail(h, r, "書く準備ができません");
    uint32_t done = 0;
    int stop = 0;
    for (uint32_t o = 0; o < size; o += GBM_PAGE) {
        if (h && h->cancelled && h->cancelled(h->user)) { stop = DUMPER_E_CANCELLED; break; }
        uint32_t pg = o / GBM_PAGE;
        if (!(skip[pg >> 3] & (1u << (pg & 7))) && (r = gbm_write_page(start + o, data + o, 1000))) { stop = fail(h, r, "書けません"); break; }
        done = o + GBM_PAGE;
        if (h && h->progress) h->progress(h->user, done, size);
    }
    /* 読み出しの状態に戻してから、書いた所を読み戻して確かめる */
    wr(0x4000 + 0x3FFF, 0xF0);
    if ((r = gbm_enable_full())) return fail(h, r, "読み出しの状態に戻せません");
    for (uint32_t o = 0; o < done; o += GBM_PAGE) {
        uint32_t cpu;
        if ((r = gbm_select(start + o, &cpu)) || (r = gbx_rom_read(&S.io, cpu, cur, GBM_PAGE))) return fail(h, r, "読み戻しができません");
        for (uint32_t i = 0; i < GBM_PAGE; i++)
            if (cur[i] != data[o + i]) {
                char b[128]; Str t; s_init(&t, b, sizeof b);
                s_s(&t, "チビ：読み戻しが合いません（0x"); s_x2(&t, (uint8_t)((start + o + i) >> 16));
                s_x2(&t, (uint8_t)((start + o + i) >> 8)); s_x2(&t, (uint8_t)(start + o + i)); s_s(&t, "）。ここで止めます");
                log1(h, b);
                *written = o;
                return DUMPER_E_DEVICE;
            }
    }
    *written = done;
    if (stop) return stop;
    log1(h, "チビ：書いて、読み戻しも合いました");
    return DUMPER_OK;
}

/* 地図に書く。erase=0 は消さずに書く（W2）、erase=1 は地図を消してから書く（rewriteAll）。
 * 手順は FlashGBX の UnlockForWriting（地図の保護を外す所）と EraseHiddenSector と同じ並び */
static int gbm_wait_ready(uint32_t lives, uint32_t stepMs) {
    for (uint32_t i = 0;; i++) {   /* 状態：bit7 が立てば終わり */
        uint8_t sr;
        int r = gbx_rom_read(&S.io, 0, &sr, 1);
        if (r) return r;
        if (sr & 0x80) return GBX_OK;
        if (i >= lives) return GBX_E_TIMEOUT;
        cdj_port_sleep_ms(stepMs);
    }
}
static int gbm_map_cmd(uint8_t last) {
    int r = gbm_flash_cmd(0x5555, 0xAA);
    if (!r) r = gbm_flash_cmd(0x2AAA, 0x55);
    if (!r) r = gbm_flash_cmd(0x5555, 0x60);
    if (!r) r = gbm_flash_cmd(0x5555, 0xAA);
    if (!r) r = gbm_flash_cmd(0x2AAA, 0x55);
    if (!r) r = gbm_flash_cmd(last == 0x40 ? 0x0000 : 0x5555, last);
    return r;
}
static int gbm_unlock_full(void) {
    int r = gbm_unlock_for_write();
    if (!r) r = gbm_flash_cmd(0x0000, 0xB0);
    if (!r) r = gbm_map_cmd(0x40);
    if (!r) r = gbm_wait_ready(20, 100);
    return r;
}

static int gbm_map_program(const DumperHost *h, const uint8_t *data, int erase) {
    /* 書く準備（W1 と同じ）＋前の消去の中断＋地図の保護を外す */
    int r = gbm_unlock_full();
    if (r) { gbm_enable_full(); return fail(h, r, "地図の保護を外せません"); }
    if (erase) {   /* 地図を消す（60 → 04） */
        r = gbm_map_cmd(0x04);
        if (!r) r = gbm_wait_ready(20, 500);
        if (r) { gbm_enable_full(); return fail(h, r, "地図を消せません"); }
    }
    /* 地図に書く形にする（60 → E0） */
    r = gbm_map_cmd(0xE0);
    if (!r) r = wr(0x2100, 0x01);
    if (!r) r = gbm_write_page_at(0x0000, 0x01, data, 2000);
    if (!r) r = gbm_win(0x10, 0, 0);
    if (!r) r = gbm_win(0x08, 0, 0);
    int e2 = gbm_enable_full();
    if (r || e2) return fail(h, r ? r : e2, "地図に書けません");
    return GBX_OK;
}

/* ------------------------------------------------------------------ W2：地図の空き項目に書く */

/* 地図（隠れた場所）を、消さずに書く。data は 128 バイトの地図まるごと。
 * 今の地図から「ビットを落とすだけ」で作れる形のときだけ書く（FF の項目を埋める・同じ所はそのまま）。
 * 手順は FlashGBX の UnlockForWriting の地図の保護を外す所と、EraseHiddenSector の後半（地図に書く形にする所）・
 * WriteROM_GBMEMORY(0, 地図, バンク 1) と同じ。消す命令（04）だけは送らない */
static int c_writeMap(DumperSession *s, const DumperHost *h, const DumperCart *cart,
                      const uint8_t *data, uint32_t size, uint32_t *written) {
    static uint8_t cur[0x100];
    uint8_t hdr[0x50];
    uint32_t n = 0;
    int isGbm, r;
    *written = 0;
    if (s != &S || !sOpen) return DUMPER_E_NO_DEVICE;
    if (!data || size != GBM_PAGE) { log1(h, "チビ：地図は 128 バイトまるごとで渡してください。何も書きません"); return DUMPER_E_UNSUPPORTED; }
    if ((r = prepare(h, hdr, &isGbm))) return r;
    if (!isGbm) { log1(h, "チビ：GB メモリカートリッジではないので書きません"); return DUMPER_E_UNSUPPORTED; }
    if ((r = c_dumpMap(s, h, cart, cur, sizeof cur, &n)) != DUMPER_OK) return r;
    int same = 1;
    for (uint32_t i = 0; i < GBM_PAGE; i++) {
        if (cur[i] != data[i]) same = 0;
        if ((cur[i] & data[i]) != data[i]) {
            log1(h, "チビ：今の地図から、消さずには作れない形です（ビットを立てる所があります）。何も書きません");
            return DUMPER_E_UNSUPPORTED;
        }
    }
    if (same) { log1(h, "チビ：地図はもう同じ中身なので、書きません"); *written = GBM_PAGE; return DUMPER_OK; }

    if ((r = gbm_map_program(h, data, 0))) return r;
    /* 読み戻して確かめる */
    if ((r = c_dumpMap(s, h, cart, cur, sizeof cur, &n)) != DUMPER_OK) return r;
    for (uint32_t i = 0; i < GBM_PAGE; i++)
        if (cur[i] != data[i]) { log1(h, "チビ：地図の読み戻しが合いません。ここで止めます"); return DUMPER_E_DEVICE; }
    *written = GBM_PAGE;
    log1(h, "チビ：地図に書いて、読み戻しも合いました");
    return DUMPER_OK;
}

/* ------------------------------------------------------------------ まるごと消して書き直す */

/* 1 バンク（16KB）を読む。0 番は 0x0000 側、ほかは 0x2000 で選んで 0x4000 側 */
static int gbm_read_bank(uint32_t b, uint8_t *dst) {
    int r = 0;
    if (b) r = wr(0x2000, (uint8_t)b);
    return r ? r : gbx_rom_read(&S.io, b ? 0x4000u : 0x0000u, dst, 0x4000);
}

/* チップを消す（FlashGBX の GB メモリの ChipErase と同じ並び：80 → 10、0 番地の状態を待つ、
 * F0 で読み出しに戻す、窓 04 で全体を見えるようにする） */
static int gbm_chip_erase(const DumperHost *h) {
    int r = gbm_unlock_full();          /* ブロック 0 の保護も外す（外さないとブロック 0 だけ残る） */
    if (!r) r = wr(0x2100, 0x01);
    if (!r) r = gbm_flash_cmd(0x5555, 0xAA);
    if (!r) r = gbm_flash_cmd(0x2AAA, 0x55);
    if (!r) r = gbm_flash_cmd(0x5555, 0x80);
    if (!r) r = gbm_flash_cmd(0x5555, 0xAA);
    if (!r) r = gbm_flash_cmd(0x2AAA, 0x55);
    if (!r) r = gbm_flash_cmd(0x5555, 0x10);
    if (!r) r = gbm_wait_ready(60, 500);   /* 30 秒まで（FlashGBX は 5 秒） */
    if (!r) r = gbm_flash_cmd(0x4080, 0xF0);
    if (!r) r = gbm_win(0x04, 0, 0);
    int e2 = gbm_enable_full();
    if (r || e2) return fail(h, r ? r : e2, "チップを消せません");
    return GBX_OK;
}

/* 書き直し・戻すための準備。ヘッダーがまるごと FF（消えたカート）でも、
 * フラッシュの ID が GB メモリなら受ける（途中で失敗したカートを控えから戻すため）。*blank に 1 */
static int prepare_rewrite(const DumperHost *h, uint8_t *hdr, int *isGbm, int *blank) {
    int r = gbx_mode_dmg(&S.io);
    if (r) return fail(h, r, "ゲームボーイのモードにできません");
    if ((r = gbx_rom_read(&S.io, 0x100, hdr, 0x50))) return fail(h, r, "ヘッダーを読めません");
    *blank = all_ff(hdr, 0x50);
    if (!*blank) return prepare(h, hdr, isGbm);
    if ((r = probe_gbmem(isGbm))) return fail(h, r, "カートを調べられません");
    if ((r = gbx_mbc_reset(&S.io))) return fail(h, r, "カートをリセットできません");
    if (*isGbm && (r = gbm_enable_full())) return fail(h, r, "GB メモリを読む準備ができません");
    log1(h, *isGbm ? "チビ：中身が空の GB メモリカートリッジです" : "チビ：ヘッダーが読めません（空のカートか、差し込みが浅いかもしれません）");
    return DUMPER_OK;
}

static int c_rewriteAll(DumperSession *s, const DumperHost *h, const DumperCart *cart,
                        const uint8_t *flash, uint32_t flashSize,
                        const uint8_t *map, uint32_t mapSize, uint32_t *written) {
    static uint8_t cur[0x4000];
    uint8_t hdr[0x50];
    uint32_t n = 0;
    int isGbm, r;
    *written = 0;
    if (s != &S || !sOpen) return DUMPER_E_NO_DEVICE;
    if (!flash || flashSize != GBM_SIZE || !map || mapSize != GBM_PAGE) {
        log1(h, "チビ：書き直しは、フラッシュ 1MB と地図 128 バイトのまるごとで渡してください。何も消しません");
        return DUMPER_E_UNSUPPORTED;
    }
    if (!header_ok(flash + 0x100)) {
        log1(h, "チビ：書く中身のメニューのヘッダーが正しくありません。何も消しません");
        return DUMPER_E_UNSUPPORTED;
    }
    int blank = 0, got = 0;
    if ((r = prepare_rewrite(h, hdr, &isGbm, &blank))) return r;
    if (!isGbm) { log1(h, "チビ：GB メモリカートリッジではないので消しません"); return DUMPER_E_UNSUPPORTED; }

    /* 消す前の確かめ：メニューの頭（ロゴ）と、地図の後ろ（カートの番号など）が今のカートと同じこと。
     * 途中で失敗して消えているところ（全部 FF）は、比べずに受ける（控えから戻すため） */
    if (!blank) {
        if ((r = gbm_read_bank(0, cur))) return fail(h, r, "消す前の確かめができません");
        for (uint32_t i = 0x0104; i < 0x0134; i++)
            if (cur[i] != flash[i]) { log1(h, "チビ：書く中身のメニューの頭が、今のカートと違います。何も消しません"); return DUMPER_E_UNSUPPORTED; }
    }
    if ((r = gbm_read_map_raw(h, cur, &got))) return r;
    if (!got && !blank) { log1(h, "チビ：地図を読む形に切り替わりませんでした。何も消しません"); return DUMPER_E_DEVICE; }
    if (got && !all_ff(cur + 0x6E, GBM_PAGE - 0x6E))
        for (uint32_t i = 0x6E; i < GBM_PAGE; i++)
            if (cur[i] != map[i]) { log1(h, "チビ：地図の後ろ（0x6E〜0x7F）が今のカートと違います。何も消しません"); return DUMPER_E_UNSUPPORTED; }
    if (h && h->cancelled && h->cancelled(h->user)) return DUMPER_E_CANCELLED;

    log1(h, "チビ：これからカートをまるごと消して書き直します。チビはいっぱい頑張るので、数分かかります。途中でケーブルを抜かないでください");
    const uint32_t total = GBM_SIZE * 3;   /* 空の確かめ・書く・読み戻し */
    if ((r = gbm_chip_erase(h))) return r;
    log1(h, "チビ：消しました。全部空になったか確かめます");
    for (uint32_t b = 0; b < GBM_SIZE / 0x4000; b++) {
        if ((r = gbm_read_bank(b, cur))) return fail(h, r, "消したあとの確かめができません");
        if (!all_ff(cur, 0x4000)) {   /* どこで止まったかを出す（ブロックと番地） */
            uint32_t i = 0; while (cur[i] == 0xFF) i++;
            uint32_t a = b * 0x4000 + i;
            char m[256]; Str t; s_init(&t, m, sizeof m);
            s_s(&t, "チビ：消したはずの所に FF でない所があります（ブロック "); s_u(&t, a / 0x20000);
            s_s(&t, "、0x"); s_x2(&t, (uint8_t)(a >> 16)); s_x2(&t, (uint8_t)(a >> 8)); s_x2(&t, (uint8_t)a);
            s_s(&t, "）。ここで止めます。書き込みはまだしていません");
            log1(h, m);
            return DUMPER_E_DEVICE;
        }
        if (h && h->progress) h->progress(h->user, (b + 1) * 0x4000, total);
    }
    log1(h, "チビ：書いています");
    if ((r = gbm_unlock_full())) return fail(h, r, "書く準備ができません");
    for (uint32_t o = 0; o < GBM_SIZE; o += GBM_PAGE) {
        if (!all_ff(flash + o, GBM_PAGE)) {
            uint32_t bank = o >> 14, cpu = bank ? 0x4000u + (o & 0x3FFFu) : o;
            if (bank && (r = wr(0x2000, (uint8_t)bank))) return fail(h, r, "書けません");
            if ((r = gbm_write_page_at(cpu, (uint8_t)bank, flash + o, 1000))) {
                wr(0x4000 + 0x3FFF, 0xF0); gbm_enable_full();
                return fail(h, r, "書けません");
            }
        }
        if (h && h->progress && (o & 0x3FFF) == 0x3F80) h->progress(h->user, GBM_SIZE + o + GBM_PAGE, total);
    }
    wr(0x4000 + 0x3FFF, 0xF0);
    if ((r = gbm_enable_full())) return fail(h, r, "読み出しの状態に戻せません");
    log1(h, "チビ：地図を書き直しています");
    if ((r = gbm_map_program(h, map, 1))) return r;

    log1(h, "チビ：読み戻して確かめています");
    for (uint32_t b = 0; b < GBM_SIZE / 0x4000; b++) {
        if ((r = gbm_read_bank(b, cur))) return fail(h, r, "読み戻しができません");
        for (uint32_t i = 0; i < 0x4000; i++)
            if (cur[i] != flash[b * 0x4000 + i]) {
                uint32_t a = b * 0x4000 + i;
                char m[128]; Str t; s_init(&t, m, sizeof m);
                s_s(&t, "チビ：読み戻しが合いません（0x"); s_x2(&t, (uint8_t)(a >> 16));
                s_x2(&t, (uint8_t)(a >> 8)); s_x2(&t, (uint8_t)a); s_s(&t, "）。ここで止めます");
                log1(h, m);
                return DUMPER_E_DEVICE;
            }
        if (h && h->progress) h->progress(h->user, GBM_SIZE * 2 + (b + 1) * 0x4000, total);
    }
    if ((r = c_dumpMap(s, h, cart, cur, 0x100, &n)) != DUMPER_OK) return r;
    for (uint32_t i = 0; i < GBM_PAGE; i++)
        if (cur[i] != map[i]) { log1(h, "チビ：地図の読み戻しが合いません。ここで止めます"); return DUMPER_E_DEVICE; }
    *written = GBM_SIZE;
    log1(h, "チビ：まるごと書き直して、読み戻しも合いました");
    return DUMPER_OK;
}

/* ------------------------------------------------------------------ 時計（読むだけ） */
/* 返す形は本体の dumpClock の形で、ムサシダンパー（MusashiRipper）と同じ：
 *   MBC3（0x0F・0x10）：秒・分・時・日の下位・日の上位＋制御の 5 バイト（未使用のビットを消すのは本体）
 *   HuC-3（0xFE）：時計のメモリ 256 ニブル（1 バイトに 1 ニブル、場所 0 から）。$00〜$05 は吸い出した瞬間の時刻
 *   TAMA5（0xFD）：時計（TC8521）の 4 ページ × 16 レジスタ（64 バイト）＋ 動いているかの印と端数の 8 バイト（0 = 動いている）
 * 本体（MusashiGB 0.9.0a）がセーブのあとで頼み、.sav の後ろに付ける。0.9.0 が頼むのは MBC3 だけ。
 * どれも時刻を変える命令は送らない。 */

#define CLOCK_E_NOTREADY (-50)   /* 時計のマイコンが用意できない（GBxCart RW は答えている） */
#define CLOCK_WAIT_MS 300u   /* 時計のマイコンの用意を待つ長さ（ムサシダンパーのファームウェアと同じ 300 ms） */

/* MBC3：RAM を開く（0x0000 に 0x0A）→ 0x6000 に 0 → 1 で今の時刻を写し取る（ラッチ）
 * → 0x4000 に 0x08〜0x0C を書いて 1 つずつ選び、0xA000 を読む → 0x6000 を 0 に戻し、RAM を閉じる。
 * ラッチは写し取るだけで、時計は動いたまま */
static int mbc3_clock(uint8_t *out) {
    uint8_t blk[64];   /* 選んだ数は 0xA000〜0xBFFF のどこを読んでも同じ。いつもの読む量で読み、頭の 1 バイトを使う */
    int e = wr(0x0000, 0x0A);
    if (!e) e = wr(0x6000, 0x00);
    if (!e) e = wr(0x6000, 0x01);
    for (uint32_t i = 0; !e && i < 5; i++) {
        e = wr(0x4000, (uint8_t)(0x08 + i));
        if (!e) e = gbx_ram_read(&S.io, 0, blk, sizeof blk);
        if (!e) out[i] = blk[0];
    }
    /* 次の 0 → 1 に備えて 0 に戻し（ゲームと同じ）、0 番のバンクに戻して RAM を閉じる（失敗していても閉じに行く） */
    wr(0x6000, 0x00);
    wr(0x4000, 0x00);
    wr(0x0000, 0x00);
    return e;
}

/* HuC-3：MBC の 0x0000 で A000〜BFFF のつなぎ先を選ぶ（0x0B = 命令、0x0C = 答え、0x0D = 合図）。
 * 手順は MusashiRipper のファームウェア（read_rtc_huc3）と同じ。A000 への書き込みは FlashGBX と同じく MBC の書き込みで送る。
 *   用意：0x0000 ← 0x0D、A000 の bit0 が 1 になるまで待つ
 *   命令：0x0000 ← 0x0B、A000 ← 命令 → 0x0000 ← 0x0D、A000 ← 0xFE（ここで動く）→ 0x0000 ← 0x00
 *   答え：用意 → 0x0000 ← 0x0C、A000 の下 4 ビット → 0x0000 ← 0x00
 * 使う命令は 0x60（今の時刻を $00〜$05 に写す。ゲームも読むたびにする）、0x5n・0x4n（場所）、0x10（読んで場所を 1 進める）だけ。
 * 時刻を変える命令（0x3n・0x61）、音、赤外線は使わない */
static int h3_ready(void) {
    uint8_t v = 0;
    int e = wr(0x0000, 0x0D);
    uint64_t end = S.io.now(S.io.ctx) + CLOCK_WAIT_MS;
    while (!e) {
        if ((e = gbx_ram_read(&S.io, 0, &v, 1))) break;
        if (v & 1) return GBX_OK;
        if (S.io.now(S.io.ctx) > end) { e = CLOCK_E_NOTREADY; break; }
    }
    wr(0x0000, 0x00);
    return e;
}
static int h3_cmd(uint8_t c) {
    int e = h3_ready();
    if (!e) e = wr(0x0000, 0x0B);
    if (!e) e = wr(0xA000, c);
    if (!e) e = wr(0x0000, 0x0D);
    if (!e) e = wr(0xA000, 0xFE);
    if (!e) e = wr(0x0000, 0x00);
    return e;
}
static int h3_answer(uint8_t *v) {
    int e = h3_ready();
    if (!e) e = wr(0x0000, 0x0C);
    if (!e) e = gbx_ram_read(&S.io, 0, v, 1);
    if (!e) *v &= 0x0F;
    wr(0x0000, 0x00);
    return e;
}
static int huc3_clock(const DumperHost *h, uint8_t *out) {
    int e = h3_cmd(0x60);
    if (!e) e = h3_cmd(0x50);   /* 場所 0 から */
    if (!e) e = h3_cmd(0x40);
    for (uint32_t i = 0; !e && i < 256; i++) {
        if (h && h->cancelled && h->cancelled(h->user)) { e = -100; break; }
        e = h3_cmd(0x10);
        if (!e) e = h3_answer(&out[i]);
        if (!e && h && h->progress && (i & 15) == 15) h->progress(h->user, i + 1, 256);
    }
    wr(0x0000, 0x00);   /* A000〜BFFF は「RAM を読むだけ」に戻す */
    return e;
}

/* TAMA5：手順は MusashiRipper のファームウェア（read_rtc_tama5）と同じ。セーブと同じく 0xA001 で番号を選び、0xA000 に値を書く。
 *   用意：0xA001 ← 0x0A、A000 を読んで (値 & 3) == 1 になるまで待つ
 *   時計を読む：用意 → 4 ← レジスタ番号、6 ← 8（時計のページ）、7 ← ページ × 2 + 1（奇数 = 読む。ここで動く）→ 用意 → 0x0C を読む
 * レジスタ 13〜15（モード・テスト・リセット）はゲームも読まないので触らず 0。時計へ書く命令（7 ← 偶数）は送らない */
static int t5_ready(void) {
    uint8_t v = 0;
    uint64_t end = S.io.now(S.io.ctx) + CLOCK_WAIT_MS;
    int e = t5w(0xA001, 0x0A);
    while (!e) {
        if ((e = t5_read_a000(&v))) break;
        if ((v & 3) == 1) return GBX_OK;
        if (S.io.now(S.io.ctx) > end) return CLOCK_E_NOTREADY;
    }
    return e;
}
static int t5_set(uint8_t reg, uint8_t v) { int e = t5w(0xA001, reg); return e ? e : t5w(0xA000, v); }
static int tama5_clock(const DumperHost *h, uint8_t *out) {
    int e = 0;
    for (uint32_t i = 0; !e && i < 64; i++) {
        uint8_t page = (uint8_t)(i >> 4), reg = (uint8_t)(i & 15), v = 0;
        if (h && h->cancelled && h->cancelled(h->user)) { e = -100; break; }
        if (reg >= 13) { out[i] = 0; continue; }
        e = t5_ready();
        if (!e) e = t5_set(0x04, reg);
        if (!e) e = t5_set(0x06, 0x08);
        if (!e) e = t5_set(0x07, (uint8_t)(page * 2 + 1));
        if (!e) e = t5_ready();
        if (!e) e = t5w(0xA001, 0x0C);
        if (!e) e = t5_read_a000(&v);
        out[i] = (uint8_t)(v & 0x0F);
    }
    for (uint32_t i = 64; i < 72; i++) out[i] = 0;   /* 動いている（0）。1 秒未満の端数は分からないので 0 */
    t5_done();
    return e;
}

static int c_dumpClock(DumperSession *s, const DumperHost *h, const DumperCart *cart,
                       uint8_t *buf, uint32_t cap, uint32_t *size) {
    uint8_t hdr[0x50];
    int isGbm, r;
    if (!size || !buf) return DUMPER_E_DEVICE;
    *size = 0;
    if (s != &S || !sOpen) return DUMPER_E_NO_DEVICE;
    if ((r = prepare(h, hdr, &isGbm))) return r;
    if (cart && cart->header && cart->headerSize >= 0x150) {
        for (uint32_t i = 0x34; i <= 0x4F; i++)
            if (cart->header[0x100 + i] != hdr[i]) {
                log1(h, "チビ：挿さっているカートが、読み込んでいるゲームと違います");
                return DUMPER_E_NO_CART;
            }
    }
    uint8_t t = hdr[0x47];
    uint32_t n = (t == 0x0F || t == 0x10) ? 5 : t == 0xFE ? 256 : t == 0xFD ? 72 : 0;
    if (isGbm || n == 0) {
        log1(h, "チビ：このカートには、読める時計がありません");
        return DUMPER_E_UNSUPPORTED;
    }
    if (cap < n) { *size = n; return DUMPER_E_TOO_SMALL; }
    static uint8_t v[256];
    int e = n == 5 ? mbc3_clock(v) : n == 256 ? huc3_clock(h, v) : tama5_clock(h, v);
    if (e == -100) return DUMPER_E_CANCELLED;
    if (e == CLOCK_E_NOTREADY) {
        log1(h, "チビ：時計が答えません。セーブは吸い出せています。カートを抜き差ししてから、もう一度試してください");
        return DUMPER_E_DEVICE;
    }
    if (e) return fail(h, e, "時計を読めません");
    for (uint32_t i = 0; i < n; i++) buf[i] = v[i];
    *size = n;
    return DUMPER_OK;
}

/* ------------------------------------------------------------------ 口 */

static const DumperInfo kInfo = {
    DUMPER_API_VERSION, sizeof(DumperInfo),
    "チビ（GBxCart RW v1.3）", "0.8.3",
    DUMPER_CAP_ROM | DUMPER_CAP_SAVE | DUMPER_CAP_PORT | DUMPER_CAP_MAP | DUMPER_CAP_FLASH | DUMPER_CAP_MAPW |
    DUMPER_CAP_REWRITE | DUMPER_CAP_CLOCK,
    "gb,gbc",
};

static const DumperApi kApi = {
    DUMPER_API_VERSION, sizeof(DumperApi),
    c_open, c_close, c_dumpRom, c_dumpSave,
    c_dumpClock,   /* MBC3・HuC-3・TAMA5 の時計（読むだけ） */
    0,   /* restoreSave：まだ（段階2の最後に別に確かめる） */
    c_writeFlash,   /* W1：空きブロックに書く（消さない） */
    c_dumpMap,
    c_writeMap,
    c_rewriteAll,   /* まるごと消して書き直す（控えと確認画面は本体） */
};

DUMPER_EXPORT uint32_t dumper_api_version(void) { return DUMPER_API_VERSION; }
DUMPER_EXPORT const DumperInfo *dumper_info(void) { return &kInfo; }
DUMPER_EXPORT const DumperApi *dumper_api(void) { return &kApi; }
