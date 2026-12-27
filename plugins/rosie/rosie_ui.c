/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
 * etc_Plug-in: MusashiGB の公式プラグイン集 / official plugins for MusashiGB */
/* ロージー（耳まもり）。音が決めた線をこえたら音量を下げる、つぶさない、という形はリコの案（2026-12-26）。
 * 音を下げるのは本体。ここは、線を決めて、いまの音の大きさを見せる窓だけ。
 * ゲームの手前に出したまま使うので、窓を触ってもキーボードはゲームから離れない（WS_EX_NOACTIVATE）。 */
#include "rosie_win32.h"
#include "../../include/tool_plugin.h"
#include "rosie_logic.h"
#include "rosie_art.h"

#define VERSION "0.4.0"

void *memset(void *d, int c, size_t n);
void *memcpy(void *d, const void *s, size_t n);
void *memset(void *d, int c, size_t n) { uint8_t *p = d; while (n--) *p++ = (uint8_t)c; return d; }
void *memcpy(void *d, const void *s, size_t n) { uint8_t *p = d; const uint8_t *q = s; while (n--) *p++ = *q++; return d; }

static HINSTANCE g_inst;
static int g_en;
static HWND volatile g_hw;                 /* tool_request_close は別のスレッドから読む */
static int volatile g_quit;                /* ムサシが終わるので閉じる（使う人が × で閉じたのではない） */
BOOL WINAPI _DllMainCRTStartup(HINSTANCE h, DWORD reason, void *r);
BOOL WINAPI _DllMainCRTStartup(HINSTANCE h, DWORD reason, void *r) { (void)r; if (reason == 1) g_inst = h; return 1; }
#define TR(ja, en) (g_en ? (en) : (ja))

/* 窓の中の場所（96 dpi） */
enum { CW = 264, CH = 388, DOG_X = 12, DOG_Y = 12, DOG_W = 240, DOG_H = 158,
       TX = 22, TW = 220, TY = 213, FIT_Y = 258, FIT_H = 32, ON_Y = 298, ON_H = 36, RECENT = 100,
       BAR_H = 36, HIDE_X = 184, HIDE_W = 72, HIDE_H = 24, HIDE_Y = 6 };
#define STYLE 0x80C80000u                  /* POPUP|CAPTION|SYSMENU */
#define EX 0x08000080u                     /* NOACTIVATE|TOOLWINDOW */

static struct {
    const ToolHost *h;
    int dpi, on, line, owned, drag, level, down, quiet, hide;    /* line は dB、level と down は 0.1 dB */
    uint64_t until, retry;
    int recent[RECENT], at;                                /* この 10 秒の、いちばん大きい音（0.1 秒ごと） */
    uint64_t slot;
    HFONT big, mid, small;
    HBRUSH bg, gray, green, orange, knob;
} G;
static uint8_t g_pic[3][ART_W * ART_H];
static BITMAPINFO64 g_bi;

static int px(int v) { return v * G.dpi / 96; }
static COLORREF rgb(uint32_t c) { return (c >> 16 & 255) | (c & 0xFF00) | (c & 255) << 16; }

/* 覚え書き。DLL と同じフォルダの rosie.ini に、線の場所と、見はり中かを置く。
 * 書けない場所なら、覚えないだけで、ほかは同じに動く */
static WCHAR g_ini[300];
static void ini_load(void) {
    int n = (int)GetModuleFileNameW(g_inst, g_ini, 280), k = n > 0 && n < 280 ? n : 0;
    while (k > 0 && g_ini[k - 1] != '\\') k--;
    if (!k) { g_ini[0] = 0; return; }
    const WCHAR *f = L"rosie.ini";
    for (int i = 0; i < 10; i++) g_ini[k + i] = f[i];
    G.line = line_kept((int)(0u - GetPrivateProfileIntW(L"rosie", L"line", -LINE_FIRST, g_ini)));   /* 0 か、下げた分 */
    G.on = GetPrivateProfileIntW(L"rosie", L"on", 0, g_ini) == 1;
    G.hide = GetPrivateProfileIntW(L"rosie", L"hide", 0, g_ini) == 1;
}
static void ini_save(void) {
    WCHAR t[16];
    if (!g_ini[0]) return;
    wsprintfW(t, L"%d", -G.line);
    WritePrivateProfileStringW(L"rosie", L"line", t, g_ini);
    WritePrivateProfileStringW(L"rosie", L"on", G.on ? L"1" : L"0", g_ini);
    WritePrivateProfileStringW(L"rosie", L"hide", G.hide ? L"1" : L"0", g_ini);
}

/* 窓が開いたままムサシを閉じたか。開いた時に 1、× で閉じた時だけ 0 にする */
static void ini_open(int v) { if (g_ini[0]) WritePrivateProfileStringW(L"rosie", L"open", v ? L"1" : L"0", g_ini); }

static void apply(void) { G.owned = G.h->set_ear_guard(G.on, G.line * 10) == TOOL_EAR_E_OWNED; }

static int recent_peak(void) {
    int p = -960;
    for (int i = 0; i < RECENT; i++) if (G.recent[i] > p) p = G.recent[i];
    return p;
}

static void see(HWND hw) {                  /* 50 ミリ秒ごとに、本体の音の大きさを聞く */
    uint64_t now = GetTickCount64();
    ToolEarGuard e; memset(&e, 0, sizeof e); e.structSize = sizeof e;
    int32_t r = G.h->ear_guard_state(&e);
    int was = G.owned;
    if (r == TOOL_EAR_E_OWNED) { G.owned = 1; e.before = -960; e.down = 0; }
    else if (was) apply();                  /* ほかの道具が放したので、もう一度頼む */
    if (now - G.slot >= 100) { G.slot = now; G.at = (G.at + 1) % RECENT; G.recent[G.at] = -960; }
    if (r == TOOL_OK && e.before > G.recent[G.at]) G.recent[G.at] = e.before;
    int level = e.before > G.level - 20 ? e.before : G.level - 20;      /* 針は、上がる時は早く、下がる時はゆっくり */
    int down = G.on ? e.down : 0;
    if (down >= 5) { G.down = down; G.until = now + 500; }              /* 顔がちらつかないように、少し残す */
    else if (now >= G.until) G.down = 0;
    if (G.quiet > 0) G.quiet--;
    G.level = level;
    InvalidateRect(hw, 0, 0);
}

static void box(HDC dc, int x, int y, int w, int h, HBRUSH b) {
    RECT r = {px(x), px(y), px(x + w), px(y + h)}; FillRect(dc, &r, b);
}
static void text(HDC dc, const WCHAR *s, int x, int y, int w, int h, HFONT f, uint32_t color, UINT how) {
    RECT r = {px(x), px(y), px(x + w), px(y + h)};
    SelectObject(dc, f); SetTextColor(dc, rgb(color)); DrawTextW(dc, s, -1, &r, how | 0x800);
}
static void round_px(HDC dc, int l, int t, int r, int b, int c, HBRUSH br) {
    HGDIOBJ ob = SelectObject(dc, br), op = SelectObject(dc, GetStockObject(8));   /* NULL_PEN */
    RoundRect(dc, l, t, r + 1, b + 1, c, c);
    SelectObject(dc, ob); SelectObject(dc, op);
}
static void round_box(HDC dc, int x, int y, int w, int h, int c, HBRUSH b) { round_px(dc, px(x), px(y), px(x + w), px(y + h), px(c), b); }

static void hide_button(HDC dc) {
    round_box(dc, HIDE_X, HIDE_Y, HIDE_W, HIDE_H, 8, G.gray);
    text(dc, G.hide ? TR(L"出ておいで", L"Come out") : TR(L"かくれる", L"Hide"), HIDE_X, HIDE_Y, HIDE_W, HIDE_H, G.small, 0x444444, 0x25);
}
static void draw_bar(HDC dc) {
    WCHAR s[64]; const WCHAR *m = s;
    if (G.owned) m = TR(L"ほかの道具が見はり中", L"Another tool guards");
    else if (!G.on) m = TR(L"お休み中（音はそのまま）", L"Resting (sound as it is)");
    else if (G.down) wsprintfW(s, TR(L"%d dB 下げています", L"Turned down %d dB"), round_db(G.down) ? round_db(G.down) : 1);
    else wsprintfW(s, TR(L"見はり中：線 %d dB", L"On guard: %d dB"), G.line);
    text(dc, m, 12, 0, HIDE_X - 14, BAR_H, G.on && G.down && !G.owned ? G.mid : G.small, G.on && G.down && !G.owned ? 0x993556 : 0x222222, 0x24);
}
static void draw(HDC dc) {
    WCHAR s[64];
    box(dc, 0, 0, CW + 2, CH + 2, G.bg);
    SetBkMode(dc, 1);
    if (G.hide) { draw_bar(dc); hide_button(dc); return; }
    SetStretchBltMode(dc, 4); SetBrushOrgEx(dc, 0, 0, 0);        /* HALFTONE */
    int resting = !G.on || G.owned;
    StretchDIBits(dc, px(DOG_X), px(DOG_Y), px(DOG_W), px(DOG_H), 0, 0, ART_W, ART_H,
                  g_pic[resting ? 2 : G.down ? 1 : 0], &g_bi, 0, 0x00CC0020);

    hide_button(dc);
    text(dc, TR(L"いまの音", L"Sound now"), 14, 178, 120, 22, G.mid, 0x222222, 0x24);
    if (G.level <= -600) text(dc, TR(L"しずか", L"quiet"), 120, 178, CW - 134, 22, G.mid, 0x5E5E5E, 0x26);
    else { wsprintfW(s, L"%d dB", round_db(G.level)); text(dc, s, 120, 178, CW - 134, 22, G.mid, 0x222222, 0x26); }

    /* 音の針と、線のつまみ。同じ目もりの上にある */
    int l = px(TX), w = px(TW), t = px(TY - 5), b = px(TY + 5), k = l + bar_at(G.line * 10, w), v = l + bar_at(G.level, w);
    round_px(dc, l, t, l + w, b, px(6), G.gray);
    if (v > l) {
        round_px(dc, l, t, v < k ? v : k, b, px(6), G.green);
        if (v > k) round_px(dc, k, t, v, b, px(6), G.orange);
    }
    round_px(dc, k - px(3), px(TY - 13), k + px(3), px(TY + 13), px(5), G.knob);

    text(dc, TR(L"この線をこえたら下げる", L"Turn down over this line"), 14, 230, 180, 22, G.small, 0x222222, 0x24);
    wsprintfW(s, L"%d dB", G.line); text(dc, s, 160, 228, CW - 174, 26, G.big, 0x993556, 0x26);

    round_box(dc, 14, FIT_Y, CW - 28, FIT_H, 10, G.gray);
    text(dc, TR(L"いまの音に線を合わせる", L"Put the line at the sound now"), 14, FIT_Y, CW - 28, FIT_H, G.mid, 0x444444, 0x25);
    round_box(dc, 14, ON_Y, CW - 28, ON_H, 10, G.on ? G.knob : G.gray);
    text(dc, G.on ? TR(L"見はり中（押すとお休み）", L"On guard (press to rest)") : TR(L"耳を守ってもらう", L"Guard my ears"),
         14, ON_Y, CW - 28, ON_H, G.mid, G.on ? 0xFFFFFF : 0x222222, 0x25);

    const WCHAR *m = s;
    if (G.owned) m = TR(L"ほかの道具が、音を見はっています。", L"Another tool is watching the sound.");
    else if (G.quiet) m = TR(L"ゲームの音が鳴っている時に押してください。", L"Press it while the game makes sound.");
    else if (!G.on) m = TR(L"ロージーはお休み中です。\n音は、そのまま出ています。", L"Rosie is resting.\nThe sound is as it is.");
    else if (G.down) wsprintfW(s, TR(L"いま %d dB 下げています。", L"Turned down by %d dB."), round_db(G.down) ? round_db(G.down) : 1);
    else m = TR(L"聞いています。\n線をこえたら、音量を下げます。", L"Listening.\nThe volume goes down over the line.");
    text(dc, m, 14, 342, CW - 28, 40, G.small, 0x5E5E5E, 0x10);
}

static int hit(LPARAM l, int x, int y, int w, int h) {
    int mx = (int16_t)(l & 0xFFFF), my = (int16_t)(l >> 16 & 0xFFFF);
    return mx >= px(x) && mx < px(x + w) && my >= px(y) && my < px(y + h);
}
/* かくれんぼ（リコの案、2026-12-27）：絵とつまみをしまって、様子を書いた細い帯だけにする。
 * すっかり消すと、動いていることを忘れるし、呼びもどせないので、帯は残す。 */
static void fold(HWND hw, int hide) {
    RECT r = {0, 0, px(CW), px(hide ? BAR_H : CH)}, at = {0, 0, 0, 0}, wa = {0, 0, 0, 0};
    AdjustWindowRectEx(&r, STYLE, 0, EX);
    GetWindowRect(hw, &at); SystemParametersInfoW(0x30, 0, &wa, 0);
    int h = r.bottom - r.top, y = at.top;
    if (y < wa.bottom && y + h > wa.bottom) y = wa.bottom - h > wa.top ? wa.bottom - h : wa.top;   /* 下の端で出てきても、はみ出さない */
    G.hide = hide;
    SetWindowPos(hw, 0, at.left, y, r.right - r.left, h, 0x0014);
    InvalidateRect(hw, 0, 0);
}
static void put_line(int db) { if (db != G.line) { G.line = db; if (G.on) apply(); } }

static LRESULT WINAPI proc(HWND hw, UINT msg, WPARAM w, LPARAM l) {
    switch (msg) {
    case 0x0021: return 3;                                     /* WM_MOUSEACTIVATE: MA_NOACTIVATE */
    case 0x0014: return 1;                                     /* WM_ERASEBKGND */
    case 0x0216: {                                             /* WM_MOVING: 選ばれない窓は、自分で動かさないと離すまで動かない */
        const RECT *r = (const RECT *)l;
        SetWindowPos(hw, 0, r->left, r->top, 0, 0, 0x0015); return 1;
    }
    case 0x0113: see(hw); return 0;                            /* WM_TIMER */
    case 0x0203:                                               /* 続けて押した 2 回目も、1 回として数える */
    case 0x0201:                                               /* WM_LBUTTONDOWN */
        if (hit(l, HIDE_X, HIDE_Y, HIDE_W, HIDE_H)) { fold(hw, !G.hide); ini_save(); return 0; }
        if (G.hide) return 0;
        if (hit(l, TX - 10, TY - 16, TW + 20, 32)) { G.drag = 1; SetCapture(hw); put_line(line_at((int16_t)(l & 0xFFFF) - px(TX), px(TW))); }
        else if (hit(l, 14, FIT_Y, CW - 28, FIT_H)) {
            int db = line_over(recent_peak());
            if (db > 0) G.quiet = 60; else { put_line(db); ini_save(); }
        } else if (hit(l, 14, ON_Y, CW - 28, ON_H)) { G.on = !G.on; G.down = 0; apply(); ini_save(); }
        InvalidateRect(hw, 0, 0); return 0;
    case 0x0200: if (G.drag) { put_line(line_at((int16_t)(l & 0xFFFF) - px(TX), px(TW))); InvalidateRect(hw, 0, 0); } return 0;
    case 0x0202: if (G.drag) ReleaseCapture(); return 0;       /* 終わりは、次の WM_CAPTURECHANGED で */
    case 0x0215: if (G.drag) { G.drag = 0; ini_save(); } return 0;                         /* WM_CAPTURECHANGED */
    case 0x000F: {                                             /* WM_PAINT */
        PAINTSTRUCT ps; HDC dc = BeginPaint(hw, &ps), m = CreateCompatibleDC(dc);
        HBITMAP b = CreateCompatibleBitmap(dc, px(CW), px(CH)); HGDIOBJ o = SelectObject(m, b);
        draw(m); BitBlt(dc, 0, 0, px(CW), px(CH), m, 0, 0, 0x00CC0020);
        SelectObject(m, o); DeleteObject(b); DeleteDC(m); EndPaint(hw, &ps); return 0;
    }
    case 0x0010: if (!g_quit) ini_open(0); DestroyWindow(hw); return 0;       /* WM_CLOSE */
    case 0x0002: KillTimer(hw, 1); PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(hw, msg, w, l);
}

static int32_t run(void) {
    HDC dc = GetDC(0); G.dpi = GetDeviceCaps(dc, 88); ReleaseDC(0, dc);
    if (G.dpi < 96) G.dpi = 96;
    unpack(g_pic[0], sizeof g_pic[0], ART_LISTEN, sizeof ART_LISTEN);
    unpack(g_pic[1], sizeof g_pic[1], ART_GUARD, sizeof ART_GUARD);
    unpack(g_pic[2], sizeof g_pic[2], ART_NAP, sizeof ART_NAP);
    memset(&g_bi, 0, sizeof g_bi);
    g_bi.biSize = 40; g_bi.biPlanes = 1; g_bi.biBitCount = 8; g_bi.biClrUsed = 64;
    g_bi.biWidth = ART_W; g_bi.biHeight = -ART_H; g_bi.biSizeImage = ART_W * ART_H;
    for (int i = 0; i < 64; i++) g_bi.colors[i] = ART_PAL[i];

    WNDCLASSEXW wc; memset(&wc, 0, sizeof wc);
    wc.cbSize = sizeof wc; wc.style = 8; wc.lpfnWndProc = proc; wc.hInstance = g_inst;
    wc.hCursor = LoadCursorW(0, (const WCHAR *)(uintptr_t)32512); wc.lpszClassName = L"RosieMain";
    if (!RegisterClassExW(&wc)) return TOOL_E_WINDOW;
#define FONT(h, w) CreateFontW(-px(h), 0, 0, 0, w, 0, 0, 0, 128, 0, 0, 5, 0, L"Meiryo UI")
    G.big = FONT(17, 700); G.mid = FONT(14, 400); G.small = FONT(12, 400);
    G.bg = CreateSolidBrush(0xFFFFFF); G.gray = CreateSolidBrush(rgb(0xE2E2E2));
    G.green = CreateSolidBrush(rgb(0x1D9E75)); G.orange = CreateSolidBrush(rgb(0xD85A30)); G.knob = CreateSolidBrush(rgb(0x993556));

    const DWORD style = STYLE, ex = EX;
    RECT r = {0, 0, px(CW), px(G.hide ? BAR_H : CH)}, host = {0, 0, 0, 0}, wa = {0, 0, 0, 0};
    AdjustWindowRectEx(&r, style, 0, ex);
    int w = r.right - r.left, h = r.bottom - r.top;
    GetWindowRect((HWND)G.h->window, &host); SystemParametersInfoW(0x30, 0, &wa, 0);
    int x = host.left - w - 8, y = host.top;                   /* 左がわ（右はバディの場所） */
    if (x < wa.left && host.right > wa.left) x = wa.left;
    if (y + h > wa.bottom) y = wa.bottom - h;
    if (y < wa.top) y = wa.top;
    /* 持ち主は本体の窓：いつもゲームの手前にいて、ほかのソフトのじゃまはしない */
    HWND hw = CreateWindowExW(ex, L"RosieMain", TR(L"ロージー（耳まもり）", L"Rosie (ear guard)"), style, x, y, w, h, (HWND)G.h->window, 0, g_inst, 0);
    int32_t ret = TOOL_E_WINDOW;
    if (hw) {
        ret = TOOL_OK;
        ShowWindow(hw, 4);                                     /* SHOWNOACTIVATE */
        g_hw = hw; ini_open(1);
        if (G.on) apply();                                     /* 前に見はり中だった */
        SetTimer(hw, 1, 50, 0);
        MSG m;
        while (GetMessageW(&m, 0, 0, 0) > 0) DispatchMessageW(&m);
        g_hw = 0;
        G.h->set_ear_guard(0, 0);
    }
    HGDIOBJ o[] = {G.big, G.mid, G.small, G.bg, G.gray, G.green, G.orange, G.knob};
    for (size_t i = 0; i < sizeof o / sizeof *o; i++) DeleteObject(o[i]);
    UnregisterClassW(L"RosieMain", g_inst);
    return ret;
}

__declspec(dllexport) uint32_t tool_api_version(void);
__declspec(dllexport) uint32_t tool_api_version(void) { return TOOL_API_VERSION; }
__declspec(dllexport) const ToolInfo *tool_info(void);
__declspec(dllexport) const ToolInfo *tool_info(void) {
    static const ToolInfo info = {TOOL_API_VERSION, sizeof(ToolInfo), "ロージー", "Rosie", VERSION,
                                  "ロージー（耳まもり）...", "Rosie (ear guard)..."};
    return &info;
}
__declspec(dllexport) int32_t tool_open(const ToolHost *h);
__declspec(dllexport) int32_t tool_open(const ToolHost *h) {
    if (!h) return TOOL_E_PARAM;
    g_en = h->language == TOOL_LANG_EN;
    if (h->structSize < offsetof(ToolHost, ear_guard_state) + sizeof(void *) || !h->set_ear_guard || !h->ear_guard_state) {
        MessageBoxW((HWND)h->window, TR(L"このムサシには、まだ耳まもりの口がありません。\n新しい MusashiGB で使ってください。",
                    L"This MusashiGB has no ear guard for tools yet.\nPlease use a newer one."), TR(L"ロージー", L"Rosie"), 0x40);
        return TOOL_OK;
    }
    memset(&G, 0, sizeof G);
    g_quit = 0;
    G.h = h; G.line = LINE_FIRST; G.level = -960;              /* 初めての時は切。使う人が入れる */
    ini_load();
    for (int i = 0; i < RECENT; i++) G.recent[i] = -960;
    return run();
}
__declspec(dllexport) void tool_request_close(void);
__declspec(dllexport) void tool_request_close(void) {
    HWND w = g_hw;
    g_quit = 1;
    if (w) PostMessageW(w, 0x0010, 0, 0);
}
/* 見はり中のまま、ムサシを閉じていたら 1（リコの決定、2026-12-27） */
__declspec(dllexport) int32_t tool_wants_open(void);
__declspec(dllexport) int32_t tool_wants_open(void) {
    if (g_hw) return 0;
    ini_load();
    return g_ini[0] && G.on && GetPrivateProfileIntW(L"rosie", L"open", 0, g_ini) == 1;
}
