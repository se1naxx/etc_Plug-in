/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
 * etc_Plug-in: MusashiGB の公式プラグイン集 / official plugins for MusashiGB */
/* muppi_ui.c — ムッピー（G-MMC1 書き込み）の画面。Windows の DLL（muppi.dll）。
 *
 * 0.2 は「画面だけ」のプレビュー。0.3 で W1（本体だけ、空きブロックだけ）を本体に頼めるようにした。
 *   本体が muppi_set_write_callback(&MuppiWriter) で口を登録したときだけ、計画（MuppiWritePlan）を本体に渡す。
 *   控えのチェック・確認画面・書き込み（writeFlash）は本体がする。Muppi は計画するだけ。
 *   今のカートの中身は、本体の roms\NP M-MENU  MENU.gbc（控え）から読む。なければ見本を出す。
 *   本体（MusashiGB）：plugins\muppi.dll を読み込み、MuppiPreview(本体の窓) を呼ぶ（窓を閉じるまで戻らない）。
 *                       窓が開いているあいだ、サイドバーの ROM を放すと muppi_add_rom(パス) を呼ぶ。
 *   単体で試す：rundll32 muppi.dll,MuppiPreview
 * 画面は、デザインの画面案（1. メイン、2. 書き込みの計画、3. 確認と書き込み中）のとおり。
 * windows.h も libc も使わない（muppi_win32.h）。 */
#include "muppi_win32.h"
#include "muppi_plan.h"
#include "muppi_lang.h"
#include "../../include/muppi_write.h"
#include "muppi_title.h"
#include "muppi_custom.h"

#if defined(__clang__)
void *memset(void *d, int c, size_t n);
void *memcpy(void *d, const void *s, size_t n);
void *memset(void *d, int c, size_t n) { uint8_t *p = d; while (n--) *p++ = (uint8_t)c; return d; }
void *memcpy(void *d, const void *s, size_t n) { uint8_t *p = d; const uint8_t *q = s; while (n--) *p++ = *q++; return d; }
#endif

static HINSTANCE g_inst;
static MuppiWriter g_wr;   /* 本体の書き込みの口（登録されていなければ structSize = 0） */
static int g_realCart;     /* 1：「更新」で実カートを読めた */
static int g_noMenu;       /* 1：読んだカートにメニューがない（自作のメニューを書ける相手） */
static int g_ctrlOk;       /* 1：控えを読めた */
static int g_ctrlMatch;    /* 1：実カートと控えが 1 バイトも違わない */
static HWND g_host;   /* 本体の窓。ムッピーの窓はどれもこれが持ち主（本体はそれでドロップ先を見分ける） */
BOOL WINAPI _DllMainCRTStartup(HINSTANCE h, DWORD reason, void *r);
BOOL WINAPI _DllMainCRTStartup(HINSTANCE h, DWORD reason, void *r) { (void)r; if (reason == 1) g_inst = h; return 1; }

#define MUPPI_VERSION L"0.5.4"
#define MUPPI_VERSION_A "0.5.4"   /* MUPPI_VERSION と同じに保つ（本体に出るのはこちら） */

/* ------------------------------------------------------------------ 色と文字 */

#define C_FACE   RGB(0xF3, 0xF3, 0xF3)
#define C_PANEL  RGB(0xFF, 0xFF, 0xFF)
#define C_LINE   RGB(0xB8, 0xBE, 0xC6)
#define C_TEXT   RGB(0x1B, 0x1B, 0x1B)
#define C_SUB    RGB(0x55, 0x55, 0x55)
#define C_MENU   RGB(0x3D, 0x46, 0x52)
#define C_EMPTY  RGB(0xEC, 0xEE, 0xF1)
#define C_ERR    RGB(0xB0, 0x00, 0x20)
#define C_WARN   RGB(0x8A, 0x4B, 0x00)
static const COLORREF kGameColor[MUPPI_MAX_TITLES] = {   /* 明るさも違えて、色だけに頼らない */
    RGB(0x00, 0x67, 0xC0), RGB(0xE0, 0x7A, 0x1F), RGB(0x1F, 0x8A, 0x5B), RGB(0x7B, 0x4F, 0xC4),
    RGB(0x00, 0x83, 0x8F), RGB(0xC0, 0x39, 0x2B), RGB(0x8D, 0x6E, 0x63),
};
static int text_dark(int g) { return g == 1; }   /* オレンジの上は黒い字 */

static HFONT g_font, g_bold, g_small;
static HBRUSH g_faceBrush, g_whiteBrush;

/* 読むだけの EDIT（ログ）も WM_CTLCOLORSTATIC で来る。透かすと字が重なるので、白く塗る */
static LRESULT color_static(WPARAM w, LPARAM l, HWND log) {
    HDC dc = (HDC)w;
    if ((HWND)l == log) { SetBkMode(dc, OPAQUE); SetBkColor(dc, C_PANEL); return (LRESULT)g_whiteBrush; }
    SetBkMode(dc, TRANSPARENT); return (LRESULT)g_faceBrush;
}

static void u8w(const char *s, WCHAR *out, int cap) {
    int n = s ? MultiByteToWideChar(CP_UTF8, 0, s, -1, out, cap) : 0;
    if (n <= 0) out[0] = 0;
}
static void wu8(const WCHAR *s, char *out, int cap) {
    int n = WideCharToMultiByte(CP_UTF8, 0, s, -1, out, cap, 0, 0);
    if (n <= 0) out[0] = 0; else out[cap - 1] = 0;
}

/* ------------------------------------------------------------------ 子ウィンドウを作る小道具 */

static HWND mk(HWND parent, const WCHAR *cls, const WCHAR *text, DWORD style, int x, int y, int w, int h, int id) {
    HWND c = CreateWindowExW(0, cls, text, WS_CHILD | WS_VISIBLE | style, x, y, w, h, parent, (HMENU)(uintptr_t)id, g_inst, 0);
    SendMessageW(c, WM_SETFONT, (WPARAM)g_font, 1);
    return c;
}
static HWND label(HWND p, const WCHAR *t, int x, int y, int w, int h) { return mk(p, L"STATIC", t, SS_LEFT, x, y, w, h, 0); }
static HWND button(HWND p, const WCHAR *t, int x, int y, int w, int h, int id) { return mk(p, L"BUTTON", t, BS_PUSHBUTTON | WS_TABSTOP, x, y, w, h, id); }

static void log_add(HWND edit, const WCHAR *line) {
    SendMessageW(edit, EM_SETSEL, (WPARAM)-1, -1);
    SendMessageW(edit, EM_REPLACESEL, 0, (LPARAM)line);
    SendMessageW(edit, EM_REPLACESEL, 0, (LPARAM)L"\r\n");
}

static HWND top_window(const WCHAR *cls, const WCHAR *title, int cw, int ch, HWND owner, void *data) {
    RECT r = { 0, 0, cw, ch };
    AdjustWindowRectEx(&r, WS_OVERLAPPEDWINDOW_SMALL, 0, 0);
    return CreateWindowExW(0, cls, title, WS_OVERLAPPEDWINDOW_SMALL, CW_USEDEFAULT, CW_USEDEFAULT,
                           r.right - r.left, r.bottom - r.top, owner, 0, g_inst, data);
}

/* ------------------------------------------------------------------ ブロックの絵（メインと計画で同じもの） */

typedef struct Blocks {
    const MuppiPlan *plan;
    MuppiLayout layout;
    int selected;          /* 選んでいるゲーム（-1 = なし） */
    int newFrom;           /* この番号から後ろは「新しく書く」（計画の画面）。-1 = 使わない */
    HWND notify;           /* クリックを知らせる先 */
    int unknown;           /* 1：まだカートを読んでいない（全部「未確認」と出す） */
    uint8_t partial[MUPPI_BLOCKS];   /* 1：ディレクトリにはないが FF ではない（書いてあるがメニューに未登録。メニューには出ない） */
    char ptitle[MUPPI_BLOCKS][17];   /* そのブロックの頭にあるゲームの名前（ヘッダー）。なければ空 */
    uint8_t mapped[MUPPI_BLOCKS];    /* 1：メニュー未登録だが、地図にはもう項目がある（W2 のあと） */
    int noMenu;                      /* 1：メイン画面で、メニューがないカートの今の中身を出す */
    int customMenu;                  /* 1：計画の画面で、ブロック 0 に自作のメニューを書く */
} Blocks;

#define BLK_COLS 4
#define BLK_H 74
#define BLK_GAP 6
#define WM_APP_PICK 0x8001   /* wParam = ゲームの番号、lParam = 1（右クリック） */

static void blk_rect(const RECT *all, int b, RECT *r) {
    int w = (all->right - all->left - BLK_GAP * (BLK_COLS - 1)) / BLK_COLS;
    int col = b % BLK_COLS, row = b / BLK_COLS;
    r->left = all->left + col * (w + BLK_GAP); r->right = r->left + w;
    r->top = all->top + row * (BLK_H + BLK_GAP); r->bottom = r->top + BLK_H;
}

static void fill(HDC dc, const RECT *r, COLORREF c) { HBRUSH b = CreateSolidBrush(c); FillRect(dc, r, b); DeleteObject(b); }

static void frame(HDC dc, const RECT *r, COLORREF c, int dotted, int width) {
    HPEN p = CreatePen(dotted ? PS_DOT : PS_SOLID, width, c);
    HGDIOBJ op = SelectObject(dc, p), ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
    Rectangle(dc, r->left, r->top, r->right, r->bottom);
    SelectObject(dc, op); SelectObject(dc, ob); DeleteObject(p);
}

static void tile_text(HDC dc, RECT r, const WCHAR *a, const WCHAR *b, const WCHAR *c, COLORREF col) {
    SetTextColor(dc, col); SetBkMode(dc, TRANSPARENT);
    r.left += 8; r.right -= 6; r.top += 6;
    RECT x = r; x.bottom = x.top + 18;
    SelectObject(dc, g_small); DrawTextW(dc, a, -1, &x, DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
    x.top += 20; x.bottom = x.top + 20;
    SelectObject(dc, g_bold); DrawTextW(dc, b, -1, &x, DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
    x.top += 22; x.bottom = x.top + 18;
    SelectObject(dc, g_small); DrawTextW(dc, c, -1, &x, DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
}

static void size_text(uint32_t bytes, WCHAR *out) {
    if (bytes >= 1024) wsprintfW(out, L"%u KB", bytes / 1024); else wsprintfW(out, TR(L"%u バイト", L"%u bytes"), bytes);
}

static void blk_paint(HWND hw, Blocks *B) {
    PAINTSTRUCT ps; HDC dc = BeginPaint(hw, &ps);
    RECT all; GetClientRect(hw, &all);
    fill(dc, &all, C_FACE);
    const MuppiPlan *p = B->plan;
    const MuppiLayout *L = &B->layout;
    int first = p->mode == MUPPI_MODE_MENU ? 1 : 0;
    int owner[MUPPI_BLOCKS];
    for (int b = 0; b < MUPPI_BLOCKS; b++) owner[b] = -1;
    for (int g = 0; g < p->count; g++)
        for (int k = 0; k < p->games[g].blocks; k++) { int b = L->blockOf[g] + k; if (b < MUPPI_BLOCKS) owner[b] = g; }
    if (B->unknown) {   /* まだ実カートを読んでいない：中身を出さない */
        for (int b = 0; b < MUPPI_BLOCKS; b++) {
            RECT r; blk_rect(&all, b, &r);
            fill(dc, &r, C_EMPTY); frame(dc, &r, RGB(0x9A, 0xA1, 0xAA), 1, 1);
            WCHAR a[32]; wsprintfW(a, TR(L"ブロック %d", L"Block %d"), b);
            tile_text(dc, r, a, TR(L"未確認", L"Not read yet"), b == 0 ? TR(L"「更新」でカートを読みます", L"Press Refresh to read the cartridge") : L"", C_SUB);
        }
        EndPaint(hw, &ps);
        return;
    }
    /* 空きとメニュー */
    for (int b = 0; b < MUPPI_BLOCKS; b++) {
        RECT r; blk_rect(&all, b, &r);
        if (b == 0 && first) {
            fill(dc, &r, B->noMenu ? C_WARN : C_MENU);
            tile_text(dc, r, TR(L"ブロック 0", L"Block 0"),
                      B->noMenu ? TR(L"メニューなし", L"No menu") : B->customMenu ? TR(L"自作のメニュー", L"Muppi menu") : TR(L"メニュー", L"Menu"),
                      B->noMenu ? TR(L"自作のメニューを書けます", L"A Muppi menu can be written") : B->customMenu ? TR(L"Muppi メニューを新しく書く", L"Write a new Muppi menu") :
                      g_wr.structSize ? TR(L"W1 では書き換えない", L"Not changed in W1") : B->newFrom >= 0 ? TR(L"タイトルの一覧を書き直す", L"Rewrite the title list") : TR(L"書き換えない", L"Not changed"),
                      RGB(255, 255, 255));
        } else if (owner[b] < 0) {
            fill(dc, &r, C_EMPTY); frame(dc, &r, RGB(0x9A, 0xA1, 0xAA), 1, 1);
            WCHAR a[32]; wsprintfW(a, TR(L"ブロック %d", L"Block %d"), b);
            if (B->partial[b]) {
                WCHAR nm[20]; u8w(B->ptitle[b], nm, 20);
                if (B->selected == 1000 + b) frame(dc, &r, C_TEXT, 0, 3);   /* 選んでいる未登録ブロック */
                else frame(dc, &r, C_WARN, 0, 2);
                if (B->noMenu) tile_text(dc, r, a, TR(L"今の中身", L"Current contents"), TR(L"書き直すと消えます（控えは残ります）", L"Erased by the rewrite (the backup is kept)"), C_WARN);
                else tile_text(dc, r, a, nm[0] ? nm : TR(L"（名前なし）", L"(no name)"), B->mapped[b] ? TR(L"地図に登録済み・メニュー未登録", L"In the map, not in the menu") : TR(L"メニュー未登録", L"Not in the menu"), C_WARN);
            }
            else tile_text(dc, r, a, TR(L"空き", L"Empty"), L"", C_SUB);
        }
    }
    /* ゲーム：1 ブロックに 1 枚（8 枚の形を保つ）。2 ブロック以上のゲームは、どの枚にも名前と「1/2」を出す */
    for (int g = 0; g < p->count; g++) {
        int b0 = L->blockOf[g], n = p->games[g].blocks;
        WCHAR name[48], sz[24], sv[24], base[80];
        u8w(p->names[g], name, 40);
        if (p->muppi[g]) { int k = 0; while (name[k]) k++; const WCHAR *mk = TR(L"（Muppi）", L"(Muppi)"); for (int i = 0; mk[i] && k < 47; i++) name[k++] = mk[i]; name[k] = 0; }
        size_text(p->games[g].romSize, sz);
        if (p->games[g].ramSize) size_text(p->games[g].ramSize, sv); else wsprintfW(sv, TR(L"なし", L"none"));
        int over = 0; for (int k = 0; k < n && b0 + k < MUPPI_BLOCKS; k++) if (B->partial[b0 + k]) over = 1;
        if (B->newFrom >= 0 && g >= B->newFrom && over) wsprintfW(base, TR(L"未登録のデータあり ・ ROM %s", L"Data not in the menu · ROM %s"), sz);
        else if (B->newFrom >= 0) wsprintfW(base, TR(L"%s ・ ROM %s ・ セーブ %s", L"%s · ROM %s · save %s"), g >= B->newFrom ? TR(L"新しく書く", L"New") : TR(L"今のまま", L"Unchanged"), sz, sv);
        else wsprintfW(base, TR(L"ROM %s ・ セーブ %s", L"ROM %s · save %s"), sz, sv);
        for (int k = 0; k < n && b0 + k < MUPPI_BLOCKS; k++) {
            int b = b0 + k;
            RECT r; blk_rect(&all, b, &r);
            fill(dc, &r, kGameColor[g]);
            if (g == B->selected) frame(dc, &r, C_TEXT, 0, 3);
            else if (B->newFrom >= 0 && g >= B->newFrom) frame(dc, &r, over ? C_WARN : RGB(0x0B, 0x4D, 0x31), 0, over ? 3 : 2);
            WCHAR a[64], c[100];
            wsprintfW(a, TR(L"ブロック %d ・ タイトル %d", L"Block %d · title %d"), b, g + 1);
            if (n == 1) wsprintfW(c, L"%s", base);
            else if (B->newFrom >= 0 && g >= B->newFrom && over) wsprintfW(c, k == 0 ? TR(L"%d/%d ・ 未登録のデータあり", L"%d/%d · data not in the menu") : TR(L"%d/%d ・ ROM %s", L"%d/%d · ROM %s"), k + 1, n, sz);
            else if (k == 0 && B->newFrom >= 0) wsprintfW(c, TR(L"%d/%d ・ %s", L"%d/%d · %s"), k + 1, n, g >= B->newFrom ? TR(L"新しく書く", L"New") : TR(L"今のまま", L"Unchanged"));
            else if (k == (B->newFrom >= 0 ? 1 : 0)) wsprintfW(c, TR(L"%d/%d ・ ROM %s", L"%d/%d · ROM %s"), k + 1, n, sz);   /* メイン：1 枚目／計画：2 枚目 */
            else wsprintfW(c, TR(L"%d/%d ・ セーブ %s", L"%d/%d · save %s"), k + 1, n, sv);   /* そのあと：セーブ */
            tile_text(dc, r, a, name, c, text_dark(g) ? C_TEXT : RGB(255, 255, 255));
        }
    }
    /* 入りきらないブロック */
    if (L->freeBlocks < 0) {
        RECT r; blk_rect(&all, MUPPI_BLOCKS - 1, &r);
        frame(dc, &r, C_ERR, 0, 3);
    }
    EndPaint(hw, &ps);
}

static int blk_hit(HWND hw, Blocks *B, int x, int y) {
    RECT all; GetClientRect(hw, &all);
    for (int g = 0; g < B->plan->count; g++)
        for (int k = 0; k < B->plan->games[g].blocks; k++) {
            int b = B->layout.blockOf[g] + k; if (b >= MUPPI_BLOCKS) break;
            RECT r; blk_rect(&all, b, &r);
            if (x >= r.left && x < r.right && y >= r.top && y < r.bottom) return g;
        }
    for (int b = 1; b < MUPPI_BLOCKS; b++) {   /* メニュー未登録のブロック：1000 + ブロック番号 */
        if (!B->partial[b]) continue;
        RECT r; blk_rect(&all, b, &r);
        if (x >= r.left && x < r.right && y >= r.top && y < r.bottom) return 1000 + b;
    }
    return -1;
}

static LRESULT CALLBACK blk_proc(HWND hw, UINT m, WPARAM w, LPARAM l) {
    Blocks *B = (Blocks *)GetWindowLongPtrW(hw, GWLP_USERDATA);
    switch (m) {
    case WM_PAINT: if (B) { blk_paint(hw, B); return 0; } break;
    case WM_ERASEBKGND: return 1;
    case WM_LBUTTONDOWN: case WM_RBUTTONUP:
        if (B && B->notify) {
            int x = (int16_t)LOWORD(l), y = (int16_t)HIWORD(l);
            int g = blk_hit(hw, B, x, y);
            SendMessageW(B->notify, WM_APP_PICK, (WPARAM)(intptr_t)g, m == WM_RBUTTONUP);
        }
        return 0;
    }
    return DefWindowProcW(hw, m, w, l);
}

static HWND blk_create(HWND parent, Blocks *B, int x, int y, int w) {
    HWND c = CreateWindowExW(0, L"MuppiBlocks", L"", WS_CHILD | WS_VISIBLE, x, y, w, BLK_H * 2 + BLK_GAP, parent, 0, g_inst, 0);
    SetWindowLongPtrW(c, GWLP_USERDATA, (LONG_PTR)B);
    return c;
}

/* セーブの帯（8 KB × 16） */
typedef struct { const MuppiPlan *plan; } SaveBar;
static LRESULT CALLBACK bar_proc(HWND hw, UINT m, WPARAM w, LPARAM l) {
    SaveBar *S = (SaveBar *)GetWindowLongPtrW(hw, GWLP_USERDATA);
    if (m == WM_ERASEBKGND) return 1;
    if (m == WM_PAINT && S) {
        PAINTSTRUCT ps; HDC dc = BeginPaint(hw, &ps);
        RECT all; GetClientRect(hw, &all); fill(dc, &all, C_FACE);
        int unitW = (all.right - all.left) / MUPPI_SAVE_UNITS, u = 0;
        for (int g = 0; g < S->plan->count; g++)
            for (int k = 0; k < S->plan->games[g].saveUnits && u < MUPPI_SAVE_UNITS; k++, u++) {
                RECT r = { all.left + u * unitW, all.top, all.left + (u + 1) * unitW - 1, all.bottom };
                fill(dc, &r, kGameColor[g]);
            }
        for (; u < MUPPI_SAVE_UNITS; u++) {
            RECT r = { all.left + u * unitW, all.top, all.left + (u + 1) * unitW - 1, all.bottom };
            fill(dc, &r, C_EMPTY); frame(dc, &r, RGB(0x9A, 0xA1, 0xAA), 1, 1);
        }
        EndPaint(hw, &ps);
        return 0;
    }
    return DefWindowProcW(hw, m, w, l);
}

/* ------------------------------------------------------------------ 3. 書き込み中 */

enum { ID_W_CANCEL = 300 };
typedef struct Writer {
    HWND hw, step[4], status, log, cancel, bar;
    int stepNow, percent;
    uint32_t total;
    HWND owner;
} Writer;
static Writer g_writer;

static LRESULT CALLBACK bar2_proc(HWND hw, UINT m, WPARAM w, LPARAM l) {   /* 進み具合の帯 */
    if (m == WM_ERASEBKGND) return 1;
    if (m == WM_PAINT) {
        PAINTSTRUCT ps; HDC dc = BeginPaint(hw, &ps);
        RECT r; GetClientRect(hw, &r); fill(dc, &r, C_PANEL);
        RECT d = r; d.right = r.left + (r.right - r.left) * g_writer.percent / 100; fill(dc, &d, kGameColor[0]);
        frame(dc, &r, C_LINE, 0, 1);
        EndPaint(hw, &ps); return 0;
    }
    return DefWindowProcW(hw, m, w, l);
}

static const WCHAR *kStepsJa[4] = {
    L"1. 今の中身を保存する（ROM 1 MB・セーブ 128 KB・メニューの情報）",
    L"2. 書き換える場所を消す",
    L"3. 書く",
    L"4. 読み直して確かめる",
};
static const WCHAR *kStepsEn[4] = {
    L"1. Save the current contents (1 MB ROM, 128 KB save, menu data)",
    L"2. Erase the area to be rewritten",
    L"3. Write",
    L"4. Read back and verify",
};
#define kSteps (muppi_en ? kStepsEn : kStepsJa)

static void writer_show_steps(void) {
    for (int i = 0; i < 4; i++) {
        WCHAR t[160];
        wsprintfW(t, L"%s  %s", i < g_writer.stepNow ? TR(L"✓", L"✓") : i == g_writer.stepNow ? TR(L"▶", L"▶") : TR(L"・", L"·"), kSteps[i]);
        SetWindowTextW(g_writer.step[i], t);
    }
    WCHAR s[120];
    uint32_t done = g_writer.total / 100 * (uint32_t)g_writer.percent;
    wsprintfW(s, TR(L"%s… %u / %u バイト（%d%%）", L"%s… %u / %u bytes (%d%%)"), g_writer.stepNow < 4 ? kSteps[g_writer.stepNow] + 3 : TR(L"終わり", L"Done"), done, g_writer.total, g_writer.percent);
    SetWindowTextW(g_writer.status, g_writer.stepNow < 4 ? s : TR(L"完了：書き込んで、読み直して確かめました（プレビュー）", L"Done: written, read back and verified (preview)"));
    InvalidateRect(g_writer.bar, 0, 0);
}

static LRESULT CALLBACK writer_proc(HWND hw, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_CREATE: {
        g_writer.hw = hw;
        int y = 16;
        for (int i = 0; i < 4; i++) { g_writer.step[i] = label(hw, L"", 16, y, 680, 20); y += 24; }
        y += 6;
        g_writer.status = label(hw, L"", 16, y, 680, 20); y += 26;
        g_writer.bar = CreateWindowExW(0, L"MuppiBar2", L"", WS_CHILD | WS_VISIBLE, 16, y, 680, 18, hw, 0, g_inst, 0); y += 30;
        label(hw, TR(L"ログ:", L"Log:"), 16, y, 100, 18); y += 20;
        g_writer.log = mk(hw, L"EDIT", L"", ES_MULTILINE | ES_AUTOVSCROLL | ES_READONLY | WS_VSCROLL, 16, y, 680, 120, 0);
        y += 132;
        g_writer.cancel = mk(hw, L"BUTTON", TR(L"キャンセル（書き込み中は押せません）", L"Cancel (not available while writing)"), BS_PUSHBUTTON | WS_DISABLED, 436, y, 260, 30, ID_W_CANCEL);
        log_add(g_writer.log, TR(L"プレビュー：吸い出し機とは話していません。カートには何も書きません", L"Preview: not talking to the dumper. Nothing is written to the cartridge"));
        g_writer.stepNow = 0; g_writer.percent = 0;
        writer_show_steps();
        SetTimer(hw, 1, 60, 0);
        return 0;
    }
    case WM_TIMER:
        if (g_writer.stepNow >= 4) { KillTimer(hw, 1); return 0; }
        g_writer.percent += 4;
        if (g_writer.percent >= 100) {
            const WCHAR *done[4] = { TR(L"保存しました：MUPPI_backup.zip（プレビュー）", L"Saved: MUPPI_backup.zip (preview)"), TR(L"消しました（プレビュー）", L"Erased (preview)"),
                                            TR(L"書きました（プレビュー）", L"Written (preview)"), TR(L"読み直して、1 バイトも違いませんでした（プレビュー）", L"Read back: every byte matches (preview)") };
            log_add(g_writer.log, done[g_writer.stepNow]);
            g_writer.stepNow++; g_writer.percent = g_writer.stepNow < 4 ? 0 : 100;
            if (g_writer.stepNow >= 4) {
                KillTimer(hw, 1);
                SetWindowTextW(g_writer.cancel, TR(L"閉じる", L"Close"));
                EnableWindow(g_writer.cancel, 1);
            }
        }
        writer_show_steps();
        return 0;
    case WM_COMMAND:
        if (LOWORD(w) == ID_W_CANCEL) DestroyWindow(hw);
        return 0;
    case WM_CLOSE:
        if (g_writer.stepNow < 4) return 0;   /* 書き込み中は閉じない */
        DestroyWindow(hw); return 0;
    case WM_DESTROY:
        SetWindowPos(hw, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        if (g_writer.owner) { EnableWindow(g_writer.owner, 1); SetFocus(g_writer.owner); }
        g_writer.hw = 0;
        return 0;
    case WM_CTLCOLORSTATIC: return color_static(w, l, g_writer.log);
    }
    return DefWindowProcW(hw, m, w, l);
}

static void writer_open(HWND owner, uint32_t total) {
    g_writer.owner = owner; g_writer.total = total;
    EnableWindow(owner, 0);
    HWND w = top_window(L"MuppiWriter", TR(L"書き込み中 — ムッピー", L"Writing — Muppi"), 712, 420, g_host, 0);
    ShowWindow(w, SW_SHOW);
    SetForegroundWindow(w);
    /* 書き込み中はフォルダ等の裏に回らないよう最前面にし、前面へ出す。
       進捗更新のたびにフォーカスは奪わない。解除は WM_DESTROY。 */
    SetWindowPos(w, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    SetForegroundWindow(w);
}

/* ------------------------------------------------------------------ 2. 書き込みの計画 */

enum {
    ID_P_MENU = 200, ID_P_DIRECT, ID_P_ADD, ID_P_REMOVE, ID_P_LEFT, ID_P_RIGHT, ID_P_NAME, ID_P_FIXSUM,
    ID_P_BACKUP, ID_P_VERIFY, ID_P_KEEPSAVE, ID_P_BACK, ID_P_WRITE, ID_P_ST1, ID_P_ST2, ID_P_ST3,
};
typedef struct Planner {
    HWND hw, blocks, stats, detailTitle, name, size, type, header, fixsum, msg, write, remove, left, right, owner, st[3], titlePrev;
    int stage;              /* MUPPI_STAGE_*（本体の口があるときだけ使う） */
    MuppiPlan plan;
    Blocks B;
    int currentCount;       /* 今のカートにあるゲームの数（ここまでは「今のまま」） */
    int noMenu;             /* 1：メニューがないカートに、自作のメニューを書く計画 */
    uint8_t fixSum[MUPPI_MAX_TITLES];
    WCHAR paths[MUPPI_MAX_TITLES][260];   /* 新しく足したゲームのファイル（今のカートのゲームは空） */
    WCHAR notice[200];                     /* ドロップを断った理由（次に何かするまで出す） */
    int msgIsError;
} Planner;
static Planner g_plan;

/* 新しく書くゲームが、メニューに未登録のブロックに重なるか（最初のブロック番号、なければ -1） */
static int plan_over_partial(const Planner *P) {
    for (int g = P->currentCount; g < P->plan.count; g++)
        for (int k = 0; k < P->plan.games[g].blocks; k++) {
            int b = P->B.layout.blockOf[g] + k;
            if (b < MUPPI_BLOCKS && P->B.partial[b]) return b;
        }
    return -1;
}

static void plan_refresh(void) {
    Planner *P = &g_plan;
    muppi_layout(&P->plan, &P->B.layout);
    P->B.newFrom = P->currentCount;
    int sel = P->B.selected;
    if (sel >= P->plan.count) sel = P->B.selected = P->plan.count - 1;
    WCHAR t[320];
    int freeB = P->B.layout.freeBlocks;
    wsprintfW(t, TR(L"タイトル %d / %d ・ 空き %d ブロック ・ セーブ 空き %d KB", L"Titles %d / %d · %d blocks free · %d KB of save space free"), P->plan.count,
              P->plan.mode == MUPPI_MODE_MENU ? MUPPI_MAX_TITLES : 1, freeB < 0 ? 0 : freeB,
              P->B.layout.freeSaveUnits < 0 ? 0 : P->B.layout.freeSaveUnits * 8);
    SetWindowTextW(P->stats, t);
    if (P->titlePrev) InvalidateRect(P->titlePrev, 0, 0);
    /* 選んだブロック */
    int has = sel >= 0;
    EnableWindow(P->name, has); EnableWindow(P->remove, has);
    EnableWindow(P->left, has && sel > 0); EnableWindow(P->right, has && sel + 1 < P->plan.count);
    if (has) {
        const MuppiRom *r = &P->plan.games[sel];
        WCHAR title[40], nm[40], sz[24], mp[40], note[80];
        u8w(r->title, title, 40); u8w(P->plan.names[sel], nm, 40); u8w(r->mapper, mp, 40); u8w(r->note, note, 80);
        wsprintfW(t, TR(L"選んだブロック：%s%s", L"Selected block: %s%s"), title, sel >= P->currentCount ? TR(L"（新しく書く）", L" (new)") : TR(L"（今のカート）", L" (on the cartridge now)"));
        SetWindowTextW(P->detailTitle, t);
        WCHAR cur[40]; GetWindowTextW(P->name, cur, 40);
        int same = 1; for (int i = 0; i < 40; i++) { if (cur[i] != nm[i]) { same = 0; break; } if (!cur[i]) break; }
        if (!same) SetWindowTextW(P->name, nm);
        size_text(r->romSize, sz);
        uint32_t padded = (uint32_t)r->blocks * MUPPI_BLOCK_SIZE - r->romSize;
        if (padded) wsprintfW(t, TR(L"%s → %d ブロック（残り %u KB は FF）", L"%s → %d blocks (the remaining %u KB are FF)"), sz, r->blocks, padded / 1024);
        else wsprintfW(t, TR(L"%s → %d ブロック使用", L"%s → uses %d blocks"), sz, r->blocks);
        SetWindowTextW(P->size, t);
        wsprintfW(t, TR(L"%s（$%02X）・ %s", L"%s ($%02X) · %s"), mp, r->type,
                  r->compat == MUPPI_OK ? TR(L"書き込めます", L"Can be written") : r->compat == MUPPI_WARN ? note : note);
        SetWindowTextW(P->type, t);
        SetWindowTextW(P->header, r->headerOk ? TR(L"チェックサムは合っています", L"Checksum OK") : TR(L"チェックサムが合いません", L"Checksum does not match"));
        EnableWindow(P->fixsum, !r->headerOk);
        SendMessageW(P->fixsum, BM_SETCHECK, !r->headerOk && P->fixSum[sel], 0);
    } else {
        SetWindowTextW(P->detailTitle, TR(L"選んだブロック：なし（ブロックをクリックすると、ここに出ます）", L"Selected block: none (click a block to show it here)"));
        SetWindowTextW(P->name, L""); SetWindowTextW(P->size, L""); SetWindowTextW(P->type, L""); SetWindowTextW(P->header, L"");
        EnableWindow(P->fixsum, 0); SendMessageW(P->fixsum, BM_SETCHECK, 0, 0);
    }
    /* 書けるか */
    const char *why = P->B.layout.error;
    int ng = why != 0;
    if (!ng) for (int g = 0; g < P->plan.count; g++) if (!P->plan.games[g].headerOk && !P->fixSum[g]) { why = TR("チェックサムが合わないゲームがあります。「書くときに直す」を選んでください", "A game has a bad checksum. Tick \"Fix when writing\""); ng = 1; break; }
    WCHAR msg[400];
    if (ng) { WCHAR wy[160]; u8w(why, wy, 160); wsprintfW(msg, TR(L"書けません：%s", L"Can't write: %s"), wy); }
    else if (P->B.layout.warning) { WCHAR wy[160]; u8w(P->B.layout.warning, wy, 160); wsprintfW(msg, TR(L"注意：%s", L"Note: %s"), wy); }
    else if (P->noMenu && P->plan.mode != MUPPI_MODE_MENU) { wsprintfW(msg, TR(L"書けません：自作のメニューを書くときは「メニューつき」にしてください", L"Can't write: choose \"With a menu\" to write a Muppi menu")); ng = 1; }
    else if (P->noMenu) wsprintfW(msg, TR(L"書けます。自作のメニュー（Muppi メニュー）をブロック 0 に置いて、カートをまるごと書き直します。今の中身は消えます（控えは本体が取ります）。", L"Ready to write. A Muppi menu goes in block 0 and the whole cartridge is rewritten. The current contents will be erased (MusashiGB takes a backup first)."));
    else if (plan_over_partial(P) >= 0)
        wsprintfW(msg, TR(L"注意：ブロック %d には、メニューに未登録のデータがあります。同じロムなら書かずに済みます。違うロムなら書けません（「書き込む」で確かめます）", L"Note: block %d has data that is not in the menu. If it is the same ROM, nothing needs writing. If it is a different ROM, it can't be written (Write checks this)"), plan_over_partial(P));
    else if (g_wr.structSize && P->plan.count == P->currentCount) wsprintfW(msg, TR(L"新しいゲームを 1 本足してください（W1 では 1 本ずつ書きます）", L"Add one new game (W1 writes one game at a time)"));
    else if (g_wr.structSize && P->plan.count > P->currentCount + 1) { wsprintfW(msg, TR(L"W1 では 1 本ずつ書きます。新しいゲームを 1 本だけにしてください", L"W1 writes one game at a time. Please add only one new game")); ng = 1; }
    else wsprintfW(msg, TR(L"書けます。", L"Ready to write."));
    int shown = ng;
    if (P->notice[0]) { wsprintfW(msg, L"%s", P->notice); P->notice[0] = 0; shown = 1; }   /* ドロップを断った理由を先に出す */
    P->msgIsError = shown;
    SetWindowTextW(P->msg, msg);
    EnableWindow(P->write, !ng);
    InvalidateRect(P->blocks, 0, 0);
}

/* ROM のファイルを調べる（先頭 32 KB と大きさ）。だめなら理由を *why に */
static int read_rom_path(const WCHAR *path, MuppiRom *out, const WCHAR **why) {
    HANDLE h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0);
    if (h == INVALID_HANDLE_VALUE) { *why = TR(L"ファイルを開けませんでした", L"Couldn't open the file"); return 0; }
    int64_t size = 0; GetFileSizeEx(h, &size);
    static uint8_t head[0x8000];
    DWORD got = 0; ReadFile(h, head, sizeof head, &got, 0);
    CloseHandle(h);
    if (got < sizeof head || size > 0x800000 || !muppi_rom_info(head, (uint32_t)size, out)) { *why = TR(L"ゲームボーイの ROM ではないようです", L"This doesn't look like a Game Boy ROM"); return 0; }
    return 1;
}

static int same_path(const WCHAR *a, const WCHAR *b) {
    for (;; a++, b++) {
        WCHAR x = *a, y = *b;
        if (x >= 'A' && x <= 'Z') x = (WCHAR)(x + 32);
        if (y >= 'A' && y <= 'Z') y = (WCHAR)(y + 32);
        if (x != y) return 0;
        if (!x) return 1;
    }
}

/* 同じロムが、メニューに未登録のブロックにもう入っているか（入っていればそのブロック番号、なければ -1） */
static uint8_t g_romBuf[7 * MUPPI_BLOCK_SIZE];               /* 定義はうしろ */
static uint8_t g_flash[MUPPI_BLOCKS * MUPPI_BLOCK_SIZE];     /* 読んだカート（定義はうしろ） */
static uint8_t g_map[256];                                   /* 読んだ地図（「更新」のたびに本体から読む） */
static int g_mapOk;
static int plan_same_reserved(const MuppiPlan *pl, const WCHAR *path) {
    int any = 0; for (int b = 0; b < MUPPI_BLOCKS; b++) any |= pl->reserved[b];
    if (!any) return -1;
    HANDLE h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0);
    if (h == INVALID_HANDLE_VALUE) return -1;
    int64_t size = 0; GetFileSizeEx(h, &size);
    uint32_t got = 0;
    if (size > 0 && size <= (int64_t)sizeof g_romBuf)
        while (got < (uint32_t)size) { DWORD n = 0; if (!ReadFile(h, g_romBuf + got, (DWORD)((uint32_t)size - got), &n, 0) || !n) break; got += n; }
    CloseHandle(h);
    if (got == 0 || got != (uint32_t)size) return -1;
    for (int b = 1; b < MUPPI_BLOCKS; b++) {
        if (!pl->reserved[b] || (uint32_t)b * MUPPI_BLOCK_SIZE + got > sizeof g_flash) continue;
        const uint8_t *f = g_flash + (uint32_t)b * MUPPI_BLOCK_SIZE;
        uint32_t i = 0; while (i < got && f[i] == g_romBuf[i]) i++;
        if (i == got) return b;
    }
    return -1;
}

/* 計画に足す。足せなければ理由を *why に（容量オーバー・すでに計画済み・7 本いっぱい・書けない種類） */
static int plan_try_add(const MuppiRom *r, const WCHAR *path, const WCHAR **why) {
    Planner *P = &g_plan;
    if (P->plan.count >= MUPPI_MAX_TITLES) { *why = TR(L"メニューに入るのは 7 本までです", L"The menu holds up to 7 games"); return 0; }
    {
        int sb = plan_same_reserved(&P->plan, path);
        if (sb >= 0) {
            static WCHAR m[200];
            wsprintfW(m, TR(L"同じロムが、もうブロック %d に入っています（メニューに未登録）。書く必要はありません", L"The same ROM is already in block %d (not in the menu). No need to write it"), sb);
            *why = m; return 0;
        }
    }
    for (int g = 0; g < P->plan.count; g++) if (P->paths[g][0] && same_path(P->paths[g], path)) { *why = TR(L"このゲームは、もう計画に入っています", L"This game is already in the plan"); return 0; }
    if (r->compat == MUPPI_NG) { *why = TR(L"このカートの種類は、G-MMC1 に書けません", L"This cartridge type can't be written to a G-MMC1"); return 0; }
    muppi_plan_add(&P->plan, r);
    MuppiLayout L; muppi_layout(&P->plan, &L);
    if (L.freeBlocks < 0 || L.freeSaveUnits < 0) {
        muppi_plan_remove(&P->plan, P->plan.count - 1);
        *why = L.freeBlocks < 0 ? TR(L"ブロックが足りません（容量オーバー）", L"Not enough blocks (out of space)") : TR(L"セーブの場所（128 KB）が足りません", L"Not enough save space (128 KB)");
        return 0;
    }
    int g = P->plan.count - 1, k = 0;
    for (; path[k] && k < 259; k++) P->paths[g][k] = path[k];
    P->paths[g][k] = 0;
    P->fixSum[g] = 0;
    P->B.selected = g;
    return 1;
}

static void paths_remove(int i) {
    for (int k = i; k + 1 < MUPPI_MAX_TITLES; k++) for (int c = 0; c < 260; c++) g_plan.paths[k][c] = g_plan.paths[k + 1][c];
    g_plan.paths[MUPPI_MAX_TITLES - 1][0] = 0;
}
static void paths_swap(int a, int b) {
    for (int c = 0; c < 260; c++) { WCHAR t = g_plan.paths[a][c]; g_plan.paths[a][c] = g_plan.paths[b][c]; g_plan.paths[b][c] = t; }
}

static int pick_rom_file(HWND owner, WCHAR *file) {
    OPENFILENAMEW o; memset(&o, 0, sizeof o);
    file[0] = 0;
    o.lStructSize = sizeof o; o.hwndOwner = owner;
    o.lpstrFilter = TR(L"ゲームボーイの ROM（*.gb;*.gbc）\0*.gb;*.gbc\0すべてのファイル\0*.*\0", L"Game Boy ROMs (*.gb;*.gbc)\0*.gb;*.gbc\0All files\0*.*\0");
    o.lpstrFile = file; o.nMaxFile = 260; o.lpstrTitle = TR(L"書き込むゲームを選ぶ", L"Choose a game to write");
    o.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY;
    return GetOpenFileNameW(&o);
}

/* W1：計画を作って本体に渡す。新しく足したゲームを 1 本だけ。本体が控えのチェック・確認画面・書き込みをする */
static uint8_t g_romBuf[7 * MUPPI_BLOCK_SIZE], g_planBuf[7 * MUPPI_BLOCK_SIZE];
static void main_log_u8(const char *s);
static void progress_show(uint32_t done, uint32_t total, const WCHAR *stage);   /* メイン窓の進捗メーター（定義はメインの所） */
static void main_cart_changed(void);
static void submit_custom(HWND hw);
static void submit_w1(HWND hw) {
    Planner *P = &g_plan;
    const WCHAR *why = 0;
    int g = P->currentCount;
    MuppiLayout L; muppi_layout(&P->plan, &L);
    if (!g_realCart) why = TR(L"先に「更新」で、差しているカートを読んでください", L"First press Refresh to read the cartridge");
    else if (!g_ctrlOk) why = TR(L"控え（本体の roms\\NP M-MENU  MENU.gbc）がないので、書けません", L"Can't write: there is no backup (roms\\NP M-MENU  MENU.gbc in the MusashiGB folder)");
    else if (!g_ctrlMatch) why = TR(L"差しているカートと控えが違います。このカートの控えを取り直してから書いてください", L"The cartridge doesn't match the backup. Take a new backup of this cartridge, then write");
    else if (P->plan.mode != MUPPI_MODE_MENU) why = TR(L"W1 では「メニューつき」だけ書けます", L"W1 can only write \"With a menu\"");
    else if (P->plan.count != P->currentCount + 1) why = TR(L"W1 では、新しいゲームを 1 本だけ足してください", L"In W1, add only one new game");
    else if (L.error) why = TR(L"計画に書けない理由があります（上の表示を見てください）", L"The plan can't be written (see the message above)");
    else if (!P->paths[g][0]) why = TR(L"新しいゲームのファイルが分かりません", L"The new game's file is unknown");
    if (why) { MessageBoxW(hw, why, TR(L"書き込めません — ムッピー", L"Can't write — Muppi"), MB_OK | MB_ICONWARNING); return; }
    HANDLE h = CreateFileW(P->paths[g], GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0);
    if (h == INVALID_HANDLE_VALUE) { MessageBoxW(hw, TR(L"ゲームのファイルを開けませんでした", L"Couldn't open the game file"), TR(L"書き込めません — ムッピー", L"Can't write — Muppi"), MB_OK | MB_ICONWARNING); return; }
    int64_t size = 0; GetFileSizeEx(h, &size);
    uint32_t got = 0;
    if (size > 0 && size <= (int64_t)sizeof g_romBuf) {
        while (got < (uint32_t)size) { DWORD n = 0; if (!ReadFile(h, g_romBuf + got, (DWORD)((uint32_t)size - got), &n, 0) || !n) break; got += n; }
    }
    CloseHandle(h);
    if (got != (uint32_t)size || size == 0) { MessageBoxW(hw, TR(L"ゲームのファイルを読めませんでした", L"Couldn't read the game file"), TR(L"書き込めません — ムッピー", L"Can't write — Muppi"), MB_OK | MB_ICONWARNING); return; }
    MuppiWritePlan plan;
    int rc = muppi_write_build_w1(g_romBuf, got, L.blockOf[g], P->stage, P->plan.names[g], g_planBuf, sizeof g_planBuf, &plan);
    if (rc != MUPPI_WE_OK) {
        const WCHAR *r[] = { L"", TR(L"計画の形がおかしい", L"The plan is malformed"), TR(L"W2・W3 はまだ書けません", L"W2 and W3 can't be written yet"), TR(L"書く場所が空きブロック（3〜7）の外です", L"The target is outside the free blocks (3–7)"), TR(L"ブロック番号が合いません", L"The block number doesn't match") };
        MessageBoxW(hw, rc < 5 ? r[rc] : TR(L"計画を作れませんでした", L"Couldn't make the plan"), TR(L"書き込めません — ムッピー", L"Can't write — Muppi"), MB_OK | MB_ICONWARNING);
        return;
    }
    {   /* 書く前に、読んだカートと比べる（ファームと同じ決まりを、上の層でも守る） */
        uint32_t at = 0; WCHAR t2[300];
        int pre = muppi_write_precheck(g_flash, sizeof g_flash, &plan, &at);
        if (pre == MUPPI_PRE_SAME) {
            wsprintfW(t2, TR(L"同じロムが、もうブロック %u に入っています（番地 0x%05X、%u バイト）。書く必要はありません。\r\n"
                          L"メニューに出すには、地図とディレクトリの書き込み（W2・W3）が要ります（まだできません）", L"The same ROM is already in block %u (address 0x%05X, %u bytes). No need to write it.\r\n"
                          L"Showing it in the menu needs the map and directory writes (W2, W3), which aren't available yet"), plan.firstBlock, plan.flashStart, plan.flashLen);
            SetWindowTextW(P->msg, t2); P->msgIsError = 0;
            MessageBoxW(hw, t2, TR(L"書かずに済みます — ムッピー", L"Nothing to write — Muppi"), MB_OK | MB_ICONINFORMATION);
            static char u0[1200]; wu8(t2, u0, sizeof u0); main_log_u8(u0);
            return;
        }
        if (pre == MUPPI_PRE_CONFLICT) {
            wsprintfW(t2, TR(L"ブロック %u には、ほかのデータが入っています（番地 0x%05X のページが、空きでも同じ中身でもありません）。\r\n"
                          L"消す命令はないので、ここには書けません", L"Block %u already holds other data (the page at 0x%05X is neither empty nor the same).\r\n"
                          L"W1 never erases, so it can't write here"), plan.firstBlock, at);
            SetWindowTextW(P->msg, t2); P->msgIsError = 1;
            MessageBoxW(hw, t2, TR(L"書き込めません — ムッピー", L"Can't write — Muppi"), MB_OK | MB_ICONWARNING);
            static char u1[1200]; wu8(t2, u1, sizeof u1); main_log_u8(u1);
            return;
        }
        if (pre == MUPPI_PRE_RESUME) main_log_u8(TR("書いてあるページは飛ばして、続きから書きます", "Pages already written are skipped; writing continues from there"));
    }
    static char msg[1024]; msg[0] = 0;
    progress_show(0, 0, TR(L"書き込みを本体に頼んでいます…", L"Asking MusashiGB to write…"));
    int st = g_wr.submit(g_wr.user, &plan, msg, sizeof msg);
    progress_show(st == 0 ? 1 : 0, 1, st == 0 ? TR(L"書き込みが終わりました", L"Writing finished") : TR(L"書き込みはできませんでした", L"Writing failed"));
    msg[sizeof msg - 1] = 0;
    {   /* 本体が長い文を途中で切っても、文字の途中では切らない（UTF-8 の続きのバイトを捨てる） */
        int n = 0; while (msg[n]) n++;
        int k = n; while (k > 0 && ((uint8_t)msg[k - 1] & 0xC0) == 0x80) k--;
        if (k > 0) {
            uint8_t lead = (uint8_t)msg[k - 1]; int need = lead >= 0xF0 ? 4 : lead >= 0xE0 ? 3 : lead >= 0xC0 ? 2 : 1;
            if (n - (k - 1) < need) msg[k - 1] = 0;
        }
    }
    static WCHAR t[1200], m[1100]; u8w(msg[0] ? msg : "", m, 1100);
    const WCHAR *stName[] = { L"", TR(L"試し書き 1", L"Test write 1"), TR(L"試し書き 2", L"Test write 2"), TR(L"全部", L"Everything") };
    if (st == 0 && m[0]) wsprintfW(t, TR(L"%s（%s、番地 0x%05X、%u バイト）", L"%s (%s, address 0x%05X, %u bytes)"), m, stName[P->stage], plan.flashStart, plan.flashLen);
    else if (st == 0) wsprintfW(t, TR(L"本体に頼みました：%s（番地 0x%05X、%u バイト）", L"Sent to MusashiGB: %s (address 0x%05X, %u bytes)"), stName[P->stage], plan.flashStart, plan.flashLen);
    else wsprintfW(t, TR(L"本体からの返事：%s", L"MusashiGB says: %s"), m[0] ? m : TR(L"（理由なし）", L"(no reason given)"));
    SetWindowTextW(P->msg, t); P->msgIsError = st != 0;
    MessageBoxW(hw, t, st == 0 ? TR(L"書き込みの結果 — ムッピー", L"Write result — Muppi") : TR(L"書き込めませんでした — ムッピー", L"Couldn't write — Muppi"), MB_OK | (st == 0 ? MB_ICONINFORMATION : MB_ICONWARNING));
    if (st == 0) main_cart_changed();   /* カートの中身が変わったので、読み直すまでは書けない */
    static char u[3000]; wu8(t, u, sizeof u); main_log_u8(u);
}

/* 自作のメニューを書く計画を本体に渡す。メニューがないカートだけが相手。
   フラッシュ全部（ブロック 0 が自作のメニュー）と地図の前半を作って渡す。
   控え・確認画面・まるごと消して書き直すのは本体の仕事。セーブは消えない。
   メニューの言語は本体の設定（MuppiWriter.language）。名前には (M) の印を付けない。 */
static uint8_t g_customFlash[MUPPI_BLOCKS * MUPPI_BLOCK_SIZE], g_customMap[128];
static void submit_custom(HWND hw) {
    Planner *P = &g_plan;
    const WCHAR *why = 0;
    MuppiLayout L; muppi_layout(&P->plan, &L);
    if (!g_realCart || !g_noMenu) why = TR(L"先に「更新」で、メニューがないカートを読んでください", L"First press Refresh to read the cartridge with no menu");
    else if (!g_ctrlOk) why = TR(L"控え（本体の roms\\NP M-MENU  MENU.gbc）がないので、書けません。「全部を保存（バックアップ）」で控えを取ってください", L"Can't write: there is no backup (roms\\NP M-MENU  MENU.gbc in the MusashiGB folder). Use \"Save everything (backup)\" first");
    else if (!g_ctrlMatch) why = TR(L"差しているカートと控えが違います。このカートの控えを取り直してから書いてください", L"The cartridge doesn't match the backup. Take a new backup of this cartridge, then write");
    else if (!g_mapOk) why = TR(L"地図を読めていないので、書けません（GB メモリカートリッジかどうかも、地図で確かめます）", L"Can't write: the map hasn't been read (the map is also how Muppi checks this is a GB Memory cartridge)");
    else if (P->plan.mode != MUPPI_MODE_MENU) why = TR(L"自作のメニューを書くときは「メニューつき」にしてください", L"Choose \"With a menu\" to write a Muppi menu");
    else if (P->plan.count < 1) why = TR(L"ゲームを 1 本以上足してください", L"Add at least one game");
    else if (L.error) why = TR(L"計画に書けない理由があります（上の表示を見てください）", L"The plan can't be written (see the message above)");
    if (why) { MessageBoxW(hw, why, TR(L"書き込めません — ムッピー", L"Can't write — Muppi"), MB_OK | MB_ICONWARNING); return; }
    int lang = MUPPI_WRITER_HAS_FIELD(&g_wr, language) && g_wr.language == 1 ? MUPPI_LANG_EN : MUPPI_LANG_JA;
    MuppiCustom c;
    int rc = muppi_custom_begin(&c, lang, g_flash, g_map, g_customFlash, g_customMap);
    if (rc != MUPPI_WE_OK) {
        MessageBoxW(hw, TR(L"このカートには自作のメニューを書けません（メニューがある・ロゴが読めない・地図の形がおかしい、のどれかです）。何も書いていません", L"A Muppi menu can't be written to this cartridge (it already has a menu, the logo can't be read, or the map looks wrong). Nothing was written"),
                    TR(L"書き込めません — ムッピー", L"Can't write — Muppi"), MB_OK | MB_ICONWARNING);
        return;
    }
    SYSTEMTIME st; GetLocalTime(&st);
    for (int g = 0; g < P->plan.count; g++) {
        if (!P->paths[g][0]) { MessageBoxW(hw, TR(L"ゲームのファイルが分かりません", L"The game file is unknown"), TR(L"書き込めません — ムッピー", L"Can't write — Muppi"), MB_OK | MB_ICONWARNING); return; }
        HANDLE h = CreateFileW(P->paths[g], GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0);
        if (h == INVALID_HANDLE_VALUE) { MessageBoxW(hw, TR(L"ゲームのファイルを開けませんでした", L"Couldn't open the game file"), TR(L"書き込めません — ムッピー", L"Can't write — Muppi"), MB_OK | MB_ICONWARNING); return; }
        int64_t size = 0; GetFileSizeEx(h, &size);
        uint32_t got = 0;
        if (size > 0 && size <= (int64_t)sizeof g_romBuf)
            while (got < (uint32_t)size) { DWORD n = 0; if (!ReadFile(h, g_romBuf + got, (DWORD)((uint32_t)size - got), &n, 0) || !n) break; got += n; }
        CloseHandle(h);
        if (got != (uint32_t)size || size == 0) { MessageBoxW(hw, TR(L"ゲームのファイルを読めませんでした", L"Couldn't read the game file"), TR(L"書き込めません — ムッピー", L"Can't write — Muppi"), MB_OK | MB_ICONWARNING); return; }
        /* メニューに出す名前の絵（計画の名前そのまま。(M) の印は付けない） */
        WCHAR nm[40]; u8w(P->plan.names[g], nm, 40);
        uint16_t u[MUPPI_TITLE_CHARS]; int un = 0; for (; un < MUPPI_TITLE_CHARS && nm[un]; un++) u[un] = (uint16_t)nm[un];
        uint8_t bm[MUPPI_TITLE_BYTES]; int used = 0;
        muppi_title_bitmap(u, un, bm, &used);
        const char *title = P->plan.games[g].title[0] ? P->plan.games[g].title : "GAME";
        rc = muppi_custom_add(&c, g_romBuf, got, L.blockOf[g], P->fixSum[g], bm, title,
                              st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
        if (rc != MUPPI_WE_OK) {
            WCHAR t[300], gn[40]; u8w(P->plan.names[g], gn, 40);
            wsprintfW(t, TR(L"「%s」を入れられませんでした（%s）。何も書いていません", L"Couldn't add \"%s\" (%s). Nothing was written"), gn,
                      rc == MUPPI_WE_FUTURE ? TR(L"この種類・セーブは、まだ地図の項目を作れません（時計つき・振動つきなど）", L"Muppi can't make a map entry for this cartridge or save type yet (clock, rumble and so on)")
                                            : TR(L"大きさ・セーブの空き・置く場所のどれかが合いません", L"The size, the free save space or the position doesn't fit"));
            MessageBoxW(hw, t, TR(L"書き込めません — ムッピー", L"Can't write — Muppi"), MB_OK | MB_ICONWARNING);
            return;
        }
    }
    if (muppi_custom_check(&c, g_flash, g_map) != MUPPI_WE_OK) {
        MessageBoxW(hw, TR(L"作った中身の確かめが通りませんでした。何も書いていません", L"The prepared data failed its check. Nothing was written"), TR(L"書き込めません — ムッピー", L"Can't write — Muppi"), MB_OK | MB_ICONWARNING);
        return;
    }
    MuppiWritePlan plan; memset(&plan, 0, sizeof plan);
    plan.version = MUPPI_WRITE_VERSION; plan.structSize = sizeof plan;
    plan.flags = MUPPI_W_CUSTOM_MENU;
    plan.flashStart = 0; plan.flashLen = MUPPI_W_END; plan.data = g_customFlash;
    plan.firstBlock = 0; plan.blockCount = MUPPI_BLOCKS;
    plan.title = "MUPPI MENU";
    plan.mapIndex = 0; plan.mapEntry[0] = 0xA8; plan.mapEntry[1] = 0; plan.mapEntry[2] = 0;
    plan.dirSlot = 0; plan.dirRecord = 0;
    plan.mapData = g_customMap; plan.mapLen = 128;
    main_log_u8(lang == MUPPI_LANG_EN ? TR("自作のメニュー（英語）を書く計画を本体に渡します", "Sending the plan to write a Muppi menu (English) to MusashiGB")
                                      : TR("自作のメニュー（日本語）を書く計画を本体に渡します", "Sending the plan to write a Muppi menu (Japanese) to MusashiGB"));
    static char msg[1024]; msg[0] = 0;
    progress_show(0, 0, TR(L"自作のメニューの書き込みを本体に頼んでいます…", L"Asking MusashiGB to write the Muppi menu…"));
    int st2 = g_wr.submit(g_wr.user, &plan, msg, sizeof msg);
    progress_show(st2 == 0 ? 1 : 0, 1, st2 == 0 ? TR(L"自作のメニューの書き込みが終わりました", L"The Muppi menu has been written") : TR(L"自作のメニューの書き込みはできませんでした", L"Writing the Muppi menu failed"));
    msg[sizeof msg - 1] = 0;
    { int n = 0; while (msg[n]) n++;
      int kk = n; while (kk > 0 && ((uint8_t)msg[kk - 1] & 0xC0) == 0x80) kk--;
      if (kk > 0) { uint8_t lead = (uint8_t)msg[kk - 1]; int need = lead >= 0xF0 ? 4 : lead >= 0xE0 ? 3 : lead >= 0xC0 ? 2 : 1; if (n - (kk - 1) < need) msg[kk - 1] = 0; } }
    static WCHAR t[1200], m[1100]; u8w(msg[0] ? msg : "", m, 1100);
    wsprintfW(t, TR(L"本体からの返事：%s", L"MusashiGB says: %s"), m[0] ? m : TR(L"（理由なし）", L"(no reason given)"));
    SetWindowTextW(P->msg, t); P->msgIsError = st2 != 0;
    { static char u[3000]; wu8(t, u, sizeof u); main_log_u8(u); }
    MessageBoxW(hw, t, st2 == 0 ? TR(L"自作のメニューを書く結果 — ムッピー", L"Muppi menu result — Muppi") : TR(L"書き込めませんでした — ムッピー", L"Couldn't write — Muppi"),
                MB_OK | (st2 == 0 ? MB_ICONINFORMATION : MB_ICONWARNING));
    if (st2 == 0) main_cart_changed();
}

static void title_draw(HDC dc, const uint8_t *bm, int top, HBRUSH ink) {
    for (int t = 0; t < MUPPI_TITLE_CHARS; t++) for (int y = 0; y < 8; y++) {
        uint8_t v = bm[t * 16 + y * 2];
        for (int x = 0; x < 8; x++) if (v >> (7 - x) & 1) {
            RECT r = { 4 + (t * 8 + x) * 2, top + y * 2, 4 + (t * 8 + x) * 2 + 2, top + y * 2 + 2 };
            FillRect(dc, &r, ink);
        }
    }
}
/* メニューに出す名前の見本（8×8 × 16 を 2 倍で）。上：書く名前（美咲フォント）、下：カートに入っている本物の絵（今のカートのゲームだけ） */
static LRESULT CALLBACK title_proc(HWND hw, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_ERASEBKGND) return 1;
    if (m != WM_PAINT) return DefWindowProcW(hw, m, w, l);
    PAINTSTRUCT ps; HDC dc = BeginPaint(hw, &ps);
    RECT all; GetClientRect(hw, &all);
    fill(dc, &all, RGB(0xE8, 0xEC, 0xD8));
    Planner *P = &g_plan;
    int sel = P->B.selected;
    if (sel >= 0 && sel < P->plan.count) {
        WCHAR nm[40]; u8w(P->plan.names[sel], nm, 40);
        uint16_t u[MUPPI_TITLE_CHARS]; int n = 0; for (; n < MUPPI_TITLE_CHARS && nm[n]; n++) u[n] = (uint16_t)nm[n];
        uint8_t bm[MUPPI_TITLE_BYTES]; int used = 0;
        muppi_title_bitmap(u, n, bm, &used);
        HBRUSH ink = CreateSolidBrush(RGB(0x20, 0x28, 0x18)), old = CreateSolidBrush(RGB(0x70, 0x78, 0x68));
        title_draw(dc, bm, 4, ink);   /* 上：書く名前（美咲フォント） */
        /* 下：今のカートのゲームなら、カートに入っている本物の名前の絵（比べるため。書き直さない） */
        if (sel < P->currentCount && g_realCart) {
            int blk = P->B.layout.blockOf[sel];
            for (int nn = 1; nn <= MUPPI_MAX_TITLES; nn++) {
                const uint8_t *slot = g_flash + 0x1C000 + 0x200 * nn;
                if (slot[0] == nn && slot[1] == blk) { title_draw(dc, slot + 0x3F, 4 + 16 + 4, old); break; }
            }
        }
        DeleteObject(ink); DeleteObject(old);
    }
    frame(dc, &all, RGB(0x9A, 0xA1, 0xAA), 0, 1);
    EndPaint(hw, &ps);
    return 0;
}

static LRESULT CALLBACK planner_proc(HWND hw, UINT m, WPARAM w, LPARAM l) {
    Planner *P = &g_plan;
    switch (m) {
    case WM_CREATE: {
        P->hw = hw;
        int x = 16, y = 14, W = 700;
        label(hw, TR(L"ゲームのブロックを選んで、「前へ」「次へ」で順番を決めます。メニューには、ブロックの順に出ます。", L"Select a game's block and set the order with Earlier / Later. The menu lists games in block order."), x, y, W, 20); y += 28;
        mk(hw, L"BUTTON", TR(L"書き方", L"Layout"), BS_GROUPBOX, x, y, W, 50, 0);
        HWND r1 = mk(hw, L"BUTTON", TR(L"メニューつき（最大 7 本）", L"With a menu (up to 7 games)"), BS_AUTORADIOBUTTON | WS_GROUP | WS_TABSTOP, x + 14, y + 20, 260, 22, ID_P_MENU);
        mk(hw, L"BUTTON", TR(L"8 ブロック全部で 1 本（メニューなしで直接起動）", L"One game using all 8 blocks (starts directly, no menu)"), BS_AUTORADIOBUTTON, x + 290, y + 20, 390, 22, ID_P_DIRECT);
        SendMessageW(r1, BM_SETCHECK, 1, 0);
        y += 60;
        HWND t = label(hw, TR(L"書いたあとのブロック", L"Blocks after writing"), x, y, 200, 20); SendMessageW(t, WM_SETFONT, (WPARAM)g_bold, 1);
        P->stats = mk(hw, L"STATIC", L"", SS_RIGHT, x + 200, y, W - 200, 20, 0); y += 24;
        P->blocks = blk_create(hw, &P->B, x, y, W); y += BLK_H * 2 + BLK_GAP + 10;
        button(hw, TR(L"ゲームを足す…", L"Add a game…"), x, y, 140, 30, ID_P_ADD);
        P->remove = button(hw, TR(L"選んだゲームを外す", L"Remove selected"), x + 148, y, 160, 30, ID_P_REMOVE);
        P->left = button(hw, TR(L"← 前へ", L"← Earlier"), x + 316, y, 90, 30, ID_P_LEFT);
        P->right = button(hw, TR(L"次へ →", L"Later →"), x + 414, y, 90, 30, ID_P_RIGHT);
        y += 40;
        mk(hw, L"BUTTON", L"", BS_GROUPBOX, x, y, W, 150, 0);
        P->detailTitle = label(hw, L"", x + 12, y + 14, W - 24, 20); SendMessageW(P->detailTitle, WM_SETFONT, (WPARAM)g_bold, 1);
        label(hw, TR(L"メニューに出す名前", L"Name in the menu"), x + 12, y + 42, 140, 20);
        P->name = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, x + 156, y + 39, 260, 24, hw, (HMENU)(uintptr_t)ID_P_NAME, g_inst, 0);
        SendMessageW(P->name, WM_SETFONT, (WPARAM)g_font, 1); SendMessageW(P->name, EM_LIMITTEXT, MUPPI_TITLE_CHARS, 0);   /* メニューの名前の絵は 16 字（本家・自作とも頭の 16 字まで） */
        P->titlePrev = CreateWindowExW(0, L"MuppiTitle", L"", WS_CHILD | WS_VISIBLE, x + 424, y + 36, 128 * 2 + 8, 8 * 2 * 2 + 12, hw, 0, g_inst, 0);
        label(hw, TR(L"大きさ", L"Size"), x + 12, y + 70, 140, 20); P->size = label(hw, L"", x + 156, y + 70, 306, 20);
        label(hw, TR(L"カートの種類", L"Cartridge type"), x + 12, y + 94, 140, 20); P->type = label(hw, L"", x + 156, y + 94, 306, 20);
        label(hw, TR(L"ヘッダー", L"Header"), x + 12, y + 118, 140, 20); P->header = label(hw, L"", x + 156, y + 118, 220, 20);
        P->fixsum = mk(hw, L"BUTTON", TR(L"書くときに直す", L"Fix when writing"), BS_AUTOCHECKBOX | WS_TABSTOP, x + 380, y + 116, 200, 22, ID_P_FIXSUM);
        y += 160;
        HWND c1 = mk(hw, L"BUTTON", TR(L"書く前に、今の中身を全部保存する（必ず・外せません）", L"Save all current contents before writing (always; can't be turned off)"), BS_AUTOCHECKBOX | WS_DISABLED, x, y, W, 22, ID_P_BACKUP); y += 24;
        HWND c2 = mk(hw, L"BUTTON", TR(L"書いたあと、全部読み直して確かめる（必ず）", L"Read everything back and verify after writing (always)"), BS_AUTOCHECKBOX | WS_DISABLED, x, y, W, 22, ID_P_VERIFY); y += 24;
        HWND c3 = mk(hw, L"BUTTON", TR(L"今のゲームのセーブを残す", L"Keep the saves of the current games"), BS_AUTOCHECKBOX | WS_TABSTOP, x, y, W, 22, ID_P_KEEPSAVE); y += 30;
        SendMessageW(c1, BM_SETCHECK, 1, 0); SendMessageW(c2, BM_SETCHECK, 1, 0); SendMessageW(c3, BM_SETCHECK, 1, 0);
        {   /* 書き込みの段（W1）：実機で 1 段ずつ確かめる。本体の口がないときは押せない。
               自作のメニューはまるごと書き直すので、段はない（押せなくする） */
            DWORD dis = (g_wr.structSize && !P->noMenu) ? 0 : WS_DISABLED;
            mk(hw, L"BUTTON", P->noMenu ? TR(L"書き込みの段（自作のメニューは、まるごと書き直します）", L"Write stage (a Muppi menu rewrites the whole cartridge)") : TR(L"書き込みの段（W1：本体だけ、空きブロックだけ）", L"Write stage (W1: through MusashiGB, free blocks only)"), BS_GROUPBOX, x, y, W, 50, 0);
            P->st[0] = mk(hw, L"BUTTON", TR(L"試し書き 1（128 バイト）", L"Test write 1 (128 bytes)"), BS_AUTORADIOBUTTON | WS_GROUP | WS_TABSTOP | dis, x + 14, y + 20, 210, 22, ID_P_ST1);
            P->st[1] = mk(hw, L"BUTTON", TR(L"試し書き 2（128 バイト）", L"Test write 2 (128 bytes)"), BS_AUTORADIOBUTTON | dis, x + 234, y + 20, 210, 22, ID_P_ST2);
            P->st[2] = mk(hw, L"BUTTON", TR(L"全部（書いた所は飛ばす）", L"Everything (skip written pages)"), BS_AUTORADIOBUTTON | dis, x + 454, y + 20, 230, 22, ID_P_ST3);
            P->stage = MUPPI_STAGE_TEST1;
            SendMessageW(P->st[0], BM_SETCHECK, 1, 0);
            y += 58;
        }
        P->msg = label(hw, L"", x, y, W, 40); y += 46;
        button(hw, TR(L"もどる", L"Back"), x + W - 260, y, 120, 32, ID_P_BACK);
        P->write = mk(hw, L"BUTTON", TR(L"書き込む…", L"Write…"), BS_DEFPUSHBUTTON | WS_TABSTOP, x + W - 130, y, 130, 32, ID_P_WRITE);
        plan_refresh();
        return 0;
    }
    case WM_APP_PICK:
        P->B.selected = (int)(intptr_t)w >= 1000 ? -1 : (int)(intptr_t)w;   /* メニュー未登録のブロックは選べない */
        plan_refresh();
        return 0;
    case WM_COMMAND: {
        int id = LOWORD(w), code = HIWORD(w), sel = P->B.selected;
        if (id == ID_P_MENU && code == 0) { P->plan.mode = MUPPI_MODE_MENU; plan_refresh(); }
        else if (id == ID_P_DIRECT && code == 0) { P->plan.mode = MUPPI_MODE_DIRECT; plan_refresh(); }
        else if (id == ID_P_ADD) {
            if (P->plan.count >= MUPPI_MAX_TITLES) { MessageBoxW(hw, TR(L"メニューに入るのは 7 本までです。", L"The menu holds up to 7 games."), TR(L"ムッピー", L"Muppi"), MB_ICONINFORMATION); return 0; }
            WCHAR file[260]; MuppiRom r; const WCHAR *why = 0;
            if (pick_rom_file(hw, file)) {
                if (!read_rom_path(file, &r, &why) || !plan_try_add(&r, file, &why)) MessageBoxW(hw, why, TR(L"ムッピー", L"Muppi"), MB_ICONINFORMATION);
            }
            plan_refresh();
        } else if (id == ID_P_REMOVE && sel >= 0) {
            if (sel < P->currentCount) P->currentCount--;
            for (int k = sel; k + 1 < MUPPI_MAX_TITLES; k++) P->fixSum[k] = P->fixSum[k + 1];
            paths_remove(sel);
            muppi_plan_remove(&P->plan, sel); P->B.selected = -1; plan_refresh();
        } else if ((id == ID_P_LEFT || id == ID_P_RIGHT) && sel >= 0) {
            int to = id == ID_P_LEFT ? sel - 1 : sel + 1;
            if (to >= 0 && to < P->plan.count) {
                uint8_t f = P->fixSum[sel]; P->fixSum[sel] = P->fixSum[to]; P->fixSum[to] = f;
                paths_swap(sel, to);
                muppi_plan_move(&P->plan, sel, to); P->B.selected = to;
                P->currentCount = 0;   /* 並べ替えたら、全部を書き直す */
                plan_refresh();
            }
        } else if (id == ID_P_NAME && code == EN_CHANGE && sel >= 0) {
            WCHAR t[40]; GetWindowTextW(P->name, t, 40);
            wu8(t, P->plan.names[sel], (int)sizeof P->plan.names[sel]);
            InvalidateRect(P->blocks, 0, 0);
            if (P->titlePrev) InvalidateRect(P->titlePrev, 0, 0);
        } else if (id == ID_P_FIXSUM && sel >= 0) {
            P->fixSum[sel] = (uint8_t)SendMessageW(P->fixsum, BM_GETCHECK, 0, 0); plan_refresh();
        } else if (id == ID_P_BACK) DestroyWindow(hw);
        else if (id >= ID_P_ST1 && id <= ID_P_ST3 && code == 0) P->stage = MUPPI_STAGE_TEST1 + (id - ID_P_ST1);
        else if (id == ID_P_WRITE && g_wr.structSize) { if (P->noMenu) submit_custom(hw); else submit_w1(hw); }
        else if (id == ID_P_WRITE) {
            if (MessageBoxW(hw, TR(L"カートのフラッシュを書き換えます。\r\n\r\n今の中身は、先に全部保存します。うまくいかなかったときは、メイン画面の「バックアップから戻す」で元に戻せます。\r\n書き込み中は、カートを抜いたり、USB を外したりしないでください。\r\n\r\n（プレビュー：吸い出し機とは話さないので、カートには何も書きません）", L"This rewrites the cartridge's flash memory.\r\n\r\nEverything on it is saved first. If something goes wrong, you can put it back with \"Restore from backup\" in the main window.\r\nDon't remove the cartridge or unplug the USB cable while writing.\r\n\r\n(Preview: Muppi isn't talking to the dumper, so nothing is written to the cartridge)"),
                            TR(L"書き込みの確認 — ムッピー", L"Confirm write — Muppi"), MB_OKCANCEL | MB_ICONWARNING) == IDOK) {
                uint32_t total = (uint32_t)P->B.layout.usedBlocks * MUPPI_BLOCK_SIZE;
                HWND owner = P->owner;
                DestroyWindow(hw);
                writer_open(owner, total);
            }
        }
        return 0;
    }
    case WM_CTLCOLORSTATIC: {
        HDC dc = (HDC)w; SetBkMode(dc, TRANSPARENT);
        if ((HWND)l == P->msg) SetTextColor(dc, P->msgIsError ? C_ERR : C_WARN);
        return (LRESULT)g_faceBrush;
    }
    case WM_CLOSE: DestroyWindow(hw); return 0;
    case WM_DESTROY:
        if (P->owner && !g_writer.hw) { EnableWindow(P->owner, 1); SetFocus(P->owner); }
        P->hw = 0;
        return 0;
    }
    return DefWindowProcW(hw, m, w, l);
}

static void planner_open(HWND owner, const MuppiPlan *current, const Blocks *from) {
    memset(&g_plan, 0, sizeof g_plan);
    g_plan.noMenu = g_noMenu;
    g_plan.B.customMenu = g_noMenu;
    if (!g_noMenu)   /* メニューがないカートは、まるごと書き直すので、今の中身は計画の邪魔をしない */
        for (int b = 0; b < MUPPI_BLOCKS; b++) {   /* メニューに未登録のブロックと、その名前（読んだカートから） */
            g_plan.B.partial[b] = from ? from->partial[b] : 0;
            for (int k = 0; k < 17; k++) g_plan.B.ptitle[b][k] = from ? from->ptitle[b][k] : 0;
            g_plan.B.mapped[b] = from ? from->mapped[b] : 0;
        }
    g_plan.owner = owner;
    g_plan.plan = *current;
    if (g_noMenu) {   /* 今の 1 本は残さない（控えは残る）。計画は空から始める */
        memset(g_plan.plan.reserved, 0, sizeof g_plan.plan.reserved);
        g_plan.plan.count = 0;
    }
    g_plan.currentCount = g_noMenu ? 0 : current->count;
    g_plan.B.plan = &g_plan.plan; g_plan.B.selected = -1; g_plan.B.notify = 0;
    for (int g = 0; g < MUPPI_MAX_TITLES; g++) g_plan.fixSum[g] = 0;
    EnableWindow(owner, 0);
    HWND w = top_window(L"MuppiPlanner", TR(L"書き込みの計画 — ムッピー", L"Write plan — Muppi"), 732, 848, g_host, 0);
    g_plan.B.notify = w;
    ShowWindow(w, SW_SHOW);
    SetForegroundWindow(w);
}

/* ------------------------------------------------------------------ 1. メイン */

enum { ID_M_PORT = 100, ID_M_REFRESH, ID_M_BACKUP, ID_M_PLAN, ID_M_RESTORE, ID_M_CLOSE, ID_M_DUMPGAME, ID_M_DUMPSAVE, ID_M_MAPW, ID_M_DELETE, ID_M_REPLACE };
typedef struct Main {
    HWND hw, port, info, stats, blocks, bar, log, progLabel, progBar;
    MuppiPlan cart;          /* 今のカートの中身（プレビューでは見本） */
    Blocks B;
    SaveBar S;
} Main;
static Main g_main;
static void main_cart_changed(void) {
    g_realCart = 0; g_noMenu = 0; g_ctrlMatch = 0; g_main.B.unknown = 1; g_main.B.noMenu = 0;
    if (g_main.log) log_add(g_main.log, TR(L"カートの中身が変わったので、もう一度「更新」で読み直してください（控えとはもう違うはずです）", L"The cartridge has changed. Press Refresh to read it again (it no longer matches the backup)"));
    if (g_main.blocks) InvalidateRect(g_main.blocks, 0, 0);
}
/* COM ポートの表示：開いたときと「更新」のたびに、本体に聞き直す（本体でポートを変えたときも合わせる） */
static void main_port_label(void) {
    Main *M = &g_main;
    if (!M->port) return;
    SendMessageW(M->port, CB_RESETCONTENT, 0, 0);
    if (g_wr.structSize) {
        char pn[64]; pn[0] = 0;
        WCHAR t[120], w[64];
        if (MUPPI_WRITER_HAS(&g_wr, portName) && g_wr.portName(g_wr.user, pn, sizeof pn) && pn[0]) { pn[63] = 0; u8w(pn, w, 64); wsprintfW(t, TR(L"本体の吸い出し機：%s", L"MusashiGB's dumper: %s"), w); }
        else wsprintfW(t, TR(L"本体の吸い出し機：ポートが決まっていません（本体の「ROM吸い出し」で選んでください）", L"MusashiGB's dumper: no port chosen (choose one in MusashiGB's ROM dump window)"));
        SendMessageW(M->port, CB_ADDSTRING, 0, (LPARAM)t);
    } else SendMessageW(M->port, CB_ADDSTRING, 0, (LPARAM)TR(L"（プレビュー：吸い出し機につながずに、画面だけを見る）", L"(Preview: shows the screens only, without connecting to a dumper)"));
    SendMessageW(M->port, CB_SETCURSEL, 0, 0);
}
static void main_log_u8(const char *s) { if (!g_main.log) return; static WCHAR w[1200]; u8w(s, w, 1200); log_add(g_main.log, w); }

/* 進捗メーター（メイン窓、ログの上）。本体が書き込み・バックアップの途中で muppi_progress を呼ぶと動く。
   total = 0 は「終わりが分からない」表示（マーキー）。呼ばれているあいだに少しだけメッセージを回して描き直すが、
   クリック等は回さない（書き込みの途中で別の操作が割り込まないように、描画とタイマーだけ） */
static void progress_show(uint32_t done, uint32_t total, const WCHAR *stage) {
    Main *M = &g_main;
    if (!M->progBar || !M->progLabel) return;
    SetWindowTextW(M->progLabel, stage ? stage : L"");
    LONG_PTR style = GetWindowLongPtrW(M->progBar, GWL_STYLE);
    if (total == 0) {
        if (!(style & PBS_MARQUEE)) {
            SetWindowLongPtrW(M->progBar, GWL_STYLE, style | PBS_MARQUEE);
            SendMessageW(M->progBar, PBM_SETMARQUEE, 1, 30);
        }
    } else {
        if (style & PBS_MARQUEE) {
            SendMessageW(M->progBar, PBM_SETMARQUEE, 0, 0);
            SetWindowLongPtrW(M->progBar, GWL_STYLE, style & ~(LONG_PTR)PBS_MARQUEE);
        }
        if (done > total) done = total;
        SendMessageW(M->progBar, PBM_SETRANGE32, 0, (LPARAM)total);
        SendMessageW(M->progBar, PBM_SETPOS, done, 0);
    }
    UpdateWindow(M->progLabel); UpdateWindow(M->progBar);
    static int pumping;
    if (pumping) return;
    pumping = 1;
    MSG msg;
    for (int i = 0; i < 20; i++) {
        if (PeekMessageW(&msg, 0, WM_PAINT, WM_PAINT, PM_REMOVE) ||
            PeekMessageW(&msg, 0, WM_TIMER, WM_TIMER, PM_REMOVE)) {
            TranslateMessage(&msg); DispatchMessageW(&msg);
        } else break;
    }
    pumping = 0;
}
/* 本体が任意で呼ぶ口（呼ばなくてもよい）。done/total が進み具合、total = 0 なら不定表示。
   stageUtf8 は段階の言葉（UTF-8、NULL 可）。書き込み・バックアップの途中で、同じスレッドから呼ぶこと */
__declspec(dllexport) void muppi_progress(uint32_t done, uint32_t total, const char *stageUtf8);
__declspec(dllexport) void muppi_progress(uint32_t done, uint32_t total, const char *stageUtf8) {
    static WCHAR w[256];
    if (stageUtf8) u8w(stageUtf8, w, 256); else w[0] = 0;
    progress_show(done, total, w);
}

static void sample_cart(MuppiPlan *p) {   /* プレビューの見本：画面案と同じ 2 本 */
    static uint8_t h[0x8000];
    memset(p, 0, sizeof *p);
    struct { const char *t; uint8_t type, ram; uint32_t size; const char *name; } s[2] = {
        { "GAME A", 0x1B, 3, 0x40000, TR("[ゲーム A]", "[Game A]") }, { "GAME B", 0x03, 2, 0x20000, TR("[ゲーム B]", "[Game B]") } };
    for (int i = 0; i < 2; i++) {
        memset(h, 0, sizeof h);
        for (int k = 0; s[i].t[k]; k++) h[0x134 + k] = (uint8_t)s[i].t[k];
        h[0x147] = s[i].type; h[0x149] = s[i].ram;
        muppi_fix_header(h);
        MuppiRom r; muppi_rom_info(h, s[i].size, &r); muppi_plan_add(p, &r);
        int k = 0; for (; s[i].name[k] && k < 32; k++) p->names[i][k] = s[i].name[k]; p->names[i][k] = 0;
    }
}

/* 控え（本体の roms\NP M-MENU  MENU.gbc）を読む。控えは「実カートと照らし合わせる相手」で、カートの中身としては出さない */
static uint8_t g_ctrl[MUPPI_BLOCKS * MUPPI_BLOCK_SIZE];
static WCHAR g_cartPath[600], g_cartWhy[200];
static int load_control(void) {
    g_cartPath[0] = 0; g_cartWhy[0] = 0;
    DWORD n = GetModuleFileNameW(0, g_cartPath, 520);
    if (!n || n >= 520) { wsprintfW(g_cartWhy, TR(L"本体の場所が分かりません（%u）", L"Couldn't find the MusashiGB folder (%u)"), (unsigned)n); return 0; }
    int k = (int)n; while (k > 0 && g_cartPath[k - 1] != '\\' && g_cartPath[k - 1] != '/') k--;
    const WCHAR *rest = L"roms\\NP M-MENU  MENU.gbc";
    for (int i = 0; rest[i]; i++) g_cartPath[k++] = rest[i];
    g_cartPath[k] = 0;
    HANDLE h = CreateFileW(g_cartPath, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, 0, OPEN_EXISTING, 0, 0);
    if (h == INVALID_HANDLE_VALUE) { wsprintfW(g_cartWhy, TR(L"ファイルを開けません（エラー %u）", L"Couldn't open the file (error %u)"), (unsigned)GetLastError()); return 0; }
    int64_t size = 0; GetFileSizeEx(h, &size);
    uint32_t got = 0;
    if (size == (int64_t)sizeof g_ctrl)
        while (got < sizeof g_ctrl) { DWORD r = 0; if (!ReadFile(h, g_ctrl + got, sizeof g_ctrl - got, &r, 0) || !r) break; got += r; }
    CloseHandle(h);
    if (size != (int64_t)sizeof g_ctrl) { wsprintfW(g_cartWhy, TR(L"大きさが 1 MB ではありません（%u バイト）", L"The size isn't 1 MB (%u bytes)"), (unsigned)size); return 0; }
    if (got != sizeof g_ctrl) { wsprintfW(g_cartWhy, TR(L"読み切れませんでした（%u バイト）", L"Couldn't read it all (%u bytes)"), (unsigned)got); return 0; }
    return 1;
}

static void main_refresh(void) {
    Main *M = &g_main;
    muppi_layout(&M->cart, &M->B.layout);
    WCHAR t[160];
    if (M->B.unknown) wsprintfW(t, TR(L"未確認", L"Not read yet"));
    else if (g_noMenu) wsprintfW(t, TR(L"メニューがないカート（自作のメニューを書けます）", L"Cartridge with no menu (a Muppi menu can be written)"));
    else wsprintfW(t, TR(L"タイトル %d / 7 ・ 空き %d ブロック", L"Titles %d / 7 · %d blocks free"), M->cart.count, M->B.layout.freeBlocks);
    SetWindowTextW(M->stats, t);
    InvalidateRect(M->blocks, 0, 0); InvalidateRect(M->bar, 0, 0);
}

/* 「更新」：本体に頼んで実カートを読み、ディレクトリから中身を出す。控えと照らし合わせる */
/* 読んだ 1 MB（g_flash）から中身を出し、控えと照らし合わせる */
static void main_control_match(void) {
    Main *M = &g_main;
    if (!g_ctrlOk) log_add(M->log, TR(L"控え（roms\\NP M-MENU  MENU.gbc）がないので、書き込みはできません。「全部を保存（バックアップ）」で控えを取ってください", L"Writing isn't possible: there is no backup (roms\\NP M-MENU  MENU.gbc). Use \"Save everything (backup)\" first"));
    else {
        int same = 1; for (uint32_t i = 0; i < sizeof g_flash; i++) if (g_flash[i] != g_ctrl[i]) { same = 0; break; }
        g_ctrlMatch = same;
        log_add(M->log, same ? TR(L"控えと照らし合わせました：1 バイトも違いません", L"Compared with the backup: every byte matches") : TR(L"控えと違います。「全部を保存（バックアップ）」で控えを取り直してから書いてください（書き込みはできません）", L"Doesn't match the backup. Use \"Save everything (backup)\" to take a new backup before writing (writing is blocked)"));
    }
}
static void main_show_cart(uint32_t size) {
    Main *M = &g_main;
    MuppiPlan p;
    int rc = muppi_cart_from_flash(g_flash, size, &p);
    if (rc < 0) {
        /* メニューがないカート（8 ブロック全部で 1 本など）：自作のメニューを書く相手として出す。
           GB メモリカートリッジかどうかは、このあと地図が読めるかで確かめる */
        MuppiRom head;
        if (rc == -1 && size == sizeof g_flash && muppi_rom_info(g_flash, size, &head) && head.headerOk) {
            memset(&M->cart, 0, sizeof M->cart);
            M->cart.mode = MUPPI_MODE_MENU; M->cart.menuKind = MUPPI_MENU_NONE;
            g_realCart = 1; g_noMenu = 1; M->B.unknown = 0; M->B.noMenu = 1; M->B.selected = -1;
            for (int b = 0; b < MUPPI_BLOCKS; b++) {
                M->B.partial[b] = 0; M->B.mapped[b] = 0; M->B.ptitle[b][0] = 0;
                for (uint32_t i = 0; i < MUPPI_BLOCK_SIZE; i++)
                    if (g_flash[(uint32_t)b * MUPPI_BLOCK_SIZE + i] != 0xFF) { M->B.partial[b] = 1; break; }
            }
            { WCHAR t[240], nm[24]; u8w(head.title, nm, 24);
              wsprintfW(t, TR(L"カートを読みました：メニューがありません（今は「%s」の 1 本）。「書き込みの計画」で、自作のメニュー（Muppi メニュー）を書けます。今の中身は消えますが、控えは残ります", L"Cartridge read: it has no menu (only \"%s\" right now). You can write a Muppi menu from \"Write plan\". The current contents will be erased, but the backup is kept"), nm);
              log_add(M->log, t); }
            main_control_match();
            SetWindowTextW(M->info, TR(L"種類　　G-MMC1（ニンテンドウパワー GB メモリカートリッジ）\r\nフラッシュ　1 MB（128 KB × 8 ブロック）　セーブ　128 KB\r\n中身　　メニューがありません（自作のメニューを書けます）", L"Type      G-MMC1 (Nintendo Power GB Memory cartridge)\r\nFlash     1 MB (128 KB × 8 blocks)    Save  128 KB\r\nContents  No menu (a Muppi menu can be written)"));
            main_refresh(); return;
        }
        g_noMenu = 0; M->B.noMenu = 0;
        log_add(M->log, rc == -1 ? TR(L"差しているカートは、GB メモリのメニューではありません", L"The cartridge isn't a GB Memory menu") : TR(L"カートのディレクトリがおかしいので、中身を出せません", L"The cartridge's directory looks wrong, so its contents can't be shown"));
        main_refresh(); return;
    }
    g_noMenu = 0; M->B.noMenu = 0;
    M->cart = p; g_realCart = 1; M->B.unknown = 0;
    WCHAR t[200]; wsprintfW(t, TR(L"カートを読みました：ゲーム %d 本", L"Cartridge read: %d games"), p.count); log_add(M->log, t);
    {   /* ムッピーの印（ディレクトリの記録に MUPPI と数字）があるゲームを数える。お店で書いたものと見分けるため */
        int nm = 0;
        for (int n = 1; n <= MUPPI_MAX_TITLES; n++) {
            const uint8_t *slot = g_flash + 0x1C000 + 0x200 * n;
            if (slot[0] == n && muppi_dir_has_mark(slot)) {
                nm++;
                for (int g = 0; g < p.count; g++) if (p.at[g] == slot[1]) p.muppi[g] = 1;   /* その欄のゲーム */
            }
        }
        M->cart = p;
        if (nm) { wsprintfW(t, TR(L"そのうちムッピーで書いたゲーム（印 " L"MUPPI" L"）：%d 本", L"Games written by Muppi (mark " L"MUPPI" L"): %d"), nm); log_add(M->log, t); }
    }
    {   /* ディレクトリにないブロックでも、FF でなければ「メニューに未登録」と出す（空きと言わない。計画でも使わない） */
        int nPartial = 0;
        for (int b = 0; b < MUPPI_BLOCKS; b++) {
            M->B.partial[b] = p.reserved[b]; nPartial += p.reserved[b];
            M->B.ptitle[b][0] = 0;
            if (!p.reserved[b]) continue;
            const uint8_t *h = g_flash + (uint32_t)b * MUPPI_BLOCK_SIZE + 0x134;   /* ヘッダーの名前（英数字だけ出す） */
            int k = 0; for (; k < 16 && h[k] >= 0x20 && h[k] < 0x7F; k++) M->B.ptitle[b][k] = (char)h[k];
            while (k > 0 && M->B.ptitle[b][k - 1] == ' ') k--;
            M->B.ptitle[b][k] = 0;
        }
        if (nPartial) { wsprintfW(t, TR(L"書いてあるのにメニューに未登録のブロックが %d 個あります（ディレクトリにないので、メニューには出ません）", L"%d blocks hold data that isn't in the menu (they aren't in the directory, so the menu doesn't show them)"), nPartial); log_add(M->log, t); }
    }
    main_control_match();
    if (p.menuKind == MUPPI_MENU_CUSTOM) log_add(M->log, TR(L"ブロック 0 は自作のメニュー（Muppi メニュー）です", L"Block 0 is a Muppi menu"));
    SetWindowTextW(M->info, g_ctrlMatch ? TR(L"種類　　G-MMC1（ニンテンドウパワー GB メモリカートリッジ）\r\nフラッシュ　1 MB（128 KB × 8 ブロック）　セーブ　128 KB\r\n中身　　差しているカートから読みました（控えと同じ）", L"Type      G-MMC1 (Nintendo Power GB Memory cartridge)\r\nFlash     1 MB (128 KB × 8 blocks)    Save  128 KB\r\nContents  Read from the cartridge (matches the backup)")
                                        : TR(L"種類　　G-MMC1（ニンテンドウパワー GB メモリカートリッジ）\r\nフラッシュ　1 MB（128 KB × 8 ブロック）　セーブ　128 KB\r\n中身　　差しているカートから読みました（控えとは照らし合わせられていません）", L"Type      G-MMC1 (Nintendo Power GB Memory cartridge)\r\nFlash     1 MB (128 KB × 8 blocks)    Save  128 KB\r\nContents  Read from the cartridge (not compared with a backup)"));
    main_refresh();
}

/* 地図（256 バイト）を読む。読めなければ、地図への登録も自作のメニューもできない
   （地図が読めることが、GB メモリカートリッジであることの確かめにもなる） */
static void main_read_map(void) {
    Main *M = &g_main;
    g_mapOk = 0;
    for (int b = 0; b < MUPPI_BLOCKS; b++) M->B.mapped[b] = 0;
    if (!MUPPI_WRITER_HAS(&g_wr, readBackup)) return;
    static char msg[512]; msg[0] = 0; uint32_t size = 0;
    if (g_wr.readBackup(g_wr.user, MUPPI_BK_MAP, g_map, sizeof g_map, &size, msg, sizeof msg) != 0 || size != 256) {
        log_add(M->log, g_noMenu ? TR(L"地図を読めませんでした（GB メモリカートリッジではないか、地図が読めないため、自作のメニューは書けません）", L"Couldn't read the map (this may not be a GB Memory cartridge, so a Muppi menu can't be written)") : TR(L"地図を読めませんでした（地図への登録はできません）", L"Couldn't read the map (games can't be added to the map)")); return;
    }
    g_mapOk = 1;
    if (g_noMenu) { log_add(M->log, TR(L"地図も読めました（GB メモリカートリッジです）", L"The map was read too (this is a GB Memory cartridge)")); return; }
    int n = 0;
    for (int i = 1; i <= 7; i++) {   /* 項目 i が指すブロックが、メニュー未登録なら「地図に登録済み」 */
        const uint8_t *e = g_map + i * 3;
        if (e[0] == 0xFF && e[1] == 0xFF && e[2] == 0xFF) continue;
        if (e[1] & 3) continue;
        int b = e[1] / 4;
        if (b >= 1 && b < MUPPI_BLOCKS && M->B.partial[b] && !M->B.mapped[b]) { M->B.mapped[b] = 1; n++; }
    }
    if (n) { WCHAR t[160]; wsprintfW(t, TR(L"地図には登録してあるのに、メニュー（ディレクトリ）に未登録のブロックが %d 個あります", L"%d blocks are in the map but not in the menu (directory)"), n); log_add(M->log, t); }
    InvalidateRect(M->blocks, 0, 0);
}

static uint8_t g_dirRec[512];   /* ディレクトリの欄（512 バイト）。登録・入れ替えで作って計画に入れる */
/* メニュー未登録のブロック b のゲームを登録する計画を作って本体に渡す（本体はもう書いてある）。
   地図の項目だけでなく、ディレクトリの欄（名前の絵つき）も一緒に作る：flags = HAS_MAP|HAS_DIR、
   dirSlot = mapIndex = 空いている番号。地図だけだとメニューに出ない（本体も両方を期待する） */
static void main_submit_w2(HWND hw, int b) {
    Main *M = &g_main;
    const WCHAR *why = 0;
    if (!g_realCart) why = TR(L"先に「更新」で、差しているカートを読んでください", L"First press Refresh to read the cartridge");
    else if (g_noMenu) why = TR(L"メニューがないカートです。「書き込みの計画」で自作のメニューを書いてください", L"This cartridge has no menu. Write a Muppi menu from \"Write plan\"");
    else if (!g_ctrlOk) why = TR(L"控え（本体の roms\\NP M-MENU  MENU.gbc）がないので、書けません", L"Can't write: there is no backup (roms\\NP M-MENU  MENU.gbc in the MusashiGB folder)");
    else if (!g_ctrlMatch) why = TR(L"差しているカートと控えが違います。控えを取り直してから登録してください", L"The cartridge doesn't match the backup. Take a new backup, then add the game");
    else if (!g_mapOk) why = TR(L"地図を読めていないので、登録できません", L"Can't add the game: the map hasn't been read");
    else if (b < 1 || b >= MUPPI_BLOCKS || !M->B.partial[b]) why = TR(L"このブロックは、メニュー未登録のブロックではありません", L"This block isn't one of the blocks missing from the menu");
    else if (M->B.mapped[b]) why = TR(L"このブロックのゲームは、もう地図に登録してあります", L"The game in this block is already in the map");
    if (why) { MessageBoxW(hw, why, TR(L"地図に登録できません — ムッピー", L"Can't add to the map — Muppi"), MB_OK | MB_ICONWARNING); return; }
    const uint8_t *h = g_flash + (uint32_t)b * MUPPI_BLOCK_SIZE + 0x100;
    uint8_t type = h[0x47], romCode = h[0x48], ramCode = h[0x49];
    uint32_t romSize = romCode <= 5 ? (0x8000u << romCode) : 0;
    /* セーブ：ヘッダーの種類と RAM の大きさから枠の数を出し、地図の項目が使っていない枠を割り当てる */
    uint8_t scode = 0; uint32_t units = 0, ramBlock = 0;
    {
        int sr = muppi_save_code(type, ramCode, &scode, &units);
        if (sr == MUPPI_WE_OK && units) sr = muppi_map_sram_alloc(g_map, units, &ramBlock);
        if (sr != MUPPI_WE_OK) {
            const WCHAR *m = sr == MUPPI_WE_RANGE ? TR(L"セーブの空きが足りません（128 KB = 8 KB × 16 の枠が、ほかのゲームでうまっています）", L"Not enough save space (all sixteen 8 KB save slots in the 128 KB are used by other games)")
                           : sr == MUPPI_WE_FORMAT ? TR(L"今の地図で、ゲームどうしのセーブの場所が重なっています。地図がおかしいので登録しません", L"In the current map, two games' save areas overlap. The map looks wrong, so nothing is added")
                           : TR(L"この種類のセーブは、まだ地図の項目を作れません（時計つき・振動つき・64 KB 以上のセーブ）", L"Muppi can't make a map entry for this save type yet (clock, rumble, or saves of 64 KB or more)");
            MessageBoxW(hw, m, TR(L"地図に登録できません — ムッピー", L"Can't add to the map — Muppi"), MB_OK | MB_ICONWARNING); return;
        }
    }
    /* 項目番号：地図の項目が FF で、ディレクトリの欄も空いている、いちばん小さい番号（メニューの番号と地図の番号をそろえる） */
    int idx = 0;
    for (int i = 1; i <= 7 && !idx; i++) {
        const uint8_t *e = g_map + i * 3;
        const uint8_t *slot = g_flash + 0x1C000 + 0x200 * i;
        if (e[0] == 0xFF && e[1] == 0xFF && e[2] == 0xFF && slot[0] != i) idx = i;
    }
    if (!idx) { MessageBoxW(hw, TR(L"地図とディレクトリの両方が空いている番号がありません", L"There is no number that is free in both the map and the directory"), TR(L"地図に登録できません — ムッピー", L"Can't add to the map — Muppi"), MB_OK | MB_ICONWARNING); return; }
    static char title[17]; int k = 0; for (; k < 16 && M->B.ptitle[b][k]; k++) title[k] = M->B.ptitle[b][k]; title[k] = 0;
    if (!title[0]) { title[0] = 'G'; title[1] = 'A'; title[2] = 'M'; title[3] = 'E'; title[4] = 0; k = 4; }
    MuppiWritePlan plan;
    int rc = romSize ? muppi_write_build_w2(type, romSize, ramCode, (uint32_t)b, ramBlock, (uint32_t)idx, title, &plan) : MUPPI_WE_FORMAT;
    if (rc != MUPPI_WE_OK) {
        const WCHAR *r[] = { L"", TR(L"ゲームのヘッダーの形が分かりません", L"The game's header isn't recognised"), TR(L"この種類のゲームは、まだ地図の項目を作れません（時計つき・振動つきなど）", L"Muppi can't make a map entry for this game type yet (clock, rumble and so on)"), TR(L"範囲の外です", L"Out of range"), TR(L"ブロックが合いません", L"The blocks don't match") };
        MessageBoxW(hw, rc < 5 ? r[rc] : TR(L"計画を作れませんでした", L"Couldn't make the plan"), TR(L"地図に登録できません — ムッピー", L"Can't add to the map — Muppi"), MB_OK | MB_ICONWARNING);
        return;
    }
    { WCHAR t[320], nm[20]; u8w(title, nm, 20);
      WCHAR sv[60];
      if (scode == 1) wsprintfW(sv, TR(L"MBC2 のセーブを %d 番の枠に", L"MBC2 save in slot %d"), (int)ramBlock);
      else if (units) wsprintfW(sv, TR(L"セーブ %d KB を %d 番の枠から", L"%d KB save from slot %d"), (int)(units * 8), (int)ramBlock);
      else wsprintfW(sv, TR(L"セーブなし", L"no save"));
      wsprintfW(t, TR(L"地図の項目 %d と名前一覧の欄 %d に「%s」（ブロック %d、%d ブロック、%s）を登録する計画を本体に渡します（項目 %02X %02X %02X）", L"Sending the plan to MusashiGB: map entry %d and title-list slot %d get \"%s\" (block %d, %d blocks, %s) (entry %02X %02X %02X)"),
                idx, idx, nm, b, (int)plan.blockCount, sv, plan.mapEntry[0], plan.mapEntry[1], plan.mapEntry[2]);
      log_add(M->log, t); }
    {   /* ディレクトリの欄も作る（入れ替えと同じ作り方：名前の絵＋日時＋MUPPI001 の印） */
        uint16_t u[MUPPI_TITLE_CHARS]; int un = 0; for (; un < MUPPI_TITLE_CHARS && title[un]; un++) u[un] = (uint8_t)title[un];
        uint8_t bm[MUPPI_TITLE_BYTES]; int used = 0; muppi_title_bitmap_marked(u, un, bm, &used);   /* 本家のメニューには（M）を付ける */
        SYSTEMTIME st2; GetLocalTime(&st2);
        if (muppi_dir_record((uint32_t)idx, plan.mapEntry, "DMG -    -  ", (const uint8_t *)title, (uint32_t)k, bm,
                             st2.wYear, st2.wMonth, st2.wDay, st2.wHour, st2.wMinute, st2.wSecond, g_dirRec) != 0) {
            MessageBoxW(hw, TR(L"名前一覧の欄を作れませんでした（大きさがはみ出しています）", L"Couldn't make the title-list slot (it's too big)"), TR(L"地図に登録できません — ムッピー", L"Can't add to the map — Muppi"), MB_OK | MB_ICONWARNING);
            return;
        }
        plan.flags = MUPPI_W_HAS_MAP | MUPPI_W_HAS_DIR;
        plan.dirSlot = (uint32_t)idx; plan.dirRecord = g_dirRec;
    }
    static char msg[1024]; msg[0] = 0;
    progress_show(0, 0, TR(L"メニューへの登録を本体に頼んでいます…", L"Asking MusashiGB to add the game to the menu…"));
    int st = g_wr.submit(g_wr.user, &plan, msg, sizeof msg);
    progress_show(st == 0 ? 1 : 0, 1, st == 0 ? TR(L"メニューへの登録が終わりました", L"The game has been added to the menu") : TR(L"メニューへの登録はできませんでした", L"Adding to the menu failed"));
    msg[sizeof msg - 1] = 0;
    { int n = 0; while (msg[n]) n++;   /* 文字の途中では切らない */
      int kk = n; while (kk > 0 && ((uint8_t)msg[kk - 1] & 0xC0) == 0x80) kk--;
      if (kk > 0) { uint8_t lead = (uint8_t)msg[kk - 1]; int need = lead >= 0xF0 ? 4 : lead >= 0xE0 ? 3 : lead >= 0xC0 ? 2 : 1; if (n - (kk - 1) < need) msg[kk - 1] = 0; } }
    static WCHAR t[1200], m[1100]; u8w(msg[0] ? msg : "", m, 1100);
    if (st == 0) wsprintfW(t, TR(L"地図とメニューへの登録が終わりました：%s", L"Added to the map and the menu: %s"), m[0] ? m : TR(L"（本体からの返事なし）", L"(no reply from MusashiGB)"));
    else wsprintfW(t, TR(L"本体からの返事：%s", L"MusashiGB says: %s"), m[0] ? m : TR(L"（理由なし）", L"(no reason given)"));
    log_add(M->log, t);
    MessageBoxW(hw, t, st == 0 ? TR(L"メニューへの登録の結果 — ムッピー", L"Add to menu result — Muppi") : TR(L"登録できませんでした — ムッピー", L"Couldn't add — Muppi"), MB_OK | (st == 0 ? MB_ICONINFORMATION : MB_ICONWARNING));
    if (st == 0) main_cart_changed();
}


/* 消す・入れ替える（2026-12-19 本体と合意した渡し方）。
   消す：flags = MUPPI_W_DELETE、dirSlot に欄の番号、data なし。
   入れ替える：flags = DELETE|HAS_MAP|HAS_DIR、data に ROM、dirRecord と mapEntry、mapIndex = dirSlot。
   控え・確認画面・まるごと消して書き直すのは本体の仕事。セーブは消えない。 */
static int main_slot_of(int g) {
    int blk = g_main.cart.at[g];
    for (int n = 1; n <= MUPPI_MAX_TITLES; n++) {
        const uint8_t *slot = g_flash + 0x1C000 + 0x200 * n;
        if (slot[0] == n && slot[1] == blk) return n;
    }
    return 0;
}
static const WCHAR *main_delete_why(int g, int *slot) {
    if (!g_wr.structSize) return TR(L"プレビューでは消せません（本体の書き込みの口がありません）", L"Can't delete in the preview (MusashiGB's write connection isn't available)");
    if (!g_realCart) return TR(L"先に「更新」で、差しているカートを読んでください", L"First press Refresh to read the cartridge");
    if (g_noMenu) return TR(L"メニューがないカートです。「書き込みの計画」で自作のメニューを書いてください", L"This cartridge has no menu. Write a Muppi menu from \"Write plan\"");
    if (!g_ctrlOk) return TR(L"控え（本体の roms\\NP M-MENU  MENU.gbc）がないので、消せません", L"Can't delete: there is no backup (roms\\NP M-MENU  MENU.gbc in the MusashiGB folder)");
    if (!g_ctrlMatch) return TR(L"差しているカートと控えが違います。控えを取り直してからにしてください", L"The cartridge doesn't match the backup. Take a new backup first");
    if (g < 0 || g >= g_main.cart.count) return TR(L"先にゲームのブロックを選んでください", L"Select a game's block first");
    *slot = main_slot_of(g);
    if (!*slot) return TR(L"このゲームの欄（ディレクトリ）が見つかりません", L"This game's slot (directory) wasn't found");
    return 0;
}
static void main_submit_result(HWND hw, MuppiWritePlan *plan, const WCHAR *doneTitle) {
    static char msg[1024]; msg[0] = 0;
    progress_show(0, 0, TR(L"本体に頼んでいます…（控え・確認画面・書き直しは本体がします）", L"Asking MusashiGB… (MusashiGB takes the backup, asks you to confirm, and rewrites)"));
    int st = g_wr.submit(g_wr.user, plan, msg, sizeof msg);
    progress_show(st == 0 ? 1 : 0, 1, st == 0 ? TR(L"終わりました", L"Finished") : TR(L"できませんでした", L"Failed"));
    msg[sizeof msg - 1] = 0;
    { int n = 0; while (msg[n]) n++;
      int kk = n; while (kk > 0 && ((uint8_t)msg[kk - 1] & 0xC0) == 0x80) kk--;
      if (kk > 0) { uint8_t lead = (uint8_t)msg[kk - 1]; int need = lead >= 0xF0 ? 4 : lead >= 0xE0 ? 3 : lead >= 0xC0 ? 2 : 1; if (n - (kk - 1) < need) msg[kk - 1] = 0; } }
    static WCHAR t[1200], m[1100]; u8w(msg[0] ? msg : "", m, 1100);
    wsprintfW(t, TR(L"本体からの返事：%s", L"MusashiGB says: %s"), m[0] ? m : TR(L"（理由なし）", L"(no reason given)"));
    log_add(g_main.log, t);
    MessageBoxW(hw, t, st == 0 ? doneTitle : TR(L"できませんでした — ムッピー", L"Failed — Muppi"), MB_OK | (st == 0 ? MB_ICONINFORMATION : MB_ICONWARNING));
    if (st == 0) main_cart_changed();
}
static void main_submit_delete(HWND hw, int g) {
    int slot = 0; const WCHAR *why = main_delete_why(g, &slot);
    if (why) { MessageBoxW(hw, why, TR(L"消せません — ムッピー", L"Can't delete — Muppi"), MB_OK | MB_ICONWARNING); return; }
    WCHAR nm[40], t[300]; u8w(g_main.cart.names[g], nm, 40);
    wsprintfW(t, TR(L"「%s」（欄 %d）を消す計画を本体に渡します。\r\n本体が控えを取り、確認画面を出してから、チップをまるごと消して書き直します（チビはいっぱい頑張るので数分かかります）。セーブは消えません。", L"Muppi will send MusashiGB a plan to delete \"%s\" (slot %d).\r\nMusashiGB takes a backup and asks you to confirm, then erases and rewrites the whole chip (Chibi works hard on this, so it takes a few minutes). Saves are kept."),
              nm, slot);
    if (MessageBoxW(hw, t, TR(L"ゲームを消す — ムッピー", L"Delete a game — Muppi"), MB_OKCANCEL | MB_ICONWARNING) != IDOK) return;
    MuppiWritePlan plan; memset(&plan, 0, sizeof plan);
    plan.version = MUPPI_WRITE_VERSION; plan.structSize = sizeof plan;
    plan.flags = MUPPI_W_DELETE; plan.dirSlot = (uint32_t)slot;
    plan.title = g_main.cart.names[g];
    main_submit_result(hw, &plan, TR(L"消す結果 — ムッピー", L"Delete result — Muppi"));
}
static void main_submit_replace(HWND hw, int g) {
    int slot = 0; const WCHAR *why = main_delete_why(g, &slot);
    if (!why && !g_mapOk) why = TR(L"地図を読めていないので、入れ替えられません", L"Can't replace: the map hasn't been read");
    if (why) { MessageBoxW(hw, why, TR(L"入れ替えられません — ムッピー", L"Can't replace — Muppi"), MB_OK | MB_ICONWARNING); return; }
    static WCHAR file[260];
    if (!pick_rom_file(hw, file)) return;
    HANDLE h = CreateFileW(file, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0);
    if (h == INVALID_HANDLE_VALUE) { MessageBoxW(hw, TR(L"ゲームのファイルを開けませんでした", L"Couldn't open the game file"), TR(L"入れ替えられません — ムッピー", L"Can't replace — Muppi"), MB_OK | MB_ICONWARNING); return; }
    int64_t size = 0; GetFileSizeEx(h, &size); uint32_t got = 0;
    if (size > 0 && size <= (int64_t)sizeof g_romBuf)
        while (got < (uint32_t)size) { DWORD n = 0; if (!ReadFile(h, g_romBuf + got, (DWORD)((uint32_t)size - got), &n, 0) || !n) break; got += n; }
    CloseHandle(h);
    if (got != (uint32_t)size || size < 0x150) { MessageBoxW(hw, TR(L"ゲームのファイルを読めませんでした", L"Couldn't read the game file"), TR(L"入れ替えられません — ムッピー", L"Can't replace — Muppi"), MB_OK | MB_ICONWARNING); return; }
    uint8_t type = g_romBuf[0x147], ramCode = g_romBuf[0x149];
    uint32_t blocks = (got + MUPPI_BLOCK_SIZE - 1) / MUPPI_BLOCK_SIZE;
    uint32_t romSize = blocks * MUPPI_BLOCK_SIZE;
    /* セーブの枠：今の地図から自分の項目を外して割り当てる */
    uint8_t scode = 0; uint32_t units = 0, ramBlock = 0;
    int sr = muppi_save_code(type, ramCode, &scode, &units);
    if (sr == MUPPI_WE_OK && units) {
        static uint8_t map2[128]; memcpy(map2, g_map, 128);
        map2[slot * 3] = map2[slot * 3 + 1] = map2[slot * 3 + 2] = 0xFF;
        sr = muppi_map_sram_alloc(map2, units, &ramBlock);
    }
    uint8_t entry[3];
    if (sr == MUPPI_WE_OK) sr = muppi_map_entry(type, romSize, ramCode, g_main.cart.at[g], ramBlock, entry);
    if (sr != MUPPI_WE_OK) {
        MessageBoxW(hw, sr == MUPPI_WE_RANGE ? TR(L"セーブの空きが足りません", L"Not enough save space") : TR(L"この種類のゲームは、まだ入れ替えられません（時計つき・振動つきなど）", L"Muppi can't replace with this game type yet (clock, rumble and so on)"),
                    TR(L"入れ替えられません — ムッピー", L"Can't replace — Muppi"), MB_OK | MB_ICONWARNING); return;
    }
    static char title[17]; int k = 0;
    for (; k < 16 && g_romBuf[0x134 + k] >= 0x20 && g_romBuf[0x134 + k] < 0x7F; k++) title[k] = (char)g_romBuf[0x134 + k];
    while (k > 0 && title[k - 1] == ' ') k--; title[k] = 0;
    if (!title[0]) { title[0] = 'G'; title[1] = 'A'; title[2] = 'M'; title[3] = 'E'; title[4] = 0; }
    uint16_t u[MUPPI_TITLE_CHARS]; int un = 0; for (; un < MUPPI_TITLE_CHARS && title[un]; un++) u[un] = (uint8_t)title[un];
    uint8_t bm[MUPPI_TITLE_BYTES]; int used = 0; muppi_title_bitmap_marked(u, un, bm, &used);   /* 本家のメニューには（M）を付ける */
    SYSTEMTIME st; GetLocalTime(&st);
    if (muppi_dir_record((uint32_t)slot, entry, "DMG -    -  ", (const uint8_t *)title, (uint32_t)k, bm,
                         st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond, g_dirRec) != 0) {
        MessageBoxW(hw, TR(L"名前一覧の欄を作れませんでした（大きさがはみ出しています）", L"Couldn't make the title-list slot (it's too big)"), TR(L"入れ替えられません — ムッピー", L"Can't replace — Muppi"), MB_OK | MB_ICONWARNING); return;
    }
    WCHAR nm[40], t[400]; u8w(g_main.cart.names[g], nm, 40);
    wsprintfW(t, TR(L"「%s」（欄 %d）を、新しいゲーム（%u ブロック）に入れ替える計画を本体に渡します。\r\n本体が控えを取り、確認画面を出してから、チップをまるごと消して書き直します（チビはいっぱい頑張るので数分かかります）。セーブは消えません。", L"Muppi will send MusashiGB a plan to replace \"%s\" (slot %d) with the new game (%u blocks).\r\nMusashiGB takes a backup and asks you to confirm, then erases and rewrites the whole chip (Chibi works hard on this, so it takes a few minutes). Saves are kept."),
              nm, slot, blocks);
    if (MessageBoxW(hw, t, TR(L"ゲームを入れ替える — ムッピー", L"Replace a game — Muppi"), MB_OKCANCEL | MB_ICONWARNING) != IDOK) return;
    MuppiWritePlan plan; memset(&plan, 0, sizeof plan);
    plan.version = MUPPI_WRITE_VERSION; plan.structSize = sizeof plan;
    plan.flags = MUPPI_W_DELETE | MUPPI_W_HAS_MAP | MUPPI_W_HAS_DIR;
    plan.flashStart = (uint32_t)g_main.cart.at[g] * MUPPI_BLOCK_SIZE;
    plan.flashLen = got; plan.data = g_romBuf;
    plan.firstBlock = g_main.cart.at[g]; plan.blockCount = blocks;
    plan.title = title; plan.mapIndex = (uint32_t)slot;
    plan.mapEntry[0] = entry[0]; plan.mapEntry[1] = entry[1]; plan.mapEntry[2] = entry[2];
    plan.dirSlot = (uint32_t)slot; plan.dirRecord = g_dirRec;
    main_submit_result(hw, &plan, TR(L"入れ替える結果 — ムッピー", L"Replace result — Muppi"));
}

/* メニュー未登録のブロック（書いてあるが名前一覧にない。選ぶと selected = 1000 + ブロック番号）。
   消す：flags = MUPPI_W_DELETE、dirSlot = 0、firstBlock・blockCount・title で指す（欄はない）。
   入れ替える：flags = DELETE|HAS_MAP|HAS_DIR、dirSlot = 0、mapIndex は地図・欄とも空いている番号で、
   dirRecord はその番号の欄の記録。どちらも控え・確認画面・まるごと書き直しは本体の仕事。セーブは消えない */
static const WCHAR *main_unreg_why(int b) {
    if (!g_wr.structSize) return TR(L"プレビューではできません（本体の書き込みの口がありません）", L"Not available in the preview (MusashiGB's write connection isn't available)");
    if (!g_realCart) return TR(L"先に「更新」で、差しているカートを読んでください", L"First press Refresh to read the cartridge");
    if (g_noMenu) return TR(L"メニューがないカートです。「書き込みの計画」で自作のメニューを書いてください", L"This cartridge has no menu. Write a Muppi menu from \"Write plan\"");
    if (!g_ctrlOk) return TR(L"控え（本体の roms\\NP M-MENU  MENU.gbc）がないので、できません", L"Not possible: there is no backup (roms\\NP M-MENU  MENU.gbc in the MusashiGB folder)");
    if (!g_ctrlMatch) return TR(L"差しているカートと控えが違います。控えを取り直してからにしてください", L"The cartridge doesn't match the backup. Take a new backup first");
    if (b < 1 || b >= MUPPI_BLOCKS || !g_main.B.partial[b]) return TR(L"先に、メニュー未登録のブロックを選んでください", L"Select a block that isn't in the menu first");
    return 0;
}
static void main_unreg_title(int b, char title[17]) {
    int k = 0; for (; k < 16 && g_main.B.ptitle[b][k]; k++) title[k] = g_main.B.ptitle[b][k]; title[k] = 0;
    if (!title[0]) { title[0] = 'G'; title[1] = 'A'; title[2] = 'M'; title[3] = 'E'; title[4] = 0; }
}
static void main_submit_delete_unreg(HWND hw, int b) {
    const WCHAR *why = main_unreg_why(b);
    if (why) { MessageBoxW(hw, why, TR(L"消せません — ムッピー", L"Can't delete — Muppi"), MB_OK | MB_ICONWARNING); return; }
    static char title[17]; main_unreg_title(b, title);
    uint8_t romCode = g_flash[(uint32_t)b * MUPPI_BLOCK_SIZE + 0x148];
    uint32_t blocks = romCode <= 5 ? ((0x8000u << romCode) + MUPPI_BLOCK_SIZE - 1) / MUPPI_BLOCK_SIZE : 1;
    if (blocks > (uint32_t)(MUPPI_BLOCKS - b)) blocks = (uint32_t)(MUPPI_BLOCKS - b);
    WCHAR nm[20], t[400]; u8w(title, nm, 20);
    wsprintfW(t, TR(L"「%s」（ブロック %d、%u ブロック）は、メニューに未登録です（メニューには出ていませんが、データは入っています）。\r\n"
                  L"このブロックを消す計画を本体に渡します。本体が控えを取り、確認画面を出してから、チップをまるごと消して書き直します（チビはいっぱい頑張るので数分かかります）。セーブは消えません。", L"\"%s\" (block %d, %u blocks) isn't in the menu (the menu doesn't show it, but the data is there).\r\n"
                  L"Muppi will send MusashiGB a plan to delete this block. MusashiGB takes a backup and asks you to confirm, then erases and rewrites the whole chip (Chibi works hard on this, so it takes a few minutes). Saves are kept."),
              nm, b, blocks);
    if (MessageBoxW(hw, t, TR(L"未登録のブロックを消す — ムッピー", L"Delete a block not in the menu — Muppi"), MB_OKCANCEL | MB_ICONWARNING) != IDOK) return;
    MuppiWritePlan plan; memset(&plan, 0, sizeof plan);
    plan.version = MUPPI_WRITE_VERSION; plan.structSize = sizeof plan;
    plan.flags = MUPPI_W_DELETE; plan.dirSlot = 0;
    plan.firstBlock = (uint32_t)b; plan.blockCount = blocks;
    plan.title = title;
    main_submit_result(hw, &plan, TR(L"消す結果 — ムッピー", L"Delete result — Muppi"));
}
static void main_submit_replace_unreg(HWND hw, int b) {
    const WCHAR *why = main_unreg_why(b);
    if (!why && !g_mapOk) why = TR(L"地図を読めていないので、入れ替えられません", L"Can't replace: the map hasn't been read");
    if (why) { MessageBoxW(hw, why, TR(L"入れ替えられません — ムッピー", L"Can't replace — Muppi"), MB_OK | MB_ICONWARNING); return; }
    /* 入れる番号：地図の項目が FF で、ディレクトリの欄も空いている、いちばん小さい番号 */
    int idx = 0;
    for (int i = 1; i <= 7 && !idx; i++) {
        const uint8_t *e = g_map + i * 3;
        const uint8_t *slot = g_flash + 0x1C000 + 0x200 * i;
        if (e[0] == 0xFF && e[1] == 0xFF && e[2] == 0xFF && slot[0] != i) idx = i;
    }
    if (!idx) { MessageBoxW(hw, TR(L"地図とディレクトリの両方が空いている番号がありません", L"There is no number that is free in both the map and the directory"), TR(L"入れ替えられません — ムッピー", L"Can't replace — Muppi"), MB_OK | MB_ICONWARNING); return; }
    static WCHAR file[260];
    if (!pick_rom_file(hw, file)) return;
    HANDLE h = CreateFileW(file, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0);
    if (h == INVALID_HANDLE_VALUE) { MessageBoxW(hw, TR(L"ゲームのファイルを開けませんでした", L"Couldn't open the game file"), TR(L"入れ替えられません — ムッピー", L"Can't replace — Muppi"), MB_OK | MB_ICONWARNING); return; }
    int64_t size = 0; GetFileSizeEx(h, &size); uint32_t got = 0;
    if (size > 0 && size <= (int64_t)sizeof g_romBuf)
        while (got < (uint32_t)size) { DWORD n = 0; if (!ReadFile(h, g_romBuf + got, (DWORD)((uint32_t)size - got), &n, 0) || !n) break; got += n; }
    CloseHandle(h);
    if (got != (uint32_t)size || size < 0x150) { MessageBoxW(hw, TR(L"ゲームのファイルを読めませんでした", L"Couldn't read the game file"), TR(L"入れ替えられません — ムッピー", L"Can't replace — Muppi"), MB_OK | MB_ICONWARNING); return; }
    uint8_t type = g_romBuf[0x147], ramCode = g_romBuf[0x149];
    uint32_t blocks = (got + MUPPI_BLOCK_SIZE - 1) / MUPPI_BLOCK_SIZE;
    if (b + (int)blocks > MUPPI_BLOCKS) { MessageBoxW(hw, TR(L"新しいゲームが、このブロックから先に入りきりません", L"The new game doesn't fit from this block onward"), TR(L"入れ替えられません — ムッピー", L"Can't replace — Muppi"), MB_OK | MB_ICONWARNING); return; }
    uint32_t romSize = blocks * MUPPI_BLOCK_SIZE;
    /* セーブの枠：このブロックを指す地図の項目（登録済みなら）が使っている枠は、空くものとして割り当てる */
    uint8_t scode = 0; uint32_t units = 0, ramBlock = 0;
    int sr = muppi_save_code(type, ramCode, &scode, &units);
    if (sr == MUPPI_WE_OK && units) {
        static uint8_t map2[128]; memcpy(map2, g_map, 128);
        for (int i = 1; i <= 7; i++) {
            uint8_t *e = map2 + i * 3;
            if (!(e[0] == 0xFF && e[1] == 0xFF && e[2] == 0xFF) && !(e[1] & 3) && e[1] / 4 == b)
                e[0] = e[1] = e[2] = 0xFF;
        }
        sr = muppi_map_sram_alloc(map2, units, &ramBlock);
    }
    uint8_t entry[3];
    if (sr == MUPPI_WE_OK) sr = muppi_map_entry(type, romSize, ramCode, (uint32_t)b, ramBlock, entry);
    if (sr != MUPPI_WE_OK) {
        MessageBoxW(hw, sr == MUPPI_WE_RANGE ? TR(L"セーブの空きが足りません", L"Not enough save space") : TR(L"この種類のゲームは、まだ入れ替えられません（時計つき・振動つきなど）", L"Muppi can't replace with this game type yet (clock, rumble and so on)"),
                    TR(L"入れ替えられません — ムッピー", L"Can't replace — Muppi"), MB_OK | MB_ICONWARNING); return;
    }
    static char title[17]; int k = 0;
    for (; k < 16 && g_romBuf[0x134 + k] >= 0x20 && g_romBuf[0x134 + k] < 0x7F; k++) title[k] = (char)g_romBuf[0x134 + k];
    while (k > 0 && title[k - 1] == ' ') k--; title[k] = 0;
    if (!title[0]) { title[0] = 'G'; title[1] = 'A'; title[2] = 'M'; title[3] = 'E'; title[4] = 0; k = 4; }
    uint16_t u[MUPPI_TITLE_CHARS]; int un = 0; for (; un < MUPPI_TITLE_CHARS && title[un]; un++) u[un] = (uint8_t)title[un];
    uint8_t bm[MUPPI_TITLE_BYTES]; int used = 0; muppi_title_bitmap_marked(u, un, bm, &used);   /* 本家のメニューには（M）を付ける */
    SYSTEMTIME st; GetLocalTime(&st);
    if (muppi_dir_record((uint32_t)idx, entry, "DMG -    -  ", (const uint8_t *)title, (uint32_t)k, bm,
                         st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond, g_dirRec) != 0) {
        MessageBoxW(hw, TR(L"名前一覧の欄を作れませんでした（大きさがはみ出しています）", L"Couldn't make the title-list slot (it's too big)"), TR(L"入れ替えられません — ムッピー", L"Can't replace — Muppi"), MB_OK | MB_ICONWARNING); return;
    }
    static char oldTitle[17]; main_unreg_title(b, oldTitle);
    WCHAR nm[20], t[440]; u8w(oldTitle, nm, 20);
    wsprintfW(t, TR(L"「%s」（ブロック %d）は、メニューに未登録です（メニューには出ていませんが、データは入っています）。\r\n"
                  L"このブロックを、新しいゲーム（%u ブロック、名前一覧の欄 %d に登録）に入れ替える計画を本体に渡します。\r\n"
                  L"本体が控えを取り、確認画面を出してから、チップをまるごと消して書き直します（チビはいっぱい頑張るので数分かかります）。セーブは消えません。", L"\"%s\" (block %d) isn't in the menu (the menu doesn't show it, but the data is there).\r\n"
                  L"Muppi will send MusashiGB a plan to replace this block with the new game (%u blocks, added as title-list slot %d).\r\n"
                  L"MusashiGB takes a backup and asks you to confirm, then erases and rewrites the whole chip (Chibi works hard on this, so it takes a few minutes). Saves are kept."),
              nm, b, blocks, idx);
    if (MessageBoxW(hw, t, TR(L"未登録のブロックを入れ替える — ムッピー", L"Replace a block not in the menu — Muppi"), MB_OKCANCEL | MB_ICONWARNING) != IDOK) return;
    MuppiWritePlan plan; memset(&plan, 0, sizeof plan);
    plan.version = MUPPI_WRITE_VERSION; plan.structSize = sizeof plan;
    plan.flags = MUPPI_W_DELETE | MUPPI_W_HAS_MAP | MUPPI_W_HAS_DIR;
    plan.flashStart = (uint32_t)b * MUPPI_BLOCK_SIZE;
    plan.flashLen = got; plan.data = g_romBuf;
    plan.firstBlock = (uint32_t)b; plan.blockCount = blocks;
    plan.title = title; plan.mapIndex = (uint32_t)idx;
    plan.mapEntry[0] = entry[0]; plan.mapEntry[1] = entry[1]; plan.mapEntry[2] = entry[2];
    plan.dirSlot = 0; plan.dirRecord = g_dirRec;   /* dirSlot = 0：消す相手は未登録ブロック（欄はない） */
    main_submit_result(hw, &plan, TR(L"入れ替える結果 — ムッピー", L"Replace result — Muppi"));
}
/* メインのボタン：選んでいるのが登録済みのゲームか、未登録ブロックかで分ける */
static void main_delete_selected(HWND hw) {
    int sel = g_main.B.selected;
    if (sel >= 1000) main_submit_delete_unreg(hw, sel - 1000); else main_submit_delete(hw, sel);
}
static void main_replace_selected(HWND hw) {
    int sel = g_main.B.selected;
    if (sel >= 1000) main_submit_replace_unreg(hw, sel - 1000); else main_submit_replace(hw, sel);
}

static void main_backup(void);
static void main_read_cart(void) {
    Main *M = &g_main;
    if (!g_wr.structSize) { log_add(M->log, TR(L"プレビュー：本体の書き込みの口がないので、カートは読めません", L"Preview: MusashiGB's write connection isn't available, so the cartridge can't be read")); return; }
    if (!MUPPI_WRITER_HAS(&g_wr, readCart)) { log_add(M->log, TR(L"この本体は、ムッピーからカートを読めません（本体が古い版です）", L"This MusashiGB can't read the cartridge for Muppi (it's an older version)")); return; }
    static char msg[1024]; msg[0] = 0;
    uint32_t size = 0;
    main_port_label();
    log_add(M->log, TR(L"カートを読んでいます（1 MB）…", L"Reading the cartridge (1 MB)…"));
    progress_show(0, 0, TR(L"カートを読んでいます…", L"Reading the cartridge…"));
    int st = g_wr.readCart(g_wr.user, g_flash, sizeof g_flash, &size, msg, sizeof msg);
    msg[sizeof msg - 1] = 0;
    g_realCart = 0; g_noMenu = 0; g_ctrlMatch = 0; M->B.unknown = 1; M->B.noMenu = 0;
    if (st != 0) { static WCHAR t[1200], m[1100]; u8w(msg, m, 1100); wsprintfW(t, TR(L"カートを読めませんでした：%s", L"Couldn't read the cartridge: %s"), m[0] ? m : TR(L"（理由なし）", L"(no reason given)")); log_add(M->log, t); progress_show(0, 1, TR(L"カートを読めませんでした", L"Couldn't read the cartridge")); main_refresh(); return; }
    main_show_cart(size);
    if (g_realCart) { progress_show(0, 0, TR(L"地図を読んでいます…", L"Reading the map…")); main_read_map(); }
    progress_show(1, 1, TR(L"カートを読みました", L"Cartridge read"));
    /* 控えがない・控えと違うときは、その場で控えを取るか聞く（書き込みは、控えと同じカートでないと始められないため。
       リコの提案、2026-12-19：テトリスを登録したあと「控えと違う」で止まり、何をすればよいか分かりにくかった） */
    if (g_realCart && !g_ctrlMatch && MUPPI_WRITER_HAS(&g_wr, readBackup)) {
        if (MessageBoxW(M->hw, g_ctrlOk
                ? TR(L"差しているカートと控えが違います（前の書き込みのあとなど）。\r\n\r\nこのまま書き込みや消すことをするには、今のカートの控えが要ります。今すぐ控えを取りますか？\r\n（ROM・セーブ・地図を読んで本体の roms に保存します。前の控えは日付つきの名前で残します。カートには何も書きません）", L"The cartridge doesn't match the backup (for example, after an earlier write).\r\n\r\nTo write or delete anything, you need a backup of the cartridge as it is now. Take a backup now?\r\n(Muppi reads the ROM, save and map and stores them in MusashiGB's roms folder. The old backup is kept under a dated name. Nothing is written to the cartridge)")
                : TR(L"このカートの控えがまだありません。\r\n\r\n書き込みや消すことをするには、控えが要ります。今すぐ控えを取りますか？\r\n（ROM・セーブ・地図を読んで本体の roms に保存します。カートには何も書きません）", L"There is no backup of this cartridge yet.\r\n\r\nTo write or delete anything, you need a backup. Take a backup now?\r\n(Muppi reads the ROM, save and map and stores them in MusashiGB's roms folder. Nothing is written to the cartridge)"),
                TR(L"控えを取りますか — ムッピー", L"Take a backup? — Muppi"), MB_YESNO | MB_ICONQUESTION) == IDYES)
            main_backup();
    }
}

/* 「全部を保存（バックアップ）」：本体に頼んで ROM・セーブ・地図を読み、roms の控えにする。
   1. 3 つとも読めたときだけ進む（1 つでも読めなければ、何も変えない）
   2. まず「控えの名前.new」に書く。書けなければ .new を消して、何も変えない
   3. 今の控えは、日付つきの名前（例 NP M-MENU  MENU_20261212-1652.gbc）に変えて残す。上書きはしない
   4. .new を控えの名前にする
   「めっちゃ超大事なやつ」など、roms の外には触らない */
static uint8_t g_bkSave[0x20000], g_bkMap[256];
static int write_file(const WCHAR *path, const uint8_t *d, uint32_t n) {
    HANDLE h = CreateFileW(path, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
    if (h == INVALID_HANDLE_VALUE) return 0;
    uint32_t done = 0;
    while (done < n) { DWORD w = 0; if (!WriteFile(h, d + done, n - done, &w, 0) || !w) break; done += w; }
    int ok = done == n && FlushFileBuffers(h);
    CloseHandle(h);
    return ok;
}
static void control_path(WCHAR *out, const WCHAR *suffix) {   /* <本体>\roms\NP M-MENU  MENU<suffix> */
    DWORD n = GetModuleFileNameW(0, out, 520);
    int k = (int)n; while (k > 0 && out[k - 1] != '\\' && out[k - 1] != '/') k--;
    const WCHAR *rest = L"roms\\NP M-MENU  MENU";
    for (int i = 0; rest[i]; i++) out[k++] = rest[i];
    for (int i = 0; suffix[i]; i++) out[k++] = suffix[i];
    out[k] = 0;
}
static void main_backup(void) {
    Main *M = &g_main;
    if (!g_wr.structSize) { log_add(M->log, TR(L"プレビュー：本体の書き込みの口がないので、控えは取れません", L"Preview: MusashiGB's write connection isn't available, so no backup can be taken")); return; }
    if (!MUPPI_WRITER_HAS(&g_wr, readBackup)) { log_add(M->log, TR(L"この本体は、ムッピーから控えを取れません（本体が古い版です）", L"This MusashiGB can't take a backup for Muppi (it's an older version)")); return; }
    const struct { uint32_t kind, size; const WCHAR *ext, *name; } K[3] = {
        { MUPPI_BK_ROM, MUPPI_BLOCKS * MUPPI_BLOCK_SIZE, L".gbc", TR(L"ROM（1 MB）", L"ROM (1 MB)") },
        { MUPPI_BK_SAVE, 0x20000, L".sav", TR(L"セーブ（128 KB）", L"save (128 KB)") },
        { MUPPI_BK_MAP, 256, L".map", TR(L"地図（256 バイト）", L"map (256 bytes)") },
    };
    uint8_t *buf[3] = { g_flash, g_bkSave, g_bkMap };
    static char msg[1024];
    static WCHAR t[1300], m[1100];
    for (int i = 0; i < 3; i++) {
        wsprintfW(t, TR(L"控えを取っています：%s…", L"Taking a backup: %s…"), K[i].name); log_add(M->log, t);
        progress_show((uint32_t)i, 3, t);
        uint32_t size = 0; msg[0] = 0;
        int st = g_wr.readBackup(g_wr.user, K[i].kind, buf[i], K[i].size, &size, msg, sizeof msg);
        msg[sizeof msg - 1] = 0;
        if (st != 0 || size != K[i].size) {
            u8w(msg, m, 1100);
            wsprintfW(t, TR(L"控えを取れませんでした（%s）：%s　控えは何も変えていません", L"Couldn't take the backup (%s): %s. The existing backup wasn't changed"), K[i].name, st != 0 ? (m[0] ? m : TR(L"（理由なし）", L"(no reason given)")) : TR(L"大きさが合いません", L"the size doesn't match"));
            log_add(M->log, t);
            progress_show(0, 1, TR(L"バックアップに失敗しました（控えは変えていません）", L"Backup failed (the existing backup wasn't changed)"));
            g_realCart = 0; g_ctrlMatch = 0; M->B.unknown = 1; main_refresh();
            return;
        }
    }
    progress_show(0, 0, TR(L"バックアップをファイルに保存しています…", L"Saving the backup to files…"));
    WCHAR path[600], tmp[620], dated[640];
    for (int i = 0; i < 3; i++) {          /* 2. まず .new に書く */
        control_path(path, K[i].ext); wsprintfW(tmp, L"%s.new", path);
        if (!write_file(tmp, buf[i], K[i].size)) {
            for (int j = 0; j <= i; j++) { control_path(path, K[j].ext); wsprintfW(tmp, L"%s.new", path); DeleteFileW(tmp); }
            wsprintfW(t, TR(L"控えのファイルを書けませんでした（%s、エラー %u）。控えは何も変えていません", L"Couldn't write the backup file (%s, error %u). The existing backup wasn't changed"), K[i].name, (unsigned)GetLastError());
            log_add(M->log, t); progress_show(0, 1, TR(L"バックアップに失敗しました（控えは変えていません）", L"Backup failed (the existing backup wasn't changed)")); return;
        }
    }
    SYSTEMTIME st; GetLocalTime(&st);
    int kept = 0;
    for (int i = 0; i < 3; i++) {          /* 3. 今の控えは日付つきで残す → 4. .new を控えに */
        control_path(path, K[i].ext); wsprintfW(tmp, L"%s.new", path);
        if (GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES) {
            WCHAR base[600]; control_path(base, L"");
            wsprintfW(dated, L"%s_%04u%02u%02u-%02u%02u%02u%s", base, st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond, K[i].ext);
            if (!MoveFileW(path, dated)) {
                wsprintfW(t, TR(L"今の控え（%s）の名前を変えられませんでした（エラー %u）。新しい控えは %s.new に残しています", L"Couldn't rename the current backup (%s, error %u). The new backup was left as %s.new"), K[i].name, (unsigned)GetLastError(), path);
                log_add(M->log, t); continue;
            }
            kept++;
        }
        if (!MoveFileW(tmp, path)) { wsprintfW(t, TR(L"新しい控え（%s）を置けませんでした（エラー %u）", L"Couldn't put the new backup in place (%s, error %u)"), K[i].name, (unsigned)GetLastError()); log_add(M->log, t); }
    }
    wsprintfW(t, TR(L"控えを取りました：ROM・セーブ・地図（roms\\NP M-MENU  MENU.*）。前の控え %d 個は、日付つきの名前で残しました", L"Backup taken: ROM, save and map (roms\\NP M-MENU  MENU.*). %d older backup files were kept under dated names"), kept);
    log_add(M->log, t);
    progress_show(1, 1, TR(L"バックアップが終わりました", L"Backup finished"));
    for (uint32_t i = 0; i < sizeof g_ctrl; i++) g_ctrl[i] = g_flash[i];
    g_ctrlOk = 1;
    main_show_cart(sizeof g_flash);   /* 読んだ中身を出し、新しい控えと照らし合わせる（同じになる） */
    wsprintfW(t, TR(L"控えを取りました。\r\n\r\nROM（1 MB）・セーブ（128 KB）・地図（256 バイト）を、本体の roms に保存しました。\r\n前の控え %d 個は、日付つきの名前で残しました。\r\n\r\n%s", L"Backup taken.\r\n\r\nThe ROM (1 MB), save (128 KB) and map (256 bytes) are stored in MusashiGB's roms folder.\r\n%d older backup files were kept under dated names.\r\n\r\n%s"), kept,
              g_ctrlMatch ? TR(L"差しているカートと控えは、1 バイトも違いません。", L"The cartridge and the backup match byte for byte.") : TR(L"★ 差しているカートと控えが合いません。もう一度「全部を保存」をしてください。", L"★ The cartridge and the backup don't match. Please use \"Save everything\" again."));
    MessageBoxW(M->hw, t, TR(L"控えを取りました — ムッピー", L"Backup taken — Muppi"), MB_OK | (g_ctrlMatch ? MB_ICONINFORMATION : MB_ICONWARNING));
}

static LRESULT CALLBACK main_proc(HWND hw, UINT m, WPARAM w, LPARAM l) {
    Main *M = &g_main;
    switch (m) {
    case WM_CREATE: {
        M->hw = hw;
        int x = 16, y = 14, W = 700;
        label(hw, TR(L"COM ポート:", L"COM port:"), x, y + 4, 90, 20);
        M->port = mk(hw, L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_TABSTOP | WS_VSCROLL, x + 96, y, 480, 200, ID_M_PORT);
        main_port_label();
        button(hw, TR(L"更新", L"Refresh"), x + 588, y - 1, 112, 28, ID_M_REFRESH);
        y += 40;
        mk(hw, L"BUTTON", TR(L"カート", L"Cartridge"), BS_GROUPBOX, x, y, W, 104, 0);
        M->info = label(hw, TR(L"種類　　G-MMC1（ニンテンドウパワー GB メモリカートリッジ）\r\nフラッシュ　MX29F008（8 Mbit = 1 MB、128 KB × 8 ブロック）\r\nセーブ　　HY628100B（1 Mbit = 128 KB）・電池 CR2025\r\n制御　　MX15002UCA　　※ プレビューの見本です", L"Type      G-MMC1 (Nintendo Power GB Memory cartridge)\r\nFlash     MX29F008 (8 Mbit = 1 MB, 128 KB × 8 blocks)\r\nSave      HY628100B (1 Mbit = 128 KB), CR2025 battery\r\nControl   MX15002UCA    * Sample for the preview"),
                        x + 12, y + 20, W - 24, 80);
        y += 114;
        HWND t = label(hw, TR(L"ブロック（1 ブロック = 128 KB、メニュー＋最大 7 タイトル）", L"Blocks (1 block = 128 KB; menu + up to 7 titles)"), x, y, 440, 20); SendMessageW(t, WM_SETFONT, (WPARAM)g_bold, 1);
        M->stats = mk(hw, L"STATIC", L"", SS_RIGHT, x + 440, y, W - 440, 20, 0); y += 24;
        M->blocks = blk_create(hw, &M->B, x, y, W); y += BLK_H * 2 + BLK_GAP + 6;
        HWND hint = label(hw, TR(L"ブロックをクリックで選び、右クリックで吸い出し・登録・消す・入れ替えるができます。", L"Click a block to select it. Right-click to dump, add to the menu, delete or replace."), x, y, W, 18);
        SendMessageW(hint, WM_SETFONT, (WPARAM)g_small, 1); y += 26;
        t = label(hw, TR(L"セーブの使い方（128 KB = 8 KB × 16）", L"Save space (128 KB = 8 KB × 16)"), x, y, W, 20); SendMessageW(t, WM_SETFONT, (WPARAM)g_bold, 1); y += 22;
        M->bar = CreateWindowExW(0, L"MuppiSaveBar", L"", WS_CHILD | WS_VISIBLE, x, y, W, 20, hw, 0, g_inst, 0);
        SetWindowLongPtrW(M->bar, GWLP_USERDATA, (LONG_PTR)&M->S); y += 34;
        button(hw, TR(L"全部を保存（バックアップ）", L"Save everything (backup)"), x, y, 210, 34, ID_M_BACKUP);
        button(hw, TR(L"書き込みの計画…", L"Write plan…"), x + 218, y, 160, 34, ID_M_PLAN);
        button(hw, TR(L"バックアップから戻す…", L"Restore from backup…"), x + 386, y, 190, 34, ID_M_RESTORE);
        button(hw, TR(L"閉じる", L"Close"), x + W - 110, y, 110, 34, ID_M_CLOSE);
        y += 42;
        button(hw, TR(L"選んだゲームを消す…", L"Delete the selected game…"), x, y, 210, 30, ID_M_DELETE);
        button(hw, TR(L"選んだゲームを入れ替える…", L"Replace the selected game…"), x + 218, y, 240, 30, ID_M_REPLACE);
        y += 38;
        M->progLabel = label(hw, TR(L"進捗：（待機中）", L"Progress: (idle)"), x, y, W, 18); y += 20;
        M->progBar = CreateWindowExW(0, L"msctls_progress32", L"", WS_CHILD | WS_VISIBLE, x, y, W, 16, hw, 0, g_inst, 0);
        if (M->progBar) { SendMessageW(M->progBar, PBM_SETRANGE32, 0, 1); SendMessageW(M->progBar, PBM_SETPOS, 0, 0); }
        y += 22;
        label(hw, TR(L"ログ:", L"Log:"), x, y, 100, 18); y += 20;
        M->log = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_MULTILINE | ES_AUTOVSCROLL | ES_READONLY | WS_VSCROLL,
                                 x, y, W, 72, hw, 0, g_inst, 0);
        SendMessageW(M->log, WM_SETFONT, (WPARAM)g_font, 1);
        if (g_wr.structSize) {
            log_add(M->log, TR(L"ムッピー " MUPPI_VERSION L"：本体の書き込みの口があります。W1（本体だけ、空きブロックだけ）を本体に頼めます", L"Muppi " MUPPI_VERSION L": connected to MusashiGB for writing. W1 (through MusashiGB, free blocks only) is available"));
            log_add(M->log, TR(L"「更新」を押すと、差しているカートを読みます。読むまで中身は出しません", L"Press Refresh to read the cartridge. Its contents aren't shown until it's read"));
            if (g_ctrlOk) log_add(M->log, TR(L"控え（roms\\NP M-MENU  MENU.gbc）があります。読んだカートと照らし合わせます", L"A backup (roms\\NP M-MENU  MENU.gbc) was found. The cartridge will be compared with it"));
            else { WCHAR t[900]; wsprintfW(t, TR(L"控えがありません（探した場所：%s　理由：%s）。控えがないと書けません", L"No backup found (looked in: %s, reason: %s). Writing needs a backup"), g_cartPath[0] ? g_cartPath : TR(L"（なし）", L"(none)"), g_cartWhy[0] ? g_cartWhy : TR(L"（不明）", L"(unknown)")); log_add(M->log, t); }
            SetWindowTextW(M->info, TR(L"種類　　G-MMC1（ニンテンドウパワー GB メモリカートリッジ）\r\n中身　　未確認（「更新」で差しているカートを読みます）", L"Type      G-MMC1 (Nintendo Power GB Memory cartridge)\r\nContents  Not read yet (press Refresh to read the cartridge)"));
        } else {
            log_add(M->log, TR(L"ムッピー " MUPPI_VERSION L"（プレビュー）：本体の書き込みの口がないので、画面だけを試せます。カートには何も書きません", L"Muppi " MUPPI_VERSION L" (preview): MusashiGB's write connection isn't available, so you can only try the screens. Nothing is written to the cartridge"));
            log_add(M->log, TR(L"見本のカート：G-MMC1、ゲーム 2 本（[ゲーム A] 256 KB、[ゲーム B] 128 KB）", L"Sample cartridge: G-MMC1 with 2 games ([Game A] 256 KB, [Game B] 128 KB)"));
        }
        main_refresh();
        return 0;
    }
    case WM_APP_PICK: {
        int g = (int)(intptr_t)w;
        if (g >= 1000) {   /* メニュー未登録のブロック：左クリックで選べる。右クリックで登録・消す・入れ替える */
            M->B.selected = g; InvalidateRect(M->blocks, 0, 0);
            if (l && !g_noMenu) {
                int b = g - 1000;
                HMENU pm = CreatePopupMenu();
                AppendMenuW(pm, (g_wr.structSize && !M->B.mapped[b]) ? MF_STRING : MF_GRAYED, ID_M_MAPW, M->B.mapped[b] ? TR(L"地図にはもう登録してあります", L"Already in the map") : TR(L"地図に登録…", L"Add to the map…"));
                AppendMenuW(pm, MF_SEPARATOR, 0, 0);
                AppendMenuW(pm, g_wr.structSize ? MF_STRING : MF_GRAYED, ID_M_DELETE, TR(L"このブロックを消す…", L"Delete this block…"));
                AppendMenuW(pm, g_wr.structSize ? MF_STRING : MF_GRAYED, ID_M_REPLACE, TR(L"このブロックを入れ替える…", L"Replace this block…"));
                POINT pt; GetCursorPos(&pt);
                int cmd = TrackPopupMenu(pm, TPM_RETURNCMD | TPM_RIGHTBUTTON, pt.x, pt.y, 0, hw, 0);
                DestroyMenu(pm);
                if (cmd == ID_M_MAPW) main_submit_w2(hw, b);
                else if (cmd == ID_M_DELETE) main_submit_delete_unreg(hw, b);
                else if (cmd == ID_M_REPLACE) main_submit_replace_unreg(hw, b);
            }
            return 0;
        }
        M->B.selected = g; InvalidateRect(M->blocks, 0, 0);
        if (l && g >= 0) {
            HMENU pm = CreatePopupMenu();
            AppendMenuW(pm, MF_STRING, ID_M_DUMPGAME, TR(L"このゲームを吸い出す", L"Dump this game"));
            AppendMenuW(pm, M->cart.games[g].ramSize ? MF_STRING : MF_GRAYED, ID_M_DUMPSAVE, TR(L"このゲームのセーブを吸い出す", L"Dump this game's save"));
            AppendMenuW(pm, MF_SEPARATOR, 0, 0);
            AppendMenuW(pm, g_wr.structSize ? MF_STRING : MF_GRAYED, ID_M_DELETE, TR(L"このゲームを消す…", L"Delete this game…"));
            AppendMenuW(pm, g_wr.structSize ? MF_STRING : MF_GRAYED, ID_M_REPLACE, TR(L"このゲームを入れ替える…", L"Replace this game…"));
            POINT pt; GetCursorPos(&pt);
            int cmd = TrackPopupMenu(pm, TPM_RETURNCMD | TPM_RIGHTBUTTON, pt.x, pt.y, 0, hw, 0);
            DestroyMenu(pm);
            if (cmd == ID_M_DELETE) main_submit_delete(hw, g);
            else if (cmd == ID_M_REPLACE) main_submit_replace(hw, g);
            else if (cmd) {
                WCHAR t[240], nm[40]; u8w(M->cart.names[g], nm, 40);
                wsprintfW(t, TR(L"プレビュー：「%s」の%sを吸い出すところです（まだ吸い出し機とは話しません）", L"Preview: this would dump \"%s\" (%s). Not talking to the dumper yet"), nm, cmd == ID_M_DUMPGAME ? TR(L" ROM ", L"ROM") : TR(L"セーブ", L"save"));
                log_add(M->log, t);
            }
        }
        return 0;
    }
    case WM_COMMAND:
        switch (LOWORD(w)) {
        case ID_M_REFRESH: main_read_cart(); break;
        case ID_M_BACKUP:
            if (!g_wr.structSize) { log_add(M->log, TR(L"プレビュー：ROM 1 MB・セーブ 128 KB・メニューの情報を保存するところです", L"Preview: this would save the 1 MB ROM, the 128 KB save and the menu data")); break; }
            if (MessageBoxW(hw, TR(L"差しているカートの ROM（1 MB）・セーブ（128 KB）・地図（256 バイト）を読んで、本体の roms に控えとして保存します。\r\n\r\n今ある控えは上書きせず、日付つきの名前に変えて残します。カートには何も書きません。", L"Muppi reads the cartridge's ROM (1 MB), save (128 KB) and map (256 bytes) and stores them as a backup in MusashiGB's roms folder.\r\n\r\nAn existing backup isn't overwritten; it's kept under a dated name. Nothing is written to the cartridge."),
                            TR(L"控えを取る — ムッピー", L"Take a backup — Muppi"), MB_OKCANCEL) == IDOK) main_backup();
            break;
        case ID_M_RESTORE: log_add(M->log, TR(L"プレビュー：保存したファイルを選んで、カートを元に戻すところです", L"Preview: this is where you'd choose saved files to restore the cartridge")); break;
        case ID_M_PLAN:
            if (g_wr.structSize && !g_realCart) { log_add(M->log, TR(L"先に「更新」で、差しているカートを読んでください（読むまで計画は作れません）", L"First press Refresh to read the cartridge (a plan can't be made until it's read)")); break; }
            planner_open(hw, &M->cart, &M->B); break;
        case ID_M_DELETE: main_delete_selected(hw); break;
        case ID_M_REPLACE: main_replace_selected(hw); break;
        case ID_M_CLOSE: DestroyWindow(hw); break;
        }
        return 0;
    case WM_CTLCOLORSTATIC: return color_static(w, l, M->log);
    case WM_CLOSE: DestroyWindow(hw); return 0;
    case WM_DESTROY: M->progBar = 0; M->progLabel = 0; PostQuitMessage(0); return 0;   /* 閉じたあと本体が muppi_progress を呼んでも、古い窓を触らない */
    }
    return DefWindowProcW(hw, m, w, l);
}

/* ------------------------------------------------------------------ 入口 */

static int g_registered;
static void setup(void) {
    if (g_registered) return;
    {   /* 進捗バー（msctls_progress32）のために comctl32 を読み込む（本体が読んでいなくても出るように） */
        HINSTANCE cc = LoadLibraryW(L"comctl32.dll");
        if (cc) {
            typedef struct { DWORD dwSize, dwICC; } INITCOMMONCONTROLSEX;
            BOOL (WINAPI *init)(const INITCOMMONCONTROLSEX *) =
                (BOOL (WINAPI *)(const INITCOMMONCONTROLSEX *))GetProcAddress(cc, "InitCommonControlsEx");
            if (init) { INITCOMMONCONTROLSEX ic = { sizeof ic, 0x20 /* ICC_PROGRESS_CLASS */ }; init(&ic); }
        }
    }
    g_faceBrush = CreateSolidBrush(C_FACE);
    g_whiteBrush = CreateSolidBrush(C_PANEL);
    g_font = CreateFontW(-15, 0, 0, 0, 400, 0, 0, 0, 1, 0, 0, 5, 0, L"Yu Gothic UI");
    g_bold = CreateFontW(-15, 0, 0, 0, 700, 0, 0, 0, 1, 0, 0, 5, 0, L"Yu Gothic UI");
    g_small = CreateFontW(-13, 0, 0, 0, 400, 0, 0, 0, 1, 0, 0, 5, 0, L"Yu Gothic UI");
    static const struct { const WCHAR *name; WNDPROC proc; } cls[] = {
        { L"MuppiMain", main_proc }, { L"MuppiPlanner", planner_proc }, { L"MuppiWriter", writer_proc },
        { L"MuppiBlocks", blk_proc }, { L"MuppiSaveBar", bar_proc }, { L"MuppiBar2", bar2_proc },
        { L"MuppiTitle", title_proc },
    };
    for (unsigned i = 0; i < sizeof cls / sizeof cls[0]; i++) {
        WNDCLASSEXW wc; memset(&wc, 0, sizeof wc);
        wc.cbSize = sizeof wc; wc.lpfnWndProc = cls[i].proc; wc.hInstance = g_inst;
        wc.hCursor = LoadCursorW(0, IDC_ARROW); wc.hbrBackground = g_faceBrush; wc.lpszClassName = cls[i].name;
        RegisterClassExW(&wc);
    }
    g_registered = 1;
}

static void teardown(void) {   /* FreeLibrary のあとに古い窓の種類が残らないように、全部片づける */
    static const WCHAR *names[] = { L"MuppiMain", L"MuppiPlanner", L"MuppiWriter", L"MuppiBlocks", L"MuppiSaveBar", L"MuppiBar2", L"MuppiTitle" };
    for (unsigned i = 0; i < sizeof names / sizeof names[0]; i++) UnregisterClassW(names[i], g_inst);
    DeleteObject(g_font); DeleteObject(g_bold); DeleteObject(g_small); DeleteObject(g_faceBrush); DeleteObject(g_whiteBrush);
    g_registered = 0;
}

/* 本体（MuppiPreview(本体の窓)）と rundll32（MuppiPreview(窓, inst, 文字, show)）の両方から呼ばれる。
   x64 では余分な引数は見ないだけ。ムッピーの窓を閉じるまで戻らない。本体の窓は止めない（サイドバーからドロップできるように） */
__declspec(dllexport) void CALLBACK MuppiPreview(HWND parent, HINSTANCE inst, char *cmd, int show);
__declspec(dllexport) void CALLBACK MuppiPreview(HWND parent, HINSTANCE inst, char *cmd, int show) {
    (void)inst; (void)cmd; (void)show;
    if (g_main.hw) return;   /* もう開いている */
    /* 画面の言葉は本体の言語の設定に合わせる（muppi_set_write_callback で受け取ったもの。なければ日本語） */
    muppi_en = MUPPI_WRITER_HAS_FIELD(&g_wr, language) && g_wr.language == 1;
    setup();
    g_host = parent;
    memset(&g_main, 0, sizeof g_main);
    memset(&g_plan, 0, sizeof g_plan);
    g_realCart = 0; g_noMenu = 0; g_ctrlMatch = 0;
    g_ctrlOk = load_control();
    if (!g_wr.structSize) sample_cart(&g_main.cart);   /* プレビュー（本体の口なし）だけ見本を出す */
    else g_main.B.unknown = 1;                          /* 本体の口があるとき：「更新」で実カートを読むまで中身を出さない */
    g_main.B.plan = &g_main.cart; g_main.B.selected = -1; g_main.B.newFrom = -1;
    g_main.S.plan = &g_main.cart;
    HWND w = top_window(L"MuppiMain", g_wr.structSize ? TR(L"ムッピー（プラグイン） — MusashiGB  [" MUPPI_VERSION L"]", L"Muppi (plugin) — MusashiGB  [" MUPPI_VERSION L"]")
                                                      : TR(L"ムッピー（プラグイン） — MusashiGB  [プレビュー " MUPPI_VERSION L"]", L"Muppi (plugin) — MusashiGB  [preview " MUPPI_VERSION L"]"), 732, 690, parent, 0);
    g_main.B.notify = w;
    ShowWindow(w, SW_SHOW); SetForegroundWindow(w); UpdateWindow(w);
    MSG msg;
    while (GetMessageW(&msg, 0, 0, 0) > 0) {
        HWND dlg = g_writer.hw ? g_writer.hw : g_plan.hw ? g_plan.hw : g_main.hw;
        if (dlg && IsDialogMessageW(dlg, &msg)) continue;
        TranslateMessage(&msg); DispatchMessageW(&msg);
    }
    g_main.hw = 0; g_host = 0;
    teardown();
}

/* 本体のサイドバーから ROM を放したとき。path は UTF-16 の絶対パス。
   1 = 計画に入った、0 = 受け付けない（容量オーバー・すでに計画済み・7 本いっぱい・GB の ROM ではない・書けない種類）、
   -1 = ムッピーの窓が開いていない。計画の画面が閉じていれば開く。断った理由は計画の画面に出す。 */
__declspec(dllexport) int muppi_add_rom(const WCHAR *path);
__declspec(dllexport) int muppi_add_rom(const WCHAR *path) {
    if (!g_main.hw) return -1;
    if (!path || !path[0]) return 0;
    if (g_writer.hw) return 0;               /* 書き込み中は受け付けない */
    if (g_wr.structSize && !g_realCart) return 0;    /* まだカートを読んでいない */
    if (!g_plan.hw) planner_open(g_main.hw, &g_main.cart, &g_main.B);
    MuppiRom r; const WCHAR *why = 0;
    int ok = read_rom_path(path, &r, &why) && plan_try_add(&r, path, &why);
    if (!ok) {
        WCHAR name[64]; int n = 0, k = 0;
        for (int i = 0; path[i]; i++) if (path[i] == '\\' || path[i] == '/') k = i + 1;
        for (; path[k] && n < 63; k++) name[n++] = path[k];
        name[n] = 0;
        wsprintfW(g_plan.notice, TR(L"追加できません：%s（%s）", L"Can't add: %s (%s)"), why, name);
    }
    plan_refresh();
    return ok;
}

/* 本体の書き込みの口を登録する（MuppiPreview の前に呼ぶ）。NULL で外す。1 = 受け付けた、0 = 形が古い・おかしい */
__declspec(dllexport) int muppi_set_write_callback(const MuppiWriter *w);
__declspec(dllexport) int muppi_set_write_callback(const MuppiWriter *w) {
    memset(&g_wr, 0, sizeof g_wr);
    if (!w) return 1;
    uint32_t need = (uint32_t)(offsetof(MuppiWriter, submit) + sizeof(w->submit));
    if (w->structSize < need || !w->submit) return 0;
    uint32_t n = w->structSize < sizeof g_wr ? w->structSize : (uint32_t)sizeof g_wr;
    memcpy(&g_wr, w, n); g_wr.structSize = n;      /* 後ろに足した欄は、本体が持っていれば使う（MUPPI_WRITER_HAS） */
    return 1;
}

/* 版を知らせる（UTF-8） */
__declspec(dllexport) const char *muppi_version(void);
__declspec(dllexport) const char *muppi_version(void) { return MUPPI_VERSION_A; }
