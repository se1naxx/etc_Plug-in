/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
 * etc_Plug-in: MusashiGB の公式プラグイン集 / official plugins for MusashiGB */
/* chibi_blank.c — ブランクカートの最初の控えを取る、小さな道具（Windows の黒い窓で動く）
 *
 * 2 回読んで（2 回目は後ろから）、比べて、ファイルに残す。カートには何も書きこまない。
 * 残すファイルは .bin。ふつうのゲームではないので、MusashiGB の一覧に出ない名前にしている。 */
#include "blank_core.h"
#include "cdj_port.h"
#include "cdj_proto.h"

typedef void *HANDLE;
typedef uint32_t DWORD;
typedef int BOOL;
#define WINAPI __stdcall
#define IMPORT __declspec(dllimport)
IMPORT HANDLE WINAPI CreateFileW(const uint16_t *, DWORD, DWORD, void *, DWORD, DWORD, HANDLE);
IMPORT BOOL WINAPI CloseHandle(HANDLE);
IMPORT BOOL WINAPI WriteFile(HANDLE, const void *, DWORD, DWORD *, void *);
IMPORT HANDLE WINAPI GetStdHandle(DWORD);
IMPORT BOOL WINAPI WriteConsoleW(HANDLE, const void *, DWORD, DWORD *, void *);
IMPORT BOOL WINAPI ReadConsoleW(HANDLE, void *, DWORD, DWORD *, void *);
IMPORT DWORD WINAPI GetModuleFileNameW(void *, uint16_t *, DWORD);
IMPORT int WINAPI MultiByteToWideChar(uint32_t, DWORD, const char *, int, uint16_t *, int);
typedef struct { uint16_t y, mo, dow, d, h, mi, s, ms; } SYSTEMTIME;
IMPORT void WINAPI GetLocalTime(SYSTEMTIME *);
IMPORT __declspec(noreturn) void WINAPI ExitProcess(uint32_t);

static uint8_t A[BLANK_SIZE], B[BLANK_SIZE];
static char note[4096];                     /* 窓に出した文を、そのままファイルにも残す */
static CdjStr N;
static HANDLE hOut, hIn;

static void show(const char *s) {
    uint16_t w[600]; DWORD d;
    int n = MultiByteToWideChar(65001, 0, s, -1, w, 600);
    if (n > 1) WriteConsoleW(hOut, w, (DWORD)n - 1, &d, 0);
}
static void say(const char *s) { show(s); show("\n"); cdj_str_s(&N, s); cdj_str_s(&N, "\r\n"); }
static uint32_t ask(uint16_t *w, uint32_t cap) {
    DWORD n = 0;
    if (!ReadConsoleW(hIn, w, cap - 1, &n, 0) || !n) { w[0] = 0; return 0xFFFFFFFFu; }   /* 読めない時は「Enter だけ」と区別する */
    while (n && (w[n - 1] == '\r' || w[n - 1] == '\n' || w[n - 1] == ' ')) n--;
    w[n] = 0;
    return n;
}
static __declspec(noreturn) void leave(uint32_t code) {
    uint16_t w[64];
    show("\nEnter を押すと、窓を閉じます。\n");
    ask(w, 64);
    ExitProcess(code);
}

static int lastWasWrite;                    /* L1 は受け取りの箱が小さいので、命令が続く時は少し空ける（チビと同じ） */
static int io_write(void *c, const uint8_t *b, uint32_t n) {
    if (lastWasWrite) cdj_port_sleep_ms(1);
    lastWasWrite = 1;
    return cdj_port_write(c, b, n);
}
static int io_read(void *c, uint8_t *b, uint32_t cap, uint32_t w) { lastWasWrite = 0; return cdj_port_read(c, b, cap, w); }

static int pass;
static void tick(uint32_t done) {
    char b[96]; CdjStr s;
    if (done % 4) return;
    cdj_str_init(&s, b, sizeof b);
    cdj_str_s(&s, "\r"); cdj_str_u(&s, (uint64_t)pass); cdj_str_s(&s, " 回目："); cdj_str_u(&s, done * 100 / BLANK_BANKS); cdj_str_s(&s, "%   ");
    show(b);
}

static void hex(CdjStr *s, uint32_t v, int digits) {
    char t[2] = { 0, 0 };
    while (digits--) { t[0] = "0123456789ABCDEF"[(v >> (digits * 4)) & 15]; cdj_str_s(s, t); }
}
static void two(uint16_t *w, uint32_t *n, uint32_t v) { w[(*n)++] = (uint16_t)('0' + v / 10 % 10); w[(*n)++] = (uint16_t)('0' + v % 10); }

/* この道具と同じ場所に、日付と時刻の名前で残す。同じ名前があれば、上書きせずにやめる */
static int save(const SYSTEMTIME *t, const char *tail, const void *data, uint32_t len) {
    uint16_t w[600];
    uint32_t n = GetModuleFileNameW(0, w, 520);
    if (!n || n >= 520) return 0;
    while (n && w[n - 1] != '\\') n--;
    for (const char *q = "blank_"; *q; q++) w[n++] = (uint8_t)*q;
    two(w, &n, t->y / 100u); two(w, &n, t->y % 100u); two(w, &n, t->mo); two(w, &n, t->d); w[n++] = '_';
    two(w, &n, t->h); two(w, &n, t->mi); two(w, &n, t->s);
    for (const char *q = tail; *q; q++) w[n++] = (uint8_t)*q;
    w[n] = 0;
    HANDLE f = CreateFileW(w, 0x40000000u, 0, 0, 1 /* CREATE_NEW */, 0x80, 0);
    if (f == (HANDLE)(intptr_t)-1) return 0;
    DWORD done = 0;
    BOOL ok = WriteFile(f, data, len, &done, 0) && done == len;
    return CloseHandle(f) && ok;
}

static void bad(CdjPort *p, int r, const char *what) {
    char b[200]; CdjStr s;
    cdj_str_init(&s, b, sizeof b);
    cdj_str_s(&s, "\n"); cdj_str_s(&s, what);
    cdj_str_s(&s, r == GBX_E_TIMEOUT ? "（チビが答えません）" : "（チビとの通信に失敗しました）");
    say(b);
    say("何も残していません。USB とカートを見て、もう一度ためしてください。");
    cdj_port_close(p);
    leave(1);
}

static void report(const uint8_t *buf) {
    BlankLook k; char b[240]; CdjStr s;
    blank_look(buf, &k);
    cdj_str_init(&s, b, sizeof b);
    if (k.same) {
        cdj_str_s(&s, "中身：全部が "); hex(&s, k.value, 2); cdj_str_s(&s, " でした。"); say(b);
        say("空のカートか、差しこみが浅いかは、これだけでは分かりません。大きさも、まだ分かりません。");
        return;
    }
    cdj_str_s(&s, "中身：FF だけではないバンクが、"); cdj_str_u(&s, k.used); cdj_str_s(&s, " / 256 ありました。"); say(b);
    say(k.header ? "先頭：ゲームのヘッダーの形があります（何か入っています）。" : "先頭：ゲームのヘッダーの形は、ありません。");
    cdj_str_init(&s, b, sizeof b);
    if (k.flat) {
        cdj_str_s(&s, "くり返し：1 番から 255 番のバンクは、全部 "); hex(&s, k.fill, 2); cdj_str_s(&s, " でした。"); say(b);
        say("空いているだけか、バンクが切り替わっていないかは、これだけでは分かりません。");
    } else if (k.rest) {
        say("注意：1 番から 255 番のバンクが、全部同じ中身です。バンクが切り替わっていないかもしれません。");
        say("この控えは、まだ信用できません。MBC5 ではないか、差しこみが悪いことがあります。");
    } else if (k.period < BLANK_SIZE) {
        cdj_str_s(&s, "くり返し："); cdj_str_u(&s, k.period / 1024); cdj_str_s(&s, "KB ごとに、同じ中身がくり返します。本当の大きさは、4MB より小さいかもしれません。"); say(b);
    } else say("くり返し：見つかりませんでした。");
}

void start(void);
void start(void) {
    char name[16], b[260], err[160]; CdjStr s; uint16_t w[64]; uint32_t n, first, d; int r;
    GbxIo io; GbxInfo inf; SYSTEMTIME t;
    hOut = GetStdHandle((DWORD)-11); hIn = GetStdHandle((DWORD)-10);
    cdj_str_init(&N, note, sizeof note);
    say("まっさらカートの控え（チビ用） 0.1.1");
    say("カートを読むだけの道具です。カートには、何も書きこみません。");
    say("売り場の表示から、MBC5・4MB と仮定して読みます。");
    show("\nMusashiGB を閉じて、チビにカートを差してから、チビの COM の番号を入れてください（例：3）\nCOM");
    n = ask(w, 64);
    uint32_t c = 0;
    if (!n || n > 3) c = 0; else for (uint32_t i = 0; i < n; i++) { if (w[i] < '0' || w[i] > '9') { c = 0; break; } c = c * 10 + (w[i] - '0'); }
    if (!c) { say("番号だけを入れてください。何もしていません。"); leave(1); }
    cdj_str_init(&s, name, sizeof name); cdj_str_s(&s, "COM"); cdj_str_u(&s, c);

    CdjPort *p = cdj_port_open(name, GBX_BAUD, err, sizeof err);
    if (!p) { cdj_str_init(&s, b, sizeof b); cdj_str_s(&s, name); cdj_str_s(&s, "："); cdj_str_s(&s, err); say(b); leave(1); }
    io.ctx = p; io.write = io_write; io.read = io_read; io.now = cdj_port_now_ms;
    if (gbx_query(&io, &inf) || !gbx_info_supported(&inf)) {
        say("この番号の機械は、チビ（GBxCart RW v1.3、L1）として答えませんでした。カートには何もしていません。");
        cdj_port_close(p); leave(1);
    }
    say("チビを見つけました（GBxCart RW v1.3、L1）。カートは、まだ読んでいません。");
    say("カートは 5V で読みます。チップの写真で、5V でよいと確かめたカートだけにしてください。");
    show("カートと電圧がよければ Enter で始めます。やめる時は、何か文字を入れて Enter を押してください。\n");
    if (ask(w, 64)) { say("やめました。カートは読んでいません。"); cdj_port_close(p); leave(1); }
    say("2 回読みます。抜かずに待ってください。");
    GetLocalTime(&t);

    uint64_t t0 = cdj_port_now_ms(p);
    uint32_t again = 0;
    pass = 1; if ((r = blank_read(&io, A, 0, tick))) bad(p, r, "1 回目を読めません");
    again += gbx_stat.retries;
    pass = 2; if ((r = blank_read(&io, B, 1, tick))) bad(p, r, "2 回目を読めません");
    again += gbx_stat.retries;
    uint64_t sec = (cdj_port_now_ms(p) - t0) / 1000;
    cdj_port_close(p);

    show("\n\n");
    d = blank_diff(A, B, BLANK_SIZE, &first);
    cdj_str_init(&s, b, sizeof b);
    if (!d) say("結果：1 回目と 2 回目（後ろから読んだ分）は、全部同じでした。");
    else {
        cdj_str_s(&s, "結果：1 回目と 2 回目が、"); cdj_str_u(&s, d); cdj_str_s(&s, " バイト違います。最初に違う所は 0x"); hex(&s, first, 6); cdj_str_s(&s, " です。"); say(b);
        say("この控えは、まだ信用できません。差しこみと端子を見て、もう一度読んでください。");
    }
    report(A);
    cdj_str_init(&s, b, sizeof b);
    cdj_str_s(&s, "CRC32：1 回目 "); hex(&s, blank_crc32(A, BLANK_SIZE), 8); cdj_str_s(&s, "、2 回目 "); hex(&s, blank_crc32(B, BLANK_SIZE), 8); say(b);
    cdj_str_init(&s, b, sizeof b);
    cdj_str_s(&s, "かかった時間 "); cdj_str_u(&s, sec); cdj_str_s(&s, " 秒、読み直し "); cdj_str_u(&s, again); cdj_str_s(&s, " 回"); say(b);

    int ok = save(&t, "_1.bin", A, BLANK_SIZE);
    ok &= save(&t, "_2.bin", B, BLANK_SIZE);
    ok &= save(&t, ".txt", note, N.len);
    show(ok ? "\nこの道具と同じ場所に、blank_（日付）の名前で 3 つ残しました（1 回目、2 回目、この結果）。\n"
            : "\n残せないファイルがありました。書きこめる場所（デスクトップなど）に置いて、もう一度ためしてください。\n");
    leave(ok && !d ? 0 : 1);
}
