/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
 * etc_Plug-in: MusashiGB の公式プラグイン集 / official plugins for MusashiGB */
/* hotaru_ui.c — ホタル（Hotaru）の窓。MusashiIR プロジェクト、1 段目：実機の手紙を受け取って見せる。
 * 光の会話は全部 Uno がする。ここは COM ポートを読んで、窓に出すだけ。
 * 本体からは include/tool_plugin.h（道具プラグインの口 v1）で開く。
 * 本体なしで試す（Windows）：rundll32 tool_hotaru.dll,HotaruOpen      英語：rundll32 tool_hotaru.dll,HotaruOpen en */
#include "hotaru_win32.h"
#include "hotaru_port.h"
#include "hotaru_proto.h"
#include "../../include/tool_plugin.h"

#define VERSION_A "0.3.0"
#define VERSION_W L"0.3.0"

static int g_en;
#define TR(ja, en) (g_en ? (en) : (ja))

static HINSTANCE g_inst;
static HFONT g_font, g_bold, g_small, g_mail;
static HBRUSH g_face, g_white, g_track, g_green, g_yellow, g_mid, g_needle;

void *memset(void *d, int c, size_t n);
void *memcpy(void *d, const void *s, size_t n);
void *memset(void *d, int c, size_t n) { uint8_t *p = d; while (n--) *p++ = (uint8_t)c; return d; }
void *memcpy(void *d, const void *s, size_t n) { uint8_t *p = d; const uint8_t *q = s; while (n--) *p++ = *q++; return d; }
BOOL WINAPI _DllMainCRTStartup(HINSTANCE h, DWORD reason, void *r);
BOOL WINAPI _DllMainCRTStartup(HINSTANCE h, DWORD reason, void *r) { (void)r; if (reason == 1) g_inst = h; return 1; }

enum { ID_PORT = 101, ID_CONNECT, ID_REFRESH, ID_SAVE, ID_GIVE, ID_TIMER };
enum { ST_CLOSED, ST_ASKING, ST_READY };
#define BLIND_MS      10000u    /* [仮] つないでから光がまったく来ない時に、リモコンで試す案内を出すまで */
#define HELLO_WAIT_MS 6000u    /* [仮] 名乗りを待つ長さ。Uno は最初の 1〜2 秒、起動の準備をしている */
/* 光のメーター。ゲームのいちばん短い間かくは 110us。光が 0 なら見えず、110 なら次の光とつながって読めない。
   だから、まんなかの 55 がいちばん余裕のある所になる（リコの案、2026-12-23） */
#define LIGHT_FULL    110      /* [決] */
#define LIGHT_MID     (LIGHT_FULL / 2)
#define LIGHT_BAND    15       /* [仮] まんなかから、ここまでを「いい感じ」とする */

static struct {
    HWND hw, port, connect, refresh, status, title, body, save, give;
    int state, portNo;
    int dumperNo;              /* 本体が教えてくれた、ダンパーのポート。0 = 分からない */
    uint64_t openedAt, meterAt;
    uint64_t blindAt;                     /* 0 でなければ、つないでから光を 1 度も見ていない（始めた時刻） */
    int busy;                  /* 1 = 会話の途中（動かさないで） */
    int got;                   /* 受け取った手紙の数 */
    int32_t (*send)(const uint8_t *, uint32_t);   /* 本体の「中のゲームへ渡す」口。0 = 本体が対応していない */
    uint8_t letter[HOTARU_MAIL];                   /* 窓に出ている手紙（次の通信が始まっても残る） */
    WCHAR titleW[HOTARU_COLS + 1], bodyW[8 * (HOTARU_COLS + 2) + 1];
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

static const RECT METER = { 16, 142, 444, 232 };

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

static void paint(HWND hw) {
    PAINTSTRUCT ps; HDC dc = BeginPaint(hw, &ps);
    HGDIOBJ old = SelectObject(dc, g_font);
    SetBkMode(dc, 1); SetTextColor(dc, RGB(30, 40, 55));
    FillRect(dc, &METER, g_face);
    bar(dc, 142, TR(L"聞く", L"Hearing"), G.h.heard);
    bar(dc, 170, TR(L"届く", L"Reaching"), G.h.reached);
    /* 光：まんなかの緑に、針を合わせる */
    WCHAR t[48];
    int L = G.h.light, x0 = 100, w = 220;
    RECT a = { 16, 198, 96, 222 }, b = { 330, 198, 444, 222 }, all = { x0, 203, x0 + w, 217 };
    RECT good = { x0 + w * (LIGHT_MID - LIGHT_BAND) / LIGHT_FULL, 203, x0 + w * (LIGHT_MID + LIGHT_BAND) / LIGHT_FULL, 217 };
    RECT mid = { x0 + w / 2, 200, x0 + w / 2 + 1, 220 };
    DrawTextW(dc, TR(L"光", L"Light"), -1, &a, DT_VCENTER_SINGLE);
    FillRect(dc, &all, g_track);
    FillRect(dc, &good, L ? g_green : g_mid);
    FillRect(dc, &mid, g_needle);
    if (L) {
        int x = x0 + w * (L > LIGHT_FULL ? LIGHT_FULL : L) / LIGHT_FULL;
        RECT n = { x - 3, 198, x + 3, 222 };
        FillRect(dc, &n, g_needle);
        wsprintfW(t, L"%d %s", L, light_side() < 0 ? TR(L"弱い", L"Weak") : light_side() > 0 ? TR(L"まぶしい", L"Too bright") : TR(L"いい感じ", L"Good"));
        DrawTextW(dc, t, -1, &b, DT_VCENTER_SINGLE);
    }
    SelectObject(dc, old);
    EndPaint(hw, &ps);
}

static void list_ports(void) {
    WCHAR t[32];
    SendMessageW(G.port, CB_RESETCONTENT, 0, 0);
    int sel = -1, k = 0;
    for (int n = 1; n <= 99; n++) {
        if (!hotaru_port_exists(n)) continue;
        if (n == G.dumperNo) wsprintfW(t, TR(L"COM%d（ダンパー）", L"COM%d (dumper)"), n);
        else wsprintfW(t, L"COM%d", n);
        LRESULT i = SendMessageW(G.port, CB_ADDSTRING, 0, (LPARAM)t);
        if (i < 0) continue;
        SendMessageW(G.port, CB_SETITEMDATA, (WPARAM)i, n);
        if (n == G.portNo) sel = k;
        k++;
    }
    /* 前に自分でつなげたポートがあるときだけ選んでおく。勝手には選ばない */
    SendMessageW(G.port, CB_SETCURSEL, (WPARAM)(LRESULT)sel, 0);
}

static void set_state(int st) {
    G.state = st;
    SetWindowTextW(G.connect, st == ST_CLOSED ? TR(L"つなぐ", L"Connect") : TR(L"切る", L"Disconnect"));
    EnableWindow(G.port, st == ST_CLOSED);
    EnableWindow(G.refresh, st == ST_CLOSED);
}

static void disconnect(const WCHAR *why) {
    hotaru_port_close();
    hotaru_init(&G.h);
    G.busy = 0;
    set_state(ST_CLOSED);
    set_status(why);
    InvalidateRect(G.hw, &METER, 0);
}

static void connect_port(void) {
    LRESULT i = SendMessageW(G.port, CB_GETCURSEL, 0, 0);
    if (i < 0) { set_status(TR(L"Uno の COM ポートを選んでください。\r\nダンパー（吸い出し機）のポートは選ばないでください。", L"Choose the Uno's COM port.\r\nDo not choose your dumper's port.")); return; }
    int n = (int)SendMessageW(G.port, CB_GETITEMDATA, (WPARAM)i, 0);
    if (n < 1 || n == G.dumperNo) {         /* 本体が吸い出し機のために覚えているポートは、開かない */
        WCHAR t[200];
        wsprintfW(t, TR(L"COM%d は、吸い出し機のポートです。ホタルは開きません。\r\nUno のポートを選んでください。", L"COM%d is your dumper's port, so Hotaru will not open it.\r\nChoose the Uno's port."), n);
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
    set_status(TR(L"相手がホタルか確かめています…（こちらからは何も送りません）", L"Checking that this is Hotaru... (nothing is sent)"));
}

static void waiting(void) {
    set_status(TR(L"手紙を待っています。\r\nゲームの KISS MAIL で「そうしんする」を選び、赤外線の窓を近づけてください。",
                  L"Waiting for a letter.\r\nIn KISS MAIL, choose そうしんする (Send), then bring the infrared window close."));
}

static void show_mail(void) {
    hotaru_text(G.h.mail, HOTARU_COLS, G.titleW);
    int o = 0, last = 0;
    for (int r = 0; r < 8; r++) {
        int k = hotaru_text(G.h.mail + HOTARU_COLS * (r + 1), HOTARU_COLS, G.bodyW + o);
        o += k;
        if (k) last = o;
        if (r < 7) { G.bodyW[o++] = '\r'; G.bodyW[o++] = '\n'; }
    }
    G.bodyW[last] = 0;                      /* 後ろの空の行は出さない */
    GetLocalTime(&G.when);
    G.got++;
    SetWindowTextW(G.title, G.titleW);
    SetWindowTextW(G.body, G.bodyW);
    for (int i = 0; i < HOTARU_MAIL; i++) G.letter[i] = G.h.mail[i];
    EnableWindow(G.save, 1);
    if (G.give) EnableWindow(G.give, 1);
    set_status(TR(L"手紙が届きました！\r\nゲームのほうにも、終わりの知らせが出ているか見てください。",
                  L"A letter has arrived!\r\nCheck that the game also says it has finished."));
}

static void on_result(void) {
    static const WCHAR *ja[] = { L"", L"", L"あいさつが続きませんでした", L"始まりの印が読めませんでした", L"文字を聞きのがしました", L"確かめ算が合いませんでした", L"KISS MAIL ではない通信です（KISS メニューの「送信」にはまだ対応していません）", L"呼びかけに返事がありませんでした" };
    static const WCHAR *en[] = { L"", L"", L"The greeting stopped", L"Could not read the start mark", L"Missed some characters", L"The checksum did not match", L"This is not KISS MAIL (sending from the KISS menu is not supported yet)", L"No answer to our call" };
    WCHAR t[256];
    G.busy = 0;
    if (G.h.complete) { show_mail(); return; }
    int r = G.h.result;
    if (r == 6) {                                 /* 同じ所から送りなおしても届かないので、送る場所を案内する */
        set_status(TR(L"KISS MAIL の手紙ではない通信でした。\r\nKISS メニューの「送信」ではなく、KISS MAIL を開いて「そうしんする」を選んでください。",
                      L"This was not a KISS MAIL letter.\r\nOpen KISS MAIL and choose そうしんする (Send), not the send item of the KISS menu."));
        return;
    }
    const WCHAR *why = r == 0 ? TR(L"手紙は届きましたが、パソコンへ送る途中で欠けました", L"The letter arrived, but part of it was lost on the way to the PC")
                     : r >= 2 && r <= 7 ? TR(ja[r], en[r]) : TR(L"分からない結果です", L"Unknown result");
    wsprintfW(t, TR(L"途中で切れました：%s（%d 文字まで）。\r\n動かさずに、もう一度送ってください。", L"Stopped: %s (%d characters).\r\nSend again and keep it still."), why, G.h.count);
    set_status(t);
}

static void tick(void) {
    if (G.state == ST_CLOSED) return;
    uint8_t b[512];
    for (int round = 0; round < 8; round++) {
        int n = hotaru_port_read(b, sizeof b);
        if (n < 0) { disconnect(TR(L"Uno との線が切れました。USB を確かめて、もう一度つないでください。", L"Lost the Uno. Check the USB cable and connect again.")); return; }
        for (int i = 0; i < n; i++) {
            switch (hotaru_feed(&G.h, b[i])) {
            case HT_HELLO:
                if (G.h.hello < 0) { disconnect(TR(L"Uno のプログラムの版が合いません。Hotaru_Uno を新しくしてください。", L"The Uno sketch version does not match. Please update Hotaru_Uno.")); return; }
                if (G.state == ST_ASKING) { set_state(ST_READY); waiting(); G.blindAt = GetTickCount64(); }
                break;
            case HT_METER:
                G.blindAt = 0;
                G.meterAt = GetTickCount64();
                InvalidateRect(G.hw, &METER, 0);
                if (light_side() > 0) set_status(TR(L"光がまぶしすぎて、点めつが読みにくくなっています。\r\n少し遠ざけてください。", L"The light is too bright to read the blinking.\r\nMove a little away."));
                else if (light_side() < 0 && G.h.heard < 25) set_status(TR(L"光が弱いです。もう少し近づけてください。", L"The light is weak. Move a little closer."));
                else if (G.h.heard == 25 && G.h.reached == 25) set_status(TR(L"いい感じです。そのまま動かさないでください。", L"Good. Keep it still."));
                else if (G.h.heard < 25) set_status(TR(L"ゲームの光が見えています。「聞く」が 25 になる場所を探してください。", L"The game's light is visible. Find the spot where Hearing reaches 25."));
                else set_status(TR(L"よく聞こえています。「届く」が 25 になるように、LED のほうへ寄せてください。", L"Hearing is good. Move toward the LED until Reaching is 25."));
                break;
            case HT_LIGHT:
                G.blindAt = 0;
                set_status(TR(L"光は見えましたが、手紙ではありません（リモコンなど）。\r\nゲームのときは、向きと距離を変えてみてください。", L"Light seen, but not a letter (a TV remote, for example).\r\nIf it is the game, change the angle or distance."));
                break;
            case HT_GO:
                G.busy = 1;
                set_status(TR(L"つながりました！ 動かさないでください…", L"Connected! Keep it still..."));
                break;
            case HT_RESULT:
                on_result();
                break;
            }
        }
        if (n < (int)sizeof b) break;
    }
    uint64_t now = GetTickCount64();
    if (G.state == ST_ASKING && now - G.openedAt > HELLO_WAIT_MS) {
        disconnect(TR(L"ホタルの返事がないので切りました（何も送っていません）。\r\nポートの番号と、Uno のプログラムを見てください。",
                      L"Hotaru did not introduce itself, so the port was closed. Nothing was sent.\r\nCheck the port number and that Hotaru_Uno is on the Uno."));
        return;
    }
    if (G.state == ST_READY && G.blindAt && now - G.blindAt > BLIND_MS) {
        G.blindAt = 0;
        set_status(TR(L"まだ光が 1 つも見えていません。テレビのリモコンを黒い部品に向けて、ボタンを押してみてください。それでも変わらなければ、部品の足と線を見てください。",
                      L"No light seen yet. Point a TV remote at the black part and press a button. If nothing changes, check its legs and wires."));
    }
    if (G.meterAt && !G.busy && now - G.meterAt > 3000) {      /* 光が離れた */
        G.meterAt = 0; G.h.heard = G.h.reached = G.h.light = 0;
        InvalidateRect(G.hw, &METER, 0);
    }
}

static int put(WCHAR *o, int n, const WCHAR *s) { while (*s) o[n++] = *s++; o[n] = 0; return n; }

static void save_mail(void) {
    static WCHAR path[1024], text[600];
    static char utf8[2000];
    if (!G.got) return;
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
    n = put(text, n, TR(L"受け取った日時：", L"Received: ")); n = put(text, n, d);
    n = put(text, n, G.bodyW); n = put(text, n, L"\r\n");
    int k = WideCharToMultiByte(65001, 0, text, n, utf8, sizeof utf8, 0, 0);
    HANDLE f = CreateFileW(path, 0x40000000u, 0, 0, 2u /* CREATE_ALWAYS */, 0x80u, 0);
    DWORD done = 0; int ok = k > 0 && f != INVALID_HANDLE;
    if (ok) ok = WriteFile(f, utf8, (DWORD)k, &done, 0) && done == (DWORD)k;
    if (f != INVALID_HANDLE) CloseHandle(f);
    if (!ok) MessageBoxW(G.hw, TR(L"保存できませんでした。場所を変えて、もう一度試してください。", L"Could not save. Please try another place."), TR(L"ホタル", L"Hotaru"), MB_ICONERROR);
    else set_status(TR(L"手紙を保存しました。", L"The letter was saved."));
}

/* 窓に出ている手紙を、MusashiGB の中のゲームへ渡す。押されたときだけ */
static void give_mail(void) {
    if (!G.got || !G.send) return;
    set_status(TR(L"中のゲームへ渡しています…", L"Giving the letter to the game..."));
    UpdateWindow(G.status);
    const WCHAR *t;
    switch (G.send(G.letter, HOTARU_MAIL)) {
    case TOOL_LETTER_OK:
        t = TR(L"中のゲームへ渡しました！\r\nゲームの画面を見てください。手紙を残すには、ゲームの「セーブする」を選びます。",
               L"The game has the letter!\r\nLook at the game screen. To keep it, choose セーブする (Save) in the game."); break;
    case TOOL_LETTER_E_NO_GAME:
        t = TR(L"MusashiGB でゲームが動いていません。\r\n先にゲームを開いてください。", L"No game is running in MusashiGB.\r\nOpen a game first."); break;
    case TOOL_LETTER_E_NO_IR:
        t = TR(L"このゲームのカートには、赤外線がありません。", L"This game's cartridge has no infrared."); break;
    case TOOL_LETTER_E_WAITING:
        t = TR(L"中のゲームが、手紙を待っていません。\r\nKISS MAIL の「じゅしんする」で待たせてから、押してください。（KISS メニューの「受信」は別のものです）",
               L"The game is not waiting for a letter.\r\nChoose じゅしんする (Receive) in KISS MAIL first (not 受信 in the KISS menu), then press again."); break;
    case TOOL_LETTER_E_BROKEN:
        t = TR(L"途中で切れました。ゲームは、渡す前に戻しました。\r\nもう一度押してください。", L"It was cut off. The game was put back as it was.\r\nPlease press again."); break;
    case TOOL_LETTER_E_BUSY:
        t = TR(L"いまは渡せません。\r\n一時停止や 2P の通信をやめてから、もう一度押してください。", L"Not possible right now.\r\nEnd the pause or 2P link play, then press again."); break;
    case TOOL_LETTER_E_TIMEOUT:
        t = TR(L"MusashiGB が受け取れませんでした。\r\n開いているメニューや設定の窓を閉じて、もう一度押してください。", L"MusashiGB could not take the letter.\r\nClose any open menu or dialog, then press again."); break;
    case TOOL_LETTER_E_BACKUP:
        t = TR(L"セーブの控えを取れなかったので、渡しませんでした。\r\nディスクの空きを見てください。", L"The save data could not be backed up, so nothing was given.\r\nCheck the free disk space."); break;
    default:
        t = TR(L"渡せませんでした。", L"The letter could not be given."); break;
    }
    set_status(t);
}

static HWND child(const WCHAR *cls, const WCHAR *text, DWORD style, DWORD ex, int x, int y, int w, int h, int id, HFONT f) {
    HWND c = CreateWindowExW(ex, cls, text, WS_CHILD | WS_VISIBLE | style, x, y, w, h, G.hw, (HMENU)(uintptr_t)id, g_inst, 0);
    SendMessageW(c, WM_SETFONT, (WPARAM)f, 1);
    return c;
}

static LRESULT CALLBACK proc(HWND hw, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_CREATE:
        G.hw = hw;
        child(L"STATIC", TR(L"COM ポート", L"COM port"), 0, 0, 16, 18, 84, 22, 0, g_font);
        G.port = child(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, 0, 100, 14, 120, 240, ID_PORT, g_font);
        G.connect = child(L"BUTTON", L"", BS_DEFPUSHBUTTON | WS_TABSTOP, 0, 230, 13, 104, 28, ID_CONNECT, g_bold);
        G.refresh = child(L"BUTTON", TR(L"一覧を更新", L"Refresh"), WS_TABSTOP, 0, 340, 13, 104, 28, ID_REFRESH, g_font);
        G.status = child(L"STATIC", L"", 0, 0, 16, 50, 428, 64, 0, g_font);
        child(L"STATIC", TR(L"つながり具合", L"Connection"), 0, 0, 16, 120, 200, 22, 0, g_bold);
        child(L"STATIC", TR(L"手紙", L"Letter"), 0, 0, 16, 236, 200, 22, 0, g_bold);
        G.title = child(L"EDIT", L"", ES_READONLY | ES_AUTOHSCROLL | WS_TABSTOP, WS_EX_CLIENTEDGE, 16, 260, 428, 30, 0, g_mail);
        G.body = child(L"EDIT", L"", ES_READONLY | ES_MULTILINE | WS_TABSTOP, WS_EX_CLIENTEDGE, 16, 296, 428, 196, 0, g_mail);
        G.save = child(L"BUTTON", TR(L"保存...", L"Save..."), WS_TABSTOP | WS_DISABLED, 0, 16, 502, 104, 28, ID_SAVE, g_font);
        if (G.send) G.give = child(L"BUTTON", TR(L"中のゲームへ渡す", L"Give to the game"), WS_TABSTOP | WS_DISABLED, 0, 130, 502, 160, 28, ID_GIVE, g_font);
        child(L"BUTTON", TR(L"閉じる", L"Close"), WS_TABSTOP, 0, 340, 502, 104, 28, IDCANCEL, g_font);
        child(L"STATIC", TR(L"ポートへは何も書きません。読むだけです。", L"Nothing is written to the port. It is only read."), 0, 0, 16, 540, 428, 20, 0, g_small);
        set_state(ST_CLOSED);
        list_ports();
        set_status(TR(L"Uno の COM ポートを選んで「つなぐ」を押してください。\r\nダンパー（吸い出し機）のポートは選ばないでください。", L"Choose the Uno's COM port and press Connect.\r\nDo not choose your dumper's port."));
        SetTimer(hw, ID_TIMER, 30, 0);
        return 0;
    case WM_TIMER: tick(); return 0;
    case WM_PAINT: paint(hw); return 0;
    case WM_CTLCOLORSTATIC: {
        int edit = (HWND)l == G.title || (HWND)l == G.body;     /* 読むだけの入力欄も、ここに来る */
        SetBkColor((HDC)w, edit ? RGB(255, 255, 255) : RGB(245, 246, 248));
        SetTextColor((HDC)w, RGB(30, 40, 55));
        return (LRESULT)(edit ? g_white : g_face);
    }
    case WM_COMMAND:
        switch (LOWORD(w)) {
        case ID_CONNECT:
            if (G.state == ST_CLOSED) connect_port();
            else disconnect(TR(L"切りました。", L"Disconnected."));
            break;
        case ID_REFRESH: list_ports(); break;
        case ID_SAVE: save_mail(); break;
        case ID_GIVE: give_mail(); break;
        case IDCANCEL: DestroyWindow(hw); break;
        }
        return 0;
    case WM_CLOSE: DestroyWindow(hw); return 0;
    case WM_DESTROY:
        KillTimer(hw, ID_TIMER);
        hotaru_port_close();
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hw, m, w, l);
}

/* 窓を開き、閉じるまで戻らない */
static int run(HWND parent, int dumperNo, int32_t (*send)(const uint8_t *, uint32_t)) {
    if (G.hw) return TOOL_E_WINDOW;                            /* もう開いている */
    int lastPort = G.portNo;
    memset(&G, 0, sizeof G);
    G.portNo = lastPort == dumperNo ? 0 : lastPort;
    G.dumperNo = dumperNo;
    G.send = send;
    g_face = CreateSolidBrush(RGB(245, 246, 248)); g_white = CreateSolidBrush(RGB(255, 255, 255));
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
    RECT r = { 0, 0, 460, 568 };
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
    G.hw = 0;
    UnregisterClassW(L"HotaruMain", g_inst);
    DeleteObject(g_font); DeleteObject(g_bold); DeleteObject(g_small); DeleteObject(g_mail);
    DeleteObject(g_face); DeleteObject(g_white); DeleteObject(g_track); DeleteObject(g_green); DeleteObject(g_yellow);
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
        "ホタル（赤外線の手紙）...", "Hotaru (infrared letters)...",
    };
    return &info;
}

__declspec(dllexport) int32_t tool_open(const ToolHost *h);
__declspec(dllexport) int32_t tool_open(const ToolHost *h) {
    if (!h || h->structSize < offsetof(ToolHost, send_kiss_mail_letter)) return TOOL_E_PARAM;
    g_en = h->language == TOOL_LANG_EN;
    /* 前の本体には、手紙を渡す口がない。そのときはボタンを出さない */
    int has = h->structSize >= offsetof(ToolHost, send_kiss_mail_letter) + sizeof h->send_kiss_mail_letter;
    return run((HWND)h->window, com_number(h->dumperPort), has ? h->send_kiss_mail_letter : 0);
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
    run(parent, 0, 0);
}
