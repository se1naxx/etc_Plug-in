/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
 * etc_Plug-in: MusashiGB の公式プラグイン集 / official plugins for MusashiGB */
/* windows.h を使わずに、ロージーに要る宣言だけを書く（書き方はホタルと同じ）。 */
#ifndef ROSIE_WIN32_H
#define ROSIE_WIN32_H
#include <stdint.h>
#include <stddef.h>
#define WINAPI __stdcall
typedef void *HANDLE, *HWND, *HINSTANCE, *HDC, *HBRUSH, *HFONT, *HGDIOBJ, *HMENU, *HCURSOR, *HICON, *HBITMAP;
typedef uint32_t DWORD, UINT, COLORREF;
typedef int BOOL;
typedef uint16_t WCHAR;
typedef uintptr_t WPARAM;
typedef intptr_t LPARAM, LRESULT;
typedef LRESULT (WINAPI *WNDPROC)(HWND, UINT, WPARAM, LPARAM);
typedef struct { int32_t left, top, right, bottom; } RECT;
typedef struct { int32_t x, y; } POINT;
typedef struct {
    UINT cbSize, style; WNDPROC lpfnWndProc; int cbClsExtra, cbWndExtra; HINSTANCE hInstance;
    HICON hIcon; HCURSOR hCursor; HBRUSH hbrBackground; const WCHAR *lpszMenuName, *lpszClassName; HICON hIconSm;
} WNDCLASSEXW;
typedef struct { HWND hwnd; UINT message; WPARAM wParam; LPARAM lParam; DWORD time; POINT pt; DWORD lPrivate; } MSG;
typedef struct { HDC hdc; BOOL fErase; RECT rcPaint; BOOL fRestore, fIncUpdate; uint8_t rgbReserved[32]; } PAINTSTRUCT;
typedef struct {
    DWORD biSize; int32_t biWidth, biHeight; uint16_t biPlanes, biBitCount; DWORD biCompression, biSizeImage;
    int32_t biXPelsPerMeter, biYPelsPerMeter; DWORD biClrUsed, biClrImportant; uint32_t colors[64];
} BITMAPINFO64;
_Static_assert(sizeof(WNDCLASSEXW) == 80, "WNDCLASSEXW");
_Static_assert(sizeof(MSG) == 48, "MSG");
_Static_assert(sizeof(PAINTSTRUCT) == 72, "PAINTSTRUCT");
_Static_assert(sizeof(BITMAPINFO64) == 40 + 256, "BITMAPINFO");
#define IMP __declspec(dllimport)
IMP uint16_t WINAPI RegisterClassExW(const WNDCLASSEXW *);
IMP BOOL WINAPI UnregisterClassW(const WCHAR *, HINSTANCE);
IMP HWND WINAPI CreateWindowExW(DWORD, const WCHAR *, const WCHAR *, DWORD, int, int, int, int, HWND, HMENU, HINSTANCE, void *);
IMP LRESULT WINAPI DefWindowProcW(HWND, UINT, WPARAM, LPARAM);
IMP BOOL WINAPI DestroyWindow(HWND);
IMP BOOL WINAPI ShowWindow(HWND, int);
IMP BOOL WINAPI GetMessageW(MSG *, HWND, UINT, UINT);
IMP LRESULT WINAPI DispatchMessageW(const MSG *);
IMP void WINAPI PostQuitMessage(int);
IMP BOOL WINAPI PostMessageW(HWND, UINT, WPARAM, LPARAM);
IMP BOOL WINAPI InvalidateRect(HWND, const RECT *, BOOL);
IMP BOOL WINAPI AdjustWindowRectEx(RECT *, DWORD, BOOL, DWORD);
IMP BOOL WINAPI GetWindowRect(HWND, RECT *);
IMP BOOL WINAPI SetWindowPos(HWND, HWND, int, int, int, int, UINT);
IMP BOOL WINAPI SystemParametersInfoW(UINT, UINT, void *, UINT);
IMP BOOL WINAPI SetLayeredWindowAttributes(HWND, COLORREF, uint8_t, DWORD);
IMP HCURSOR WINAPI LoadCursorW(HINSTANCE, const WCHAR *);
IMP int WINAPI MessageBoxW(HWND, const WCHAR *, const WCHAR *, UINT);
IMP HDC WINAPI BeginPaint(HWND, PAINTSTRUCT *);
IMP BOOL WINAPI EndPaint(HWND, const PAINTSTRUCT *);
IMP HDC WINAPI GetDC(HWND);
IMP int WINAPI ReleaseDC(HWND, HDC);
IMP int WINAPI FillRect(HDC, const RECT *, HBRUSH);
IMP int WINAPI DrawTextW(HDC, const WCHAR *, int, RECT *, UINT);
IMP uintptr_t WINAPI SetTimer(HWND, uintptr_t, UINT, void *);
IMP BOOL WINAPI KillTimer(HWND, uintptr_t);
IMP HWND WINAPI SetCapture(HWND);
IMP BOOL WINAPI ReleaseCapture(void);
IMP int __cdecl wsprintfW(WCHAR *, const WCHAR *, ...);
/* gdi32 */
IMP int WINAPI GetDeviceCaps(HDC, int);
IMP HBRUSH WINAPI CreateSolidBrush(COLORREF);
IMP HGDIOBJ WINAPI GetStockObject(int);
IMP HFONT WINAPI CreateFontW(int, int, int, int, int, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, const WCHAR *);
IMP HGDIOBJ WINAPI SelectObject(HDC, HGDIOBJ);
IMP BOOL WINAPI DeleteObject(HGDIOBJ);
IMP int WINAPI SetBkMode(HDC, int);
IMP COLORREF WINAPI SetTextColor(HDC, COLORREF);
IMP HDC WINAPI CreateCompatibleDC(HDC);
IMP HBITMAP WINAPI CreateCompatibleBitmap(HDC, int, int);
IMP BOOL WINAPI DeleteDC(HDC);
IMP BOOL WINAPI BitBlt(HDC, int, int, int, int, HDC, int, int, DWORD);
IMP int WINAPI StretchDIBits(HDC, int, int, int, int, int, int, int, int, const void *, const void *, UINT, DWORD);
IMP int WINAPI SetStretchBltMode(HDC, int);
IMP BOOL WINAPI SetBrushOrgEx(HDC, int, int, POINT *);
IMP BOOL WINAPI RoundRect(HDC, int, int, int, int, int, int);
/* kernel32 */
IMP uint64_t WINAPI GetTickCount64(void);
IMP DWORD WINAPI GetModuleFileNameW(HINSTANCE, WCHAR *, DWORD);
IMP UINT WINAPI GetPrivateProfileIntW(const WCHAR *, const WCHAR *, int, const WCHAR *);
IMP BOOL WINAPI WritePrivateProfileStringW(const WCHAR *, const WCHAR *, const WCHAR *, const WCHAR *);
#endif
