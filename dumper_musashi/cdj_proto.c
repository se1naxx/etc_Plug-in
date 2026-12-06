/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
 * etc_Plug-in: MusashiGB の公式プラグイン集 / official plugins for MusashiGB */
/* cdj_proto.c — CheapDumperJP の通信（OS に依存しない部分）
 *
 * MusashiGB 0.8.2 の dumpproto.go の C 版。関数ごとに、元の Go の名前を書いておく。
 *
 *   包み：0xAA | 種類 | 長さ（2バイト BE）| 中身 | チェックサム（中身の XOR）
 *   本体 → 機械：IDENTIFY 0x10、START_DUMP 0x11、ABORT 0x12、SEND_DATA 0x13
 *   機械 → 本体：LOG 0x20、DATA 0x21、ERROR 0x22、COMPLETE 0x23、
 *                PROGRESS 0x24（処理済み u32BE ＋ 全体 u32BE）、HANDSHAKE 0x25
 *
 * 失敗したときは、詳しい文を s->err に入れ、h->log で送ってから負の値を返す。
 * （本体は「失敗の直前に来たログの1行」を、エラーの文として出せる。）
 */
#include "cdj_proto.h"

enum {
    PKT_START = 0xAA,
    CMD_IDENTIFY = 0x10, CMD_START_DUMP = 0x11, CMD_ABORT = 0x12, CMD_SEND_DATA = 0x13,
    PKT_LOG = 0x20, PKT_DATA = 0x21, PKT_ERROR = 0x22, PKT_COMPLETE = 0x23,
    PKT_PROGRESS = 0x24, PKT_HANDSHAKE = 0x25,
    PLATFORM_GB = 0x03,
    FT_ROM = 0x01, FT_RAM = 0x02, FT_RTC = 0x03,
    PH_START = 0x00, PH_DATA = 0x01, PH_END = 0x02,
    RESTORE_CHUNK = 1024
};

CdjTimeouts cdj_timeouts = { 2000, 5000, 15000, 300000, 60000 };

/* ---- 文字列 ---- */
void cdj_str_init(CdjStr *b, char *p, uint32_t cap) { b->p = p; b->cap = cap; b->len = 0; if (cap) p[0] = 0; }
void cdj_str_n(CdjStr *b, const char *s, uint32_t n) {
    for (uint32_t i = 0; i < n && s[i]; i++) {
        if (b->len + 1 >= b->cap) break;
        b->p[b->len++] = s[i];
    }
    if (b->cap) b->p[b->len] = 0;
}
void cdj_str_s(CdjStr *b, const char *s) { cdj_str_n(b, s, 0xFFFFFFFFu); }
void cdj_str_u(CdjStr *b, uint64_t v) {
    char t[24]; int i = 0;
    do { t[i++] = (char)('0' + v % 10); v /= 10; } while (v);
    char r[24]; int j = 0;
    while (i) r[j++] = t[--i];
    r[j] = 0;
    cdj_str_s(b, r);
}

static int has_sub(const uint8_t *p, uint32_t n, const char *sub) {
    uint32_t m = 0; while (sub[m]) m++;
    if (m == 0) return 1;
    for (uint32_t i = 0; i + m <= n; i++) {
        uint32_t k = 0;
        while (k < m && p[i + k] == (uint8_t)sub[k]) k++;
        if (k == m) return 1;
    }
    return 0;
}
static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }
static void put_be32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v; }

static void logs(CdjSess *s, const char *m) { if (s->h && s->h->log) s->h->log(s->h->user, m); }
static void prog(CdjSess *s, uint32_t done, uint32_t total) { if (s->h && s->h->progress) s->h->progress(s->h->user, done, total); }
static int cancelled(CdjSess *s) { return s->h && s->h->cancelled && s->h->cancelled(s->h->user); }
static uint64_t now(CdjSess *s) { return s->io.nowMs(s->io.user); }

/* 中身を文字列として扱う（終端を付ける） */
static const char *pay_str(CdjSess *s) { s->pay[s->payLen] = 0; return (const char *)s->pay; }

/* s->err を作る道具 */
static CdjStr E;
static void e_begin(CdjSess *s) { cdj_str_init(&E, s->err, sizeof s->err); }
static int e_fail(CdjSess *s, int code) { logs(s, s->err); return code; }
static int fail(CdjSess *s, int code, const char *msg) { e_begin(s); cdj_str_s(&E, msg); return e_fail(s, code); }
static int fail_dev(CdjSess *s, int code) {   /* 「機器からエラーが返されました: <中身>」 */
    e_begin(s); cdj_str_s(&E, "機器からエラーが返されました: "); cdj_str_n(&E, pay_str(s), s->payLen);
    return e_fail(s, code);
}

void cdj_sess_init(CdjSess *s, const CdjIo *io) {
    s->io = *io; s->h = 0; s->rxPos = s->rxLen = 0; s->payLen = 0; s->typ = 0;
    s->err[0] = 0; s->sizeMismatch = s->smHost = s->smDevice = s->retriable = 0;
}

/* ---- 包みの読み書き（dumpWritePacket / dumpReadPacket / readPacketUntil） ---- */

static int write_packet(CdjSess *s, uint8_t typ, const uint8_t *p, uint32_t n) {
    if (n + 5 > sizeof s->tx) return -1;
    uint8_t cs = 0;
    s->tx[0] = PKT_START; s->tx[1] = typ; s->tx[2] = (uint8_t)(n >> 8); s->tx[3] = (uint8_t)n;
    for (uint32_t i = 0; i < n; i++) { s->tx[4 + i] = p[i]; cs ^= p[i]; }
    s->tx[4 + n] = cs;
    return s->io.write(s->io.user, s->tx, n + 5);
}

enum { R_OK, R_CHECKSUM, R_TIMEOUT, R_CANCEL, R_IOERR };

static int get_byte(CdjSess *s, uint64_t deadline, uint8_t *b) {
    while (s->rxPos == s->rxLen) {
        if (cancelled(s)) return R_CANCEL;
        uint64_t t = now(s);
        if (t >= deadline) return R_TIMEOUT;
        uint64_t left = deadline - t;
        uint32_t w = left > 50 ? 50 : (uint32_t)left;   /* 50 ms ごとに中止を確かめる */
        int n = s->io.read(s->io.user, s->rx, sizeof s->rx, w);
        if (n < 0) return R_IOERR;
        s->rxPos = 0; s->rxLen = (uint32_t)n;
    }
    *b = s->rx[s->rxPos++];
    return R_OK;
}

/* 1つの包みを読む。0xAA より前のごみは読み飛ばす。チェックサムが違えば R_CHECKSUM
 * （致命的ではない。呼ぶ側は次を読む）。 */
static int read_packet(CdjSess *s, uint64_t deadline) {
    uint8_t b, lh, ll, cs;
    int r;
    do { if ((r = get_byte(s, deadline, &b)) != R_OK) return r; } while (b != PKT_START);
    if ((r = get_byte(s, deadline, &s->typ)) != R_OK) return r;
    if ((r = get_byte(s, deadline, &lh)) != R_OK) return r;
    if ((r = get_byte(s, deadline, &ll)) != R_OK) return r;
    s->payLen = (uint32_t)lh << 8 | ll;
    uint8_t x = 0;
    for (uint32_t i = 0; i < s->payLen; i++) {
        if ((r = get_byte(s, deadline, &s->pay[i])) != R_OK) return r;
        x ^= s->pay[i];
    }
    if ((r = get_byte(s, deadline, &cs)) != R_OK) return r;
    return cs == x ? R_OK : R_CHECKSUM;
}

/* ---- ヘッダーの道具（gbROMSize） ---- */
static uint32_t rom_size_of(const uint8_t *hdr, uint32_t len) {
    if (!hdr || len <= 0x148 || hdr[0x148] > 0x08) return 0;
    return (uint32_t)32 * 1024 << hdr[0x148];
}

/* ---- IDENTIFY → HANDSHAKE（dumpHandshake） ---- */
static int handshake(CdjSess *s) {
    if (write_packet(s, CMD_IDENTIFY, 0, 0) < 0)
        return fail(s, DUMPER_E_DEVICE, "IDENTIFY の送信に失敗しました");
    uint64_t deadline = now(s) + cdj_timeouts.handshake;
    for (;;) {
        int r = read_packet(s, deadline);
        if (r == R_CANCEL) return fail(s, DUMPER_E_CANCELLED, "吸い出しを中止しました");
        if (r == R_TIMEOUT) return fail(s, DUMPER_E_NO_DEVICE, "吸い出し機が応答しません（HANDSHAKE タイムアウト）。COM ポートが違うか、機器の電源・接続を確認してください");
        if (r == R_CHECKSUM) continue;
        if (r == R_IOERR) return fail(s, DUMPER_E_DEVICE, "IDENTIFY の応答読み取りに失敗しました");
        switch (s->typ) {
        case PKT_HANDSHAKE: {
            uint32_t n = s->payLen;
            while (n && s->pay[n - 1] == 0) n--;
            char m[160]; CdjStr b; cdj_str_init(&b, m, sizeof m);
            cdj_str_s(&b, "機器を認識しました: "); cdj_str_n(&b, (const char *)s->pay, n);
            logs(s, m);
            return 0;
        }
        case PKT_LOG: logs(s, pay_str(s)); break;
        case PKT_ERROR: return fail_dev(s, DUMPER_E_DEVICE);
        default: break;
        }
    }
}

/* ---- 吸い出し（runDumpSessionKind） ---- */
typedef struct { uint32_t size, romSize; uint8_t cartType; } Expect;

static int size_mismatch(CdjSess *s, uint32_t got, Expect *exp) {
    e_begin(s);
    cdj_str_s(&E, "セーブデータのサイズが合いません（受信 "); cdj_str_u(&E, got);
    cdj_str_s(&E, " バイト、想定 "); cdj_str_u(&E, exp->size);
    if (exp->romSize > 0 && got == exp->romSize)
        cdj_str_s(&E, " バイト）。機器がROMを送っているようです。古いファームウェアはセーブ吸い出しに対応していません。Arduino のファームウェアを更新してください");
    else
        cdj_str_s(&E, " バイト）。古いファームウェアはセーブ吸い出しに対応しておらず ROM を送っている可能性があります。Arduino のファームウェアを更新してください");
    return e_fail(s, DUMPER_E_DEVICE);
}

static int dump_kind(CdjSess *s, uint8_t fileType, Expect exp, int save,
                     uint8_t *buf, uint32_t cap, uint32_t *size) {
    *size = 0;
    int rc = handshake(s);
    if (rc) return rc;
    uint8_t start[17] = { PLATFORM_GB, fileType };
    if (write_packet(s, CMD_START_DUMP, start, sizeof start) < 0)
        return fail(s, DUMPER_E_DEVICE, "START_DUMP の送信に失敗しました");

    uint32_t len = 0;
    uint32_t total = exp.size;            /* セーブは最初から分かっている */
    uint64_t lastPacket = now(s);
    uint64_t overall = lastPacket + cdj_timeouts.overall;
    for (;;) {
        uint64_t dl = lastPacket + cdj_timeouts.stall;
        if (overall < dl) dl = overall;
        int r = read_packet(s, dl);
        if (r == R_CANCEL) {
            write_packet(s, CMD_ABORT, 0, 0);   /* 機械に止まるよう伝える（できれば） */
            return fail(s, DUMPER_E_CANCELLED, "吸い出しを中止しました");
        }
        if (r == R_TIMEOUT) {
            e_begin(s);
            if (now(s) >= overall) {
                cdj_str_s(&E, "吸い出しがタイムアウトしました（"); cdj_str_u(&E, len); cdj_str_s(&E, " バイト受信済み）");
            } else {
                cdj_str_s(&E, "機器からの応答が "); cdj_str_u(&E, cdj_timeouts.stall / 1000);
                cdj_str_s(&E, " 秒ありません（"); cdj_str_u(&E, len); cdj_str_s(&E, " バイト受信済み）。ケーブル・カセットを確認してください");
            }
            return e_fail(s, DUMPER_E_TIMEOUT);
        }
        if (r == R_CHECKSUM) { lastPacket = now(s); continue; }
        if (r == R_IOERR) return fail(s, DUMPER_E_DEVICE, "吸い出し中の読み取りに失敗しました");
        lastPacket = now(s);

        switch (s->typ) {
        case PKT_DATA:
            if (s->payLen > cap - len) {
                write_packet(s, CMD_ABORT, 0, 0);
                if (save) return size_mismatch(s, len + s->payLen, &exp);
                *size = total > len + s->payLen ? total : len + s->payLen;
                e_begin(s);
                cdj_str_s(&E, "受け取る場所が足りません（"); cdj_str_u(&E, cap);
                cdj_str_s(&E, " バイト、少なくとも "); cdj_str_u(&E, *size); cdj_str_s(&E, " バイト必要）");
                return e_fail(s, DUMPER_E_TOO_SMALL);
            }
            for (uint32_t i = 0; i < s->payLen; i++) buf[len + i] = s->pay[i];
            len += s->payLen;
            if (!save && total == 0 && len >= 0x150) total = rom_size_of(buf, len);
            prog(s, len, total);
            break;
        case PKT_PROGRESS:
            if (s->payLen >= 8) {
                uint32_t processed = be32(s->pay), tot = be32(s->pay + 4);
                if (save) {
                    if (tot == exp.size) {
                        /* ヘッダーと同じ */
                    } else if (exp.cartType == 32 && tot == 0x108000) {
                        total = exp.size = tot;
                    } else if (exp.cartType == 34 && (tot == 256 || tot == 512)) {
                        total = exp.size = tot;
                    } else if (exp.romSize > 0 && tot == exp.romSize) {
                        write_packet(s, CMD_ABORT, 0, 0);
                        e_begin(s);
                        cdj_str_s(&E, "機器がセーブデータではなくROMを送っています（受信予定 "); cdj_str_u(&E, tot);
                        cdj_str_s(&E, " バイトがROMサイズと一致）。古いファームウェアの可能性があります。Arduino のファームウェアを更新してください");
                        return e_fail(s, DUMPER_E_DEVICE);
                    }
                    /* それ以外：ヘッダーの大きさのまま。COMPLETE で確かめる */
                } else if (tot > 0) {
                    total = tot;
                }
                prog(s, processed, total);
            }
            break;
        case PKT_LOG:
            logs(s, pay_str(s));
            break;
        case PKT_ERROR:
            if (save && has_sub(s->pay, s->payLen, "SRAM")) {
                e_begin(s);
                cdj_str_s(&E, "カセットにセーブデータ（SRAM）がありません。電池付きカートリッジか確認してください（機器: ");
                cdj_str_n(&E, pay_str(s), s->payLen); cdj_str_s(&E, "）");
                return e_fail(s, DUMPER_E_NO_SAVE);
            }
            return fail_dev(s, DUMPER_E_DEVICE);
        case PKT_COMPLETE:
            prog(s, len, len);
            /* MBC7：256 か 512 は機械の送った大きさが正しい（コロコロカービィの実機） */
            if (save && exp.cartType == 34 && (len == 256 || len == 512)) exp.size = len;
            if (save && len != exp.size) return size_mismatch(s, len, &exp);
            if (!save && total > 0 && len != total) {
                e_begin(s);
                cdj_str_s(&E, "ROM のサイズが合いません（受信 "); cdj_str_u(&E, len);
                cdj_str_s(&E, " バイト、想定 "); cdj_str_u(&E, total);
                cdj_str_s(&E, " バイト）。吸い出しが途中で止まっている可能性があります。カセットを挿し直して再試行してください");
                return e_fail(s, DUMPER_E_DEVICE);
            }
            *size = len;
            return 0;
        default:
            break;
        }
    }
}

int cdj_dump_rom(CdjSess *s, uint8_t *buf, uint32_t cap, uint32_t *size) {
    Expect e = { 0, 0, 0 };
    return dump_kind(s, FT_ROM, e, 0, buf, cap, size);
}

int cdj_dump_save(CdjSess *s, const uint8_t *hdr, uint32_t expected,
                  uint8_t *buf, uint32_t cap, uint32_t *size) {
    *size = 0;
    if (expected == 0)
        return fail(s, DUMPER_E_NO_SAVE, "このROMにはセーブデータがありません（SRAM サイズ 0）");
    Expect e = { expected, rom_size_of(hdr, hdr ? 0x150 : 0), hdr ? hdr[0x147] : 0 };
    return dump_kind(s, FT_RAM, e, 1, buf, cap, size);
}

int cdj_dump_rtc(CdjSess *s, uint8_t rtc5[5]) {
    Expect e = { 5, 0, 0 };
    uint32_t n = 0;
    return dump_kind(s, FT_RTC, e, 1, rtc5, 5, &n);
}

/* ---- 書き戻し（runSaveRestoreSession / runSaveRestoreAttempt） ---- */

/* "Size mismatch: host <H> device <D>"（parseSizeMismatch） */
static int parse_uint(const char **p, int *v) {
    const char *q = *p; int n = 0, any = 0;
    while (*q >= '0' && *q <= '9') { n = n * 10 + (*q - '0'); q++; any = 1; if (n > 100000000) return 0; }
    *p = q; *v = n; return any;
}
static int match(const char **p, const char *lit) {
    const char *q = *p;
    while (*lit) { if (*q != *lit) return 0; q++; lit++; }
    *p = q; return 1;
}
static int parse_size_mismatch(const char *m, int *h, int *d) {
    return match(&m, "Size mismatch: host ") && parse_uint(&m, h) && match(&m, " device ") && parse_uint(&m, d);
}

typedef struct { uint64_t lastPacket, overall; int starting; } RState;

/* 書き戻し中の次の包み（runSaveRestoreAttempt の next） */
static int r_next(CdjSess *s, RState *st) {
    for (;;) {
        uint64_t dl = st->lastPacket + cdj_timeouts.stall;
        if (st->overall < dl) dl = st->overall;
        int r = read_packet(s, dl);
        if (r == R_CHECKSUM) { st->lastPacket = now(s); continue; }
        if (r == R_CANCEL) return fail(s, DUMPER_E_CANCELLED, "書き戻しを中止しました");
        if (r == R_TIMEOUT) {
            e_begin(s);
            if (now(s) >= st->overall) {
                cdj_str_s(&E, "書き戻しがタイムアウトしました（全体 "); cdj_str_u(&E, cdj_timeouts.restoreOverall / 1000); cdj_str_s(&E, " 秒）");
            } else {
                cdj_str_s(&E, "機器からの応答が "); cdj_str_u(&E, cdj_timeouts.stall / 1000); cdj_str_s(&E, " 秒ありません。ケーブル・カセットを確認してください");
            }
            /* 開始に一度も返事がない＝書き戻し非対応のファームウェアが多い。まだ何も書いていない */
            if (st->starting)
                cdj_str_s(&E, "。ファームウェアが書き戻しに対応していない可能性があります（カートには何も書いていません）");
            return e_fail(s, DUMPER_E_TIMEOUT);
        }
        if (r == R_IOERR) return fail(s, DUMPER_E_DEVICE, "書き戻し中の読み取りに失敗しました");
        st->lastPacket = now(s);
        return 0;
    }
}

/* 機械の ERROR を受けたとき：やり直せる種類かを覚えてから失敗にする */
static int r_device_error(CdjSess *s) {
    s->retriable = has_sub(s->pay, s->payLen, "Offset mismatch") || has_sub(s->pay, s->payLen, "Restore overflow") ||
                   has_sub(s->pay, s->payLen, "Incomplete restore") || has_sub(s->pay, s->payLen, "No restore session");
    return fail_dev(s, has_sub(s->pay, s->payLen, "SRAM") ? DUMPER_E_NO_SAVE : DUMPER_E_DEVICE);
}

static int r_progress_mismatch(CdjSess *s, uint32_t p, uint32_t t, uint32_t wp, uint32_t wt) {
    e_begin(s);
    cdj_str_s(&E, "機器の応答が想定と合いません（PROGRESS "); cdj_str_u(&E, p); cdj_str_s(&E, " / "); cdj_str_u(&E, t);
    cdj_str_s(&E, "、想定 "); cdj_str_u(&E, wp); cdj_str_s(&E, " / "); cdj_str_u(&E, wt); cdj_str_s(&E, "）");
    return e_fail(s, DUMPER_E_DEVICE);
}

static int restore_attempt(CdjSess *s, const uint8_t *data, uint32_t total, uint64_t overall) {
    RState st = { now(s), overall, 1 };
    int rc;
    s->sizeMismatch = s->retriable = 0;

    uint8_t p[6 + RESTORE_CHUNK];
    p[0] = PLATFORM_GB; p[1] = PH_START; p[2] = FT_RAM; put_be32(p + 3, total);
    if (write_packet(s, CMD_SEND_DATA, p, 7) < 0) return fail(s, DUMPER_E_DEVICE, "書き戻し開始の送信に失敗しました");
    for (int started = 0; !started;) {
        if ((rc = r_next(s, &st))) return rc;
        switch (s->typ) {
        case PKT_PROGRESS:
            if (s->payLen >= 8) {
                uint32_t a = be32(s->pay), t = be32(s->pay + 4);
                if (a == 0 && t == total) started = 1;
                else return r_progress_mismatch(s, a, t, 0, total);
            }
            break;
        case PKT_LOG: logs(s, pay_str(s)); break;
        case PKT_ERROR: {
            int h, d;
            if (parse_size_mismatch(pay_str(s), &h, &d)) {
                s->sizeMismatch = 1; s->smHost = h; s->smDevice = d;
                e_begin(s);
                cdj_str_s(&E, "セーブデータのサイズが合いません（ホスト "); cdj_str_u(&E, (uint32_t)h);
                cdj_str_s(&E, " バイト、機器 "); cdj_str_u(&E, (uint32_t)d);
                cdj_str_s(&E, " バイト）。カートリッジとセーブファイルの組み合わせを確認してください");
                return e_fail(s, DUMPER_E_DEVICE);
            }
            return r_device_error(s);
        }
        case PKT_COMPLETE: return fail(s, DUMPER_E_DEVICE, "機器が書き戻し開始前に完了を返しました");
        default: break;
        }
    }
    st.starting = 0;
    prog(s, 0, total);

    for (uint32_t off = 0; off < total;) {
        uint32_t end = off + RESTORE_CHUNK; if (end > total) end = total;
        uint32_t n = end - off;
        p[0] = PLATFORM_GB; p[1] = PH_DATA; put_be32(p + 2, off);
        for (uint32_t i = 0; i < n; i++) p[6 + i] = data[off + i];
        if (write_packet(s, CMD_SEND_DATA, p, 6 + n) < 0) {
            e_begin(s); cdj_str_s(&E, "セーブデータの送信に失敗しました（オフセット "); cdj_str_u(&E, off); cdj_str_s(&E, "）");
            return e_fail(s, DUMPER_E_DEVICE);
        }
        uint32_t want = off + n;
        for (int got = 0; !got;) {
            if ((rc = r_next(s, &st))) return rc;
            switch (s->typ) {
            case PKT_PROGRESS:
                if (s->payLen >= 8) {
                    uint32_t a = be32(s->pay), t = be32(s->pay + 4);
                    if (a == want && t == total) got = 1;
                    else return r_progress_mismatch(s, a, t, want, total);
                }
                break;
            case PKT_LOG: logs(s, pay_str(s)); break;
            case PKT_ERROR: return r_device_error(s);
            case PKT_COMPLETE: return fail(s, DUMPER_E_DEVICE, "機器が書き戻し途中で完了を返しました");
            default: break;
            }
        }
        prog(s, want, total);
        off = end;
    }

    p[0] = PLATFORM_GB; p[1] = PH_END;
    if (write_packet(s, CMD_SEND_DATA, p, 2) < 0) return fail(s, DUMPER_E_DEVICE, "書き戻し終了の送信に失敗しました");
    for (;;) {
        if ((rc = r_next(s, &st))) return rc;
        switch (s->typ) {
        case PKT_COMPLETE: prog(s, total, total); return 0;
        case PKT_LOG: logs(s, pay_str(s)); break;
        case PKT_ERROR: return r_device_error(s);
        default: break;   /* END のあとの PROGRESS は無視 */
        }
    }
}

int cdj_restore(CdjSess *s, const uint8_t *hdr, const uint8_t *data, uint32_t size, uint32_t *written) {
    *written = 0;
    uint8_t cartType = hdr ? hdr[0x147] : 0;
    if (cartType == 32)
        return fail(s, DUMPER_E_UNSUPPORTED, "MBC6 の書き戻しは未対応です。MBC6 カートのセーブ書き戻しはできません（吸い出しはできます）。");
    if (size == 0 || !data)
        return fail(s, DUMPER_E_DEVICE, "書き戻すセーブデータが空です");
    int rc = handshake(s);
    if (rc) return rc;
    uint64_t overall = now(s) + cdj_timeouts.restoreOverall;
    uint32_t n = size;
    for (int attempt = 0; attempt < 3; attempt++) {
        rc = restore_attempt(s, data, n, overall);
        if (rc == 0) { *written = n; return 0; }
        if (rc == DUMPER_E_CANCELLED) {
            write_packet(s, CMD_ABORT, 0, 0);
            return rc;
        }
        /* MBC7：ヘッダーでは 256 か 512 か分からない。機械の数が正しい（§4.2） */
        if (s->sizeMismatch && cartType == 34 && (s->smDevice == 256 || s->smDevice == 512) && size >= (uint32_t)s->smDevice) {
            if (n == (uint32_t)s->smDevice) return rc;
            n = (uint32_t)s->smDevice;
            char m[160]; CdjStr b; cdj_str_init(&b, m, sizeof m);
            cdj_str_s(&b, "MBC7 の EEPROM サイズは "); cdj_str_u(&b, n);
            cdj_str_s(&b, " バイトでした。先頭 "); cdj_str_u(&b, n); cdj_str_s(&b, " バイトで書き戻しをやり直します");
            logs(s, m);
            continue;
        }
        if (s->retriable && attempt < 2) {
            char m[900]; CdjStr b; cdj_str_init(&b, m, sizeof m);
            cdj_str_s(&b, "書き戻しを最初からやり直します（"); cdj_str_s(&b, s->err); cdj_str_s(&b, "）");
            logs(s, m);
            continue;
        }
        return rc;
    }
    return fail(s, DUMPER_E_DEVICE, "書き戻しに 3 回失敗しました");
}

/* ------------------------------------------------------------------ ROM の線の見張り */

uint32_t cdj_rom_line_check(const uint8_t *rom, uint32_t size) {
    if (!rom || size < 0x8000u) return 0;
    uint32_t bad = 0;
    for (uint32_t line = 0; line < 14; line++) {
        uint32_t bit = 1u << line, a = 0;
        for (; a < size; a++) {
            if (a & bit) continue;
            if (rom[a] != rom[a | bit]) break;
        }
        if (a >= size) bad |= 1u << line;
    }
    uint8_t all_or = 0, all_and = 0xFF;
    for (uint32_t a = 0; a < size; a++) { all_or |= rom[a]; all_and &= rom[a]; }
    for (uint32_t d = 0; d < 8; d++) {
        uint8_t m = (uint8_t)(1u << d);
        if (!(all_or & m) || (all_and & m)) bad |= 1u << (16 + d);
    }
    return bad;
}

int cdj_rom_line_text(uint32_t bad, char *out, uint32_t cap) {
    if (!bad) return 0;
    CdjStr b; cdj_str_init(&b, out, cap);
    cdj_str_s(&b, "注意：吸い出した ROM がおかしいかもしれません（");
    int first = 1;
    for (uint32_t i = 0; i < 24; i++) {
        if (!(bad & (1u << i))) continue;
        if (!first) cdj_str_s(&b, "・");
        first = 0;
        cdj_str_s(&b, i < 16 ? "A" : "D");
        cdj_str_u(&b, i < 16 ? i : i - 16);
    }
    cdj_str_s(&b, " の線が届いていないようです）。カートと差し込み口の端子をふいて、奥まで挿し直してから、吸い出し直してください");
    return 1;
}
