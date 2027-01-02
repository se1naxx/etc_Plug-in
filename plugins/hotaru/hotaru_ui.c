/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
 * etc_Plug-in: MusashiGB の公式プラグイン集 / official plugins for MusashiGB */
/* hotaru_ui.c — ホタル（Hotaru）の窓。MusashiIR プロジェクト。実機の手紙のやり取りと、ポケモンピンボールの点のこうかん。
 * 光の会話は全部 Uno がする。ここは COM ポートを読んで、窓に出すだけ。
 * 本体からは include/tool_plugin.h（道具プラグインの口 v1）で開く。
 * 本体なしで試す（Windows）：rundll32 tool_hotaru.dll,HotaruOpen      英語：rundll32 tool_hotaru.dll,HotaruOpen en */
#include "hotaru_win32.h"
#include "hotaru_file.h"
#include "hotaru_port.h"
#include "hotaru_proto.h"
#include "hotaru_pinball.h"
#include "hotaru_gift.h"
#include "hotaru_games.h"
#include "../../include/tool_plugin.h"

#define VERSION_A "0.9.0"
#define VERSION_W L"0.9.0"

static int g_en;
#define TR(ja, en) (g_en ? (en) : (ja))

static HINSTANCE g_inst;
static HFONT g_font, g_bold, g_small, g_mail;
static HBRUSH g_face, g_track, g_green, g_yellow, g_mid, g_needle;

void *memset(void *d, int c, size_t n);
void *memcpy(void *d, const void *s, size_t n);
void *memset(void *d, int c, size_t n) { uint8_t *p = d; while (n--) *p++ = (uint8_t)c; return d; }
void *memcpy(void *d, const void *s, size_t n) { uint8_t *p = d; const uint8_t *q = s; while (n--) *p++ = *q++; return d; }
BOOL WINAPI _DllMainCRTStartup(HINSTANCE h, DWORD reason, void *r);
BOOL WINAPI _DllMainCRTStartup(HINSTANCE h, DWORD reason, void *r) { (void)r; if (reason == 1) g_inst = h; return 1; }

enum { ID_PORT = 101, ID_CONNECT, ID_REFRESH, ID_SAVE, ID_GIVE, ID_POST, ID_TAKE, ID_BODY, ID_CLOSE, ID_AUTO, ID_GAME, ID_TRADE, ID_EASY, ID_TIMER };
#define WM_TALKED     0x8001u   /* 本体との会話（別のスレッド）が終わった。w = 答え */
enum { ST_CLOSED, ST_ASKING, ST_READY };
#define BLIND_MS      10000u    /* [仮] つないでから光がまったく来ない時に、リモコンで試す案内を出すまで */
#define POST_QUIET_MS 15000u   /* [仮] 送る会話はふつう 1 秒。呼びなおしを入れても、これより短い */
#define HELLO_WAIT_MS 6000u    /* [仮] 名乗りを待つ長さ。Uno は最初の 1〜2 秒、起動の準備をしている */
#define ARM_MS        60000u   /* [仮] ゲームの「そうしん」を待つ長さ。本体の上限と同じ */
#define HOLD_MS       180000u  /* 実機を待つ間、ゲームを止めておく長さ。ハチは 170 秒であきらめる */
#define GAMES_MAX     64
#define SHINE_MS      400u     /* [仮] ハチは、リモコンが見えている間、最長 0.3 秒ごとに「光が見えた」と知らせる。それより少し長く */
#define FILE_TALK_MS  9000u     /* [仮] ファイルを渡す会話の、ゲームの中の時間。ふつうは 3.3 秒 */
#define LIT_MS        800u     /* [仮] 窓の「見えています」を消すまで。ちらつかないように長め */
/* 光のメーター。ゲームのいちばん短い間かくは 110us。光が 0 なら見えず、110 なら次の光とつながって読めない。
   だから、まんなかの 55 がいちばん余裕のある所になる（リコの案、2026-12-23） */
#define LIGHT_FULL    110      /* [決] */
#define LIGHT_MID     (LIGHT_FULL / 2)
#define LIGHT_BAND    20       /* [仮] まんなかから、ここまでを「いい感じ」とする。実機では 74us で送れた。90us では通りにくかった */

/* 点のこうかんの段 */
enum { XS_IDLE, XS_ARM /* 中のゲームの「そうしん」を待つ */, XS_REAL /* 実機の「そうしん」を待つ */, XS_GIVE /* 中のゲームへ渡す */, XS_FILE /* 中の KISS メニューへ、手紙のファイルを渡す */ };
typedef struct { int kind, running; WCHAR name[48]; } Item;

static struct {
    HWND hw, port, autoBox, connect, refresh, status, title, body, save, give, post;
    HWND game, mailHead, takeBtn, head, red, blue, trade, note, easy;
    Item items[GAMES_MAX + 1];
    int itemN, sel, picked;    /* picked = 1: 使う人が自分で選んだ。動いているゲームに合わせない */
    uint64_t listAt;
    int xs, asked, askedGift, unsure;
    uint32_t turn;             /* 何回目の会話か。やめた会話の答えが、あとから来ても使わない */
    uint64_t realAt;           /* 実機を待ち始めた時刻 */
    HANDLE thread;
    ToolTalk tt;
    PinTalk px;
    GiftTalk gx;
    int gift;                  /* 1 = こうかんの相手は、ふしぎなおくりもの（形はピンボールと同じ段で進む） */
    int32_t (*talk)(const ToolTalk *);            /* 本体の口。0 = 本体が対応していない */
    void (*cancel)(void);
    int32_t (*games)(ToolGame *, int32_t, int32_t *);
    int state, portNo;
    int dumperNo;              /* 本体が教えてくれた、吸い出し機のポート。0 = 分からない */
    uint64_t openedAt, meterAt, postAt;
    int32_t (*bursts)(const ToolBurst *, uint32_t);   /* 本体の「見えたとおりに渡す」口。0 = 本体が対応していない */
    int32_t (*remote)(uint32_t);  /* 本体の「リモコンの光を当てる」口。0 = 本体が対応していない */
    const WCHAR *wayShown;     /* 窓に出ている渡し方 */
    uint64_t litAt;            /* リモコンの光を渡した時刻。0 = いまは見えていない */
    uint64_t blindAt;                     /* 0 でなければ、つないでから光を 1 度も見ていない（始めた時刻） */
    int busy;                  /* 1 = 会話の途中（動かさないで） */
    int got;                   /* 受け取った手紙の数 */
    int hasFile;               /* 1 = 窓の手紙は、KISS メニューのファイルとして預かったもの。直すと、ふつうの手紙になる */
    uint8_t file[FILE_BYTES], giving[FILE_BYTES];   /* giving = いま別のスレッドが渡している写し */
    int host;                  /* 1 = MusashiGB から開かれた（MusashiGB のボタンを出す） */
    int32_t (*send)(const uint8_t *, uint32_t);   /* 本体の「中のゲームへ渡す」口。0 = 本体が対応していない */
    int32_t (*take)(uint8_t *, uint32_t);         /* 本体の「中のゲームから受け取る」口。0 = 本体が対応していない */
    int fixing;                /* 1 = 改行を直している途中 */
    HotaruPost po;             /* Uno に手紙を預けて、実機へ送らせる */
    int asking;                /* 1 = 書きかけの手紙をどうするか、聞いている */
    WCHAR titleW[64], bodyW[512];       /* 窓の文字を読んだもの */
    SYSTEMTIME when;
    WCHAR shown[256];
    Hotaru h;
} G;

static void set_status(const WCHAR *s) {
    int same = 1, i = 0;
    for (;; i++) { if (G.shown[i] != s[i]) { same = 0; break; } if (!s[i]) break; }
    if (same) return;
    for (i = 0; s[i] && i < 255; i++) G.shown[i] = s[i];
    G.shown[i] = 0;
    SetWindowTextW(G.status, G.shown);
}

static int light_side(void) { return G.h.light < LIGHT_MID - LIGHT_BAND ? -1 : G.h.light > LIGHT_MID + LIGHT_BAND ? 1 : 0; }

static const RECT METER = { 16, 176, 444, 266 };

static void bar(HDC dc, int y, const WCHAR *name, int v) {
    WCHAR t[32];
    RECT n = { 16, y, 96, y + 24 }, all = { 100, y + 5, 370, y + 19 }, fill = all, num = { 380, y, 444, y + 24 };
    DrawTextW(dc, name, -1, &n, DT_VCENTER_SINGLE);
    FillRect(dc, &all, g_track);
    fill.right = fill.left + (all.right - all.left) * v / 25;
    if (v) FillRect(dc, &fill, v == 25 ? g_green : g_yellow);
    wsprintfW(t, L"%d/25", v);
    DrawTextW(dc, t, -1, &num, DT_VCENTER_SINGLE);
}

static int kind(void);
static const WCHAR *way(void);

static void paint(HWND hw) {
    PAINTSTRUCT ps; HDC dc = BeginPaint(hw, &ps);
    HGDIOBJ old = SelectObject(dc, g_font);
    SetBkMode(dc, 1); SetTextColor(dc, RGB(30, 40, 55));
    FillRect(dc, &METER, g_face);
    if (kind() == GK_REMOTE) {              /* 話をしないので、見えたかどうかだけを出す */
        RECT n = { 16, 188, 116, 212 }, lamp = { 120, 188, 144, 212 }, w = { 156, 188, 444, 212 };
        DrawTextW(dc, TR(L"リモコンの光", L"Remote"), -1, &n, DT_VCENTER_SINGLE);
        FillRect(dc, &lamp, G.litAt ? g_green : g_track);
        DrawTextW(dc, G.litAt ? TR(L"見えています", L"Seen") : TR(L"待っています", L"Waiting"), -1, &w, DT_VCENTER_SINGLE);
        n.top = w.top = 220; n.bottom = w.bottom = 244; w.left = lamp.left;
        DrawTextW(dc, TR(L"渡し方", L"Passed"), -1, &n, DT_VCENTER_SINGLE);
        G.wayShown = way();
        DrawTextW(dc, G.wayShown, -1, &w, DT_VCENTER_SINGLE);
        SelectObject(dc, old);
        EndPaint(hw, &ps);
        return;
    }
    bar(dc, 176, TR(L"聞く", L"Hearing"), G.h.heard);
    bar(dc, 204, TR(L"届く", L"Reaching"), G.h.reached);
    /* 光：まんなかの緑に、針を合わせる */
    WCHAR t[48];
    int L = G.h.light, x0 = 100, w = 220;
    RECT a = { 16, 232, 96, 256 }, b = { 330, 232, 444, 256 }, all = { x0, 237, x0 + w, 251 };
    RECT good = { x0 + w * (LIGHT_MID - LIGHT_BAND) / LIGHT_FULL, 237, x0 + w * (LIGHT_MID + LIGHT_BAND) / LIGHT_FULL, 251 };
    RECT mid = { x0 + w / 2, 234, x0 + w / 2 + 1, 254 };
    DrawTextW(dc, TR(L"光", L"Light"), -1, &a, DT_VCENTER_SINGLE);
    FillRect(dc, &all, g_track);
    FillRect(dc, &good, L ? g_green : g_mid);
    FillRect(dc, &mid, g_needle);
    if (L) {
        int x = x0 + w * (L > LIGHT_FULL ? LIGHT_FULL : L) / LIGHT_FULL;
        RECT n = { x - 3, 232, x + 3, 256 };
        FillRect(dc, &n, g_needle);
        wsprintfW(t, L"%d %s", L, light_side() < 0 ? TR(L"弱い", L"Weak") : light_side() > 0 && G.h.heard < 25 ? TR(L"まぶしい", L"Too bright") : TR(L"いい感じ", L"Good"));
        DrawTextW(dc, t, -1, &b, DT_VCENTER_SINGLE);
    }
    SelectObject(dc, old);
    EndPaint(hw, &ps);
}

static int g_okNo;             /* 前に「HOTARU」と名乗ったポート。0 = まだない */
static int g_easy;             /* 1 = リモコンの光を、光りっぱなしにして渡す（つかまえやすい） */
static int g_auto = 1;         /* 1 = 窓を開いたら、g_okNo に自動でつなぐ */

/* 覚え書き。DLL と同じフォルダの hotaru.ini に、名乗ったポートの番号と製品名、自動でつなぐかを置く。
 * 書けない場所なら、覚えないだけで、ほかは同じに動く */
static WCHAR g_ini[300], g_okName[96];

static int same_text(const WCHAR *a, const WCHAR *b) {
    while (*a && *a == *b) { a++; b++; }
    return *a == *b;
}

static void ini_load(void) {
    int n = (int)GetModuleFileNameW(g_inst, g_ini, 280), k = n;
    g_ini[k = n > 0 && n < 280 ? n : 0] = 0;
    while (k > 0 && g_ini[k - 1] != '\\') k--;
    if (!k) { g_ini[0] = 0; return; }
    const WCHAR *f = L"hotaru.ini";
    for (int i = 0; i < 11; i++) g_ini[k + i] = f[i];
    int port = (int)GetPrivateProfileIntW(L"hotaru", L"port", 0, g_ini);
    g_okNo = port >= 1 && port <= 99 ? port : 0;
    g_auto = GetPrivateProfileIntW(L"hotaru", L"auto", 1, g_ini) != 0;
    g_easy = GetPrivateProfileIntW(L"hotaru", L"easy", 0, g_ini) != 0;
    GetPrivateProfileStringW(L"hotaru", L"name", L"", g_okName, 96, g_ini);
}

static void ini_save(void) {
    WCHAR t[16];
    if (!g_ini[0]) return;
    wsprintfW(t, L"%d", g_okNo);
    WritePrivateProfileStringW(L"hotaru", L"port", t, g_ini);
    WritePrivateProfileStringW(L"hotaru", L"name", g_okName, g_ini);
    WritePrivateProfileStringW(L"hotaru", L"auto", g_auto ? L"1" : L"0", g_ini);
    WritePrivateProfileStringW(L"hotaru", L"easy", g_easy ? L"1" : L"0", g_ini);
}

/* 相手が HOTARU と名乗った時だけ呼ぶ */
static void remember_port(void) {
    WCHAR name[96];
    hotaru_port_name(G.portNo, name, 96);
    if (g_okNo == G.portNo && same_text(name, g_okName)) return;
    g_okNo = G.portNo;
    for (int i = 0; i < 96; i++) g_okName[i] = name[i];
    ini_save();
}

/* 自動で開いてよいのは、前に名乗ったポートだけ。吸い出し機のポートや、別の製品に変わったポートは開かない */
static int auto_port(void) {
    WCHAR name[96];
    if (!g_auto || !g_okNo || g_okNo == G.dumperNo || !hotaru_port_exists(g_okNo)) return 0;
    hotaru_port_name(g_okNo, name, 96);
    return same_text(name, g_okName) ? g_okNo : 0;
}

/* 番号を先に書く。箱がせまくても、番号は見える */
static void list_ports(void) {
    WCHAR t[160], name[96];
    SendMessageW(G.port, CB_RESETCONTENT, 0, 0);
    int sel = -1, k = 0;
    for (int n = 1; n <= 99; n++) {
        if (!hotaru_port_exists(n)) continue;
        hotaru_port_name(n, name, 96);
        wsprintfW(t, name[0] ? L"COM%d — %s%s" : L"COM%d%s%s", n, name,
                  n == G.dumperNo ? TR(L"（吸い出し機）", L" (dumper)") : n == g_okNo ? TR(L"（ホタル）", L" (Hotaru)") : L"");
        LRESULT i = SendMessageW(G.port, CB_ADDSTRING, 0, (LPARAM)t);
        if (i < 0) continue;
        SendMessageW(G.port, CB_SETITEMDATA, (WPARAM)i, n);
        if (n == G.portNo) sel = k;
        k++;
    }
    /* 前に自分でつなげたポートがあるときだけ選んでおく。勝手には選ばない */
    SendMessageW(G.port, CB_SETCURSEL, (WPARAM)(LRESULT)sel, 0);
}

static void post_button(void) {
    SetWindowTextW(G.post, G.po.state == HP_IDLE || G.po.go != 'S' ? TR(L"実機に送る", L"Send to GB") : TR(L"やめる", L"Stop"));
}

static void trade_end(const WCHAR *why);
static void too_old(void);

/* Uno へ書くのは、ここだけ。相手がホタルだと名乗っていて、使う人が「実機に送る」か「点をこうかんする」を押した時の行だけを書く */
static void post_line(void) {
    char line[HOTARU_OUT];
    if (G.state != ST_READY || G.h.hello != 1 || !G.h.canSend) return;
    int trading = G.po.go != 'S';
    int n = hotaru_post_next(&G.po, GetTickCount64(), line);
    if (n > 0) hotaru_port_write(line, (uint32_t)n);
    else if (n < 0) {
        post_button();
        if (trading) { if (G.xs == XS_REAL) trade_end(G.gift ? TR(L"Uno がおくりものを預かってくれませんでした。実機には何も渡していません。\r\n一度切って、つなぎなおしてください。", L"The Uno did not take the gift. Nothing was given to the real game.\r\nDisconnect and connect again.") : TR(L"Uno が点を預かってくれませんでした。実機には何も渡していません。\r\n一度切って、つなぎなおしてください。", L"The Uno did not take the scores. Nothing was given to the real game.\r\nDisconnect and connect again.")); return; }
        set_status(TR(L"Uno が手紙を預かってくれませんでした。\r\n一度切って、つなぎなおしてください。", L"The Uno did not take the letter.\r\nDisconnect and connect again."));
    }
}

static void set_state(int st) {
    G.state = st;
    SetWindowTextW(G.connect, st == ST_CLOSED ? TR(L"つなぐ", L"Connect") : TR(L"切る", L"Disconnect"));
}

static void disconnect(const WCHAR *why) {
    if (G.po.state != HP_IDLE) { hotaru_post_stop(&G.po); post_line(); }      /* 「やめる」を置いていく */
    hotaru_port_close();
    hotaru_init(&G.h);
    G.busy = 0; G.po.state = HP_IDLE;
    post_button();
    set_state(ST_CLOSED);
    if (G.xs == XS_ARM || G.xs == XS_REAL) trade_end(0);
    set_status(why);
    InvalidateRect(G.hw, &METER, 0);
}

static void connect_port(void) {
    LRESULT i = SendMessageW(G.port, CB_GETCURSEL, 0, 0);
    if (i < 0) { set_status(TR(L"Uno の COM ポートを選んでください。\r\n吸い出し機のポートは選ばないでください。", L"Choose the Uno's COM port.\r\nDo not choose your dumper's port.")); return; }
    int n = (int)SendMessageW(G.port, CB_GETITEMDATA, (WPARAM)i, 0);
    if (n < 1 || n == G.dumperNo) {         /* 本体が吸い出し機のために覚えているポートは、開かない */
        WCHAR t[200];
        wsprintfW(t, TR(L"COM%d は、吸い出し専用です。ホタルは開きません。\r\nUno のポートを選んでください。", L"COM%d is only for your dumper. Hotaru will not open it.\r\nChoose the Uno's port."), n);
        set_status(t);
        return;
    }
    uint32_t e = hotaru_port_open(n);
    if (e) {
        WCHAR t[200];
        wsprintfW(t, TR(L"COM%d を開けません（Windows のエラー %d）。\r\n%s", L"Cannot open COM%d (Windows error %d).\r\n%s"), n, (int)e,
                  e == 5 ? TR(L"Arduino IDE など、ほかのソフトが使っていないか見てください。", L"Check that no other program, such as the Arduino IDE, is using it.")
                         : TR(L"Uno がつながっているか見てください。", L"Check that the Uno is plugged in."));
        set_status(t);
        return;
    }
    hotaru_init(&G.h);
    G.portNo = n; G.openedAt = GetTickCount64(); G.meterAt = 0; G.busy = 0; G.blindAt = 0;
    set_state(ST_ASKING);
    set_status(TR(L"相手がホタルか確かめています…（まだ何も書きません）", L"Checking that this is Hotaru... Nothing is written yet."));
}

/* つないだまま、別の COM を選んだ時（ホタルを 2 つ持っている人など）。
 * 矢印キーで動かしただけでも来るので、切るだけにして、開くのは「つなぐ」を押した時だけ */
static void pick_port(void) {
    LRESULT i = SendMessageW(G.port, CB_GETCURSEL, 0, 0);
    if (G.state == ST_CLOSED || i < 0) return;
    int n = (int)SendMessageW(G.port, CB_GETITEMDATA, (WPARAM)i, 0);
    if (n == G.portNo) return;
    if (G.busy || G.po.state != HP_IDLE || G.xs != XS_IDLE) {                 /* 会話の途中では変えない */
        for (LRESULT k = 0; k < 99; k++)
            if ((int)SendMessageW(G.port, CB_GETITEMDATA, (WPARAM)k, 0) == G.portNo) { SendMessageW(G.port, CB_SETCURSEL, (WPARAM)k, 0); break; }
        return;
    }
    disconnect(TR(L"前の COM を切りました。\r\n選んだ COM につなぐには「つなぐ」を押してください。", L"Disconnected the previous port.\r\nPress Connect to use the port you chose."));
}

static int kind(void) { return G.items[G.sel].kind; }

static void waiting(void) {
    if (kind() == GK_PINBALL)
        set_status(TR(L"ハチとつながりました。\r\nMusashiGB と実機の両方で、ハイスコアの画面を出してから「点をこうかんする」を押してください。",
                      L"Hachi is connected.\r\nOpen the high score screen in MusashiGB and on the real console, then press Exchange scores."));
    else if (kind() == GK_REMOTE)
        set_status(TR(L"リモコンを待っています。\r\nゲームを「サ～チ…」の画面にしてから、テレビなどのリモコンをハチの黒い部品に向けて、ボタンを押し続けてください。",
                      L"Waiting for a remote control.\r\nOpen the search screen of the game, point a TV remote at the black part of Hachi, and hold a button."));
    else if (kind() == GK_GIFT)
        set_status(TR(L"ハチとつながりました。\r\nMusashiGB と実機の両方で「ふしぎな おくりもの」の画面を出してから、「おくりものを運ぶ」を押してください。",
                      L"Hachi is connected.\r\nOpen the ふしぎな おくりもの (Mystery Gift) screen in MusashiGB and on the real console, then press Carry the gifts."));
    else if (kind() == GK_LATER)
        set_status(TR(L"ハチとつながりました。", L"Hachi is connected."));
    else set_status(TR(L"手紙を待っています。\r\nゲームの KISS MAIL で「そうしんする」を選び、赤外線の窓を近づけてください。",
                  L"Waiting for a letter.\r\nIn KISS MAIL, choose そうしんする (Send), then bring the infrared window close."));
}

static int edited(void) { return SendMessageW(G.title, EM_GETMODIFY, 0, 0) || SendMessageW(G.body, EM_GETMODIFY, 0, 0); }

static void read_edits(void) {
    GetWindowTextW(G.title, G.titleW, 64);
    GetWindowTextW(G.body, G.bodyW, 512);
}

/* 窓の文字を手紙にする。だめなら理由を出して 0 */
static int make_mail(uint8_t *mail) {
    WCHAR t[200]; uint16_t bad = 0;
    read_edits();
    switch (hotaru_encode(G.titleW, G.bodyW, mail, &bad)) {
    case HE_OK: return 1;
    case HE_EMPTY: set_status(TR(L"手紙が空です。題名か本文を書いてください。", L"The letter is empty. Write a title or some text.")); break;
    case HE_TITLE: set_status(TR(L"題名が長すぎます。12 文字までにしてください。", L"The title is too long. Use up to 12 characters.")); break;
    case HE_BODY: set_status(TR(L"本文が長すぎます。17 文字 × 8 行までにしてください。", L"The text is too long. Use up to 8 lines of 17 characters.")); break;
    default:
        wsprintfW(t, TR(L"「%c」は、ゲームの手紙では使えません。\r\nひらがな・カタカナ・英数字・記号だけで書いてください。", L"The letter cannot use \"%c\".\r\nUse kana, English letters, digits and symbols only."), bad);
        set_status(t);
    }
    return 0;
}

/* 手紙を窓に出す */
static void put_mail(const uint8_t *mail) {
    G.got++; G.hasFile = 0;
    hotaru_text(mail, HOTARU_COLS, G.titleW);
    int o = 0, last = 0;
    for (int r = 0; r < 8; r++) {
        int k = hotaru_text(mail + HOTARU_COLS * (r + 1), HOTARU_COLS, G.bodyW + o);
        o += k;
        if (k) last = o;
        if (r < 7) { G.bodyW[o++] = '\r'; G.bodyW[o++] = '\n'; }
    }
    G.bodyW[last] = 0;                      /* 後ろの空の行は出さない */
    GetLocalTime(&G.when);
    SetWindowTextW(G.title, G.titleW);
    SetWindowTextW(G.body, G.bodyW);
    SendMessageW(G.title, EM_SETMODIFY, 0, 0); SendMessageW(G.body, EM_SETMODIFY, 0, 0);
}

/* 書きかけの手紙を、だまって消さない。1 = 入れかえてよい */
static int may_replace(const WCHAR *ask) {
    if (!edited()) return 1;
    G.asking = 1;
    int yes = MessageBoxW(G.hw, ask, TR(L"ホタル", L"Hotaru"), MB_YESNO_ASK) == IDYES;
    G.asking = 0;
    if (!yes) set_status(TR(L"書きかけの手紙を残しました。", L"Kept the letter you are writing."));
    return yes;
}

static void show_mail(void) {
    if (!may_replace(TR(L"手紙が届きました。\r\n書きかけの手紙と入れかえますか？（「いいえ」なら、届いた手紙は消えます）", L"A letter has arrived.\r\nReplace the letter you are writing? (With No, the received letter is lost.)"))) return;
    put_mail(G.h.mail);
    set_status(TR(L"手紙が届きました！\r\nゲームのほうにも、終わりの知らせが出ているか見てください。",
                  L"A letter has arrived!\r\nCheck that the game also says it has finished."));
}

/* 改行のしるしが \n だけの文を貼ると、窓では行がつながって見える。\r\n に直す（トワが見つけた、2026-12-23） */
static void fix_lines(void) {
    static WCHAR in[512], out[1024];
    int n = GetWindowTextW(G.body, in, 512), o = 0, bad = 0;
    for (int i = 0; i < n; i++) {
        if (in[i] == '\n' && (i == 0 || in[i - 1] != '\r')) { out[o++] = '\r'; bad = 1; }
        out[o++] = in[i];
    }
    if (!bad || G.fixing) return;
    out[o] = 0;
    G.fixing = 1;
    SetWindowTextW(G.body, out);
    SendMessageW(G.body, EM_SETSEL, (WPARAM)o, o);
    SendMessageW(G.body, EM_SETMODIFY, 1, 0);
    G.fixing = 0;
}

/* 実機の KISS メニューの「送信」から、手紙のファイルを預かった */
static void on_file(void) {
    uint8_t mail[HOTARU_MAIL];
    if (!G.busy) return;                                        /* 前の知らせの 2 回目 */
    G.busy = 0;
    if (G.h.fileComplete && file_is_letter(G.h.file)) {
        if (!may_replace(TR(L"手紙のファイルが届きました。\r\n書きかけの手紙と入れかえますか？（「いいえ」なら、届いたファイルは消えます）", L"A letter file has arrived.\r\nReplace the letter you are writing? (With No, the received file is lost.)"))) return;
        file_to_mail(G.h.file, mail);
        put_mail(mail);
        for (int i = 0; i < FILE_BYTES; i++) G.file[i] = G.h.file[i];
        G.hasFile = 1;
        set_status(TR(L"KISS メニューから、手紙のファイルが届きました！\r\nMusashiGB の KISS メニューで空いた所を選び、「受信」→ A のあとに「MusashiGBに渡す」を押してください。",
                      L"A letter file has arrived from the KISS menu!\r\nIn MusashiGB, pick an empty slot in the KISS menu, choose 受信 (Receive), press A, then press Give to MusashiGB."));
        return;
    }
    if (G.h.fileResult == 6)
        set_status(TR(L"ホタルが運べるファイルは、手紙だけです。\r\nこのファイルは受け取りませんでした。", L"Hotaru carries letters only.\r\nThis file was not taken."));
    else
        set_status(TR(L"ファイルが途中で切れました。\r\n動かさずに、もう一度「送信」してください。", L"The file was cut off.\r\nKeep it still and choose 送信 (Send) again."));
}

static void on_result(void) {
    static const WCHAR *ja[] = { L"", L"", L"あいさつが続きませんでした", L"始まりの印が読めませんでした", L"文字を聞きのがしました", L"確かめ算が合いませんでした", L"KISS MAIL ではない通信です", L"呼びかけに返事がありませんでした" };
    static const WCHAR *en[] = { L"", L"", L"The greeting stopped", L"Could not read the start mark", L"Missed some characters", L"The checksum did not match", L"This is not KISS MAIL", L"No answer to our call" };
    WCHAR t[256];
    G.busy = 0;
    if (G.h.complete) { show_mail(); return; }
    int r = G.h.result;
    if (r == 6) {                                 /* 同じ所から送りなおしても届かないので、送る場所を案内する */
        set_status(TR(L"KISS MAIL の手紙ではない通信でした。\r\nKISS メニューの「送信」には、ハチ 0.8.0 からが要ります。KISS MAIL の「そうしんする」なら、このまま使えます。",
                      L"This was not a KISS MAIL letter.\r\nThe KISS menu's 送信 (Send) needs Hachi 0.8.0 or later. そうしんする (Send) in KISS MAIL works as it is."));
        return;
    }
    const WCHAR *why = r == 0 ? TR(L"手紙は届きましたが、パソコンへ送る途中で欠けました", L"The letter arrived, but part of it was lost on the way to the PC")
                     : r >= 2 && r <= 7 ? TR(ja[r], en[r]) : TR(L"分からない結果です", L"Unknown result");
    wsprintfW(t, TR(L"途中で切れました：%s（%d 文字まで）。\r\n動かさずに、もう一度送ってください。", L"Stopped: %s (%d characters).\r\nSend again and keep it still."), why, G.h.count);
    set_status(t);
}

/* 実機へ送っている間の、つながり具合の言葉 */
static void post_meter(void) {
    /* 全部読めていれば、まぶしくても困らない（実機で 83〜86us でも送れた） */
    if (G.h.heard == 25) set_status(TR(L"いい感じです。そのまま動かさないでください。", L"Good. Keep it still."));
    else if (light_side() > 0) set_status(TR(L"光がまぶしすぎます。少し遠ざけてください。", L"The light is too bright. Move a little away."));
    else if (G.h.heard) set_status(TR(L"ゲームが答えています。両方が 25 になる場所を探してください。", L"The game answers. Find the spot where both bars reach 25."));
    else set_status(TR(L"実機を呼んでいます。\r\nゲームの KISS MAIL で「じゅしんする」を選び、赤外線の窓を近づけてください。", L"Calling the Game Boy.\r\nIn KISS MAIL, choose じゅしんする (Receive), then bring the infrared window close."));
}

static void on_sent(void) {
    if (G.po.state == HP_IDLE) return;                         /* 同じ知らせは 2 回来る */
    G.po.state = HP_IDLE; G.busy = 0;
    post_button();
    switch (G.h.sent) {
    case HS_SENT: set_status(TR(L"実機に手紙を送りました！\r\nゲームに「つうしんがしゅうりょうしました」と出ているか見てください。残すには、ゲームの「セーブする」を選びます。", L"The letter was sent to the Game Boy!\r\nCheck that the game says it has finished. To keep it, choose セーブする (Save) in the game.")); break;
    case HS_NOBODY: set_status(TR(L"実機が見つかりませんでした。\r\nKISS MAIL の「じゅしんする」で待たせてから、もう一度押してください。", L"No Game Boy answered.\r\nChoose じゅしんする (Receive) in KISS MAIL, then press again.")); break;
    case HS_NOTMAIL: set_status(TR(L"相手が KISS MAIL ではなかったので、送りませんでした。", L"The other side is not KISS MAIL, so nothing was sent.")); break;
    case HS_STOPPED: set_status(TR(L"送るのをやめました。", L"Sending was stopped.")); break;
    default: set_status(TR(L"途中で切れました。\r\nゲームをもう一度「じゅしんする」にして、動かさずに送りなおしてください。", L"It was cut off.\r\nChoose じゅしんする (Receive) again and resend, keeping it still.")); break;
    }
}

/* ------------------------------------------------------------------ 点のこうかん
 * 1. 構える: 中のゲームの「そうしん」を待ち、点を読む。ゲームは読む前に戻り、止まったまま待つ
 * 2. ハチに点を預ける。ハチが実機の「そうしん」に答えて、点をこうかんする
 * 3. 実機の点を持って、止めておいたゲームに答える
 * 途中でやめたら、中のゲームには何も残らない */

static void trade_button(void) {
    SetWindowTextW(G.trade, G.xs != XS_IDLE ? TR(L"やめる", L"Stop") : kind() == GK_GIFT ? TR(L"おくりものを運ぶ", L"Carry the gifts") : TR(L"点をこうかんする", L"Exchange scores"));
    EnableWindow(G.trade, G.xs != XS_GIVE);
    EnableWindow(G.game, G.xs == XS_IDLE);
}

/* やめる。止めておいたゲームも動かす。why が 0 なら、言葉は変えない */
static void trade_end(const WCHAR *why) {
    if (G.xs == XS_IDLE) return;
    G.xs = XS_IDLE;
    if (G.cancel) G.cancel();
    trade_button();
    if (why) set_status(why);
}

static void gift_forget(void) { memset(&G.gx, 0, sizeof G.gx); memset(G.h.mail, 0, GIFT_SIZE); hotaru_clear(&G.h); memset(G.po.mail, 0, sizeof G.po.mail); }

static void show_scores(const WCHAR *head, const uint8_t *p) {
    WCHAR t[240];
    SetWindowTextW(G.head, head);
    for (int k = 0; k < 2; k++) {
        const WCHAR *name = k ? TR(L"青の台", L"Blue field") : TR(L"赤の台", L"Red field");
        int n = 0;
        while (*name) t[n++] = *name++;
        for (int r = 0; r < PIN_RANKS; r++) {
            t[n++] = '\r'; t[n++] = '\n'; t[n++] = (WCHAR)('1' + r); t[n++] = ' ';
            n += pin_row(p, k, r, t + n);
        }
        SetWindowTextW(k ? G.blue : G.red, t);
    }
}

/* 本体と話す間も窓が動くように、別のスレッドで呼ぶ。答えは WM_TALKED で来る */
static DWORD WINAPI talk_thread(void *arg) {
    PostMessageW(G.hw, WM_TALKED, (WPARAM)(uint32_t)G.talk(&G.tt), (LPARAM)arg);
    return 0;
}

static int talk_start(int give) {
    if (G.thread) { WaitForSingleObject(G.thread, 1000); CloseHandle(G.thread); G.thread = 0; }
    memset(&G.tt, 0, sizeof G.tt);
    G.tt.structSize = sizeof G.tt; G.tt.port = TOOL_LIGHT_CGB;
    G.tt.armMs = ARM_MS; G.tt.talkMs = PIN_TALK_MS; G.tt.holdMs = HOLD_MS; G.tt.resume = (uint32_t)give;
    G.tt.talk = pin_talk; G.tt.user = &G.px;
    if (G.gift) { G.tt.talkMs = GIFT_TALK_MS; G.tt.talk = gift_talk; G.tt.user = &G.gx; G.gx.give = give; }
    G.px.give = give; G.px.unfair = 0;
    G.thread = CreateThread(0, 0, talk_thread, (void *)(uintptr_t)++G.turn, 0, 0);
    return G.thread != 0;
}

static void trade_why(int32_t code) {
    const WCHAR *t;
    switch (code) {
    case TOOL_LIGHT_E_NO_GAME: case TOOL_LIGHT_E_NO_IR:
        t = TR(L"MusashiGB で、ポケモンピンボールが動いていません。\r\nカラーモードで開いてください。", L"Pokemon Pinball is not running in MusashiGB.\r\nOpen it in color mode."); break;
    case TOOL_LIGHT_E_WAITING:
        t = TR(L"MusashiGB のゲームが「そうしん」になりませんでした。\r\nもう一度押してから、ハイスコアの画面で「そうしん」を選んでください。", L"The game in MusashiGB did not start sending.\r\nPress again, then choose そうしん (Send) on the high score screen."); break;
    case TOOL_LIGHT_E_BUSY:
        t = TR(L"いまはできません。\r\n一時停止や 2P の通信をやめてから、もう一度押してください。", L"Not possible right now.\r\nEnd the pause or 2P link play, then press again."); break;
    case TOOL_LIGHT_E_TIMEOUT:
        t = TR(L"MusashiGB の答えがありませんでした。\r\n開いているメニューや設定の窓を閉じて、もう一度押してください。", L"MusashiGB did not answer.\r\nClose any open menu or dialog, then press again."); break;
    case TOOL_LIGHT_E_BACKUP:
        t = TR(L"MusashiGB のセーブの控えを取れなかったので、やめました。\r\nディスクの空きを見てください。", L"The save data in MusashiGB could not be backed up, so it was stopped.\r\nCheck the free disk space."); break;
    case TOOL_LIGHT_E_CANCELLED:
        t = TR(L"やめました。どちらの点も変わっていません。", L"Stopped. No scores were changed."); break;
    case PIN_E_SCORE:
        t = TR(L"MusashiGB のハイスコアに、ゲームでは作れない点か名前があるので、止めました。\r\nどちらの点も変わっていません。",
               L"Stopped: the high scores in MusashiGB contain a score or name the game cannot make.\r\nNo scores were changed."); break;
    default:
        t = TR(L"MusashiGB のゲームの点を読めませんでした。どちらの点も変わっていません。\r\nもう一度押してください。", L"Could not read the scores of the game in MusashiGB. Nothing was changed.\r\nPlease press again."); break;
    }
    set_status(t);
}

static void gift_why(int32_t code) {
    const WCHAR *t;
    switch (code) {
    case TOOL_LIGHT_E_NO_GAME: case TOOL_LIGHT_E_NO_IR:
        t = TR(L"MusashiGB で、ポケットモンスター クリスタルが動いていません。\r\nカラーモードで開いてください。", L"Pokemon Crystal is not running in MusashiGB.\r\nOpen it in color mode."); break;
    case TOOL_LIGHT_E_WAITING:
        t = TR(L"MusashiGB のゲームが話し始めませんでした。\r\nもう一度押してから、「ふしぎな おくりもの」の画面で A ボタンを押してください。", L"The game in MusashiGB did not start talking.\r\nPress again, then press A on the ふしぎな おくりもの (Mystery Gift) screen."); break;
    case TOOL_LIGHT_E_CANCELLED:
        t = TR(L"やめました。どちらのゲームも変わっていません。", L"Stopped. Neither game was changed."); break;
    case TOOL_LIGHT_E_BUSY: case TOOL_LIGHT_E_TIMEOUT: case TOOL_LIGHT_E_BACKUP: trade_why(code); return;
    default:
        t = TR(L"MusashiGB のゲームと話せませんでした。どちらのゲームも変わっていません。\r\nもう一度押してください。", L"Could not talk to the game in MusashiGB. Neither game was changed.\r\nPlease press again."); break;
    }
    set_status(t);
}

/* 「おくりものを運ぶ」。押されたときだけ。段は点のこうかんと同じ */
static void gift_press(void) {
    if (!G.talk || !G.cancel) { too_old(); return; }
    if (G.state != ST_READY) { set_status(TR(L"先に、Uno とつないでください。", L"Connect to the Uno first.")); return; }
    if (!G.h.canGift) { set_status(TR(L"この Uno のプログラムは、まだおくりものを運べません。\r\n新しいハチ（Hachi.ino、0.8.0 から）を書き込んでください。", L"This Uno sketch cannot carry gifts yet.\r\nPlease write the new Hachi.ino (0.8.0 or later).")); return; }
    if (G.busy || G.po.state != HP_IDLE) return;
    if (!G.askedGift) {
        G.asking = 1;
        int yes = MessageBoxW(G.hw, TR(L"実機と MusashiGB の、両方のゲームにおくりものが届き、両方のセーブが書きかわります。\r\n何が届くかと、1 日の回数は、ゲームが決めます。ホタルは運ぶだけです。\r\n\r\n実機のセーブの控えは取りましたか？（「はい」で始めます）",
                                       L"A gift arrives in both the real game and the game in MusashiGB, and both saves change.\r\nThe games decide what arrives and how often. Hotaru only carries it.\r\n\r\nHave you backed up the save of the real cartridge? (Yes starts)"),
                              TR(L"ホタル", L"Hotaru"), MB_YESNO_ASK | MB_DEFBUTTON2) == IDYES;
        G.asking = 0;
        if (!yes) { set_status(TR(L"始めませんでした。先に、実機のセーブの控えを取ってください。", L"Not started. Please back up the real cartridge's save first.")); return; }
        G.askedGift = 1;
        if (G.state != ST_READY || G.busy || G.po.state != HP_IDLE) return;
    }
    G.gift = 1;
    if (!talk_start(0)) { set_status(TR(L"できませんでした。", L"It could not be done.")); return; }
    G.xs = XS_ARM;
    trade_button();
    set_status(TR(L"1/2  MusashiGB の「ふしぎな おくりもの」の画面で、A ボタンを押してください。\r\nおくりものを預かったら、ゲームは止まって待ちます。",
                  L"1/2  Press A on the ふしぎな おくりもの (Mystery Gift) screen in MusashiGB.\r\nIt then pauses and waits."));
}

static void gift_talked(int32_t code) {
    if (G.xs == XS_ARM) {
        if (code != TOOL_TALK_HOLD) { G.xs = XS_IDLE; trade_button(); gift_forget(); gift_why(code); return; }
        hotaru_clear(&G.h);
        hotaru_gift_begin(&G.po, G.gx.got, GIFT_SIZE);
        G.xs = XS_REAL; G.postAt = G.realAt = GetTickCount64();
        trade_button();
        set_status(TR(L"2/2  次は実機です。「ふしぎな おくりもの」の画面にして、本体の赤外線の窓をハチに近づけてから、A ボタンを押してください。",
                      L"2/2  Now the real console. Open the ふしぎな おくりもの (Mystery Gift) screen, hold its infrared window close to Hachi, then press A."));
        post_line();
    } else if (G.xs == XS_GIVE) {
        G.xs = XS_IDLE;
        trade_button(); gift_forget();
        set_status(code == TOOL_TALK_COMMIT ? TR(L"おくりものを運びました！\r\n両方のゲームの画面を見てください。", L"The gifts were carried!\r\nLook at the screen of both games.")
                                            : TR(L"実機には届きましたが、MusashiGB へは渡せませんでした。\r\nMusashiGB のゲームは変わっていません。", L"The real game got its gift, but the game in MusashiGB did not.\r\nThe game in MusashiGB was not changed."));
    }
}

/* ハチから結果が来た。光の終わりの一瞬だけは、実機に届いたかをハチも知りようがないので、実機の画面を見た人に聞く */
static void gift_done(int r) {
    G.po.state = HP_IDLE;
    if (r != HQ_DONE && r != HQ_UNSURE) {
        gift_forget();
        trade_end(r == HQ_NOBODY ? TR(L"実機が話しかけてきませんでした。どちらのゲームも変わっていません。\r\n本体の赤外線の窓を近づけて、もう一度試してください。", L"The real game did not call. Neither game was changed.\r\nHold the console's infrared window closer and try again.")
                                 : TR(L"やめました。", L"Stopped."));
        return;
    }
    if (!hotaru_have(&G.h, GIFT_SIZE) || !gift_ok(G.h.mail)) {
        gift_forget();
        trade_end(TR(L"実機のおくりものが、パソコンへ来る途中で欠けました。\r\nMusashiGB のゲームは変わっていません。実機の画面を見てください。", L"The real game's gift was lost on the way to the PC.\r\nThe game in MusashiGB was not changed. Check the real game's screen."));
        return;
    }
    memcpy(G.gx.mine, G.h.mail, GIFT_SIZE);
    G.asking = 1;
    set_status(TR(L"実機の画面を見てください。", L"Look at the screen of the real game."));
    int yes = MessageBoxW(G.hw, TR(L"実機の画面に「おくられた！」と出ましたか？\r\n\r\n「はい」で、MusashiGB のゲームにも届けます。\r\n失敗や「うけとれません」と出た時は「いいえ」を押してください。",
                                   L"Does the real game say おくられた！ (a gift was sent)?\r\n\r\nYes delivers the gift to the game in MusashiGB too.\r\nIf it shows a failure or says it cannot be received, choose No."),
                          TR(L"ホタル", L"Hotaru"), MB_YESNO_ASK | MB_DEFBUTTON2) == IDYES;
    G.asking = 0;
    if (G.xs != XS_REAL) { gift_forget(); return; }          /* 聞いている間にやめた */
    if (!yes) { gift_forget(); trade_end(TR(L"MusashiGB には渡しませんでした。MusashiGB のゲームは変わっていません。", L"Not given to MusashiGB. The game in MusashiGB was not changed.")); return; }
    G.xs = XS_GIVE;
    trade_button();
    set_status(TR(L"MusashiGB のゲームに届けています…", L"Delivering to the game in MusashiGB..."));
    if (!talk_start(1)) gift_talked(TOOL_LIGHT_E_BROKEN);
}

/* 「点をこうかんする」。押されたときだけ */
static void trade_press(void) {
    if (G.xs != XS_IDLE) {
        if (G.xs == XS_GIVE) return;
        if (G.xs == XS_REAL) { hotaru_post_stop(&G.po); post_line(); }
        int arm = G.xs == XS_ARM;
        if (G.gift) {
            trade_end(arm ? TR(L"やめました。どちらのゲームも変わっていません。", L"Stopped. Neither game was changed.")
                          : TR(L"やめました。MusashiGB のゲームは変わっていません。\r\n実機で A ボタンを押した後なら、実機の画面を見てください。", L"Stopped. The game in MusashiGB was not changed.\r\nIf you had already pressed A on the real game, check its screen."));
            return;
        }
        trade_end(arm ? TR(L"やめました。どちらの点も変わっていません。", L"Stopped. No scores were changed.")
                      : TR(L"やめました。MusashiGB の点は変わっていません。\r\n実機に「そうしん」をした後なら、実機のハイスコアを見てください。", L"Stopped. The scores in MusashiGB were not changed.\r\nIf the real game had already started sending, check its high scores."));
        return;
    }
    if (kind() == GK_GIFT) { gift_press(); return; }
    G.gift = 0;
    if (!G.talk || !G.cancel) { too_old(); return; }
    if (G.state != ST_READY) { set_status(TR(L"先に、Uno とつないでください。", L"Connect to the Uno first.")); return; }
    if (!G.h.canTrade) { set_status(TR(L"この Uno のプログラムは、まだ点をこうかんできません。\r\n新しいハチ（Hachi.ino、0.6.0 から）を書き込んでください。", L"This Uno sketch cannot exchange scores yet.\r\nPlease write the new Hachi.ino (0.6.0 or later).")); return; }
    if (G.busy || G.po.state != HP_IDLE) return;
    if (!G.asked) {
        G.asking = 1;
        int yes = MessageBoxW(G.hw, TR(L"実機と MusashiGB の、両方のハイスコアが書きかわります。\r\n2 人の点を合わせた上から 5 つが残り、下の点は消えます。\r\n\r\n実機のセーブの控えは取りましたか？（「はい」で始めます）",
                                       L"The high scores of both the real game and the game in MusashiGB will be replaced.\r\nThe best 5 of the two are kept, and the lower scores disappear.\r\n\r\nHave you backed up the save of the real cartridge? (Yes starts the exchange)"),
                              TR(L"ホタル", L"Hotaru"), MB_YESNO_ASK) == IDYES;
        G.asking = 0;
        if (!yes) { set_status(TR(L"始めませんでした。先に、実機のセーブの控えを取ってください。", L"Not started. Please back up the real cartridge's save first.")); return; }
        G.asked = 1;
        if (G.state != ST_READY || G.busy || G.po.state != HP_IDLE) return;     /* 聞いている間に変わった */
    }
    if (!talk_start(0)) { set_status(TR(L"できませんでした。", L"It could not be done.")); return; }
    G.xs = XS_ARM;
    trade_button();
    set_status(TR(L"1/2  MusashiGB のピンボールで「そうしん」を選んでください。\r\n点を読んだら、ゲームは止まって待ちます。",
                  L"1/2  Choose そうしん (Send) in the game in MusashiGB.\r\nIt then pauses and waits."));
}

/* 本体との会話が終わった */
static void send_letter(void);

static void file_talked(int32_t code) {
    const WCHAR *t;
    G.xs = XS_IDLE;
    EnableWindow(G.game, 1); EnableWindow(G.give, 1);
    if (code == FILE_E_OTHER) { send_letter(); return; }        /* KISS メニューではなかった。KISS MAIL の「じゅしんする」かもしれない */
    switch (code) {
    case TOOL_TALK_COMMIT:
        t = TR(L"MusashiGB の KISS メニューに、手紙のファイルを渡しました！\r\nゲームの画面を見てください。セーブは、もう変わっています。", L"The KISS menu in MusashiGB has the letter file!\r\nLook at the game screen. It is saved already."); break;
    case FILE_E_HAVE:
        t = TR(L"同じ題名のファイルが、もう MusashiGB の側にあります。\r\nゲームの決まりで、2 つは入りません。何も変わっていません。", L"MusashiGB already has a file with this title.\r\nThe game does not take two. Nothing was changed."); break;
    case TOOL_LIGHT_E_NO_GAME: case TOOL_LIGHT_E_NO_IR:
        t = TR(L"MusashiGB で、赤外線つきのゲームが動いていません。", L"No game with infrared is running in MusashiGB."); break;
    case TOOL_LIGHT_E_BUSY:
        t = TR(L"いまはできません。\r\n一時停止や 2P の通信をやめてから、もう一度押してください。", L"Not possible right now.\r\nEnd the pause or 2P link play, then press again."); break;
    case TOOL_LIGHT_E_BACKUP:
        t = TR(L"MusashiGB のセーブの控えを取れなかったので、やめました。\r\nディスクの空きを見てください。", L"The save data in MusashiGB could not be backed up, so it was stopped.\r\nCheck the free disk space."); break;
    default:
        t = TR(L"途中で切れました。ゲームは、始める前に戻しました。\r\nもう一度押してください。", L"It was cut off. The game was put back as it was.\r\nPlease press again."); break;
    }
    set_status(t);
}

static void on_talked(int32_t code) {
    if (G.gift) { gift_talked(code); return; }
    if (G.xs == XS_FILE) { file_talked(code); return; }
    if (G.xs == XS_ARM) {
        if (code != TOOL_TALK_HOLD) { G.xs = XS_IDLE; trade_button(); trade_why(G.px.unfair ? PIN_E_SCORE : code); return; }
        show_scores(TR(L"MusashiGB の点", L"Scores in MusashiGB"), G.px.got);
        hotaru_clear(&G.h);
        hotaru_trade_begin(&G.po, G.px.got, PIN_SIZE);
        G.xs = XS_REAL; G.postAt = G.realAt = GetTickCount64();
        trade_button();
        set_status(TR(L"2/2  次は実機です。ハイスコアの画面で「そうしん」を選び、ゲームボーイカラー本体の赤外線の窓を、ハチに近づけてください。",
                      L"2/2  Now the real console. Choose そうしん (Send) on the high score screen and hold its own infrared window close to Hachi."));
        post_line();
    } else if (G.xs == XS_GIVE) {
        G.xs = XS_IDLE;
        trade_button();
        if (code == TOOL_TALK_COMMIT) {
            WCHAR t[80];
            if (G.h.way >= 0 && !G.unsure) wsprintfW(t, TR(L"実機から届いた点（光の長さ：%d 番）", L"Scores from the real game (light length %d)"), G.h.way);
            else wsprintfW(t, L"%s", TR(L"実機から届いた点", L"Scores from the real game"));
            show_scores(t, G.h.mail);
            set_status(G.unsure ? TR(L"MusashiGB に実機の点が入りました。\r\n実機の返事が読めなかったので、実機のハイスコアも見てください。入っていなければ、もう一度こうかんできます。",
                                     L"MusashiGB has the scores of the real game.\r\nIts last answer could not be read, so check the high scores there too. You can exchange again if needed.")
                                : TR(L"点をこうかんしました！\r\n両方のハイスコアを見てください。", L"The scores were exchanged!\r\nLook at the high scores on both sides."));
        } else
            set_status(TR(L"実機には点が届きましたが、MusashiGB へは渡せませんでした。\r\nもう一度こうかんしてください（同じ点は 2 つになりません）。",
                          L"The real game got the scores, but the game in MusashiGB did not.\r\nPlease exchange again (the same score is not listed twice)."));
    }
}

/* ハチから結果が来た。同じ知らせは 2 回来る */
static void on_traded(void) {
    if (G.xs != XS_REAL) return;
    int r = G.h.traded;
    if (G.gift) { gift_done(r); return; }
    G.po.state = HP_IDLE;
    if (r == HQ_DONE || r == HQ_UNSURE) {
        if (!hotaru_have(&G.h, PIN_SIZE) || !pin_ok(G.h.mail)) {
            trade_end(TR(L"実機には点が届きましたが、実機の点がパソコンへ来る途中で欠けました。\r\nもう一度こうかんしてください（同じ点は 2 つになりません）。",
                         L"The real game got the scores, but its own were lost on the way to the PC.\r\nPlease exchange again (the same score is not listed twice)."));
            return;
        }
        if (!pin_fair(G.h.mail)) {
            show_scores(TR(L"実機から届いた点（渡していません）", L"Scores from the real game (not given)"), G.h.mail);
            trade_end(TR(L"実機の点に、ゲームでは作れない点か名前があるので、MusashiGB へは渡しませんでした。\r\n実機には、MusashiGB の点が届いています。",
                         L"The real game sent a score or name the game cannot make, so it was not given to MusashiGB.\r\nThe real game did get the scores from MusashiGB."));
            return;
        }
        G.unsure = r == HQ_UNSURE;
        memcpy(G.px.mine, G.h.mail, PIN_SIZE);
        G.xs = XS_GIVE;
        trade_button();
        set_status(TR(L"実機とこうかんできました。MusashiGB に渡しています…", L"Exchanged with the real game. Giving the scores to MusashiGB..."));
        if (!talk_start(1)) on_talked(TOOL_LIGHT_E_BROKEN);
    } else trade_end(r == HQ_NOBODY ? TR(L"実機の「そうしん」が来ませんでした。どちらの点も変わっていません。\r\n本体の赤外線の窓を近づけて、もう一度試してください。", L"The real game did not start sending. No scores were changed.\r\nHold the console's infrared window closer and try again.")
                                    : TR(L"やめました。", L"Stopped."));
}

/* 実機を待つ間の、つながり具合の言葉 */
static void trade_meter(void) {
    if (G.gift) {
        if (G.h.reached < 25) set_status(TR(L"光が途中で欠けました。実機のゲームは変わっていません。\r\n向きを少し変えて、実機でもう一度 A ボタンを押してください。", L"Part of the light was lost. The real game was not changed.\r\nChange the angle a little and press A on the real game again."));
        return;
    }
    if (G.h.heard == 25 && G.h.reached == 25) return;          /* すぐあとに、結果か「もう一度」が来る */
    if (!G.h.reached) set_status(TR(L"実機の合図は見えましたが、こちらの返事が届いていません。\r\nLED のほうへ寄せて、もう一度「そうしん」を選んでください。", L"The real game's call is visible, but our answer does not reach it.\r\nMove it toward the LED and choose そうしん (Send) again."));
    else set_status(TR(L"光が途中で欠けました。実機の点は変わっていません。\r\n向きを少し変えて、もう一度「そうしん」を選んでください。", L"Part of the light was lost. The real game's scores were not changed.\r\nChange the angle a little and choose そうしん (Send) again."));
}

/* ------------------------------------------------------------------ ゲームの欄 */

/* 見えたとおりに渡せるか。できなければ、光りっぱなしにして渡す */
static int exact(void) { return !g_easy && G.bursts && G.h.canBurst; }

/* いまの渡し方。本体かハチが古いと、だまって「のばして渡す」になるので、理由も出す */
static const WCHAR *way(void) {
    if (G.state != ST_READY) return L"-";
    if (!G.remote) return TR(L"渡せません（MusashiGB が古い）", L"Not possible (MusashiGB is too old)");
    if (g_easy) return TR(L"光をのばして渡します", L"Stretched");
    if (!G.h.canBurst) return TR(L"光をのばして渡します（ハチが古い）", L"Stretched (the Hachi sketch is old)");
    if (!G.bursts) return TR(L"光をのばして渡します（MusashiGB が古い）", L"Stretched (MusashiGB is old)");
    return TR(L"見えたとおりに渡します", L"Just as it is seen");
}

/* 本物のリモコンの光を、いま動いているゲームに渡す。ハチが「光が見えた」（@L）か、見えた光（@B、burst = 1）を言うたびに呼ぶ */
static void remote_seen(int burst) {
    if (burst != exact()) return;                /* 新しいハチは両方を送る。使うのは、どちらか 1 つ */
    if (!G.remote) { too_old(); return; }
    if (!G.items[G.sel].running) { set_status(TR(L"光は見えました。\r\nMusashiGB で、ちっちゃいエイリアンを開いてください。", L"Light seen.\r\nOpen Chee-Chai Alien in MusashiGB.")); return; }
    int32_t code;
    if (burst) {
        ToolBurst b[8];
        for (int i = 0; i < G.h.bursts; i++) { b[i].at = G.h.at[i]; b[i].len = G.h.len[i]; }
        code = G.bursts(b, (uint32_t)G.h.bursts);
    } else code = G.remote(SHINE_MS);
    switch (code) {
    case TOOL_OK:
        if (!G.litAt) InvalidateRect(G.hw, &METER, 0);
        G.litAt = GetTickCount64();
        set_status(TR(L"リモコンの光を、ゲームに渡しています！\r\n「ロックオン！」が出たら A ボタン。「れんだせよ！」が出たら、A を連打してください。",
                      L"Passing the light to the game!\r\nPress A when it locks on, then press A as fast as you can when the game tells you to."));
        break;
    case TOOL_LIGHT_E_BUSY: set_status(TR(L"光は見えましたが、いまは渡せません。\r\n一時停止や 2P の通信をやめてください。", L"Light seen, but it cannot be passed now.\r\nEnd the pause or 2P link play.")); break;
    case TOOL_LIGHT_E_NO_IR: set_status(TR(L"光は見えましたが、渡せませんでした。\r\nMusashiGB のゲームを、カラーモードで開いてください。", L"Light seen, but it could not be passed.\r\nOpen the game in color mode.")); break;
    default: set_status(TR(L"光は見えましたが、ゲームに渡せませんでした。\r\nMusashiGB で、ちっちゃいエイリアンが動いているか見てください。", L"Light seen, but it could not be passed to the game.\r\nCheck that Chee-Chai Alien is running in MusashiGB.")); break;
    }
}

/* 手紙のゲーム（カートに赤外線がある）が動いている時は、リモコンの光も、見えたとおりに渡す（リモコンシャワー）。
 * 「光っている」だけを渡すと、ゲームはどのリモコンにも同じ答えを出す。だから、光を写せない古いハチの時は渡さない。
 * 手紙の光は 1 つ 0.1ms より短く、ハチがリモコンと見分ける */
static int shower(void) { return kind() == GK_MAIL && G.items[G.sel].running && G.bursts && G.h.canBurst; }

static void shower_seen(void) {
    ToolBurst b[8];
    if (!shower() || G.busy || G.po.state != HP_IDLE) return;
    for (int i = 0; i < G.h.bursts; i++) { b[i].at = G.h.at[i]; b[i].len = G.h.len[i]; }
    int32_t code = G.bursts(b, (uint32_t)G.h.bursts);
    G.litAt = GetTickCount64();
    if (code == TOOL_OK)
        set_status(TR(L"リモコンの光を、見えたとおりにゲームへ渡しています。\r\nゲームに「リモコンのボタンをおしてね」と出ている間、押し続けてください。",
                      L"Passing the remote's light to the game just as it is seen.\r\nHold the button while the game asks you to press one."));
    else if (code == TOOL_LIGHT_E_BUSY)
        set_status(TR(L"リモコンの光は見えましたが、いまは渡せません。\r\n一時停止や 2P の通信をやめてください。", L"The remote's light was seen, but it cannot be passed now.\r\nEnd the pause or 2P link play."));
    else
        set_status(TR(L"リモコンの光は見えましたが、ゲームに渡せませんでした。\r\n新しい MusashiGB で、ゲームが動いているか見てください。", L"The remote's light was seen, but it could not be passed.\r\nCheck that the game is running in a new MusashiGB."));
}

static void show(HWND w, int on) { if (w) ShowWindow(w, on ? SW_SHOW : SW_HIDE); }

static void show_panel(void) {
    int k = kind(), mail = k == GK_MAIL, pin = k == GK_PINBALL, gift = k == GK_GIFT;
    show(G.mailHead, mail); show(G.title, mail); show(G.body, mail); show(G.save, mail); show(G.post, mail); show(G.takeBtn, mail); show(G.give, mail);
    show(G.head, pin); show(G.red, pin); show(G.blue, pin); show(G.trade, pin || gift); trade_button();
    show(G.note, k == GK_LATER || k == GK_REMOTE || gift); show(G.easy, k == GK_REMOTE);
    SetWindowTextW(G.note, gift ? TR(L"ふしぎなおくりもの：ホタルは運ぶだけです。\r\n何が届くかと、1 日の回数は、ゲームが決めます。", L"Mystery Gift: Hotaru only carries it.\r\nThe games decide what arrives and how often.") : k == GK_REMOTE ? TR(L"リモコンのどのボタンでもかまいません。\r\nつかまえるまで、押し続けてください。", L"Any button of the remote will do.\r\nHold it until you catch the alien.")
                                          : TR(L"このゲームには、まだ対応していません。\r\nこれから増やしていきます。", L"This game is not supported yet.\r\nMore games will be added."));
    G.litAt = 0;
    InvalidateRect(G.hw, &METER, 0);
}

static void choose(int i) {
    int before = kind();
    G.sel = i;
    SendMessageW(G.game, CB_SETCURSEL, (WPARAM)i, 0);
    if (kind() == before) return;
    show_panel();
    if (G.state == ST_READY && !G.busy && G.po.state == HP_IDLE) waiting();
}

/* 本体の一覧から、赤外線のゲームだけを出す。最後に、いつでも使える「手紙」を置く */
static void list_games(void) {
    static ToolGame g[256];
    static Item now[GAMES_MAX + 1];
    int32_t more = 0, n = G.games ? G.games(g, 256, &more) : 0;
    int k = 0, run = -1;
    for (int i = 0; i < n && k < GAMES_MAX; i++) {
        int kd = hotaru_game(g[i].header, g_en, now[k].name), same = 0;
        if (kd == GK_NONE) continue;
        for (int j = 0; j < k; j++) if (same_text(now[j].name, now[k].name)) same = 1;
        if (same) continue;
        now[k].kind = kd; now[k].running = g[i].running != 0;
        if (now[k].running) run = k;
        k++;
    }
    now[k].kind = GK_MAIL; now[k].running = 0;
    const WCHAR *m = TR(L"手紙（GB KISS の KISS MAIL）", L"Letters (KISS MAIL of GB KISS)");
    int c = 0; for (; m[c]; c++) now[k].name[c] = m[c];
    now[k++].name[c] = 0;
    G.listAt = GetTickCount64() + (more ? 500 : 5000);
    int same = k == G.itemN;
    for (int i = 0; same && i < k; i++) same = now[i].running == G.items[i].running && same_text(now[i].name, G.items[i].name);
    if (same || G.xs != XS_IDLE) return;
    int before = G.itemN ? kind() : -1, sel = k - 1;
    if (G.picked) { for (int i = 0; i < k; i++) if (same_text(now[i].name, G.items[G.sel].name)) sel = i; }
    else if (run >= 0) sel = run;
    SendMessageW(G.game, CB_RESETCONTENT, 0, 0);
    for (int i = 0; i < k; i++) {
        WCHAR t[80];
        G.items[i] = now[i];
        wsprintfW(t, L"%s%s", now[i].name, now[i].running ? TR(L"（いま動いている）", L" (running)") : L"");
        SendMessageW(G.game, CB_ADDSTRING, 0, (LPARAM)t);
    }
    G.itemN = k; G.sel = sel;
    SendMessageW(G.game, CB_SETCURSEL, (WPARAM)sel, 0);
    if (kind() != before) {
        show_panel();
        if (G.state == ST_READY && !G.busy && G.po.state == HP_IDLE) waiting();
    }
}

static void tick(void) {
    if (!G.asking && GetTickCount64() > G.listAt) list_games();
    if (G.state == ST_CLOSED || G.asking) return;
    uint8_t b[512];
    for (int round = 0; round < 8; round++) {
        int n = hotaru_port_read(b, sizeof b);
        if (n < 0) { disconnect(TR(L"Uno との線が切れました。USB を確かめて、もう一度つないでください。", L"Lost the Uno. Check the USB cable and connect again.")); return; }
        for (int i = 0; i < n; i++) {
            switch (hotaru_feed(&G.h, b[i])) {
            case HT_HELLO:
                if (G.h.hello < 0) { disconnect(TR(L"Uno のプログラムの版が合いません。ハチ（Hachi.ino）を新しくしてください。", L"The Uno sketch version does not match. Please update Hachi.ino.")); return; }
                if (G.state == ST_ASKING) { remember_port(); set_state(ST_READY); waiting(); G.blindAt = GetTickCount64(); }
                if (G.xs == XS_REAL) G.postAt = GetTickCount64();           /* ハチは、実機を待つ間も名乗る */
                break;
            case HT_METER:
                G.blindAt = 0;
                G.meterAt = GetTickCount64();
                InvalidateRect(G.hw, &METER, 0);
                if (G.xs == XS_REAL) { G.postAt = G.meterAt; trade_meter(); break; }
                if (kind() != GK_MAIL) break;
                if (G.po.state != HP_IDLE) { G.postAt = G.meterAt; hotaru_post_listening(&G.po); if (G.po.state == HP_RUN) post_meter(); break; }
                if (light_side() > 0 && G.h.heard < 25) set_status(TR(L"光がまぶしすぎて、点めつが読みにくくなっています。\r\n少し遠ざけてください。", L"The light is too bright to read the blinking.\r\nMove a little away."));
                else if (light_side() < 0 && G.h.heard < 25) set_status(TR(L"光が弱いです。もう少し近づけてください。", L"The light is weak. Move a little closer."));
                else if (G.h.heard == 25 && G.h.reached == 25) set_status(TR(L"いい感じです。そのまま動かさないでください。", L"Good. Keep it still."));
                else if (G.h.heard < 25) set_status(TR(L"ゲームの光が見えています。「聞く」が 25 になる場所を探してください。", L"The game's light is visible. Find the spot where Hearing reaches 25."));
                else set_status(TR(L"よく聞こえています。「届く」が 25 になるように、LED のほうへ寄せてください。", L"Hearing is good. Move toward the LED until Reaching is 25."));
                break;
            case HT_CAP:
                if (kind() == GK_REMOTE && way() != G.wayShown) InvalidateRect(G.hw, &METER, 0);
                break;
            case HT_LIGHT:
                G.blindAt = 0;
                if (G.xs != XS_IDLE) break;
                if (kind() == GK_REMOTE) { remote_seen(0); break; }
                if (kind() == GK_GIFT) { set_status(TR(L"光が見えました。\r\n先に「おくりものを運ぶ」を押してください。", L"Light seen.\r\nPress Carry the gifts first.")); break; }
                if (shower() && G.litAt) break;                             /* 写した光のほうを渡している */
                if (kind() == GK_PINBALL) { set_status(TR(L"光が見えました。\r\n点をこうかんするには、先に「点をこうかんする」を押してください。", L"Light seen.\r\nTo exchange scores, press Exchange scores first.")); break; }
                set_status(TR(L"光は見えましたが、手紙ではありません（リモコンなど）。\r\nゲームのときは、向きと距離を変えてみてください。", L"Light seen, but not a letter (a TV remote, for example).\r\nIf it is the game, change the angle or distance."));
                break;
            case HT_BURST:
                G.blindAt = 0;
                if (G.xs == XS_IDLE && kind() == GK_REMOTE) remote_seen(1);
                else if (G.xs == XS_IDLE) shower_seen();
                break;
            case HT_ACK:
                hotaru_post_ack(&G.po, G.h.ack);
                G.postAt = GetTickCount64();
                if (G.po.state == HP_IDLE) post_button();
                break;
            case HT_SENT:
                on_sent();
                break;
            case HT_TRADED:
                on_traded();
                break;
            case HT_AGAIN:
                if (G.xs == XS_REAL) set_status(TR(L"実機の点は受け取れました。渡すほうが届いたか分かりません。\r\n実機に「失敗」と出たら、もう一度「そうしん」を選んでください（光の長さを変えて試します）。", L"We have the real game's scores, but cannot tell whether ours arrived.\r\nIf the real game shows a failure, choose そうしん (Send) again. Another light length will be tried."));
                break;
            case HT_GO:
                G.busy = 1;
                G.postAt = GetTickCount64();
                set_status(TR(L"つながりました！ 動かさないでください…", L"Connected! Keep it still..."));
                break;
            case HT_FILE:
                on_file();
                break;
            case HT_RESULT:
                on_result();
                break;
            }
        }
        if (n < (int)sizeof b) break;
    }
    uint64_t now = GetTickCount64();
    post_line();
    if (G.po.state == HP_RUN && now - G.postAt > POST_QUIET_MS) {   /* 結果の行が来ない（途中で消えた、Uno がやり直した） */
        G.po.state = HP_IDLE; G.busy = 0;
        post_button();
        if (G.xs == XS_REAL) { trade_end(G.gift ? TR(L"Uno から返事が来なくなりました。\r\n実機の画面を見てください。MusashiGB のゲームは変わっていません。", L"The Uno stopped answering.\r\nCheck the screen of the real game. The game in MusashiGB was not changed.") : TR(L"Uno から返事が来なくなりました。\r\n実機のハイスコアを見てください。MusashiGB の点は変わっていません。", L"The Uno stopped answering.\r\nCheck the high scores on the real game. The scores in MusashiGB were not changed.")); return; }
        set_status(TR(L"Uno から結果が来ませんでした。\r\nゲームの画面で、届いたか見てください。", L"The Uno did not report a result.\r\nCheck the game screen to see whether it arrived."));
    }
    if (G.xs == XS_REAL && now - G.realAt > HOLD_MS) {         /* Uno がやり直して、忘れてしまった時など */
        hotaru_post_stop(&G.po); post_line();
        trade_end(G.gift ? TR(L"実機が話しかけてきませんでした。\r\nもう一度試してください。", L"The real game did not call.\r\nPlease try again.") : TR(L"実機の「そうしん」が来ませんでした。\r\nもう一度試してください。", L"The real game did not start sending.\r\nPlease try again."));
    }
    if (G.state == ST_ASKING && now - G.openedAt > HELLO_WAIT_MS) {
        disconnect(TR(L"ホタルが見つかりません。何も書いていません。\r\nポートの番号、配線、Uno のプログラム（ハチ）を確かめてください。",
                      L"Hotaru was not found. Nothing was written.\r\nCheck the port, the wiring and the Uno sketch (Hachi)."));
        return;
    }
    if (G.po.state != HP_IDLE || G.xs != XS_IDLE) G.blindAt = 0;
    if (G.state == ST_READY && G.blindAt && now - G.blindAt > BLIND_MS) {
        G.blindAt = 0;
        set_status(TR(L"まだ光が 1 つも見えていません。テレビのリモコンを黒い部品に向けて、ボタンを押してみてください。それでも変わらなければ、部品の足と線を見てください。",
                      L"No light seen yet. Point a TV remote at the black part and press a button. If nothing changes, check its legs and wires."));
    }
    if (G.litAt && now - G.litAt > LIT_MS) {         /* リモコンが離れた */
        G.litAt = 0;
        InvalidateRect(G.hw, &METER, 0);
        if (G.state == ST_READY && !G.busy && G.po.state == HP_IDLE && G.xs == XS_IDLE) waiting();
    }
    if (G.meterAt && !G.busy && G.xs != XS_REAL && now - G.meterAt > 3000) {      /* 光が離れた */
        G.meterAt = 0; G.h.heard = G.h.reached = G.h.light = 0;
        InvalidateRect(G.hw, &METER, 0);
    }
}

static int put(WCHAR *o, int n, const WCHAR *s) { while (*s) o[n++] = *s++; o[n] = 0; return n; }

static void save_mail(void) {
    static WCHAR path[1024], text[800];
    static char utf8[2600];
    uint8_t mail[HOTARU_MAIL]; uint16_t bad; int own = edited() || !G.got;       /* own = 自分で書いた（直した）手紙 */
    read_edits();
    if (hotaru_encode(G.titleW, G.bodyW, mail, &bad) == HE_EMPTY) { set_status(TR(L"手紙が空です。", L"The letter is empty.")); return; }
    if (own) GetLocalTime(&G.when);
    const SYSTEMTIME *w = &G.when;
    wsprintfW(path, L"hotaru_%04d%02d%02d_%02d%02d%02d.txt", w->wYear, w->wMonth, w->wDay, w->wHour, w->wMinute, w->wSecond);
    OPENFILENAMEW of; memset(&of, 0, sizeof of);
    of.lStructSize = sizeof of; of.hwndOwner = G.hw; of.lpstrFile = path; of.nMaxFile = 1024;
    of.lpstrFilter = L"Text (*.txt)\0*.txt\0"; of.lpstrDefExt = L"txt"; of.Flags = OFN_FLAGS;
    of.lpstrTitle = TR(L"手紙を保存", L"Save the letter");
    if (!GetSaveFileNameW(&of)) return;
    WCHAR d[64];
    wsprintfW(d, L"%04d-%02d-%02d %02d:%02d:%02d\r\n\r\n", w->wYear, w->wMonth, w->wDay, w->wHour, w->wMinute, w->wSecond);
    int n = put(text, 0, TR(L"題名：", L"Title: ")); n = put(text, n, G.titleW); n = put(text, n, L"\r\n");
    n = put(text, n, own ? TR(L"書いた日時：", L"Written: ") : TR(L"受け取った日時：", L"Received: ")); n = put(text, n, d);
    n = put(text, n, G.bodyW); n = put(text, n, L"\r\n");
    int k = WideCharToMultiByte(65001, 0, text, n, utf8, sizeof utf8, 0, 0);
    HANDLE f = CreateFileW(path, 0x40000000u, 0, 0, 2u /* CREATE_ALWAYS */, 0x80u, 0);
    DWORD done = 0; int ok = k > 0 && f != INVALID_HANDLE;
    if (ok) ok = WriteFile(f, utf8, (DWORD)k, &done, 0) && done == (DWORD)k;
    if (f != INVALID_HANDLE) CloseHandle(f);
    if (!ok) MessageBoxW(G.hw, TR(L"保存できませんでした。場所を変えて、もう一度試してください。", L"Could not save. Please try another place."), TR(L"ホタル", L"Hotaru"), MB_ICONERROR);
    else set_status(TR(L"手紙を保存しました。", L"The letter was saved."));
}

/* 窓に出ている手紙を、Uno から実機へ送る。押されたときだけ */
static void post_mail(void) {
    uint8_t mail[HOTARU_MAIL];
    if (G.po.state != HP_IDLE) {
        if (G.busy) return;                                    /* 会話が始まったら、終わるまで待つ */
        hotaru_post_stop(&G.po); post_line();
        set_status(TR(L"やめています…", L"Stopping..."));
        return;
    }
    if (G.state != ST_READY) { set_status(TR(L"先に、Uno とつないでください。", L"Connect to the Uno first.")); return; }
    if (!G.h.canSend) { set_status(TR(L"この Uno のプログラムは、まだ送れません。\r\n新しいハチ（Hachi.ino、0.4.0 から）を書き込んでください。", L"This Uno sketch cannot send yet.\r\nPlease write the new Hachi.ino (0.4.0 or later).")); return; }
    if (G.busy || G.xs != XS_IDLE || !make_mail(mail)) return;
    hotaru_post_begin(&G.po, mail);
    G.postAt = GetTickCount64();
    post_button();
    set_status(TR(L"手紙を Uno に預けています…", L"Handing the letter to the Uno..."));
    post_line();
}

/* 渡せない・受け取れない理由 */
static void show_why(int32_t code, int take) {
    const WCHAR *t;
    switch (code) {
    case TOOL_LETTER_E_NO_GAME:
        t = TR(L"MusashiGB でゲームが動いていません。\r\n先にゲームを開いてください。", L"No game is running in MusashiGB.\r\nOpen a game first."); break;
    case TOOL_LETTER_E_NO_IR:
        t = TR(L"このゲームのカートには、赤外線がありません。", L"This game's cartridge has no infrared."); break;
    case TOOL_LETTER_E_WAITING:
        t = !take ? TR(L"MusashiGB のゲームが、手紙を待っていません。\r\nKISS MAIL の「じゅしんする」で待たせてから、押してください。（KISS メニューの「受信」は別のものです）",
               L"The game is not waiting for a letter.\r\nChoose じゅしんする (Receive) in KISS MAIL first (not 受信 in the KISS menu), then press again.")
                  : TR(L"MusashiGB のゲームが、手紙を送っていないか、手紙ではないものを送っています。\r\nKISS MAIL の「そうしんする」で待たせてください。",
                       L"The game is not sending a letter.\r\nChoose そうしんする (Send) in KISS MAIL first (not 送信 in the KISS menu), then press again."); break;
    case TOOL_LETTER_E_BROKEN:
        t = TR(L"途中で切れました。ゲームは、始める前に戻しました。\r\nもう一度押してください。", L"It was cut off. The game was put back as it was.\r\nPlease press again."); break;
    case TOOL_LETTER_E_BUSY:
        t = TR(L"いまはできません。\r\n一時停止や 2P の通信をやめてから、もう一度押してください。", L"Not possible right now.\r\nEnd the pause or 2P link play, then press again."); break;
    case TOOL_LETTER_E_TIMEOUT:
        t = TR(L"MusashiGB の答えがありませんでした。\r\n開いているメニューや設定の窓を閉じて、もう一度押してください。", L"MusashiGB did not answer.\r\nClose any open menu or dialog, then press again."); break;
    case TOOL_LETTER_E_BACKUP:
        t = TR(L"セーブの控えを取れなかったので、渡しませんでした。\r\nディスクの空きを見てください。", L"The save data could not be backed up, so nothing was given.\r\nCheck the free disk space."); break;
    default:
        t = TR(L"できませんでした。", L"It could not be done."); break;
    }
    set_status(t);
}

/* 開いた MusashiGB に、その口がない。ボタンを消すと「どこ？」と迷うので、押した時にわけを出す */
static void too_old(void) {
    set_status(TR(L"この MusashiGB では、まだ使えません。\r\n新しい MusashiGB にすると使えます。", L"This MusashiGB does not support it yet.\r\nPlease use a newer MusashiGB."));
}

/* 預かったファイルのままなら、先に KISS メニューの「受信」へ渡してみる。待っていたのがそれでなければ、ふつうの手紙として渡す */
static void give_mail(void) {
    if (G.xs != XS_IDLE) return;
    if (!G.hasFile || edited() || !G.talk || !G.cancel) { send_letter(); return; }
    G.gift = 0;                                                 /* 前におくりものを運んでいても、これは手紙のファイルの会話 */
    if (G.thread) { WaitForSingleObject(G.thread, 1000); CloseHandle(G.thread); G.thread = 0; }
    memset(&G.tt, 0, sizeof G.tt);
    G.tt.structSize = sizeof G.tt; G.tt.port = TOOL_LIGHT_CART;
    G.tt.talkMs = FILE_TALK_MS;
    for (int i = 0; i < FILE_BYTES; i++) G.giving[i] = G.file[i];
    G.tt.talk = file_talk; G.tt.user = G.giving;
    G.thread = CreateThread(0, 0, talk_thread, (void *)(uintptr_t)++G.turn, 0, 0);
    if (!G.thread) { send_letter(); return; }
    G.xs = XS_FILE;
    EnableWindow(G.game, 0); EnableWindow(G.give, 0);
    set_status(TR(L"MusashiGB の中のゲームへ渡しています…", L"Giving the letter to the game in MusashiGB..."));
}

/* 窓の手紙を、MusashiGB の中のゲームへ渡す。押されたときだけ */
static void send_letter(void) {
    uint8_t mail[HOTARU_MAIL];
    if (!G.send) { too_old(); return; }
    if (!make_mail(mail)) return;
    set_status(TR(L"MusashiGB の中のゲームへ渡しています…", L"Giving the letter to the game in MusashiGB..."));
    UpdateWindow(G.status);
    int32_t code = G.send(mail, HOTARU_MAIL);
    if (code != TOOL_LETTER_OK) { show_why(code, 0); return; }
    set_status(TR(L"MusashiGB のゲームに渡しました！\r\nゲームの画面を見てください。手紙を残すには、ゲームの「セーブする」を選びます。",
                  L"The game has the letter!\r\nLook at the game screen. To keep it, choose セーブする (Save) in the game."));
}

/* MusashiGB の中のゲームが「そうしんする」で待っている手紙を、窓に受け取る。押されたときだけ */
static void take_mail(void) {
    uint8_t mail[HOTARU_MAIL];
    if (!G.take) { too_old(); return; }
    if (!may_replace(TR(L"書きかけの手紙と入れかえますか？", L"Replace the letter you are writing?"))) return;
    set_status(TR(L"MusashiGB の中のゲームから受け取っています…", L"Receiving the letter from the game in MusashiGB..."));
    UpdateWindow(G.status);
    int32_t code = G.take(mail, HOTARU_MAIL);
    if (code != TOOL_LETTER_OK) { show_why(code, 1); return; }
    put_mail(mail);
    set_status(TR(L"MusashiGB のゲームから手紙を受け取りました！\r\n「実機に送る」で、このままゲームボーイへ送れます。",
                  L"Received the letter from the game in MusashiGB!\r\nPress Send to GB to send it on to a real Game Boy."));
}

static HWND child(const WCHAR *cls, const WCHAR *text, DWORD style, DWORD ex, int x, int y, int w, int h, int id, HFONT f) {
    HWND c = CreateWindowExW(ex, cls, text, WS_CHILD | WS_VISIBLE | style, x, y, w, h, G.hw, (HMENU)(uintptr_t)id, g_inst, 0);
    SendMessageW(c, WM_SETFONT, (WPARAM)f, 1);
    return c;
}

static LRESULT CALLBACK proc(HWND hw, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_CREATE: {
        G.hw = hw;
        child(L"STATIC", TR(L"COM ポート", L"COM port"), 0, 0, 16, 18, 84, 22, 0, g_font);
        G.port = child(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, 0, 100, 14, 160, 240, ID_PORT, g_font);
        SendMessageW(G.port, CB_SETDROPPEDWIDTH, 330, 0);      /* 開いた時は、製品名まで見えるように広げる */
        G.connect = child(L"BUTTON", L"", BS_DEFPUSHBUTTON | WS_TABSTOP, 0, 266, 13, 84, 28, ID_CONNECT, g_bold);
        G.refresh = child(L"BUTTON", TR(L"一覧を更新", L"Refresh"), WS_TABSTOP, 0, 356, 13, 88, 28, ID_REFRESH, g_font);
        child(L"STATIC", TR(L"ゲーム", L"Game"), 0, 0, 16, 52, 84, 22, 0, g_font);
        G.game = child(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, 0, 100, 48, 344, 240, ID_GAME, g_font);
        G.status = child(L"STATIC", L"", 0, 0, 16, 84, 428, 64, 0, g_font);
        child(L"STATIC", TR(L"つながり具合", L"Connection"), 0, 0, 16, 154, 200, 22, 0, g_bold);
        G.autoBox = child(L"BUTTON", TR(L"開いたら自動でつなぐ", L"Connect automatically"), BS_AUTOCHECKBOX | WS_TABSTOP, 0, 250, 152, 194, 24, ID_AUTO, g_font);
        SendMessageW(G.autoBox, BM_SETCHECK, (WPARAM)g_auto, 0);
        /* 手紙 */
        G.mailHead = child(L"STATIC", TR(L"手紙", L"Letter"), 0, 0, 16, 270, 200, 22, 0, g_bold);
        G.title = child(L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP, WS_EX_CLIENTEDGE, 16, 294, 428, 30, 0, g_mail);
        G.body = child(L"EDIT", L"", ES_MULTILINE | ES_WANTRETURN | WS_TABSTOP, WS_EX_CLIENTEDGE, 16, 330, 428, 196, ID_BODY, g_mail);
        G.save = child(L"BUTTON", TR(L"保存...", L"Save..."), WS_TABSTOP, 0, 16, 536, 76, 28, ID_SAVE, g_font);
        G.post = child(L"BUTTON", L"", WS_TABSTOP, 0, 234, 536, 104, 28, ID_POST, g_bold);
        /* ピンボール */
        G.head = child(L"STATIC", TR(L"ハイスコア", L"High scores"), 0, 0, 16, 270, 428, 22, 0, g_bold);
        G.red = child(L"STATIC", TR(L"両方の上から 5 つを\r\n合わせて、上の 5 つが\r\n両方に残ります。", L"The best 5 of both\r\nlists are kept\r\non both sides."), SS_NOPREFIX, 0, 16, 300, 208, 150, 0, g_mail);
        G.blue = child(L"STATIC", L"", SS_NOPREFIX, 0, 236, 300, 208, 150, 0, g_mail);
        G.trade = child(L"BUTTON", L"", WS_TABSTOP, 0, 16, 536, 322, 28, ID_TRADE, g_bold);
        /* まだ話し方を知らないゲーム */
        G.note = child(L"STATIC", TR(L"このゲームには、まだ対応していません。\r\nこれから増やしていきます。", L"This game is not supported yet.\r\nMore games will be added."), 0, 0, 16, 274, 428, 60, 0, g_font);
        G.easy = child(L"BUTTON", TR(L"つかまえやすくする（光をのばして渡す）", L"Make it easy (stretch the light)"), BS_AUTOCHECKBOX | WS_TABSTOP, 0, 16, 340, 428, 24, ID_EASY, g_font);
        SendMessageW(G.easy, BM_SETCHECK, (WPARAM)g_easy, 0);
        child(L"BUTTON", TR(L"閉じる", L"Close"), WS_TABSTOP, 0, 368, 536, 76, 28, ID_CLOSE, g_font);
        if (G.host) G.takeBtn = child(L"BUTTON", TR(L"MusashiGBから受け取る", L"Take from MusashiGB"), WS_TABSTOP, 0, 16, 572, 210, 28, ID_TAKE, g_font);
        if (G.host) G.give = child(L"BUTTON", TR(L"MusashiGBに渡す", L"Give to MusashiGB"), WS_TABSTOP, 0, 234, 572, 210, 28, ID_GIVE, g_font);
        post_button(); trade_button();
        SendMessageW(G.title, EM_LIMITTEXT, 40, 0); SendMessageW(G.body, EM_LIMITTEXT, 400, 0);
        child(L"STATIC", TR(L"Uno へ書くのは、送る・こうかんする・運ぶのボタンを押した時だけです。", L"Writes to the Uno only when you press Send, Exchange or Carry."), 0, 0, 16, G.host ? 610 : 574, 428, 20, 0, g_small);
        list_games();
        set_state(ST_CLOSED);
        int ok = auto_port();
        if (ok) G.portNo = ok;
        list_ports();
        set_status(TR(L"Uno の COM ポートを選んで「つなぐ」を押してください。\r\n吸い出し機のポートは選ばないでください。", L"Choose the Uno's COM port and press Connect.\r\nDo not choose your dumper's port."));
        if (ok) connect_port();
        SetTimer(hw, ID_TIMER, 30, 0);
        return 0;
    }
    case WM_TIMER: tick(); return 0;
    case WM_TALKED: if ((uint32_t)l == G.turn) on_talked((int32_t)(uint32_t)w); return 0;
    case WM_PAINT: paint(hw); return 0;
    case WM_CTLCOLORSTATIC: {
        SetBkColor((HDC)w, RGB(245, 246, 248));
        SetTextColor((HDC)w, RGB(30, 40, 55));
        return (LRESULT)g_face;
    }
    case WM_COMMAND:
        switch (LOWORD(w)) {
        case ID_CONNECT:
            if (G.state == ST_CLOSED) connect_port();
            else disconnect(TR(L"切りました。", L"Disconnected."));
            break;
        case ID_REFRESH: list_ports(); break;
        case ID_GAME:
            if (HIWORD(w) == CBN_SELCHANGE) {
                LRESULT i = SendMessageW(G.game, CB_GETCURSEL, 0, 0);
                if (G.busy || G.po.state != HP_IDLE) SendMessageW(G.game, CB_SETCURSEL, (WPARAM)G.sel, 0);   /* 会話の途中では変えない */
                else if (i >= 0 && i < G.itemN) { G.picked = 1; choose((int)i); }
            }
            break;
        case ID_TRADE: trade_press(); break;
        case ID_PORT: if (HIWORD(w) == CBN_SELCHANGE) pick_port(); break;
        case ID_EASY: g_easy = SendMessageW(G.easy, BM_GETCHECK, 0, 0) == 1; ini_save(); InvalidateRect(G.hw, &METER, 0); break;
        case ID_AUTO: g_auto = SendMessageW(G.autoBox, BM_GETCHECK, 0, 0) == 1; ini_save(); break;
        case ID_SAVE: save_mail(); break;
        case ID_GIVE: give_mail(); break;
        case ID_TAKE: take_mail(); break;
        case ID_BODY: if (HIWORD(w) == EN_CHANGE) fix_lines(); break;
        case ID_POST: post_mail(); break;
        case ID_CLOSE: DestroyWindow(hw); break;               /* Esc（IDCANCEL）では閉じない。書きかけの手紙が消えるため */
        }
        return 0;
    case WM_CLOSE: DestroyWindow(hw); return 0;
    case WM_DESTROY:
        KillTimer(hw, ID_TIMER);
        if (G.po.state != HP_IDLE) { hotaru_post_stop(&G.po); post_line(); }
        if (G.xs != XS_IDLE && G.cancel) G.cancel();           /* 止めておいたゲームを動かす */
        hotaru_port_close();
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hw, m, w, l);
}

/* 窓を開き、閉じるまで戻らない */
static int run(HWND parent, int host, int dumperNo, const ToolHost *h) {
    if (G.hw) return TOOL_E_WINDOW;                            /* もう開いている */
    int lastPort = G.portNo;
    memset(&G, 0, sizeof G);
    G.portNo = lastPort == dumperNo ? 0 : lastPort;
    G.dumperNo = dumperNo;
    G.host = host;
    /* 前の本体には、後ろの口がない。ボタンは出しておき、押した時にわけを出す */
#define HAS(f) (h && h->structSize >= offsetof(ToolHost, f) + sizeof h->f ? h->f : 0)
    G.send = HAS(send_kiss_mail_letter);
    G.take = HAS(take_kiss_mail_letter);
    G.talk = HAS(talk_light);
    G.cancel = HAS(cancel_light);
    G.games = HAS(list_games);
    G.remote = HAS(remote_light); G.bursts = HAS(remote_bursts);
    ini_load();
    g_face = CreateSolidBrush(RGB(245, 246, 248));
    g_track = CreateSolidBrush(RGB(218, 222, 228)); g_green = CreateSolidBrush(RGB(120, 190, 60)); g_yellow = CreateSolidBrush(RGB(232, 190, 60));
    g_mid = CreateSolidBrush(RGB(196, 214, 178)); g_needle = CreateSolidBrush(RGB(30, 40, 55));
    g_font = CreateFontW(-15, 0, 0, 0, 400, 0, 0, 0, 1, 0, 0, 5, 0, L"Yu Gothic UI");
    g_bold = CreateFontW(-15, 0, 0, 0, 700, 0, 0, 0, 1, 0, 0, 5, 0, L"Yu Gothic UI");
    g_small = CreateFontW(-13, 0, 0, 0, 400, 0, 0, 0, 1, 0, 0, 5, 0, L"Yu Gothic UI");
    g_mail = CreateFontW(-18, 0, 0, 0, 400, 0, 0, 0, 1, 0, 0, 5, 0, L"BIZ UDGothic");
    WNDCLASSEXW wc; memset(&wc, 0, sizeof wc);
    wc.cbSize = sizeof wc; wc.lpfnWndProc = proc; wc.hInstance = g_inst;
    wc.hCursor = LoadCursorW(0, IDC_ARROW); wc.hbrBackground = g_face; wc.lpszClassName = L"HotaruMain";
    RegisterClassExW(&wc);
    RECT r = { 0, 0, 460, host ? 638 : 602 };
    AdjustWindowRectEx(&r, WS_TOP, 0, 0);
    HWND w = CreateWindowExW(0, L"HotaruMain", TR(L"ホタル（プラグイン） — MusashiGB  [" VERSION_W L"]", L"Hotaru (plugin) — MusashiGB  [" VERSION_W L"]"),
                             WS_TOP | WS_CLIPCHILDREN, CW_USEDEFAULT, CW_USEDEFAULT, r.right - r.left, r.bottom - r.top, parent, 0, g_inst, 0);
    if (w) {
        ShowWindow(w, SW_SHOW); SetForegroundWindow(w); UpdateWindow(w);
        MSG msg;
        while (GetMessageW(&msg, 0, 0, 0) > 0) {
            if (IsDialogMessageW(w, &msg)) continue;
            TranslateMessage(&msg); DispatchMessageW(&msg);
        }
    }
    /* FreeLibrary のあとに何も残らないように、全部片づける */
    if (G.thread) { WaitForSingleObject(G.thread, 3000); CloseHandle(G.thread); G.thread = 0; }
    G.hw = 0;
    UnregisterClassW(L"HotaruMain", g_inst);
    DeleteObject(g_font); DeleteObject(g_bold); DeleteObject(g_small); DeleteObject(g_mail);
    DeleteObject(g_face); DeleteObject(g_track); DeleteObject(g_green); DeleteObject(g_yellow);
    DeleteObject(g_mid); DeleteObject(g_needle);
    return w ? TOOL_OK : TOOL_E_WINDOW;
}

/* "COM6" → 6。ほかの形なら 0 */
static int com_number(const char *s) {
    if (!s || (s[0] | 32) != 'c' || (s[1] | 32) != 'o' || (s[2] | 32) != 'm') return 0;
    int n = 0, k = 0;
    for (s += 3; *s >= '0' && *s <= '9' && k < 4; s++, k++) n = n * 10 + (*s - '0');
    return *s ? 0 : n;
}

/* ------------------------------------------------------------------ 道具プラグインの口 v1（include/tool_plugin.h） */

__declspec(dllexport) uint32_t tool_api_version(void);
__declspec(dllexport) uint32_t tool_api_version(void) { return TOOL_API_VERSION; }

__declspec(dllexport) const ToolInfo *tool_info(void);
__declspec(dllexport) const ToolInfo *tool_info(void) {
    static const ToolInfo info = {
        TOOL_API_VERSION, sizeof(ToolInfo), "ホタル", "Hotaru", VERSION_A,
        "ホタル（赤外線の通信）...", "Hotaru (infrared)...",
    };
    return &info;
}

__declspec(dllexport) int32_t tool_open(const ToolHost *h);
__declspec(dllexport) int32_t tool_open(const ToolHost *h) {
    if (!h || h->structSize < offsetof(ToolHost, send_kiss_mail_letter)) return TOOL_E_PARAM;
    g_en = h->language == TOOL_LANG_EN;
    return run((HWND)h->window, 1, com_number(h->dumperPort), h);
}

/* 本体が終わるとき、別のスレッドから呼ばれる。待たずに戻る */
__declspec(dllexport) void tool_request_close(void);
__declspec(dllexport) void tool_request_close(void) {
    HWND w = G.hw;
    if (w) PostMessageW(w, WM_CLOSE, 0, 0);
}

/* 本体なしで試すため（rundll32）。"en" を付けると英語 */
__declspec(dllexport) void CALLBACK HotaruOpen(HWND parent, HINSTANCE inst, char *cmd, int show);
__declspec(dllexport) void CALLBACK HotaruOpen(HWND parent, HINSTANCE inst, char *cmd, int show) {
    (void)inst; (void)show;
    g_en = cmd && cmd[0] == 'e' && cmd[1] == 'n';
    run(parent, 0, 0, 0);
}
