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

static const char *mapper_name(uint8_t m) {
    switch (m) {
    case MRP1_GB_NONE:  return "ROM のみ";
    case MRP1_GB_MBC1:  return "MBC1";
    case MRP1_GB_MBC1M: return "MBC1M";
    case MRP1_GB_MBC2:  return "MBC2";
    case MRP1_GB_MBC3:  return "MBC3";
    case MRP1_GB_MBC30: return "MBC30";
    case MRP1_GB_MBC5:  return "MBC5";
    case MRP1_GB_MBC7:  return "MBC7";
    case MRP1_GB_TAMA5: return "TAMA5";
    case MRP1_GB_HUC1:  return "HuC1";
    case MRP1_GB_HUC3:  return "HuC3";
    case MRP1_GB_MMM01: return "MMM01";
    case MRP1_GB_GBMEM: return "GB メモリ・G-MMC1";
    default:            return "不明";
    }
}

/* セーブの書き戻しにまだ対応していない基板（ファームウェアも断るが、先にわかりやすく伝える） */
static int no_restore(uint8_t m) {
    return m == MRP1_GB_TAMA5 || m == MRP1_GB_HUC1 || m == MRP1_GB_MMM01 || m == MRP1_GB_GBMEM;
}

/* カートの 1 行：タイトル（基板）ROM nnn KB・セーブ nnn バイト */
static void log_cart(const DumperHost *h, const Mrp1GbInfo *gi) {
    char m[200]; CdjStr b; cdj_str_init(&b, m, sizeof m);
    char t[17]; uint8_t n = 0;
    /* タイトル：0x0134-0x0143。カラー対応のカートは 0x0143 がカラーの印（0x80・0xC0）なので 15 文字まで */
    uint8_t len = (gi->header[0x43] & 0x80) ? 15 : 16;
    for (uint8_t i = 0; i < len; i++) {
        uint8_t ch = gi->header[0x34 + i];
        if (ch < 0x20 || ch >= 0x7F) break;     /* 0 や見えない文字で終わり */
        t[n++] = (char)ch;
    }
    while (n && t[n - 1] == ' ') n--;
    t[n] = 0;
    cdj_str_s(&b, "カート："); cdj_str_s(&b, n ? t : "（タイトルなし）");
    cdj_str_s(&b, "（"); cdj_str_s(&b, mapper_name(gi->mapper)); cdj_str_s(&b, "）ROM ");
    cdj_str_u(&b, gi->romSize / 1024); cdj_str_s(&b, " KB・セーブ ");
    cdj_str_u(&b, gi->saveSize); cdj_str_s(&b, " バイト");
    if (gi->flags & MRP1_GBF_RTC) cdj_str_s(&b, "・時計あり");
    hlog(h, m);
}

/* GB を選んで、カートの情報を読む */
/* 読めなかったヘッダーを見て、空っぽか接触かの見当をログに出す（h は 0x0100 からの 80 バイト） */
static void log_bad_header(const DumperHost *h, const uint8_t *hd) {
    static const char hx[] = "0123456789ABCDEF";
    unsigned ff = 0, zero = 0;
    for (int i = 0; i < 80; i++) { if (hd[i] == 0xFF) ff++; if (hd[i] == 0x00) zero++; }
    char m[400]; CdjStr b; cdj_str_init(&b, m, sizeof m);
    cdj_str_s(&b, "読んだヘッダー（0x0100〜、0x0134〜）：");
    char t[4] = { 0, 0, ' ', 0 };
    for (int i = 0; i < 16; i++) { t[0] = hx[hd[i] >> 4]; t[1] = hx[hd[i] & 15]; cdj_str_s(&b, t); }
    cdj_str_s(&b, "／");
    for (int i = 0x34; i < 0x44; i++) { t[0] = hx[hd[i] >> 4]; t[1] = hx[hd[i] & 15]; cdj_str_s(&b, t); }
    hlog(h, m);
    if (ff == 80) hlog(h, "ヘッダーが全部 0xFF です。カートが空っぽ（消してある）か、カートに電気が来ていない可能性があります");
    else if (zero == 80) hlog(h, "ヘッダーが全部 0x00 です。カートが挿さっていないか、端子が触れていない可能性があります");
}

static int prepare(Mrp1Client *c, const DumperHost *h, Mrp1GbInfo *gi) {
    int st = mrp1c_select(c, MRP1_SYS_GB);
    if (st != MRP1_OK) return fail(c, h, st, "ゲームボーイを選べませんでした");
    gi->flags = 0;
    st = mrp1c_gb_info(c, gi);
    if (st == MRP1_E_NO_CART && gi->flags == 0x80) log_bad_header(h, gi->header);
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
    log_cart(h, gi);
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

/* GB メモリのフラッシュの ID とセクター保護（読むだけ）をログに出す。読めた値と、その読み方を分けて書く。 */
static void log_gbmem_flashid(Mrp1Client *c, const DumperHost *h) {
    static const char hx[] = "0123456789ABCDEF";
    uint8_t d[MRP1_FLASHID_LEN];
    int st = mrp1c_read(c, MRP1_SPACE_FLASHID, 0, MRP1_FLASHID_LEN, d, 0);
    if (st != MRP1_OK) {
        char e[200]; CdjStr b; cdj_str_init(&b, e, sizeof e);
        cdj_str_s(&b, st == MRP1_E_VERIFY ? "フラッシュの ID：Macronix ではなかったので、保護は読みませんでした" : "フラッシュの ID を読めませんでした：");
        if (st != MRP1_E_VERIFY) cdj_str_s(&b, mrp1c_status_text(st));
        hlog(h, e); return;
    }
    char line[160]; CdjStr b; char t[4] = { 0, 0, ' ', 0 };
    cdj_str_init(&b, line, sizeof line);
    cdj_str_s(&b, "フラッシュの ID（読めた値）：メーカー ");
    t[0] = hx[d[0] >> 4]; t[1] = hx[d[0] & 15]; cdj_str_s(&b, t);
    cdj_str_s(&b, "品番 "); t[0] = hx[d[1] >> 4]; t[1] = hx[d[1] & 15]; cdj_str_s(&b, t);
    hlog(h, line);
    cdj_str_init(&b, line, sizeof line);
    cdj_str_s(&b, "セクター保護（読めた値、ブロック 0〜7 の 前半/後半）：");
    for (int n = 0; n < 8; n++) {
        char u[8] = { (char)('0' + n), ':', hx[d[2 + 2 * n] >> 4], hx[d[2 + 2 * n] & 15], '/', hx[d[3 + 2 * n] >> 4], hx[d[3 + 2 * n] & 15], 0 };
        cdj_str_s(&b, u); if (n < 7) cdj_str_s(&b, " ");
    }
    hlog(h, line);
    int std = 1, ee = 0, b0 = d[2] == 1 && d[3] == 1;
    for (int i = 2; i < MRP1_FLASHID_LEN; i++) { if (d[i] == 0xEE) ee = 1; else if (d[i] > 1) std = 0; }
    if (ee) hlog(h, "読み方：EE のところは、そのブロックで ID 読みに入れなかった（保護は分からない）。標準品の応答とは違う");
    if (!std) hlog(h, "読み方：保護の値に 00・01・EE 以外がある。標準品の応答とは違う（解釈しない）");
    else if (d[2] > 1 || d[3] > 1) hlog(h, "読み方：ブロック 0（メニュー）の保護は分からない");
    else if (b0) hlog(h, "読み方（標準品のデータシートどおりなら）：ブロック 0（メニュー）は保護されている");
    else hlog(h, "読み方（標準品のデータシートどおりなら）：ブロック 0（メニュー）は保護されていない");
}

/* 保護の読み比べ（読むだけ、16 か所）をログに出す。古いファームは「範囲の外」と答えるので、そのときは黙って飛ばす */
static void log_gbmem_probe(Mrp1Client *c, const DumperHost *h) {
    static const char hx[] = "0123456789ABCDEF";
    static const uint32_t at[MRP1_PROBE_COUNT] = MRP1_PROBE_ADDRS;
    uint8_t d[MRP1_FLASHPROBE_LEN];
    int st = mrp1c_read(c, MRP1_SPACE_FLASHID, 1, MRP1_FLASHPROBE_LEN, d, 0);
    if (st == MRP1_E_RANGE) return;
    if (st != MRP1_OK) {
        char e[200]; CdjStr b; cdj_str_init(&b, e, sizeof e);
        cdj_str_s(&b, "保護の読み比べができませんでした："); cdj_str_s(&b, mrp1c_status_text(st)); hlog(h, e); return;
    }
    hlog(h, "保護の読み比べ（読むだけ、読めた値。番地：+0 +1 +2 +3。+0 が C2 でなければ ID 読みに入れなかった場所）：");
    for (int row = 0; row < MRP1_PROBE_COUNT; row += 4) {
        char line[200]; CdjStr b; cdj_str_init(&b, line, sizeof line);
        cdj_str_s(&b, "  ");
        for (int n = row; n < row + 4; n++) {
            char u[24]; int k = 0; uint32_t a = at[n];
            u[k++] = hx[(a >> 16) & 15]; u[k++] = hx[(a >> 12) & 15]; u[k++] = hx[(a >> 8) & 15]; u[k++] = hx[(a >> 4) & 15]; u[k++] = hx[a & 15];
            u[k++] = ':';
            for (int i = 0; i < 4; i++) { u[k++] = ' '; u[k++] = hx[d[n * 4 + i] >> 4]; u[k++] = hx[d[n * 4 + i] & 15]; }
            u[k] = 0;
            cdj_str_s(&b, u); if (n < row + 3) cdj_str_s(&b, "  ");
        }
        hlog(h, line);
    }
}

/* 窓の /WP の手順を送って、読むだけで観測する（2026-12-13 リコの決定。このテスト用の DLL だけ）。
   フラッシュに書く・消す・保護を変える命令は送らない。/WP を元に戻す命令は分からないので送らない（電源を切れば戻る見込み）。
   DLL を読み込んでから 1 回だけ動く（MusashiGB を起動し直すと、また 1 回） */
static int wpobs_done;
static void hex_row(const DumperHost *h, const char *head, const uint8_t *p, int n) {
    static const char hx[] = "0123456789ABCDEF";
    char line[220]; CdjStr b; cdj_str_init(&b, line, sizeof line);
    cdj_str_s(&b, head);
    for (int i = 0; i < n; i++) { char t2[4] = { ' ', hx[p[i] >> 4], hx[p[i] & 15], 0 }; cdj_str_s(&b, t2); }
    hlog(h, line);
}
static void log_gbmem_wpobs(Mrp1Client *c, const DumperHost *h) {
    if (wpobs_done) return;
    uint8_t d[MRP1_WPOBS_LEN];
    int st = mrp1c_read(c, MRP1_SPACE_WPOBS, 0, MRP1_WPOBS_LEN, d, 0);
    if (st == MRP1_E_RANGE || st == MRP1_E_FORMAT || st == MRP1_E_UNKNOWN) return;
    wpobs_done = 1;
    if (st != MRP1_OK) {
        char e[200]; CdjStr b; cdj_str_init(&b, e, sizeof e);
        cdj_str_s(&b, "/WP の観測ができませんでした（窓の手順は送っていません）："); cdj_str_s(&b, mrp1c_status_text(st)); hlog(h, e); return;
    }
    hlog(h, "/WP の観測（窓の手順 0A・02 を送ったあと、読むだけ。フラッシュに書く・消す・保護を変える命令は送っていない）：");
    hex_row(h, "  窓（前）0120：", d + 0, 16);       hex_row(h, "  窓（前）0130：", d + 16, 16);
    hex_row(h, "  ID 読み（前）　　　：", d + 32, 8);
    hex_row(h, "  窓（/WP のあと）0120：", d + 40, 16); hex_row(h, "  窓（/WP のあと）0130：", d + 56, 16);
    hex_row(h, "  ID 読み（/WP のあと）：", d + 72, 8);
    hex_row(h, "  前置きのあとの ID 読み（/WP のあと）：", d + 80, 8);
    hex_row(h, "  地図を読む命令のあと（/WP のあと）：", d + 88, 8);
    hex_row(h, "  窓（開け直したあと）0120：", d + 96, 16); hex_row(h, "  窓（開け直したあと）0130：", d + 112, 16);
    int wch = 0, idch = 0, prech = 0;
    for (int i = 0; i < 32; i++) if (d[40 + i] != d[i]) wch = 1;
    for (int i = 0; i < 8; i++) { if (d[72 + i] != d[32 + i]) idch = 1; if (d[80 + i] != d[32 + i]) prech = 1; }
    hlog(h, wch ? "  ★窓の値が /WP の手順のあとで変わった（指標の候補）" : "  窓の値は /WP の手順のあとも同じ");
    hlog(h, idch ? "  ★ID 読み（保護の場所を含む）が /WP のあとで変わった" : "  ID 読みは /WP のあとも同じ");
    hlog(h, prech ? "  ★前置きのあとの ID 読みが、/WP の前の ID 読みと違う（前置きが効いた見込み）" : "  前置きのあとの ID 読みは、/WP の前の ID 読みと同じ");
    hlog(h, "  終わったら USB を抜いて 10 秒待ち、電源を入れ直してください（/WP を戻すため）");
}

/* 地図の命令への答えを見る（読むだけ。2026-12-13 ステップ 1 の非破壊観測）。書く・消す・保護を変える命令は送らない。
   古いファームは知らない頼みなので、そのときは何も出さない */
static void log_gbmem_mapobs(Mrp1Client *c, const DumperHost *h) {
    static const char hx[] = "0123456789ABCDEF";
    static const char *const stage[4] = { "段 0 ふだん　　　　", "段 1 地図を読む命令", "段 2 地図の前置き　", "段 3 F0 で戻したあと" };
    uint8_t d[MRP1_MAPOBS5_LEN];
    uint16_t n = MRP1_MAPOBS5_LEN;
    int st = mrp1c_read(c, MRP1_SPACE_MAPOBS, 0, n, d, 0);
    if (st == MRP1_E_RANGE) { n = MRP1_MAPOBS4_LEN; st = mrp1c_read(c, MRP1_SPACE_MAPOBS, 0, n, d, 0); }   /* 版 4 までのファーム */
    if (st == MRP1_E_RANGE) { n = MRP1_MAPOBS3_LEN; st = mrp1c_read(c, MRP1_SPACE_MAPOBS, 0, n, d, 0); }   /* 版 3 までのファーム */
    if (st == MRP1_E_RANGE) { n = MRP1_MAPOBS2_LEN; st = mrp1c_read(c, MRP1_SPACE_MAPOBS, 0, n, d, 0); }   /* 版 2 までのファーム */
    if (st == MRP1_E_RANGE) { n = MRP1_MAPOBS_LEN; st = mrp1c_read(c, MRP1_SPACE_MAPOBS, 0, n, d, 0); }    /* 版 1 だけのファーム */
    if (st == MRP1_E_RANGE || st == MRP1_E_FORMAT || st == MRP1_E_UNKNOWN) return;
    if (st != MRP1_OK) {
        char e[200]; CdjStr b; cdj_str_init(&b, e, sizeof e);
        cdj_str_s(&b, "地図の命令の観測ができませんでした："); cdj_str_s(&b, mrp1c_status_text(st)); hlog(h, e); return;
    }
    hlog(h, "地図の命令の観測（読むだけ、読めた値。番地：0000 0001 0002 0003 007F 0104 4000 5555）：");
    for (int s2 = 0; s2 < 4; s2++) {
        char line[200]; CdjStr b; cdj_str_init(&b, line, sizeof line);
        cdj_str_s(&b, "  "); cdj_str_s(&b, stage[s2]); cdj_str_s(&b, "：");
        for (int i = 0; i < 8; i++) { char t2[4] = { ' ', hx[d[s2 * 8 + i] >> 4], hx[d[s2 * 8 + i] & 15], 0 }; cdj_str_s(&b, t2); }
        if (s2 == 2) { int same = 1; for (int i = 0; i < 8; i++) if (d[16 + i] != d[i]) same = 0;
                       cdj_str_s(&b, same ? "（ふだんと同じ）" : "（ふだんと違う値がある）"); }
        hlog(h, line);
    }
    hlog(h, d[32] ? "  戻したあとは、ふだんと同じ読み方に戻った" : "  戻したあとも、ふだんと違う値がある（チップが別の状態のまま）");
    if (n < MRP1_MAPOBS2_LEN || d[33] < 2) return;
    static const char *const st2[5] = { "ふだん　　　　　　", "ID 読み（対照）　　", "前置きのあとの ID 読み", "F0 で戻したあと　　", "もう一度 ID 読み　　" };
    hlog(h, "地図の前置きのあとの ID 読み（読むだけ、読めた値。番地：0000 0001 0002 0003 4000 4001 4002 5555）：");
    for (int k = 0; k < 5; k++) {
        char line[200]; CdjStr b; cdj_str_init(&b, line, sizeof line);
        cdj_str_s(&b, "  "); cdj_str_s(&b, st2[k]); cdj_str_s(&b, "：");
        for (int i = 0; i < 8; i++) { char t2[4] = { ' ', hx[d[34 + k * 8 + i] >> 4], hx[d[34 + k * 8 + i] & 15], 0 }; cdj_str_s(&b, t2); }
        if (k == 2) { int sn = 1, si = 1; for (int i = 0; i < 8; i++) { if (d[50 + i] != d[34 + i]) sn = 0; if (d[50 + i] != d[42 + i]) si = 0; }
                      cdj_str_s(&b, sn ? "（ふだんと同じ）" : si ? "（対照の ID 読みと同じ）" : "（ふだんとも対照とも違う）"); }
        hlog(h, line);
    }
    hlog(h, d[74] ? "  戻したあとは、ふだんと同じ読み方に戻った" : "  戻したあとも、ふだんと違う値がある");
    hlog(h, d[75] ? "  前と後の ID 読みは同じ（保護は変わっていない）" : "  ★前と後の ID 読みが違う（保護の状態が変わった可能性。これ以上何もしないで、ログを送ってください）");
    if (n < MRP1_MAPOBS3_LEN || d[33] < 3) return;
    static const char *const st3[3] = { "バンク 1（対照）　", "バンク 2（偶数）　", "もう一度バンク 1　" };
    hlog(h, "命令を送るバンクを変えた ID 読み（読むだけ、読めた値。番地：0000 0001 0002 0003 4000 4001 4002 5555）：");
    for (int k = 0; k < 3; k++) {
        char line[200]; CdjStr b; cdj_str_init(&b, line, sizeof line);
        cdj_str_s(&b, "  "); cdj_str_s(&b, st3[k]); cdj_str_s(&b, "：");
        for (int i = 0; i < 8; i++) { char t2[4] = { ' ', hx[d[76 + k * 8 + i] >> 4], hx[d[76 + k * 8 + i] & 15], 0 }; cdj_str_s(&b, t2); }
        hlog(h, line);
    }
    hlog(h, (d[84] == d[76] && d[85] == d[77]) ? "  バンク 2 でも ID が読めた（チップは命令の番地の A14 を見ていない見込み）"
                                              : "  バンク 2 では ID 読みに入らなかった（チップは命令の番地の A14 まで見ている見込み）");
    hlog(h, d[100] ? "  バンク 1 の 2 回の ID 読みは同じ（保護は変わっていない）" : "  ★バンク 1 の 2 回の ID 読みが違う（これ以上何もしないで、ログを送ってください）");
    if (n < MRP1_MAPOBS4_LEN || d[33] < 4) return;
    static const char *const st4[4] = { "1 前置きを 2 回　　　　", "4 前置きのあと 5 ms 待つ", "3 前に窓の全体を見せる", "2 前置きを 2AAA に送る　" };
    hlog(h, "前置きの並びを変えたあとの ID 読み（読むだけ、読めた値。番地：0000 0001 0002 0003 4000 4001 4002 5555）：");
    for (int k = 0; k < 4; k++) {
        char line[220]; CdjStr b; cdj_str_init(&b, line, sizeof line);
        cdj_str_s(&b, "  "); cdj_str_s(&b, st4[k]); cdj_str_s(&b, "：");
        int sn = 1, si = 1;
        for (int i = 0; i < 8; i++) {
            uint8_t x = d[101 + k * 8 + i];
            char t2[4] = { ' ', hx[x >> 4], hx[x & 15], 0 };
            cdj_str_s(&b, t2);
            if (x != d[34 + i]) sn = 0;
            if (x != d[42 + i]) si = 0;
        }
        cdj_str_s(&b, si ? "（対照の ID 読みと同じ）" : sn ? "（ふだんと同じ）" : "（★ふだんとも対照とも違う）");
        hlog(h, line);
    }
    hlog(h, d[141] ? "  最後の対照の ID 読みは最初と同じ（保護は変わっていない）" : "  ★最後の対照の ID 読みが最初と違う（これ以上何もしないで、ログを送ってください）");
    if (n < MRP1_MAPOBS5_LEN || d[33] < 5) return;
    hlog(h, "窓の中身（読むだけ、読めた値。0120〜013F の 32 バイト。前＝観測の前、後＝観測のあと窓を開け直して）：");
    for (int k = 0; k < 2; k++) for (int half = 0; half < 2; half++) {
        char line[200]; CdjStr b; cdj_str_init(&b, line, sizeof line);
        cdj_str_s(&b, k ? "  後 " : "  前 "); cdj_str_s(&b, half ? "0130：" : "0120：");
        for (int i = 0; i < 16; i++) { uint8_t x = d[142 + k * 32 + half * 16 + i]; char t2[4] = { ' ', hx[x >> 4], hx[x & 15], 0 }; cdj_str_s(&b, t2); }
        hlog(h, line);
    }
    { int same = 1; for (int i = 0; i < 32; i++) if (d[142 + i] != d[174 + i]) same = 0;
      hlog(h, same ? "  前と後の窓は同じ" : "  前と後の窓に違うところがある（記録のため。シャム対照では電源を入れ直した前後でも比べる）"); }
}

/* GB メモリ（G-MMC1）の隠れた地図（256 バイト）を読んで、ログに 16 進で出す（.map は今は本体が作らないので、
   ログから写して使う）。先頭 8 項目（メニュー＋7 本）を読みやすく添える。 */
static void log_gbmem_map(Mrp1Client *c, const DumperHost *h) {
    static const char hx[] = "0123456789ABCDEF";
    uint8_t m[256];
    int st = mrp1c_read(c, MRP1_SPACE_MAP, 0, 256, m, 0);
    if (st != MRP1_OK) {
        if (st == MRP1_E_VERIFY) hlog(h, "隠れた地図：フラッシュの ID が Macronix ではなかったので、読みませんでした");
        else { char e[200]; CdjStr b; cdj_str_init(&b, e, sizeof e); cdj_str_s(&b, "隠れた地図を読めませんでした："); cdj_str_s(&b, mrp1c_status_text(st)); hlog(h, e); }
        return;
    }
    hlog(h, m[0x7F] == 0x00 ? "隠れた地図（256 バイト、0x7F = 00 で正しい形）：" : "隠れた地図（256 バイト、★ 0x7F が 00 ではない）：");
    for (int r = 0; r < 16; r++) {
        char line[80]; CdjStr b; cdj_str_init(&b, line, sizeof line);
        char t[4] = { 0, 0, ' ', 0 };
        t[0] = hx[r]; t[1] = '0'; t[2] = ':'; cdj_str_s(&b, t); cdj_str_s(&b, " ");
        t[2] = ' ';
        for (int i = 0; i < 16; i++) { uint8_t v = m[r * 16 + i]; t[0] = hx[v >> 4]; t[1] = hx[v & 15]; cdj_str_s(&b, t); }
        hlog(h, line);
    }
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
    if (gi.mapper == MRP1_GB_GBMEM) { log_gbmem_map(c, h); log_gbmem_flashid(c, h); log_gbmem_probe(c, h); log_gbmem_mapobs(c, h); log_gbmem_wpobs(c, h); }   /* 失敗しても ROM の吸い出しはそのまま成功 */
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
    /* MBC3：秒・分・時・日下位・日上位＋制御の 5 バイト。
       TAMA5：下の 72 バイト。
       HuC3：時計のメモリ 256 ニブル（1 バイトに 1 ニブル、場所 $00 から）。$00〜$05 は吸い出した瞬間の
             時刻（分 12 ビット・日 12 ビット、下のニブルから）。MusashiGB の HuC3 の .sav の後ろの 256 バイトと同じ並び */
    /* TAMA5：4 ページ × 16 ニブル（64 バイト）＋ 動いているかの印と 1 秒未満の端数（8 バイト、0 = 動いている）。
             MusashiGB の TAMA5 の .sav の後ろ 80 バイトのうち、時刻（unix 秒 8 バイト）以外の 72 バイト。
             本体は「64 ＋ 時刻 8 ＋ 残りの 8」の順に並べる */
    uint16_t n = gi.mapper == MRP1_GB_HUC3 ? 256 : gi.mapper == MRP1_GB_TAMA5 ? 72 : 5;
    if (cap < n) { *size = n; return DUMPER_E_TOO_SMALL; }   /* 本体が大きい場所で聞き直す（ログは出さない） */
    /* HuC3 の時計のマイコンは遅い（命令ごとに用意を待つ）。1 回の READ が答えの時間切れ（0.5 秒）を
       越えないように、8 ニブルずつ読む。2026-12-11 の実機：256 ニブルを 1 回で読むと、時間切れで
       吸い出し機と話がずれることがあった。 */
    uint16_t step = (gi.mapper == MRP1_GB_HUC3 || gi.mapper == MRP1_GB_TAMA5) ? 8 : n;
    uint16_t nread = gi.mapper == MRP1_GB_TAMA5 ? 64 : n;
    for (uint16_t i = nread; i < n; i++) buf[i] = 0;
    for (uint16_t a = 0; a < nread; a += step) {
        int st = mrp1c_read(c, MRP1_SPACE_RTC, a, step, buf + a, 0);
        if (st == MRP1_E_NO_CART && (gi.mapper == MRP1_GB_HUC3 || gi.mapper == MRP1_GB_TAMA5)) {
            hlog(h, "時計を吸い出せませんでした：時計が答えません（セーブは吸い出せています。カートを抜き差ししてから、もう一度試してください）");
            return DUMPER_E_DEVICE;
        }
        if (st != MRP1_OK) return fail(c, h, st, "時計を吸い出せませんでした");
    }
    *size = n;
    return 0;
}

int mr_restore(Mrp1Client *c, const DumperHost *h, const uint8_t *data, uint32_t size, uint32_t *written) {
    *written = 0;
    if (!data || size == 0) { hlog(h, "書き戻すセーブデータが空です"); return DUMPER_E_DEVICE; }
    Mrp1GbInfo gi;
    int rc = prepare(c, h, &gi); if (rc) return rc;
    if (gi.saveSize == 0) { hlog(h, "このカートにはセーブがありません"); return DUMPER_E_NO_SAVE; }
    if (no_restore(gi.mapper)) {
        char m[200]; CdjStr b; cdj_str_init(&b, m, sizeof m);
        cdj_str_s(&b, "このカート（"); cdj_str_s(&b, mapper_name(gi.mapper));
        cdj_str_s(&b, "）のセーブの書き戻しには、まだ対応していません。カートには何も書いていません");
        hlog(h, m);
        return DUMPER_E_UNSUPPORTED;
    }
    uint32_t n = size;
    if (size != gi.saveSize) {
        /* 時計つき .sav（後ろに 48 バイト）や、MBC7 の 512 バイトの .sav は、先頭だけを書く */
        int trailer = (gi.flags & MRP1_GBF_RTC) && (size == gi.saveSize + 48
                      || (gi.mapper == MRP1_GB_HUC3 && size == gi.saveSize + 264));   /* MBC3 は 48、HuC3 は 264 バイトの時計 */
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
    if (gi.flags & MRP1_GBF_RTC) hlog(h, "セーブを書き戻しました。カートの時計には触っていません（時計の書き戻しはまだしません）");
    return 0;
}

/* GB メモリ：フラッシュの空きブロックに書く（W1）。ファームと同じ確認をここでもする（二重の確認）。
   範囲の数字は mrp1_defs.h の定数だけを使う（ファームと食い違わないように）。 */
int mr_write_flash(Mrp1Client *c, const DumperHost *h, uint32_t start, const uint8_t *data, uint32_t size, uint32_t *written) {
    *written = 0;
    if (!data || size == 0) { hlog(h, "書くデータが空です。カートには何も書いていません"); return DUMPER_E_DEVICE; }
    Mrp1GbInfo gi;
    int rc = prepare(c, h, &gi); if (rc) return rc;
    if (gi.mapper != MRP1_GB_GBMEM) {
        hlog(h, "このカートの ROM には書けません（書けるのは GB メモリカートリッジだけ）。カートには何も書いていません");
        return DUMPER_E_UNSUPPORTED;
    }
    if ((start % MRP1_FLASH_PAGE) || (size % MRP1_FLASH_PAGE) || start < MRP1_FLASH_MIN || start >= MRP1_FLASH_END
        || size > MRP1_FLASH_END - start) {
        hlog(h, "書く場所が、空きブロック（ブロック 3〜7、128 バイト単位）の外です。カートには何も書いていません");
        return DUMPER_E_UNSUPPORTED;
    }
    Mrp1Hooks k = hooks(h);
    uint32_t bad = 0;
    int st = mrp1c_write_flash(c, start, data, size, written, &bad, &k);
    if (st == MRP1_OK) {
        char m[240]; CdjStr b; cdj_str_init(&b, m, sizeof m);
        cdj_str_s(&b, "フラッシュに書きました（"); cdj_str_u(&b, *written); cdj_str_s(&b, " バイト、読み戻しの照合も一致）");
        if (c->flash.valid && c->flash.late) { cdj_str_s(&b, "。読み戻しを待ち直して合ったページ "); cdj_str_u(&b, c->flash.late); }
        hlog(h, m);
        return 0;
    }
    if (c->flash.valid && c->flash.failAddr != 0xFFFFFFFFu) {   /* 止まったページの手がかり */
        static const char hx[] = "0123456789ABCDEF";
        char m[240]; CdjStr b; cdj_str_init(&b, m, sizeof m);
        cdj_str_s(&b, "止まったページ：0x");
        for (int sh = 16; sh >= 0; sh -= 4) { char t2[2] = { hx[(c->flash.failAddr >> sh) & 15], 0 }; cdj_str_s(&b, t2); }
        cdj_str_s(&b, "　そのページの頭 8 バイト（読めた値）：");
        for (int i = 0; i < 8; i++) { char t2[4] = { hx[c->flash.head[i] >> 4], hx[c->flash.head[i] & 15], ' ', 0 }; cdj_str_s(&b, t2); }
        hlog(h, m);
    }
    if (st == MRP1C_E_CANCELLED) return fail(c, h, st, "書くのをやめました");
    char m[240]; CdjStr b; cdj_str_init(&b, m, sizeof m);
    if (st == MRP1_E_VERIFY) {
        cdj_str_s(&b, "読み戻しが合いませんでした（違ったバイト "); cdj_str_u(&b, bad);
        cdj_str_s(&b, "）。そこで止めました。照合が合ったのは先頭から "); cdj_str_u(&b, *written); cdj_str_s(&b, " バイト");
        hlog(h, m); return DUMPER_E_DEVICE;
    }
    if (st == MRP1_E_RANGE) { hlog(h, "書く場所が、空き（全部 FF）でも、書こうとした中身と同じでもありませんでした。そこには書いていません"); return DUMPER_E_DEVICE; }
    if (st == MRP1_E_UNSUPPORTED) { hlog(h, "ファームが「書いてよいカートではない」と断りました。カートには何も書いていません"); return DUMPER_E_UNSUPPORTED; }
    return fail(c, h, st, "フラッシュに書けませんでした");
}

/* W2：隠れた地図の前半 128 バイトを書く。DLL でも先に今の地図を読み、違ってよいのは「今は FF の項目」だけかを確かめる
   （ファームも同じことを確かめる。二重の壁） */
/* 地図に書いたときの見るだけの記録をログに出す（成功でも失敗でも）。項目は 1〜7 だけ（クライアントが確かめ済み） */
static void log_map_diag(const Mrp1Client *c, const DumperHost *h, const uint8_t *data) {
    if (!c->map.valid || c->map.entry == 0xFF || c->map.entry < 1 || c->map.entry > 7) return;
    static const char hx[] = "0123456789ABCDEF";
    char m[240]; CdjStr b; cdj_str_init(&b, m, sizeof m);
    int e = c->map.entry, ff = 0, same = 0;
    for (int i = 0; i < 3; i++) { if (c->map.rb[i] == 0xFF) ff++; if (c->map.rb[i] == data[e * 3 + i]) same++; }
    cdj_str_s(&b, "項目 "); cdj_str_u(&b, (uint32_t)e); cdj_str_s(&b, " の読み戻し：");
    for (int i = 0; i < 3; i++) { char t2[4] = { hx[c->map.rb[i] >> 4], hx[c->map.rb[i] & 15], ' ', 0 }; cdj_str_s(&b, t2); }
    cdj_str_s(&b, same == 3 ? "（3 バイトとも思った値）"
                 : ff == 3 ? "（3 バイトとも FF のまま：書き込みが効かなかった形）" : "（一部だけ変わった形）");
    hlog(h, m);
    cdj_str_init(&b, m, sizeof m);
    cdj_str_s(&b, "合図のあと待った回数 "); cdj_str_u(&b, c->map.polls); cdj_str_s(&b, "。チップが返した値：");
    for (int i = 0; i < c->map.npoll && i < 8; i++) { char t2[4] = { hx[c->map.poll[i] >> 4], hx[c->map.poll[i] & 15], ' ', 0 }; cdj_str_s(&b, t2); }
    hlog(h, m);
    if (!c->map.ext) return;
    cdj_str_init(&b, m, sizeof m);
    cdj_str_s(&b, "命令の直前の読み（007F・0104）："); 
    { char t2[7] = { hx[c->map.pre7F >> 4], hx[c->map.pre7F & 15], ' ', hx[c->map.pre104 >> 4], hx[c->map.pre104 & 15], 0, 0 }; cdj_str_s(&b, t2); }
    cdj_str_s(&b, "。待つあいだの 0104："); 
    for (int i = 0; i < c->map.npoll && i < 8; i++) { char t2[4] = { hx[c->map.alt[i] >> 4], hx[c->map.alt[i] & 15], ' ', 0 }; cdj_str_s(&b, t2); }
    cdj_str_s(&b, "。F0 を送った回数 "); cdj_str_u(&b, c->map.f0);
    hlog(h, m);
}

int mr_write_map(Mrp1Client *c, const DumperHost *h, const uint8_t *data, uint32_t size, uint32_t *written) {
    *written = 0;
    if (!data || size != MRP1_MAPW_LEN) { hlog(h, "地図のデータの大きさが違います（128 バイト）。カートには何も書いていません"); return DUMPER_E_UNSUPPORTED; }
    Mrp1GbInfo gi;
    int rc = prepare(c, h, &gi); if (rc) return rc;
    if (gi.mapper != MRP1_GB_GBMEM) { hlog(h, "隠れた地図があるのは GB メモリカートリッジだけです。カートには何も書いていません"); return DUMPER_E_UNSUPPORTED; }
    uint8_t cur[256];
    int st = mrp1c_read(c, MRP1_SPACE_MAP, 0, 256, cur, 0);
    if (st != MRP1_OK) return fail(c, h, st, "今の地図を読めませんでした。カートには何も書いていません");
    int change = 0;
    if (cur[0x7F] != 0x00) { hlog(h, "今の地図の形がおかしい（0x7F が 00 ではない）ので、書きません"); return DUMPER_E_UNSUPPORTED; }
    for (int i = 0; i < (int)MRP1_MAPW_LEN; i++) {
        if (data[i] == cur[i]) continue;
        int e = i / 3;
        if (i < 3 || i >= 24 || cur[e * 3] != 0xFF || cur[e * 3 + 1] != 0xFF || cur[e * 3 + 2] != 0xFF) {
            hlog(h, "地図で変えてよいのは、今は FF の項目（1〜7）だけです。ほかが違うので書きません。カートには何も書いていません");
            return DUMPER_E_UNSUPPORTED;
        }
        change = 1;
    }
    if (!change) { hlog(h, "地図はもう同じです。書かずに済ませました"); *written = MRP1_MAPW_LEN; return 0; }
    uint32_t bad = 0;
    st = mrp1c_write_map(c, data, &bad);
    if (st == MRP1_OK) {
        char m[200]; CdjStr b; cdj_str_init(&b, m, sizeof m);
        cdj_str_s(&b, "地図に書きました（128 バイト、読み戻しの照合も一致）");
        if (c->flash.valid && c->flash.late) cdj_str_s(&b, "。読み戻しを待ち直して合いました");
        hlog(h, m); log_map_diag(c, h, data); *written = MRP1_MAPW_LEN; return 0;
    }
    log_map_diag(c, h, data);
    if (c->flash.valid) {
        static const char hx[] = "0123456789ABCDEF";
        char m[200]; CdjStr b; cdj_str_init(&b, m, sizeof m);
        cdj_str_s(&b, "読み戻した地図の頭 8 バイト（読めた値）：");
        for (int i = 0; i < 8; i++) { char t2[4] = { hx[c->flash.head[i] >> 4], hx[c->flash.head[i] & 15], ' ', 0 }; cdj_str_s(&b, t2); }
        hlog(h, m);
    }
    if (st == MRP1_E_VERIFY) {
        char m[200]; CdjStr b; cdj_str_init(&b, m, sizeof m);
        cdj_str_s(&b, "地図の読み戻しが合いませんでした（違ったバイト "); cdj_str_u(&b, bad); cdj_str_s(&b, "）。そこで止めました");
        hlog(h, m); return DUMPER_E_DEVICE;
    }
    if (st == MRP1_E_RANGE) { hlog(h, "ファームが「地図のその場所は変えられない」と断りました。カートには何も書いていません"); return DUMPER_E_UNSUPPORTED; }
    if (st == MRP1_E_UNSUPPORTED) { hlog(h, "ファームが「地図に書いてよいカートではない」と断りました（古いファーム・チビでも断ります）。カートには何も書いていません"); return DUMPER_E_UNSUPPORTED; }
    if (st == MRP1_E_FORMAT) { hlog(h, "このファームは地図の書き込みを知りません（古いファーム）。カートには何も書いていません"); return DUMPER_E_UNSUPPORTED; }
    return fail(c, h, st, "地図に書けませんでした");
}

/* GB メモリの隠れた地図（256 バイト）を読んで返す（読むだけ）。ROM の吸い出しのあとのログとは別に、本体へバイトで渡す */
int mr_dump_map(Mrp1Client *c, const DumperHost *h, uint8_t *buf, uint32_t cap, uint32_t *size) {
    *size = 0;
    Mrp1GbInfo gi;
    int rc = prepare(c, h, &gi); if (rc) return rc;
    if (gi.mapper != MRP1_GB_GBMEM) { hlog(h, "隠れた地図があるのは GB メモリカートリッジだけです"); return DUMPER_E_UNSUPPORTED; }
    if (cap < 256) return too_small(h, cap, 256, size);
    int st = mrp1c_read(c, MRP1_SPACE_MAP, 0, 256, buf, 0);
    if (st == MRP1_E_VERIFY) { hlog(h, "隠れた地図：フラッシュの ID が Macronix ではなかったので、読みませんでした"); return DUMPER_E_UNSUPPORTED; }
    if (st != MRP1_OK) return fail(c, h, st, "隠れた地図を読めませんでした");
    *size = 256;
    return 0;
}
