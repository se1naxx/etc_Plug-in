/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
 * etc_Plug-in: MusashiGB の公式プラグイン集 / official plugins for MusashiGB */
/* バディ（連射）。名前も、しっぽを振る回数が連射の回数になる形も、リコの案（2026-12-26）。
 * 連射そのものは本体がする。ここは「どのボタンを、1 秒に何回」を頼む窓だけ。
 * ゲームの手前に出したまま使うので、窓を触ってもキーボードはゲームから離れない（WS_EX_NOACTIVATE）。 */
#include "buddy_win32.h"
#include "../../include/tool_plugin.h"
#include "buddy_logic.h"
#include "buddy_art.h"

#define VERSION "0.2.0"

void *memset(void *d, int c, size_t n);
void *memcpy(void *d, const void *s, size_t n);
void *memset(void *d, int c, size_t n) { uint8_t *p = d; while (n--) *p++ = (uint8_t)c; return d; }
void *memcpy(void *d, const void *s, size_t n) { uint8_t *p = d; const uint8_t *q = s; while (n--) *p++ = *q++; return d; }

static HINSTANCE g_inst;
static int g_en;
static HWND volatile g_hw;                 /* tool_request_close は別のスレッドから読む */
BOOL WINAPI _DllMainCRTStartup(HINSTANCE h, DWORD reason, void *r);
BOOL WINAPI _DllMainCRTStartup(HINSTANCE h, DWORD reason, void *r) { (void)r; if (reason == 1) g_inst = h; return 1; }
#define TR(ja, en) (g_en ? (en) : (ja))

/* 窓の中の場所（96 dpi） */
enum { CW = 264, CH = 366, DOG_X = 12, DOG_Y = 12, DOG_W = 240, DOG_H = 158,
       TX = 22, TW = 220, TY = 218, BTN_Y = 282, BTN_H = 34, BTN_W = 115,
       BAR_H = 36, HIDE_X = 184, HIDE_W = 72, HIDE_H = 24, HIDE_Y = 6 };
#define STYLE 0x80C80000u                  /* POPUP|CAPTION|SYSMENU */
#define EX 0x08000080u                     /* NOACTIVATE|TOOLWINDOW */

static struct {
    const ToolHost *h;
    int dpi, rate, link, owned, held, drag, frame, hide;
    uint32_t buttons;
    uint64_t wag, retry;
    HFONT big, mid, small;
    HBRUSH bg, line, fill, on, fillGray, onGray;
} G;
static uint8_t g_rest[ART_W * ART_H], g_nap[ART_W * ART_H], g_wag[ART_W * ART_H], g_tail[ART_TAILS][ART_TW * ART_TH];
static BITMAPINFO64 g_bi, g_biGray;                    /* 通信プレイ中は灰色の絵（リコの案、2026-12-27） */

static int px(int v) { return v * G.dpi / 96; }
static COLORREF rgb(uint32_t c) { return (c >> 16 & 255) | (c & 0xFF00) | (c & 255) << 16; }

/* 覚え書き。DLL と同じフォルダの buddy.ini に置く。書けない場所なら、覚えないだけで、ほかは同じに動く */
static WCHAR g_ini[300];
static int ini_get(const WCHAR *key, int first) { return g_ini[0] ? (int)GetPrivateProfileIntW(L"buddy", key, first, g_ini) : first; }
static void ini_put(const WCHAR *key, int v) {
    WCHAR t[16];
    if (!g_ini[0]) return;
    wsprintfW(t, L"%d", v);
    WritePrivateProfileStringW(L"buddy", key, t, g_ini);
}
static void ini_load(void) {
    int n = (int)GetModuleFileNameW(g_inst, g_ini, 280), k = n > 0 && n < 280 ? n : 0;
    while (k > 0 && g_ini[k - 1] != '\\') k--;
    if (!k) { g_ini[0] = 0; return; }
    const WCHAR *f = L"buddy.ini";
    for (int i = 0; i < 10; i++) g_ini[k + i] = f[i];
    G.rate = rate_kept(ini_get(L"speed", RATE_FIRST));
    G.buttons = buttons_kept(ini_get(L"buttons", TOOL_TURBO_A));
    G.hide = ini_get(L"hide", 0) == 1;
}
static void ini_save(void) { ini_put(L"speed", G.rate); ini_put(L"buttons", (int)G.buttons); ini_put(L"hide", G.hide); }

static void apply(void) {
    int32_t r = G.h->set_turbo(G.buttons, (uint32_t)G.rate);
    G.link = r == TOOL_TURBO_E_BUSY;
    G.owned = r == TOOL_TURBO_E_OWNED;
}

static void see(HWND hw) {                  /* 本体の今の様子に、窓を合わせる */
    uint64_t now = GetTickCount64();
    int32_t s = G.h->turbo_state();
    int link = s == TOOL_TURBO_E_BUSY, held = s > 0 ? s : 0, redraw = 0;
    if (link != G.link) {
        G.link = link; G.drag = 0; redraw = 1;
        if (!link && G.buttons) apply();   /* 通信中は本体が覚えないので、もう一度頼む */
    }
    if (G.owned && now >= G.retry) { G.retry = now + 1000; apply(); redraw |= !G.owned; }
    if (held != G.held) { if (!G.held) G.wag = now; G.held = held; redraw = 1; }
    int f = held ? tail_at(now - G.wag, G.rate, ART_TAILS) : ART_TAILS / 2;
    if (f != G.frame) { G.frame = f; redraw = 1; }
    if (redraw) InvalidateRect(hw, 0, 0);
}

static void box(HDC dc, int x, int y, int w, int h, HBRUSH b) {
    RECT r = {px(x), px(y), px(x + w), px(y + h)}; FillRect(dc, &r, b);
}
static void text(HDC dc, const WCHAR *s, int x, int y, int w, int h, HFONT f, uint32_t color, UINT how) {
    RECT r = {px(x), px(y), px(x + w), px(y + h)};
    SelectObject(dc, f); SetTextColor(dc, rgb(color)); DrawTextW(dc, s, -1, &r, how | 0x800);
}
static void round_box(HDC dc, int x, int y, int w, int h, int r, HBRUSH b) {
    HGDIOBJ ob = SelectObject(dc, b), op = SelectObject(dc, GetStockObject(8));   /* NULL_PEN */
    RoundRect(dc, px(x), px(y), px(x + w) + 1, px(y + h) + 1, px(r), px(r));
    SelectObject(dc, ob); SelectObject(dc, op);
}
static void picture(HDC dc, const uint8_t *p, int x, int y, int w, int h) {       /* 絵の中の x, y, w, h の所 */
    BITMAPINFO64 *bi = G.link ? &g_biGray : &g_bi;
    bi->biWidth = w; bi->biHeight = -h; bi->biSizeImage = (DWORD)(w * h);
    int l = px(DOG_X) + x * px(DOG_W) / ART_W, r = px(DOG_X) + (x + w) * px(DOG_W) / ART_W;
    int t = px(DOG_Y) + y * px(DOG_H) / ART_H, b = px(DOG_Y) + (y + h) * px(DOG_H) / ART_H;
    StretchDIBits(dc, l, t, r - l, b - t, 0, 0, w, h, p, bi, 0, 0x00CC0020);
}

static void hide_button(HDC dc) {
    round_box(dc, HIDE_X, HIDE_Y, HIDE_W, HIDE_H, 8, G.line);
    text(dc, G.hide ? TR(L"出ておいで", L"Come out") : TR(L"かくれる", L"Hide"), HIDE_X, HIDE_Y, HIDE_W, HIDE_H, G.small, 0x444444, 0x25);
}
static void button(HDC dc, int x, const WCHAR *name, int on) {
    WCHAR s[24];
    wsprintfW(s, TR(L"%s　%s", L"%s  %s"), name, on ? TR(L"使う", L"on") : TR(L"使わない", L"off"));
    round_box(dc, x, BTN_Y, BTN_W, BTN_H, 10, on ? (G.link ? G.onGray : G.on) : G.line);
    text(dc, s, x, BTN_Y, BTN_W, BTN_H, G.mid, on ? 0xFFFFFF : 0x444444, 0x25);
}

static void draw_bar(HDC dc) {
    WCHAR s[64]; const WCHAR *m = s, *b = G.buttons == 3 ? L"A B" : G.buttons == TOOL_TURBO_A ? L"A" : L"B";
    if (G.link) m = TR(L"通信中はお休み", L"Resting: link play");
    else if (G.owned) m = TR(L"ほかの道具が連射中", L"Used by another tool");
    else if (!G.buttons) m = TR(L"お休み中", L"Resting");
    else wsprintfW(s, G.held ? TR(L"%s 連射中：%d 回", L"%s firing: %d/s") : TR(L"%s の連射：%d 回", L"%s rapid: %d/s"), b, G.rate);
    text(dc, m, 12, 0, HIDE_X - 14, BAR_H, G.mid, 0x222222, 0x24);
}
static void draw(HDC dc) {
    WCHAR s[64];
    box(dc, 0, 0, CW + 2, CH + 2, G.bg);
    SetBkMode(dc, 1);
    if (G.hide) { draw_bar(dc); hide_button(dc); return; }
    SetStretchBltMode(dc, 4); SetBrushOrgEx(dc, 0, 0, 0);       /* HALFTONE */
    if (G.link) picture(dc, g_nap, 0, 0, ART_W, ART_H);
    else if (G.held) {
        /* しっぽを絵に重ねてから、1 枚で伸ばす（つぎ目を出さない） */
        const uint8_t *q = g_tail[G.frame];
        for (int y = 0; y < ART_TH; y++) memcpy(g_wag + (size_t)(ART_TY + y) * ART_W + ART_TX, q + (size_t)y * ART_TW, ART_TW);
        picture(dc, g_wag, 0, 0, ART_W, ART_H);
    } else picture(dc, g_rest, 0, 0, ART_W, ART_H);

    hide_button(dc);
    text(dc, TR(L"速さ", L"Speed"), 14, 180, 80, 26, G.mid, 0x222222, 0x24);
    wsprintfW(s, TR(L"1秒に %d 回", L"%d a second"), G.rate);
    text(dc, s, 90, 178, CW - 104, 28, G.big, 0x222222, 0x26);
    round_box(dc, TX - 3, TY - 3, TW + 6, 6, 6, G.line);
    int k = knob_at(G.rate, TW);
    HBRUSH fill = G.link ? G.fillGray : G.fill;
    round_box(dc, TX - 3, TY - 3, k + 6, 6, 6, fill);
    round_box(dc, TX + k - 9, TY - 9, 18, 18, 18, fill);
    text(dc, TR(L"ゆっくり", L"Slow"), 14, 230, 100, 18, G.small, 0x5E5E5E, 0x24);
    text(dc, TR(L"16まで", L"up to 16"), CW - 114, 230, 100, 18, G.small, 0x5E5E5E, 0x26);
    text(dc, TR(L"連射にするボタン", L"Rapid-fire buttons"), 14, 256, CW - 28, 22, G.mid, 0x222222, 0x24);
    button(dc, 14, L"A", (G.buttons & TOOL_TURBO_A) != 0);
    button(dc, CW - 14 - BTN_W, L"B", (G.buttons & TOOL_TURBO_B) != 0);

    const WCHAR *m = s;
    if (G.link) m = TR(L"通信プレイ中は使えません。\n終わったら、また遊べます。", L"Not during link play.\nBuddy is back when it ends.");
    else if (G.owned) m = TR(L"ほかの道具が連射を使っています。", L"Another tool has rapid fire.");
    else if (!G.buttons) m = TR(L"バディはお休み中です。\n連射にするボタンを選んでください。", L"Buddy is resting.\nChoose a button for rapid fire.");
    else if (G.held) wsprintfW(s, TR(L"連射中：1秒に %d 回", L"Rapid fire: %d a second"), G.rate);
    else {
        const WCHAR *b = G.buttons == 3 ? TR(L"A か B", L"A or B") : G.buttons == TOOL_TURBO_A ? L"A" : L"B";
        wsprintfW(s, TR(L"%s を押している間だけ連射します。\n長押しはできません。", L"Rapid fire while you hold %s.\nIt cannot be held down."), b);
    }
    text(dc, m, 14, 324, CW - 28, 40, G.small, G.link ? 0x222222 : 0x5E5E5E, 0x10);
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
static void slide(HWND hw, LPARAM l) {
    int r = rate_at((int16_t)(l & 0xFFFF) - px(TX), px(TW));
    if (r == G.rate) return;
    G.rate = r; G.wag = GetTickCount64();
    if (G.buttons) apply();
    InvalidateRect(hw, 0, 0);
}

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
        if (G.link || G.hide) return 0;
        if (hit(l, TX - 12, TY - 14, TW + 24, 28)) { G.drag = 1; SetCapture(hw); slide(hw, l); }
        for (int i = 0; i < 2; i++)
            if (hit(l, i ? CW - 14 - BTN_W : 14, BTN_Y, BTN_W, BTN_H)) { G.buttons ^= i ? TOOL_TURBO_B : TOOL_TURBO_A; apply(); ini_save(); InvalidateRect(hw, 0, 0); }
        return 0;
    case 0x0200: if (G.drag && !G.link) slide(hw, l); return 0;   /* WM_MOUSEMOVE */
    case 0x0202: ReleaseCapture(); return 0;                   /* 終わりは、次の WM_CAPTURECHANGED で */
    case 0x0215: if (G.drag) { G.drag = 0; ini_save(); } return 0;                         /* WM_CAPTURECHANGED */
    case 0x000F: {                                             /* WM_PAINT */
        PAINTSTRUCT ps; HDC dc = BeginPaint(hw, &ps), m = CreateCompatibleDC(dc);
        HBITMAP b = CreateCompatibleBitmap(dc, px(CW), px(CH)); HGDIOBJ o = SelectObject(m, b);
        draw(m); BitBlt(dc, 0, 0, px(CW), px(CH), m, 0, 0, 0x00CC0020);
        SelectObject(m, o); DeleteObject(b); DeleteDC(m); EndPaint(hw, &ps); return 0;
    }
    case 0x0010: DestroyWindow(hw); return 0;                  /* WM_CLOSE */
    case 0x0002: KillTimer(hw, 1); PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(hw, msg, w, l);
}

static int32_t run(void) {
    HDC dc = GetDC(0); G.dpi = GetDeviceCaps(dc, 88); ReleaseDC(0, dc);
    if (G.dpi < 96) G.dpi = 96;
    unpack(g_rest, sizeof g_rest, ART_REST, sizeof ART_REST);
    unpack(g_nap, sizeof g_nap, ART_NAP, sizeof ART_NAP);
    unpack(g_wag, sizeof g_wag, ART_WAG, sizeof ART_WAG);
    for (int i = 0; i < ART_TAILS; i++) unpack(g_tail[i], sizeof g_tail[i], ART_TAIL[i].p, ART_TAIL[i].n);
    memset(&g_bi, 0, sizeof g_bi);
    g_bi.biSize = 40; g_bi.biPlanes = 1; g_bi.biBitCount = 8; g_bi.biClrUsed = 64;
    for (int i = 0; i < 64; i++) g_bi.colors[i] = ART_PAL[i];
    g_biGray = g_bi;
    for (int i = 0; i < 64; i++) g_biGray.colors[i] = gray_of(ART_PAL[i]);

    WNDCLASSEXW wc; memset(&wc, 0, sizeof wc);
    wc.cbSize = sizeof wc; wc.style = 8; wc.lpfnWndProc = proc; wc.hInstance = g_inst;
    wc.hCursor = LoadCursorW(0, (const WCHAR *)(uintptr_t)32512); wc.lpszClassName = L"BuddyMain";
    if (!RegisterClassExW(&wc)) return TOOL_E_WINDOW;
#define FONT(h, w) CreateFontW(-px(h), 0, 0, 0, w, 0, 0, 0, 128, 0, 0, 5, 0, L"Meiryo UI")
    G.big = FONT(17, 700); G.mid = FONT(14, 400); G.small = FONT(12, 400);
    G.bg = CreateSolidBrush(0xFFFFFF); G.line = CreateSolidBrush(rgb(0xE2E2E2));
    G.fill = CreateSolidBrush(rgb(0xBA7517)); G.on = CreateSolidBrush(rgb(0x0F6E56));
    G.fillGray = CreateSolidBrush(rgb(gray_of(0xBA7517))); G.onGray = CreateSolidBrush(rgb(gray_of(0x0F6E56)));

    const DWORD style = STYLE, ex = EX;
    RECT r = {0, 0, px(CW), px(G.hide ? BAR_H : CH)}, host = {0, 0, 0, 0}, wa = {0, 0, 0, 0};
    AdjustWindowRectEx(&r, style, 0, ex);
    int w = r.right - r.left, h = r.bottom - r.top;
    GetWindowRect((HWND)G.h->window, &host); SystemParametersInfoW(0x30, 0, &wa, 0);
    int x = host.right + 8, y = host.top;
    if (host.left < wa.right && x + w > wa.right) x = wa.right - w;   /* 右に入らなければ、画面の中へ */
    if (y + h > wa.bottom) y = wa.bottom - h;
    if (y < wa.top) y = wa.top;
    /* 持ち主は本体の窓：いつもゲームの手前にいて、ほかのソフトのじゃまはしない */
    HWND hw = CreateWindowExW(ex, L"BuddyMain", TR(L"バディ（連射）", L"Buddy (rapid fire)"), style, x, y, w, h, (HWND)G.h->window, 0, g_inst, 0);
    int32_t ret = TOOL_E_WINDOW;
    if (hw) {
        ret = TOOL_OK;
        apply();
        G.link = G.h->turbo_state() == TOOL_TURBO_E_BUSY;      /* 通信プレイ中に開いた時は、最初から灰色 */
        ShowWindow(hw, 4);                                     /* SHOWNOACTIVATE */
        g_hw = hw;
        SetTimer(hw, 1, 15, 0);
        MSG m;
        while (GetMessageW(&m, 0, 0, 0) > 0) DispatchMessageW(&m);
        g_hw = 0;
        G.h->set_turbo(0, 0);
    }
    HGDIOBJ o[] = {G.big, G.mid, G.small, G.bg, G.line, G.fill, G.on, G.fillGray, G.onGray};
    for (size_t i = 0; i < sizeof o / sizeof *o; i++) DeleteObject(o[i]);
    UnregisterClassW(L"BuddyMain", g_inst);
    return ret;
}

__declspec(dllexport) uint32_t tool_api_version(void);
__declspec(dllexport) uint32_t tool_api_version(void) { return TOOL_API_VERSION; }
__declspec(dllexport) const ToolInfo *tool_info(void);
__declspec(dllexport) const ToolInfo *tool_info(void) {
    static const ToolInfo info = {TOOL_API_VERSION, sizeof(ToolInfo), "バディ", "Buddy", VERSION,
                                  "バディ（連射）...", "Buddy (rapid fire)..."};
    return &info;
}
__declspec(dllexport) int32_t tool_open(const ToolHost *h);
__declspec(dllexport) int32_t tool_open(const ToolHost *h) {
    if (!h) return TOOL_E_PARAM;
    g_en = h->language == TOOL_LANG_EN;
    if (h->structSize < offsetof(ToolHost, turbo_state) + sizeof(void *) || !h->set_turbo || !h->turbo_state) {
        MessageBoxW((HWND)h->window, TR(L"このムサシには、まだ連射の口がありません。\n新しい MusashiGB で使ってください。",
                    L"This MusashiGB has no rapid fire for tools yet.\nPlease use a newer one."), TR(L"バディ", L"Buddy"), 0x40);
        return TOOL_OK;
    }
    memset(&G, 0, sizeof G);
    G.h = h; G.frame = ART_TAILS / 2;
    ini_load();
    return run();
}
__declspec(dllexport) void tool_request_close(void);
__declspec(dllexport) void tool_request_close(void) {
    HWND w = g_hw;
    if (w) PostMessageW(w, 0x0010, 0, 0);
}
