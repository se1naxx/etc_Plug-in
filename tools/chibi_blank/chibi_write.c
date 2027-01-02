/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
 * etc_Plug-in: MusashiGB の公式プラグイン集 / official plugins for MusashiGB */
/* chibi_write.c — W29GL032CB の付いたカートを、消して書く道具（Windows の黒い窓で動く）
 *
 * 名前（ID）が合う → 今の中身を 2 回読んで、控えをファイルに残す（書くと答えた時）→ 書く物を見せて聞く（Enter だけなら、やめる）→ 消す → 書く → 4MB 全部を読んでくらべる。
 * どれか 1 つでも合わなければ、カートの中身を変える前に止まる。 */
#include "flash_write.h"
#include <stddef.h>
#include "cdj_port.h"
#include "cdj_proto.h"

void *memset(void *d, int c, size_t n);
typedef void *HANDLE;
typedef uint32_t DWORD;
typedef int BOOL;
#define WINAPI __stdcall
#define IMPORT __declspec(dllimport)
IMPORT HANDLE WINAPI CreateFileW(const uint16_t *, DWORD, DWORD, void *, DWORD, DWORD, HANDLE);
IMPORT BOOL WINAPI CloseHandle(HANDLE);
IMPORT BOOL WINAPI ReadFile(HANDLE, void *, DWORD, DWORD *, void *);
IMPORT BOOL WINAPI QueryPerformanceCounter(int64_t *);
IMPORT BOOL WINAPI QueryPerformanceFrequency(int64_t *);
IMPORT BOOL WINAPI WriteFile(HANDLE, const void *, DWORD, DWORD *, void *);
IMPORT HANDLE WINAPI GetStdHandle(DWORD);
IMPORT BOOL WINAPI WriteConsoleW(HANDLE, const void *, DWORD, DWORD *, void *);
IMPORT BOOL WINAPI ReadConsoleW(HANDLE, void *, DWORD, DWORD *, void *);
IMPORT DWORD WINAPI GetModuleFileNameW(void *, uint16_t *, DWORD);
IMPORT int WINAPI MultiByteToWideChar(uint32_t, DWORD, const char *, int, uint16_t *, int);
typedef struct { uint16_t y, mo, dow, d, h, mi, s, ms; } SYSTEMTIME;
IMPORT void WINAPI GetLocalTime(SYSTEMTIME *);
typedef struct {
    DWORD size; HANDLE owner, inst; const uint16_t *filter; uint16_t *cust; DWORD ncust, ifilter;
    uint16_t *file; DWORD nfile; uint16_t *ftitle; DWORD nftitle; const uint16_t *dir, *title; DWORD flags;
    uint16_t foff, fext; const uint16_t *defext; intptr_t data; void *hook; const uint16_t *tmpl; void *res; DWORD dres, flagsEx;
} OFN;
_Static_assert(sizeof(OFN) == 152, "OFN");
IMPORT BOOL WINAPI GetOpenFileNameW(OFN *);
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

/* L1 は受け取りの箱が小さいので、命令が続く時は 2ms 空ける。
 * Sleep(1) は機械によって 15ms も待つので、時計を見て待つ（書く命令は 6 万回ほどある） */
static int lastWasWrite;
static int64_t lastAt, qpf;
static int io_write(void *c, const uint8_t *b, uint32_t n) {
    int64_t t;
    if (lastWasWrite) do QueryPerformanceCounter(&t); while (t - lastAt < qpf / 500);
    lastWasWrite = 1;
    int r = cdj_port_write(c, b, n);
    QueryPerformanceCounter(&lastAt);
    return r;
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

static uint8_t backup[BLANK_SIZE], game[BLANK_SIZE], now[BLANK_SIZE], want[BLANK_SIZE];
static uint8_t er[FW_SECTORS], wt[FW_SECTORS];
static const char *what;
static void percent(uint32_t done, uint32_t total) {
    char b[96]; CdjStr s;
    static uint32_t last = 999;
    uint32_t p = total ? done * 100 / total : 100;
    if (p == last) return;
    last = p;
    cdj_str_init(&s, b, sizeof b);
    cdj_str_s(&s, "\r"); cdj_str_s(&s, what); cdj_str_s(&s, "："); cdj_str_u(&s, p); cdj_str_s(&s, "%   ");
    show(b);
}
static void rtick(uint32_t d) { percent(d, BLANK_BANKS); }
static void wtick(int st, uint32_t d, uint32_t t) {
    static int was = -1;
    if (st != was) { was = st; show("\n"); }
    what = st ? "書いています" : "消しています"; percent(d, t);
}

/* 戻り値：読んだ大きさ。0 = 選ばなかった、読めない、4MB より大きい */
static uint32_t load(const uint16_t *title, uint8_t *to) {
    static uint16_t file[600]; OFN o; uint32_t n = 0; DWORD d; uint8_t more;
    memset(&o, 0, sizeof o); file[0] = 0;
    o.size = sizeof o; o.file = file; o.nfile = 600; o.title = title;
    o.flags = 0x1000 | 0x800 | 0x4;                 /* ある物だけ、読み取り専用の印は出さない */
    if (!GetOpenFileNameW(&o)) return 0;
    HANDLE f = CreateFileW(file, 0x80000000u, 1, 0, 3, 0x80, 0);
    if (f == (HANDLE)(intptr_t)-1) return 0;
    while (n < BLANK_SIZE && ReadFile(f, to + n, BLANK_SIZE - n, &d, 0) && d) n += d;
    if (n == BLANK_SIZE && ReadFile(f, &more, 1, &d, 0) && d) n = 0;
    CloseHandle(f);
    return n;
}

static CdjPort *P; static SYSTEMTIME T;
/* カートに触ったあとの終わり方。結果のファイルを残す */
static __declspec(noreturn) void finish(uint32_t code) {
    if (P) cdj_port_close(P);
    show(save(&T, "_write.txt", note, N.len) ? "\nこの道具と同じ場所に、blank_（日付）_write.txt を残しました。\n"
                                            : "\n結果のファイルを残せませんでした。この窓の写真を撮ってください。\n");
    leave(code);
}
static int word(const uint16_t *w, int n, const char *k) {
    int i = 0;
    while (i < n && k[i] && (w[i] | 32) == k[i]) i++;
    return i == n && !k[i];
}
static void io_bad(int r) { say(r == GBX_E_TIMEOUT ? "チビが答えなくなりました。" : "チビとの通信に失敗しました。"); }
static void untouched(void) { say("ここで止めます。カートの中身は、何も変えていません。"); }

void start(void);
void start(void) {
    char name[16], b[300], err[160]; CdjStr s; uint16_t w[64]; uint32_t n, len, i; int r;
    GbxIo io; GbxInfo inf; static FlashId f; FwGame g; char old[17];
    hOut = GetStdHandle((DWORD)-11); hIn = GetStdHandle((DWORD)-10);
    QueryPerformanceFrequency(&qpf);
    cdj_str_init(&N, note, sizeof note);
    say("カートを消して書く道具（チビ用） 0.3.0");
    say("W29GL032CB の付いた、書いてよいカート（透明の殻）だけに使ってください。");
    say("カートは 5V で動かします。チップの写真と導通で、5V でよいと確かめたカートだけにしてください。");
    show("\nMusashiGB を閉じて、チビに透明のカートを差してから、チビの COM の番号を入れてください（例：3）\nCOM");
    n = ask(w, 64);
    uint32_t c = 0;
    if (!n || n > 3) c = 0; else for (i = 0; i < n; i++) { if (w[i] < '0' || w[i] > '9') { c = 0; break; } c = c * 10 + (w[i] - '0'); }
    if (!c) { say("番号だけを入れてください。何もしていません。"); leave(1); }

    show("\n書くゲーム（.gb）を選んでください。\n");
    len = load(L"書くゲーム（.gb）を選ぶ", game);
    if (!len) { say("書くゲームを選べませんでした。カートには何もしていません。"); leave(1); }
    fw_game_look(game, len, game, &g);
    if (g.why) {
        say(g.why == FW_GAME_SIZE ? "ゲームの大きさが、ヘッダーの表示と合いません。" : g.why == FW_GAME_HEADER ? "ゲームのヘッダーのチェックサムが合いません。"
            : g.why == FW_GAME_MAPPER ? "このゲームのマッパーは、このカート（MBC5）と合いません。" : "このゲームのセーブは、このカート（32KB）と合いません。");
        say("カートには何もしていません。"); leave(1);
    }

    cdj_str_init(&s, name, sizeof name); cdj_str_s(&s, "COM"); cdj_str_u(&s, c);
    P = cdj_port_open(name, GBX_BAUD, err, sizeof err);
    if (!P) { cdj_str_init(&s, b, sizeof b); cdj_str_s(&s, name); cdj_str_s(&s, "："); cdj_str_s(&s, err); say(b); leave(1); }
    io.ctx = P; io.write = io_write; io.read = io_read; io.now = cdj_port_now_ms;
    if (gbx_query(&io, &inf) || !gbx_info_supported(&inf)) {
        say("この番号の機械は、チビ（GBxCart RW v1.3、L1）として答えませんでした。カートには何もしていません。");
        cdj_port_close(P); leave(1);
    }
    say("チビを見つけました。カートは、まだ読んでいません。");
    show("書いてよい透明のカートで、5V でよければ、Enter で始めます（まだ消しません）。やめる時は、何か文字を入れて Enter を押してください。\n");
    if (ask(w, 64)) { say("やめました。カートには何もしていません。"); cdj_port_close(P); leave(1); }
    GetLocalTime(&T);
    if ((r = flash_id_read(&io, &f))) { io_bad(r); untouched(); finish(1); }
    if (f.kind != FLASH_ID_W29GL032CB || f.swapped || !f.restored) {
        say("フラッシュの名前が、W29GL032CB とぴったり合いません（合う形は 01 7E 1A 00）。");
        row("聞く前　　　　：", f.before);
        row("聞いた時　　　：", f.raw[0]);
        if (f.kind == FLASH_ID_NONE || f.swapped) row("入れ替えて聞いた時：", f.raw[1]);
        say(f.restored ? "もどり：聞く前と同じ中身が見えています。" : "もどり：聞く前と違う中身が見えています。");
        say("差しこみが浅いと、こうなることがあります。カートを抜いて、まっすぐ差しなおして、もう一度ためしてください。");
        untouched(); finish(1);
    }
    say("フラッシュ：W29GL032CB。ぴったり合いました。");

    /* 今の中身を 2 回読む。2 回が全部同じ時だけ、それを控えにする */
    uint32_t first;
    what = "今の中身を読んでいます（1 回目）";
    gbx_stat_reset();
    if ((r = blank_read(&io, now, 0, rtick))) { show("\n"); io_bad(r); untouched(); finish(1); }
    show("\n");
    what = "今の中身を読んでいます（2 回目）";
    if ((r = blank_read(&io, backup, 1, rtick))) { show("\n"); io_bad(r); untouched(); finish(1); }
    show("\n");
    n = blank_diff(now, backup, BLANK_SIZE, &first);
    if (n) {
        cdj_str_init(&s, b, sizeof b);
        cdj_str_s(&s, "1 回目と 2 回目が、"); cdj_str_u(&s, n); cdj_str_s(&s, " バイト違います。カートを抜いて、差しなおしてください。"); say(b);
        untouched(); finish(1);
    }
    say("今の中身：2 回読んで、全部同じでした。");
    fw_game_look(game, len, now, &g);
    int none = 1;                                   /* 今のカートに、写せるロゴがあるか */
    for (i = 0x104; i < 0x134; i++) if (now[i] != 0x00 && now[i] != 0xFF) none = 0;
    if (g.logoBlank && !none) for (i = 0x104; i < 0x134; i++) game[i] = now[i];
    fw_make_want(want, game, len);
    uint32_t ne = fw_plan(now, want, er, wt);
    say("");
    for (i = 0; i < 16 && now[0x134 + i] >= 0x20 && now[0x134 + i] < 0x7F; i++) old[i] = (char)now[0x134 + i];
    old[i] = 0;
    cdj_str_init(&s, b, sizeof b);
    cdj_str_s(&s, "今入っている物："); cdj_str_s(&s, old[0] ? old : "（題名なし）"); cdj_str_s(&s, "、CRC32 "); hex(&s, blank_crc32(now, BLANK_SIZE), 8); say(b);
    cdj_str_init(&s, b, sizeof b);
    cdj_str_s(&s, "書くゲーム："); cdj_str_s(&s, g.title[0] ? g.title : "（題名なし）"); cdj_str_s(&s, "（"); cdj_str_u(&s, len / 1024); cdj_str_s(&s, "KB、マッパー "); hex(&s, g.type, 2);
    cdj_str_s(&s, "、セーブ "); cdj_str_s(&s, g.ramCode == 0 ? "なし" : g.ramCode == 3 ? "32KB" : "8KB 以下"); cdj_str_s(&s, "）"); say(b);
    if (g.logoBlank && none) say("ロゴ：このゲームにも、今のカートにも入っていません。本物のゲームボーイでは起動しません。");
    else if (g.logoBlank) say("ロゴ：このゲームには入っていないので、今のカートに入っている分を写します。");
    else if (!g.logoSame) say("ロゴ：カートの物と違います。本物のゲームボーイでは、起動しないかもしれません。");
    cdj_str_init(&s, b, sizeof b);
    cdj_str_s(&s, "消す区画："); cdj_str_u(&s, ne); cdj_str_s(&s, " / 71。前の中身は、全部消えます。"); say(b);
    say("RAM（セーブの場所）には、何もしません。");
    if (g.type >= 0x1C && g.type <= 0x1E) say("振動：振動つきのゲームです。カートに振動の部品がなければ、ふるえません。");
    if (g.type == 0x1B || g.type == 0x1E) say("セーブ：カートに電池がないと、電源を切った時に消えます。");
    uint32_t nb = 0;
    for (i = 0; i < BLANK_SIZE; i++) if (wt[i < 0x10000 ? i >> 13 : (i >> 16) + 7] && want[i] != 0xFF) nb++;
    cdj_str_init(&s, b, sizeof b);
    cdj_str_s(&s, "書く量："); cdj_str_u(&s, nb / 1024); cdj_str_s(&s, "KB。はやい書き方でおよそ "); cdj_str_u(&s, nb / 200000 + 1);
    cdj_str_s(&s, " 分、ゆっくりでおよそ "); cdj_str_u(&s, nb / 6500 + 1); cdj_str_s(&s, " 分（計算。読みくらべは別）。"); say(b);
    show("\n消して書きますか？\n　やめる時：何も入れずに Enter\n　書く時　：kaku と入れて Enter（はやい書き方）\n　ゆっくり：yukkuri と入れて Enter（はやい書き方で止まった時）\n> ");
    n = ask(w, 64);
    fw_fast = word(w, n, "kaku");
    if (!fw_fast && !word(w, n, "yukkuri")) { say("やめました。"); untouched(); finish(1); }
    if (!save(&T, "_1.bin", now, BLANK_SIZE)) { say("今の中身の控えを、ファイルに残せませんでした。書きこめる場所（デスクトップなど）に置いてください。"); untouched(); finish(1); }
    say("控え：今の中身を blank_（日付）_1.bin に残しました。");
    say("書くと決めました。終わるまで、カートと USB を抜かないでください。");

    uint64_t t0 = cdj_port_now_ms(P);
    r = fw_run(&io, want, er, wt, wtick);
    show("\n");
    if (r) {
        cdj_str_init(&s, b, sizeof b);
        if (r == FW_E_ERASE || r == FW_E_VERIFY) {
            cdj_str_s(&s, r == FW_E_ERASE ? "消せない所がありました。" : "書いた値と違う所がありました。"); cdj_str_s(&s, "番地 0x"); hex(&s, fw_where, 6); say(b);
        } else io_bad(r);
        say("途中で止まりました。控えは残っているので、大丈夫です。\r\nカートと USB を差しなおして、もう一度動かすと続きから書けます（次は yukkuri で）。この結果をレコに見せてください。");
        finish(1);
    }
    uint64_t sec = (cdj_port_now_ms(P) - t0) / 1000;
    what = "全部を読んで、くらべています";
    if ((r = blank_read(&io, now, 0, rtick))) { show("\n"); io_bad(r); say("書きおわりましたが、読みくらべができませんでした。"); finish(1); }
    show("\n");
    n = blank_diff(now, want, BLANK_SIZE, &first);
    cdj_str_init(&s, b, sizeof b);
    if (n) {
        cdj_str_s(&s, "結果：できあがりの形と、"); cdj_str_u(&s, n); cdj_str_s(&s, " バイト違います。最初に違う所は 0x"); hex(&s, first, 6); cdj_str_s(&s, " です。"); say(b);
        say("この結果をレコに見せてください。");
    } else say("結果：4MB 全部を読んで、できあがりの形とぴったり同じでした。書けました。");
    cdj_str_init(&s, b, sizeof b);
    cdj_str_s(&s, "消して書いた時間 "); cdj_str_u(&s, sec); cdj_str_s(&s, " 秒、書きなおし "); cdj_str_u(&s, fw_again); cdj_str_s(&s, fw_fast ? " バイト（はやい）、CRC32 " : " バイト（ゆっくり）、CRC32 "); hex(&s, blank_crc32(now, BLANK_SIZE), 8); say(b);
    finish(n ? 1 : 0);
}
