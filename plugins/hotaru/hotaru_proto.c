/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
 * etc_Plug-in: MusashiGB の公式プラグイン集 / official plugins for MusashiGB */
#include "hotaru_proto.h"

/* KISS MAIL の文字の番号 → Unicode。画面の文字入力の並びと番号を見くらべて作った表 */
static const uint16_t KISS_CHARS[256] = {
    0x25A1, 0x0061, 0x0062, 0x0063, 0x0064, 0x0065, 0x0066, 0x0067, 0x0068, 0x0069, 0x006A, 0x006B, 0x006C, 0x006D, 0x006E, 0x006F,
    0x0070, 0x0071, 0x0072, 0x0073, 0x0074, 0x0075, 0x0076, 0x0077, 0x0078, 0x0079, 0x007A, 0x300C, 0x007C, 0x300D, 0x007E, 0x005C,
    0x0020, 0x0021, 0x0022, 0x0023, 0x0024, 0x0025, 0x0026, 0x0027, 0x0028, 0x0029, 0x002A, 0x002B, 0x002C, 0x002D, 0x002E, 0x002F,
    0x0030, 0x0031, 0x0032, 0x0033, 0x0034, 0x0035, 0x0036, 0x0037, 0x0038, 0x0039, 0x003A, 0x003B, 0x003C, 0x003D, 0x003E, 0x003F,
    0x0040, 0x0041, 0x0042, 0x0043, 0x0044, 0x0045, 0x0046, 0x0047, 0x0048, 0x0049, 0x004A, 0x004B, 0x004C, 0x004D, 0x004E, 0x004F,
    0x0050, 0x0051, 0x0052, 0x0053, 0x0054, 0x0055, 0x0056, 0x0057, 0x0058, 0x0059, 0x005A, 0x005B, 0x00A5, 0x005D, 0x005E, 0x005F,
    0x3092, 0x3042, 0x3044, 0x3046, 0x3048, 0x304A, 0x304B, 0x304D, 0x304F, 0x3051, 0x3053, 0x3055, 0x3057, 0x3059, 0x305B, 0x305D,
    0x305F, 0x3061, 0x3064, 0x3066, 0x3068, 0x306A, 0x306B, 0x306C, 0x306D, 0x306E, 0x306F, 0x3072, 0x3075, 0x3078, 0x307B, 0x307E,
    0x307F, 0x3080, 0x3081, 0x3082, 0x3084, 0x3086, 0x3088, 0x3089, 0x308A, 0x308B, 0x308C, 0x308D, 0x308F, 0x3093, 0x304C, 0x304E,
    0x3050, 0x3052, 0x3054, 0x3056, 0x3058, 0x305A, 0x305C, 0x305E, 0x3060, 0x3062, 0x3065, 0x3067, 0x3069, 0x3070, 0x3073, 0x3076,
    0x3079, 0x307C, 0x3071, 0x3074, 0x3077, 0x307A, 0x307D, 0x3041, 0x3043, 0x3045, 0x3047, 0x3049, 0x3083, 0x3085, 0x3087, 0x3063,
    0x30F2, 0x30A2, 0x30A4, 0x30A6, 0x30A8, 0x30AA, 0x30AB, 0x30AD, 0x30AF, 0x30B1, 0x30B3, 0x30B5, 0x30B7, 0x30B9, 0x30BB, 0x30BD,
    0x30BF, 0x30C1, 0x30C4, 0x30C6, 0x30C8, 0x30CA, 0x30CB, 0x30CC, 0x30CD, 0x30CE, 0x30CF, 0x30D2, 0x30D5, 0x30D8, 0x30DB, 0x30DE,
    0x30DF, 0x30E0, 0x30E1, 0x30E2, 0x30E4, 0x30E6, 0x30E8, 0x30E9, 0x30EA, 0x30EB, 0x30EC, 0x30ED, 0x30EF, 0x30F3, 0x30AC, 0x30AE,
    0x30B0, 0x30B2, 0x30B4, 0x30B6, 0x30B8, 0x30BA, 0x30BC, 0x30BE, 0x30C0, 0x30C2, 0x30C5, 0x30C7, 0x30C9, 0x30D0, 0x30D3, 0x30D6,
    0x30D9, 0x30DC, 0x30D1, 0x30D4, 0x30D7, 0x30DA, 0x30DD, 0x30A1, 0x30A3, 0x30A5, 0x30A7, 0x30A9, 0x30E3, 0x30E5, 0x30E7, 0x30C3,
};

static int hexv(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

void hotaru_init(Hotaru *h) {
    uint8_t *p = (uint8_t *)h;
    for (uint32_t i = 0; i < sizeof *h; i++) p[i] = 0;
}

void hotaru_clear(Hotaru *h) {
    for (int i = 0; i < HOTARU_MAIL; i++) h->mail[i] = h->have[i] = 0;
    for (int i = 0; i < HOTARU_FILE; i++) h->file[i] = h->fileHave[i] = 0;
    h->complete = 0; h->count = 0; h->way = -1; h->fileComplete = 0;
}

int hotaru_have(const Hotaru *h, int n) {
    for (int i = 0; i < n; i++) if (!h->have[i]) return 0;
    return 1;
}

/* ",123" を読む。だめなら -1 */
static int num(const char **pp) {
    const char *p = *pp; int v = 0, k = 0;
    if (*p++ != ',') return -1;
    for (; *p >= '0' && *p <= '9' && k < 5; p++, k++) v = v * 10 + (*p - '0');
    *pp = p;
    return k ? v : -1;
}

static int take(const char **pp, const char *want) {
    const char *p = *pp;
    while (*want) if (*p++ != *want++) return 0;
    *pp = p;
    return 1;
}

static int on_hello(Hotaru *h, const char *p) {
    if (!take(&p, ",HOTARU,MUSASHI-IR,")) return HT_NONE;
    uint32_t k = 0;
    while (*p && *p != ',') { if (k < sizeof h->fw - 1) h->fw[k++] = *p; p++; }
    h->fw[k] = 0;
    int v = num(&p);
    if (v < 0 || *p) return HT_NONE;
    h->hello = v == HOTARU_PROTO ? 1 : -1;
    return HT_HELLO;
}

static uint8_t crc8(const char *p, uint32_t n) {
    uint8_t c = 0;
    while (n--) {
        c ^= (uint8_t)*p++;
        for (int k = 0; k < 8; k++) c = (c & 0x80) ? (uint8_t)((c << 1) ^ 0x07) : (uint8_t)(c << 1);
    }
    return c;
}

static int on_line(Hotaru *h) {
    const char *p = h->line;
    uint32_t n = h->n;
    /* @…*XX */
    if (n < 5 || p[0] != '@' || p[n - 3] != '*') return HT_NONE;
    int a = hexv(p[n - 2]), b = hexv(p[n - 1]);
    uint8_t crc = crc8(p + 1, n - 4);
    if (a < 0 || b < 0 || crc != (uint8_t)(a << 4 | b)) return HT_NONE;
    h->line[n - 3] = 0;
    char kind = p[1];
    p += 2;
    if (kind == 'H') return on_hello(h, p);
    if (h->hello != 1) return HT_NONE;            /* 名乗る前の行は信じない */
    switch (kind) {
    case 'L': return *p ? HT_NONE : HT_LIGHT;
    case 'M': {
        int x = num(&p), y = num(&p), z = num(&p);
        if (x < 0 || x > 25 || y < 0 || y > x || z < 0 || *p) return HT_NONE;
        h->heard = x; h->reached = y; h->light = z;
        return HT_METER;
    }
    case 'B': {                                   /* ,<時刻 8 けた>,<（そこからの時間、長さ）4us きざみ 4 けたずつ> */
        if (*p++ != ',') return HT_NONE;
        uint32_t at = 0, v = 0; int k = 0;
        for (; k < 8; k++) { int x = hexv(*p); if (x < 0) return HT_NONE; p++; at = at << 4 | (uint32_t)x; }
        if (*p++ != ',' || !*p) return HT_NONE;
        for (k = 0; *p; k++) {
            int x = hexv(*p++);
            if (x < 0 || k >= 64) return HT_NONE;
            v = v << 4 | (uint32_t)x;
            if (k % 8 == 3) { h->at[k / 8] = at + v * 4; v = 0; }
            if (k % 8 == 7) { if (!v) return HT_NONE; h->len[k / 8] = v * 4; v = 0; }
        }
        if (k % 8) return HT_NONE;
        h->bursts = k / 8;
        return HT_BURST;
    }
    case 'G':
        if (*p) return HT_NONE;
        hotaru_clear(h);
        return HT_GO;
    case 'D': case 'F': {
        uint8_t *to = kind == 'F' ? h->file : h->mail, *have = kind == 'F' ? h->fileHave : h->have;
        int top = kind == 'F' ? HOTARU_FILE : HOTARU_MAIL;
        int at = num(&p);
        if (at < 0 || *p++ != ',') return HT_NONE;
        for (int i = at; *p; i++, p += 2) {
            int hi = hexv(p[0]), lo = hi < 0 ? -1 : hexv(p[1]);
            if (lo < 0 || i >= top) return HT_NONE;
            to[i] = (uint8_t)(hi << 4 | lo); have[i] = 1;
        }
        return HT_DATA;
    }
    case 'V':
        if (take(&p, ",REMOTE,1")) { if (*p) return HT_NONE; h->canBurst = 1; return HT_CAP; }
        if (take(&p, ",FILE,1")) { if (*p) return HT_NONE; h->canFile = 1; return HT_CAP; }
        if (take(&p, ",PINBALL,1")) { if (*p) return HT_NONE; h->canTrade = 1; return HT_CAP; }
        if (take(&p, ",GIFT,1")) { if (*p) return HT_NONE; h->canGift = 1; return HT_CAP; }
        if (!take(&p, ",SEND,1") || *p) return HT_NONE;
        h->canSend = 1;
        return HT_CAP;
    case 'K': case 'E': case 'Q': case 'U': case 'W': {
        int v = num(&p);
        if (v < 0 || *p) return HT_NONE;
        if (kind == 'K') { h->ack = v; return HT_ACK; }
        if (kind == 'U' || kind == 'W') { h->way = v; return kind == 'U' ? HT_AGAIN : HT_CAP; }
        if (kind == 'Q') { h->traded = v; return HT_TRADED; }
        h->sent = v;
        return HT_SENT;
    }
    case 'N': {
        int r = num(&p), s = num(&p), f = num(&p), all = 1;
        if (r < 0 || s < 0 || f < 0 || *p) return HT_NONE;
        for (int i = 0; i < HOTARU_FILE; i++) all &= h->fileHave[i];
        h->fileResult = r; h->steps = s; h->fixed = f;
        h->fileComplete = r == 0 && all;
        return HT_FILE;
    }
    case 'R': {
        int r = num(&p), s = num(&p), f = num(&p), c = num(&p);
        if (r < 0 || s < 0 || f < 0 || c < 0 || c > HOTARU_MAIL || *p) return HT_NONE;
        h->result = r; h->steps = s; h->fixed = f; h->count = c;
        h->complete = r == 0 && c == HOTARU_MAIL && hotaru_have(h, HOTARU_MAIL);
        return HT_RESULT;
    }
    }
    return HT_NONE;
}

int hotaru_feed(Hotaru *h, uint8_t c) {
    if (c == '\r') return HT_NONE;
    if (c == '\n') {
        int ev = HT_NONE;
        if (h->over) h->bad++;
        else if (h->n) {
            h->line[h->n] = 0;
            ev = on_line(h);
            if (ev == HT_NONE) h->bad++;
        }
        h->n = 0; h->over = 0;
        return ev;
    }
    if (c == '@') { h->n = 0; h->over = 0; }      /* 前の行の途中でも、ここから新しい行 */
    if (h->n < sizeof h->line - 1) h->line[h->n++] = (char)c;
    else h->over = 1;
    return HT_NONE;
}

static int is_kana(uint16_t c) { return (c >= 0x3041 && c <= 0x3093) || (c >= 0x30A1 && c <= 0x30F3) || c == 0x30FC; }

int hotaru_text(const uint8_t *src, int n, uint16_t *out) {
    while (n && src[n - 1] == 0x20) n--;
    for (int i = 0; i < n; i++) {
        uint16_t c = KISS_CHARS[src[i]];
        /* 長音とマイナスは同じ番号。かなのすぐ後なら長音 */
        if (c == '-' && i && is_kana(out[i - 1])) c = 0x30FC;
        /* ゲームの「,」は「、」の形をしている。かなのすぐ後なら読点（数字の 1,000 はそのまま） */
        if (c == ',' && i && is_kana(out[i - 1])) c = 0x3001;
        out[i] = c;
    }
    out[n] = 0;
    return n;
}

/* 1 文字を手紙の番号にする。だめなら -1 */
static int encode_char(uint16_t c, uint16_t before) {
    if (c == 0x30FC) return is_kana(before) ? '-' : -1;    /* 長音は、かなのすぐ後だけ（ほかではマイナスに見えてしまう） */
    if (c == 0x25A1) return 0;                             /* 受け取った手紙に入っていた、名前のない文字 */
    if (c == 0x3000) c = ' ';
    if (c >= 0xFF01 && c <= 0xFF5E) c = (uint16_t)(c - 0xFEE0);          /* 全角の英数字と記号 */
    if (c == 0x301C) c = '~';
    if (c == 0x3001 || c == 0xFF64) c = ',';                /* 、：ゲームでも「、」の形で出る */
    if (c == 0x3002 || c == 0xFF61) c = '.';                /* 。：ゲームに丸はない。同じ役目の「.」にする */
    if (c == 0xFFE5) c = 0xA5;
    for (int i = 1; i < 256; i++) if (KISS_CHARS[i] == c) return i;
    return -1;
}

int hotaru_encode(const uint16_t *title, const uint16_t *body, uint8_t *mail, uint16_t *bad) {
    for (int i = 0; i < HOTARU_MAIL; i++) mail[i] = ' ';
    int any = 0, n = 0;
    for (uint16_t b = 0; *title; b = *title++) {
        int k = encode_char(*title, b);
        if (k < 0) { *bad = *title; return HE_CHAR; }
        if (n >= HOTARU_TITLE) { if (k == ' ') continue; return HE_TITLE; }
        mail[n++] = (uint8_t)k; any |= k != ' ';
    }
    int row = 0, col = 0;
    for (uint16_t b = 0; *body; b = *body++) {
        if (*body == '\r') continue;
        if (*body == '\n') { row++; col = 0; continue; }
        int k = encode_char(*body, b);
        if (k < 0) { *bad = *body; return HE_CHAR; }
        if (col >= HOTARU_COLS) { if (k == ' ') continue; row++; col = 0; }
        if (row >= HOTARU_ROWS) { if (k == ' ') continue; return HE_BODY; }
        mail[HOTARU_COLS * (row + 1) + col++] = (uint8_t)k; any |= k != ' ';
    }
    return any ? HE_OK : HE_EMPTY;
}

/* ------------------------------------------------------------------ 送る */

#define ACK_START 200
#define ACK_STOP  201
#define ACK_TRADE 202
#define ACK_GIFT  203
#define POST_WAIT_MS 500u      /* [仮] 返事を待つ長さ。Uno が光を見ている 0.2 秒は、返事ができない */
#define POST_TRIES   12        /* [仮] */

void hotaru_post_begin(HotaruPost *p, const uint8_t *mail) {
    hotaru_trade_begin(p, mail, HOTARU_MAIL);
    p->go = 'S';
}

void hotaru_trade_begin(HotaruPost *p, const uint8_t *data, int n) {
    p->state = HP_LOAD; p->at = 0; p->tries = 0; p->due = 0; p->go = 'P';
    for (int i = 0; i < HOTARU_MAIL; i++) p->mail[i] = i < n ? data[i] : 0;
}

void hotaru_gift_begin(HotaruPost *p, const uint8_t *data, int n) { hotaru_trade_begin(p, data, n); p->go = 'O'; }

void hotaru_post_stop(HotaruPost *p) {
    if (p->state == HP_IDLE) return;
    p->state = HP_STOP; p->tries = 0; p->due = 0;
}

void hotaru_post_listening(HotaruPost *p) { if (p->state == HP_STOP) p->due = 0; }

void hotaru_post_ack(HotaruPost *p, int v) {
    if (p->state == HP_LOAD && v == p->at) {
        p->at += 16;
        if (p->at >= HOTARU_MAIL) p->state = HP_START;
    } else if (p->state == HP_START && v == (p->go == 'P' ? ACK_TRADE : p->go == 'O' ? ACK_GIFT : ACK_START)) p->state = HP_RUN;
    else if (p->state == HP_STOP && v == ACK_STOP) p->state = HP_IDLE;
    else return;
    p->tries = 0; p->due = 0;
}

int hotaru_post_next(HotaruPost *p, uint64_t now, char *out) {
    static const char HEX[] = "0123456789ABCDEF";
    if (p->state == HP_IDLE || p->state == HP_RUN || now < p->due) return 0;
    if (p->tries++ >= POST_TRIES) { p->state = HP_IDLE; return -1; }
    p->due = now + POST_WAIT_MS;
    int n = 0;
    out[n++] = '@';
    if (p->state == HP_LOAD) {
        out[n++] = 'T'; out[n++] = ',';
        if (p->at >= 100) out[n++] = (char)('0' + p->at / 100);
        if (p->at >= 10) out[n++] = (char)('0' + p->at / 10 % 10);
        out[n++] = (char)('0' + p->at % 10);
        out[n++] = ',';
        for (int i = p->at; i < p->at + 16 && i < HOTARU_MAIL; i++) { out[n++] = HEX[p->mail[i] >> 4]; out[n++] = HEX[p->mail[i] & 15]; }
    } else out[n++] = p->state == HP_START ? p->go : 'C';
    uint8_t crc = crc8(out + 1, (uint32_t)n - 1);
    out[n++] = '*'; out[n++] = HEX[crc >> 4]; out[n++] = HEX[crc & 15]; out[n++] = '\n';
    return n;
}
