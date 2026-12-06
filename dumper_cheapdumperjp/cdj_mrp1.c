/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
 * etc_Plug-in: MusashiGB の公式プラグイン集 / official plugins for MusashiGB */
/* cdj_mrp1.c — MusashiRipper（MRP1）のファームウェアで、ROM・セーブ・時計を扱う。
 * 失敗のときは、詳しい文を h->log で 1 行送ってから負の値（DUMPER_E_*）を返す。 */
#include "cdj_mrp1.h"
#include "cdj_proto.h"   /* CdjStr（libc なしの文字列） */

static void hlog(const DumperHost *h, const char *m) { if (h && h->log) h->log(h->user, m); }

static void hk_progress(void *u, uint32_t d, uint32_t t) { const DumperHost *h = u; if (h && h->progress) h->progress(h->user, d, t); }
static int  hk_cancelled(void *u) { const DumperHost *h = u; return h && h->cancelled && h->cancelled(h->user); }
static Mrp1Hooks hooks(const DumperHost *h) { Mrp1Hooks k = { (void *)h, hk_progress, hk_cancelled }; return k; }

/* 結果コードを DUMPER_E_* にして、文を送る */
/* 答えが来ない・おかしいときに、受け取って残っているバイトを 1 行で残す（実機で原因を探すため） */
static void diag(const Mrp1Client *c, const DumperHost *h) {
    static const char hx[] = "0123456789ABCDEF";
    char m[400]; CdjStr b; cdj_str_init(&b, m, sizeof m);
    cdj_str_s(&b, "通信の記録：seq "); cdj_str_u(&b, c->seq);
    cdj_str_s(&b, "、送り直し "); cdj_str_u(&b, c->resends);
    cdj_str_s(&b, " 回、受け取って残っているバイト "); cdj_str_u(&b, c->rxLen);
    uint32_t n = c->rxLen < 40 ? c->rxLen : 40;
    if (n) cdj_str_s(&b, "（先頭：");
    for (uint32_t i = 0; i < n; i++) {
        char t[4] = { hx[c->rx[i] >> 4], hx[c->rx[i] & 15], (char)(i + 1 < n ? ' ' : 0), 0 };
        cdj_str_s(&b, t);
    }
    if (n) cdj_str_s(&b, "）");
    hlog(h, m);
}

static int fail(const Mrp1Client *c, const DumperHost *h, int st, const char *what) {
    char m[400]; CdjStr b; cdj_str_init(&b, m, sizeof m);
    cdj_str_s(&b, what); cdj_str_s(&b, "："); cdj_str_s(&b, mrp1c_status_text(st));
    hlog(h, m);
    if (st == MRP1C_E_TIMEOUT || st == MRP1C_E_PROTOCOL) diag(c, h);
    switch (st) {
    case MRP1_E_NO_CART:     return DUMPER_E_NO_CART;
    case MRP1_E_UNSUPPORTED: return DUMPER_E_UNSUPPORTED;
    case MRP1C_E_TIMEOUT:    return DUMPER_E_TIMEOUT;
    case MRP1C_E_CANCELLED:  return DUMPER_E_CANCELLED;
    default:                 return DUMPER_E_DEVICE;
    }
}

/* GB を選んで、カートの情報を読む */
static int prepare(Mrp1Client *c, const DumperHost *h, Mrp1GbInfo *gi) {
    int st = mrp1c_select(c, MRP1_SYS_GB);
    if (st != MRP1_OK) return fail(c, h, st, "ゲームボーイを選べませんでした");
    st = mrp1c_gb_info(c, gi);
    if (st != MRP1_OK) return fail(c, h, st, "カートの情報を読めませんでした");
    if (gi->mapper == MRP1_GB_UNSUPPORTED) {
        char m[200]; CdjStr b; cdj_str_init(&b, m, sizeof m);
        cdj_str_s(&b, "このカートの基板（カートの種類 0x");
        static const char hx[] = "0123456789ABCDEF";
        char t[3] = { hx[gi->header[0x47] >> 4], hx[gi->header[0x47] & 15], 0 };
        cdj_str_s(&b, t); cdj_str_s(&b, "）には、MusashiRipper はまだ対応していません");
        hlog(h, m);
        return DUMPER_E_UNSUPPORTED;
    }
    return 0;
}

static int too_small(const DumperHost *h, uint32_t cap, uint32_t need, uint32_t *size) {
    char m[200]; CdjStr b; cdj_str_init(&b, m, sizeof m);
    cdj_str_s(&b, "受け取る場所が足りません（"); cdj_str_u(&b, cap); cdj_str_s(&b, " バイト、");
    cdj_str_u(&b, need); cdj_str_s(&b, " バイト必要）");
    hlog(h, m);
    *size = need;
    return DUMPER_E_TOO_SMALL;
}

int mr_dump_rom(Mrp1Client *c, const DumperHost *h, uint8_t *buf, uint32_t cap, uint32_t *size) {
    *size = 0;
    Mrp1GbInfo gi;
    int rc = prepare(c, h, &gi); if (rc) return rc;
    if (gi.romSize > cap) return too_small(h, cap, gi.romSize, size);
    Mrp1Hooks k = hooks(h);
    int st = mrp1c_read(c, MRP1_SPACE_ROM, 0, gi.romSize, buf, &k);
    if (st != MRP1_OK) { if (st > 0 || st == MRP1C_E_CANCELLED) mrp1c_abort(c); return fail(c, h, st, "ROM を吸い出せませんでした"); }
    *size = gi.romSize;
    return 0;
}

int mr_dump_save(Mrp1Client *c, const DumperHost *h, uint8_t *buf, uint32_t cap, uint32_t *size) {
    *size = 0;
    Mrp1GbInfo gi;
    int rc = prepare(c, h, &gi); if (rc) return rc;
    if (gi.saveSize == 0) { hlog(h, "このカートにはセーブがありません"); return DUMPER_E_NO_SAVE; }
    if (gi.saveSize > cap) return too_small(h, cap, gi.saveSize, size);
    Mrp1Hooks k = hooks(h);
    int st = mrp1c_read(c, MRP1_SPACE_SAVE, 0, gi.saveSize, buf, &k);
    if (st != MRP1_OK) { if (st > 0 || st == MRP1C_E_CANCELLED) mrp1c_abort(c); return fail(c, h, st, "セーブを吸い出せませんでした"); }
    *size = gi.saveSize;   /* 本当の大きさ（MBC7 など、ヘッダーと違うことがある） */
    return 0;
}

int mr_dump_clock(Mrp1Client *c, const DumperHost *h, uint8_t *buf, uint32_t cap, uint32_t *size) {
    *size = 0;
    Mrp1GbInfo gi;
    int rc = prepare(c, h, &gi); if (rc) return rc;
    if (!(gi.flags & MRP1_GBF_RTC)) { hlog(h, "このカートには時計がありません"); return DUMPER_E_UNSUPPORTED; }
    if (cap < 5) return too_small(h, cap, 5, size);
    int st = mrp1c_read(c, MRP1_SPACE_RTC, 0, 5, buf, 0);
    if (st != MRP1_OK) return fail(c, h, st, "時計を吸い出せませんでした");
    *size = 5;
    return 0;
}

int mr_restore(Mrp1Client *c, const DumperHost *h, const uint8_t *data, uint32_t size, uint32_t *written) {
    *written = 0;
    if (!data || size == 0) { hlog(h, "書き戻すセーブデータが空です"); return DUMPER_E_DEVICE; }
    Mrp1GbInfo gi;
    int rc = prepare(c, h, &gi); if (rc) return rc;
    if (gi.saveSize == 0) { hlog(h, "このカートにはセーブがありません"); return DUMPER_E_NO_SAVE; }
    uint32_t n = size;
    if (size != gi.saveSize) {
        /* 時計つき .sav（後ろに 48 バイト）や、MBC7 の 512 バイトの .sav は、先頭だけを書く */
        int trailer = (gi.flags & MRP1_GBF_RTC) && size == gi.saveSize + 48;
        int mbc7 = gi.mapper == MRP1_GB_MBC7 && size > gi.saveSize;
        char m[240]; CdjStr b; cdj_str_init(&b, m, sizeof m);
        if (!trailer && !mbc7) {
            cdj_str_s(&b, "セーブの大きさが合いません（ファイル "); cdj_str_u(&b, size);
            cdj_str_s(&b, " バイト、カート "); cdj_str_u(&b, gi.saveSize); cdj_str_s(&b, " バイト）。書き戻しをやめました");
            hlog(h, m);
            return DUMPER_E_DEVICE;
        }
        n = gi.saveSize;
        cdj_str_s(&b, "カートのセーブは "); cdj_str_u(&b, n); cdj_str_s(&b, " バイトです。ファイルの先頭 ");
        cdj_str_u(&b, n); cdj_str_s(&b, " バイトを書き戻します");
        hlog(h, m);
    }
    Mrp1Hooks k = hooks(h);
    uint32_t bad = 0;
    int st = mrp1c_write_save(c, data, n, &bad, &k);
    if (st == MRP1_E_VERIFY) {
        char m[240]; CdjStr b; cdj_str_init(&b, m, sizeof m);
        cdj_str_s(&b, "書いたあとの照合で "); cdj_str_u(&b, bad);
        cdj_str_s(&b, " バイト違いました。カートを挿し直して、もう一度書き戻してください（元のセーブは本体が取ってあります）");
        hlog(h, m);
        return DUMPER_E_DEVICE;
    }
    if (st != MRP1_OK) return fail(c, h, st, "セーブを書き戻せませんでした");
    *written = n;
    return 0;
}
