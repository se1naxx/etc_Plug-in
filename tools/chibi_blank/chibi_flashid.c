/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
 * etc_Plug-in: MusashiGB の公式プラグイン集 / official plugins for MusashiGB */
/* chibi_flashid.c — カートのフラッシュに、名前（ID）だけを聞く小さな道具（Windows の黒い窓で動く）
 * 消す命令と書く命令は、この道具には入っていない。 */
#include "flash_id.h"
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

static void row(const char *what, const uint8_t *v) {
    char b[300]; CdjStr s;
    static const uint8_t at[4] = { 0x00, 0x02, 0x1C, 0x1E };
    cdj_str_init(&s, b, sizeof b);
    cdj_str_s(&s, what);
    for (int i = 0; i < 4; i++) { cdj_str_s(&s, " "); hex(&s, v[at[i]], 2); }
    say(b);
}

void start(void);
void start(void) {
    char name[16], b[260], err[160]; CdjStr s; uint16_t w[64]; uint32_t n; int r;
    GbxIo io; GbxInfo inf; SYSTEMTIME t; static FlashId f;
    hOut = GetStdHandle((DWORD)-11); hIn = GetStdHandle((DWORD)-10);
    cdj_str_init(&N, note, sizeof note);
    say("フラッシュの名前を聞く道具（チビ用） 0.1.1");
    say("名前を聞くだけです。消す命令と書く命令は、入っていません。");
    say("カートは 5V で動かします。チップの写真と導通で、5V でよいと確かめたカートだけにしてください。");
    show("\nMusashiGB を閉じて、チビに透明のカートを差してから、チビの COM の番号を入れてください（例：3）\nCOM");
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
    say("チビを見つけました。");
    show("控えを取った透明のカートで、5V でよければ、Enter で聞きます。やめる時は、何か文字を入れて Enter を押してください。\n");
    if (ask(w, 64)) { say("やめました。カートには何もしていません。"); cdj_port_close(p); leave(1); }
    GetLocalTime(&t);
    r = flash_id_read(&io, &f);
    cdj_port_close(p);
    if (r) {
        say(r == GBX_E_TIMEOUT ? "途中で、チビが答えなくなりました。" : "途中で、チビとの通信に失敗しました。");
        say("カートを一度抜いて、差しなおしてから、もう一度ためしてください。");
    } else {
        show("\n");
        row("聞く前　　　　：", f.before);
        row("聞いた時　　　：", f.raw[0]);
        if (f.kind == FLASH_ID_NONE || f.swapped) row("入れ替えて聞いた時：", f.raw[1]);
        if (f.kind == FLASH_ID_W29GL032CB) {
            say("結果：W29GL032CB（4MB、下からの形）と答えました。ぴったり合いました。");
            say(f.swapped ? "線　：D0 と D1 が入れ替わっています。" : "線　：まっすぐです。");
        } else if (f.kind == FLASH_ID_OTHER) say("結果：何か答えましたが、W29GL032CB ではありません。ここで止めます。");
        else say("結果：答えませんでした。ここで止めます。");
        say(f.restored ? "もどり：聞く前と同じ中身が見えています。" : "もどり：聞く前と違う中身が見えています。カートを抜いて、差しなおしてください。");
    }
    int ok = save(&t, "_id.txt", note, N.len);
    show(ok ? "\nこの道具と同じ場所に、blank_（日付）_id.txt を残しました。\n" : "\n結果のファイルを残せませんでした。この窓の写真を撮ってください。\n");
    leave(!r && f.kind == FLASH_ID_W29GL032CB && f.restored ? 0 : 1);
}
