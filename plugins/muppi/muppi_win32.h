/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
 * etc_Plug-in: MusashiGB の公式プラグイン集 / official plugins for MusashiGB */
/* muppi_win32.h — windows.h を使わずに、ムッピーの画面に要る Windows の宣言だけを書く（libc なしでビルドするため）。
 * 構造体の形は Windows の x64 の決まりどおり（大きさを _Static_assert で確かめる）。 */
#ifndef MUPPI_WIN32_H
#define MUPPI_WIN32_H
#include <stdint.h>
#include <stddef.h>

#define WINAPI __stdcall
#define CALLBACK __stdcall
typedef void *HANDLE, *HWND, *HINSTANCE, *HDC, *HBRUSH, *HFONT, *HGDIOBJ, *HPEN, *HMENU, *HCURSOR, *HICON;
typedef uint32_t DWORD, UINT;
typedef int BOOL;
typedef uint16_t WORD, WCHAR;
typedef uint8_t BYTE;
typedef uintptr_t WPARAM;
typedef intptr_t LPARAM, LRESULT, LONG_PTR;
typedef uint32_t COLORREF;
typedef LRESULT (CALLBACK *WNDPROC)(HWND, UINT, WPARAM, LPARAM);
typedef void (CALLBACK *TIMERPROC)(HWND, UINT, uintptr_t, DWORD);

typedef struct { int32_t left, top, right, bottom; } RECT;
typedef struct { int32_t x, y; } POINT;
typedef struct {
    UINT cbSize, style; WNDPROC lpfnWndProc; int cbClsExtra, cbWndExtra; HINSTANCE hInstance;
    HICON hIcon; HCURSOR hCursor; HBRUSH hbrBackground; const WCHAR *lpszMenuName, *lpszClassName; HICON hIconSm;
} WNDCLASSEXW;
typedef struct { HWND hwnd; UINT message; WPARAM wParam; LPARAM lParam; DWORD time; POINT pt; DWORD lPrivate; } MSG;
typedef struct { HDC hdc; BOOL fErase; RECT rcPaint; BOOL fRestore, fIncUpdate; BYTE rgbReserved[32]; } PAINTSTRUCT;
typedef struct {
    DWORD lStructSize; HWND hwndOwner; HINSTANCE hInstance; const WCHAR *lpstrFilter; WCHAR *lpstrCustomFilter;
    DWORD nMaxCustFilter, nFilterIndex; WCHAR *lpstrFile; DWORD nMaxFile; WCHAR *lpstrFileTitle; DWORD nMaxFileTitle;
    const WCHAR *lpstrInitialDir, *lpstrTitle; DWORD Flags; WORD nFileOffset, nFileExtension; const WCHAR *lpstrDefExt;
    LPARAM lCustData; void *lpfnHook; const WCHAR *lpTemplateName; void *pvReserved; DWORD dwReserved, FlagsEx;
} OPENFILENAMEW;
_Static_assert(sizeof(WNDCLASSEXW) == 80, "WNDCLASSEXW");
_Static_assert(sizeof(MSG) == 48, "MSG");
_Static_assert(sizeof(PAINTSTRUCT) == 72, "PAINTSTRUCT");
_Static_assert(sizeof(OPENFILENAMEW) == 152, "OPENFILENAMEW");

/* user32 */
__declspec(dllimport) uint16_t WINAPI RegisterClassExW(const WNDCLASSEXW *);
__declspec(dllimport) BOOL WINAPI UnregisterClassW(const WCHAR *, HINSTANCE);
__declspec(dllimport) HWND WINAPI CreateWindowExW(DWORD, const WCHAR *, const WCHAR *, DWORD, int, int, int, int, HWND, HMENU, HINSTANCE, void *);
__declspec(dllimport) LRESULT WINAPI DefWindowProcW(HWND, UINT, WPARAM, LPARAM);
__declspec(dllimport) BOOL WINAPI DestroyWindow(HWND);
__declspec(dllimport) BOOL WINAPI ShowWindow(HWND, int);
__declspec(dllimport) BOOL WINAPI SetForegroundWindow(HWND);
__declspec(dllimport) BOOL WINAPI SetWindowPos(HWND, HWND, int, int, int, int, UINT);
#define HWND_TOPMOST ((HWND)(LONG_PTR)-1)
#define HWND_NOTOPMOST ((HWND)(LONG_PTR)-2)
#define SWP_NOSIZE 0x0001
#define SWP_NOMOVE 0x0002
#define SWP_NOACTIVATE 0x0010
__declspec(dllimport) BOOL WINAPI UpdateWindow(HWND);
__declspec(dllimport) BOOL WINAPI GetMessageW(MSG *, HWND, UINT, UINT);
__declspec(dllimport) BOOL WINAPI PeekMessageW(MSG *, HWND, UINT, UINT, UINT);
__declspec(dllimport) BOOL WINAPI TranslateMessage(const MSG *);
__declspec(dllimport) LRESULT WINAPI DispatchMessageW(const MSG *);
__declspec(dllimport) BOOL WINAPI IsDialogMessageW(HWND, MSG *);
__declspec(dllimport) void WINAPI PostQuitMessage(int);
__declspec(dllimport) LRESULT WINAPI SendMessageW(HWND, UINT, WPARAM, LPARAM);
__declspec(dllimport) BOOL WINAPI SetWindowTextW(HWND, const WCHAR *);
__declspec(dllimport) int WINAPI GetWindowTextW(HWND, WCHAR *, int);
__declspec(dllimport) BOOL WINAPI EnableWindow(HWND, BOOL);
__declspec(dllimport) BOOL WINAPI InvalidateRect(HWND, const RECT *, BOOL);
__declspec(dllimport) BOOL WINAPI GetClientRect(HWND, RECT *);
__declspec(dllimport) BOOL WINAPI AdjustWindowRectEx(RECT *, DWORD, BOOL, DWORD);
__declspec(dllimport) LONG_PTR WINAPI SetWindowLongPtrW(HWND, int, LONG_PTR);
__declspec(dllimport) LONG_PTR WINAPI GetWindowLongPtrW(HWND, int);
__declspec(dllimport) HCURSOR WINAPI LoadCursorW(HINSTANCE, const WCHAR *);
__declspec(dllimport) int WINAPI MessageBoxW(HWND, const WCHAR *, const WCHAR *, UINT);
__declspec(dllimport) HDC WINAPI BeginPaint(HWND, PAINTSTRUCT *);
__declspec(dllimport) BOOL WINAPI EndPaint(HWND, const PAINTSTRUCT *);
__declspec(dllimport) int WINAPI FillRect(HDC, const RECT *, HBRUSH);
__declspec(dllimport) int WINAPI DrawTextW(HDC, const WCHAR *, int, RECT *, UINT);
__declspec(dllimport) uintptr_t WINAPI SetTimer(HWND, uintptr_t, UINT, TIMERPROC);
__declspec(dllimport) BOOL WINAPI KillTimer(HWND, uintptr_t);
__declspec(dllimport) HMENU WINAPI CreatePopupMenu(void);
__declspec(dllimport) BOOL WINAPI AppendMenuW(HMENU, UINT, uintptr_t, const WCHAR *);
__declspec(dllimport) BOOL WINAPI TrackPopupMenu(HMENU, UINT, int, int, int, HWND, const RECT *);
__declspec(dllimport) BOOL WINAPI DestroyMenu(HMENU);
__declspec(dllimport) BOOL WINAPI GetCursorPos(POINT *);
__declspec(dllimport) HWND WINAPI SetFocus(HWND);
__declspec(dllimport) int __cdecl wsprintfW(WCHAR *, const WCHAR *, ...);
/* gdi32 */
__declspec(dllimport) HBRUSH WINAPI CreateSolidBrush(COLORREF);
__declspec(dllimport) HPEN WINAPI CreatePen(int, int, COLORREF);
__declspec(dllimport) HFONT WINAPI CreateFontW(int, int, int, int, int, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, const WCHAR *);
__declspec(dllimport) HGDIOBJ WINAPI SelectObject(HDC, HGDIOBJ);
__declspec(dllimport) BOOL WINAPI DeleteObject(HGDIOBJ);
__declspec(dllimport) HGDIOBJ WINAPI GetStockObject(int);
__declspec(dllimport) int WINAPI SetBkMode(HDC, int);
__declspec(dllimport) COLORREF WINAPI SetTextColor(HDC, COLORREF);
__declspec(dllimport) COLORREF WINAPI SetBkColor(HDC, COLORREF);
__declspec(dllimport) BOOL WINAPI Rectangle(HDC, int, int, int, int);
/* comdlg32 */
__declspec(dllimport) BOOL WINAPI GetOpenFileNameW(OPENFILENAMEW *);
/* kernel32 */
__declspec(dllimport) int WINAPI MultiByteToWideChar(UINT, DWORD, const char *, int, WCHAR *, int);
__declspec(dllimport) int WINAPI WideCharToMultiByte(UINT, DWORD, const WCHAR *, int, char *, int, const char *, BOOL *);
__declspec(dllimport) HANDLE WINAPI CreateFileW(const WCHAR *, DWORD, DWORD, void *, DWORD, DWORD, HANDLE);
__declspec(dllimport) BOOL WINAPI ReadFile(HANDLE, void *, DWORD, DWORD *, void *);
__declspec(dllimport) BOOL WINAPI CloseHandle(HANDLE);
__declspec(dllimport) BOOL WINAPI GetFileSizeEx(HANDLE, int64_t *);
__declspec(dllimport) DWORD WINAPI GetModuleFileNameW(HINSTANCE, WCHAR *, DWORD);
__declspec(dllimport) DWORD WINAPI GetLastError(void);
__declspec(dllimport) BOOL WINAPI WriteFile(HANDLE, const void *, DWORD, DWORD *, void *);
__declspec(dllimport) BOOL WINAPI FlushFileBuffers(HANDLE);
__declspec(dllimport) BOOL WINAPI MoveFileW(const WCHAR *, const WCHAR *);
__declspec(dllimport) BOOL WINAPI DeleteFileW(const WCHAR *);
typedef struct { WORD wYear, wMonth, wDayOfWeek, wDay, wHour, wMinute, wSecond, wMilliseconds; } SYSTEMTIME;
__declspec(dllimport) void WINAPI GetLocalTime(SYSTEMTIME *);
__declspec(dllimport) DWORD WINAPI GetFileAttributesW(const WCHAR *);
__declspec(dllimport) HINSTANCE WINAPI LoadLibraryW(const WCHAR *);
__declspec(dllimport) void *WINAPI GetProcAddress(HINSTANCE, const char *);

#define RGB(r, g, b) ((COLORREF)((r) | ((g) << 8) | ((b) << 16)))
#define LOWORD(x) ((WORD)((uintptr_t)(x) & 0xFFFF))
#define HIWORD(x) ((WORD)(((uintptr_t)(x) >> 16) & 0xFFFF))

#define WM_CREATE 0x0001
#define WM_DESTROY 0x0002
#define WM_PAINT 0x000F
#define WM_CLOSE 0x0010
#define WM_ERASEBKGND 0x0014
#define WM_SETFONT 0x0030
#define WM_COMMAND 0x0111
#define WM_TIMER 0x0113
#define PM_REMOVE 0x0001
#define GWL_STYLE (-16)
#define PBS_MARQUEE 0x08u
#define PBM_SETPOS 0x0402
#define PBM_SETRANGE32 0x0406
#define PBM_SETMARQUEE 0x040A
#define WM_CTLCOLORSTATIC 0x0138
#define WM_LBUTTONDOWN 0x0201
#define WM_RBUTTONUP 0x0205
#define BM_GETCHECK 0x00F0
#define BM_SETCHECK 0x00F1
#define CB_ADDSTRING 0x0143
#define CB_SETCURSEL 0x014E
#define CB_RESETCONTENT 0x014B
#define EM_SETSEL 0x00B1
#define EM_REPLACESEL 0x00C2
#define EM_LIMITTEXT 0x00C5
#define EN_CHANGE 0x0300

#define WS_OVERLAPPEDWINDOW_SMALL 0x00CA0000u   /* CAPTION | SYSMENU | MINIMIZEBOX */
#define WS_CHILD 0x40000000u
#define WS_VISIBLE 0x10000000u
#define WS_DISABLED 0x08000000u
#define WS_TABSTOP 0x00010000u
#define WS_GROUP 0x00020000u
#define WS_VSCROLL 0x00200000u
#define WS_EX_CLIENTEDGE 0x00000200u
#define BS_PUSHBUTTON 0x0u
#define BS_DEFPUSHBUTTON 0x1u
#define BS_AUTOCHECKBOX 0x3u
#define BS_GROUPBOX 0x7u
#define BS_AUTORADIOBUTTON 0x9u
#define ES_MULTILINE 0x4u
#define ES_AUTOVSCROLL 0x40u
#define ES_AUTOHSCROLL 0x80u
#define ES_READONLY 0x800u
#define CBS_DROPDOWNLIST 0x3u
#define SS_LEFT 0x0u
#define SS_RIGHT 0x2u
#define CW_USEDEFAULT ((int)0x80000000)
#define SW_SHOW 5
#define GWLP_USERDATA (-21)
#define MB_OK 0x0u
#define MB_OKCANCEL 0x1u
#define MB_ICONWARNING 0x30u
#define MB_ICONINFORMATION 0x40u
#define IDOK 1
#define MB_YESNO 0x4u
#define MB_ICONQUESTION 0x20u
#define IDYES 6
#define DT_CENTER 0x1u
#define DT_VCENTER 0x4u
#define DT_WORDBREAK 0x10u
#define DT_SINGLELINE 0x20u
#define DT_NOPREFIX 0x800u
#define DT_END_ELLIPSIS 0x8000u
#define TRANSPARENT 1
#define OPAQUE 2
#define PS_SOLID 0
#define PS_DOT 2
#define NULL_BRUSH 5
#define TPM_RETURNCMD 0x100u
#define TPM_RIGHTBUTTON 0x2u
#define MF_STRING 0x0u
#define MF_GRAYED 0x1u
#define MF_SEPARATOR 0x800u
#define OFN_HIDEREADONLY 0x4u
#define OFN_PATHMUSTEXIST 0x800u
#define OFN_FILEMUSTEXIST 0x1000u
#define CP_UTF8 65001u
#define GENERIC_READ 0x80000000u
#define FILE_SHARE_READ 0x1u
#define OPEN_EXISTING 3u
#define FILE_SHARE_WRITE 0x2u
#define GENERIC_WRITE 0x40000000u
#define CREATE_ALWAYS 2u
#define INVALID_FILE_ATTRIBUTES 0xFFFFFFFFu
#define INVALID_HANDLE_VALUE ((HANDLE)(intptr_t)-1)
#define IDC_ARROW ((const WCHAR *)(uintptr_t)32512)
#define COLOR_BTNFACE 15

#endif
