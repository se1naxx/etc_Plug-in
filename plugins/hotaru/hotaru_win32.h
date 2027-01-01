/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
 * etc_Plug-in: MusashiGB の公式プラグイン集 / official plugins for MusashiGB */
/* hotaru_win32.h — windows.h を使わずに、ホタルに要る Windows の宣言だけを書く（libc なしでビルドするため）。
 * 書き方はムッピーの muppi_win32.h と同じ。大きさは _Static_assert で確かめる。 */
#ifndef HOTARU_WIN32_H
#define HOTARU_WIN32_H
#include <stdint.h>
#include <stddef.h>

#define WINAPI __stdcall
#define CALLBACK __stdcall
typedef void *HANDLE, *HWND, *HINSTANCE, *HDC, *HBRUSH, *HFONT, *HGDIOBJ, *HMENU, *HCURSOR, *HICON;
typedef uint32_t DWORD, UINT, COLORREF;
typedef int BOOL;
typedef uint16_t WORD, WCHAR;
typedef uint8_t BYTE;
typedef uintptr_t WPARAM;
typedef intptr_t LPARAM, LRESULT, LONG_PTR;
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
typedef struct { WORD wYear, wMonth, wDayOfWeek, wDay, wHour, wMinute, wSecond, wMilliseconds; } SYSTEMTIME;
typedef struct {
    DWORD DCBlength, BaudRate;
    DWORD fBinary : 1, fParity : 1, fOutxCtsFlow : 1, fOutxDsrFlow : 1, fDtrControl : 2, fDsrSensitivity : 1,
          fTXContinueOnXoff : 1, fOutX : 1, fInX : 1, fErrorChar : 1, fNull : 1, fRtsControl : 2, fAbortOnError : 1, fDummy2 : 17;
    WORD wReserved, XonLim, XoffLim;
    BYTE ByteSize, Parity, StopBits;
    char XonChar, XoffChar, ErrorChar, EofChar, EvtChar;
    WORD wReserved1;
} DCB;
typedef struct { DWORD ReadIntervalTimeout, ReadTotalTimeoutMultiplier, ReadTotalTimeoutConstant, WriteTotalTimeoutMultiplier, WriteTotalTimeoutConstant; } COMMTIMEOUTS;
_Static_assert(sizeof(WNDCLASSEXW) == 80, "WNDCLASSEXW");
_Static_assert(sizeof(MSG) == 48, "MSG");
_Static_assert(sizeof(PAINTSTRUCT) == 72, "PAINTSTRUCT");
_Static_assert(sizeof(OPENFILENAMEW) == 152, "OPENFILENAMEW");
_Static_assert(sizeof(DCB) == 28, "DCB");
_Static_assert(sizeof(SYSTEMTIME) == 16, "SYSTEMTIME");

#define IMP __declspec(dllimport)
/* user32 */
IMP uint16_t WINAPI RegisterClassExW(const WNDCLASSEXW *);
IMP BOOL WINAPI UnregisterClassW(const WCHAR *, HINSTANCE);
IMP HWND WINAPI CreateWindowExW(DWORD, const WCHAR *, const WCHAR *, DWORD, int, int, int, int, HWND, HMENU, HINSTANCE, void *);
IMP LRESULT WINAPI DefWindowProcW(HWND, UINT, WPARAM, LPARAM);
IMP BOOL WINAPI DestroyWindow(HWND);
IMP BOOL WINAPI ShowWindow(HWND, int);
IMP BOOL WINAPI SetForegroundWindow(HWND);
IMP BOOL WINAPI UpdateWindow(HWND);
IMP BOOL WINAPI GetMessageW(MSG *, HWND, UINT, UINT);
IMP BOOL WINAPI TranslateMessage(const MSG *);
IMP LRESULT WINAPI DispatchMessageW(const MSG *);
IMP BOOL WINAPI IsDialogMessageW(HWND, MSG *);
IMP void WINAPI PostQuitMessage(int);
IMP int WINAPI GetWindowTextW(HWND, WCHAR *, int);
IMP LRESULT WINAPI SendMessageW(HWND, UINT, WPARAM, LPARAM);
IMP BOOL WINAPI PostMessageW(HWND, UINT, WPARAM, LPARAM);
IMP BOOL WINAPI SetWindowTextW(HWND, const WCHAR *);
IMP BOOL WINAPI EnableWindow(HWND, BOOL);
IMP BOOL WINAPI InvalidateRect(HWND, const RECT *, BOOL);
IMP BOOL WINAPI AdjustWindowRectEx(RECT *, DWORD, BOOL, DWORD);
IMP HCURSOR WINAPI LoadCursorW(HINSTANCE, const WCHAR *);
IMP int WINAPI MessageBoxW(HWND, const WCHAR *, const WCHAR *, UINT);
IMP HDC WINAPI BeginPaint(HWND, PAINTSTRUCT *);
IMP BOOL WINAPI EndPaint(HWND, const PAINTSTRUCT *);
IMP int WINAPI FillRect(HDC, const RECT *, HBRUSH);
IMP int WINAPI DrawTextW(HDC, const WCHAR *, int, RECT *, UINT);
IMP uintptr_t WINAPI SetTimer(HWND, uintptr_t, UINT, TIMERPROC);
IMP BOOL WINAPI KillTimer(HWND, uintptr_t);
IMP int __cdecl wsprintfW(WCHAR *, const WCHAR *, ...);
/* gdi32 */
IMP HBRUSH WINAPI CreateSolidBrush(COLORREF);
IMP HFONT WINAPI CreateFontW(int, int, int, int, int, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, const WCHAR *);
IMP HGDIOBJ WINAPI SelectObject(HDC, HGDIOBJ);
IMP BOOL WINAPI DeleteObject(HGDIOBJ);
IMP int WINAPI SetBkMode(HDC, int);
IMP COLORREF WINAPI SetTextColor(HDC, COLORREF);
IMP COLORREF WINAPI SetBkColor(HDC, COLORREF);
/* comdlg32 */
IMP BOOL WINAPI GetSaveFileNameW(OPENFILENAMEW *);
/* kernel32 */
IMP int WINAPI WideCharToMultiByte(UINT, DWORD, const WCHAR *, int, char *, int, const char *, BOOL *);
IMP HANDLE WINAPI CreateFileW(const WCHAR *, DWORD, DWORD, void *, DWORD, DWORD, HANDLE);
IMP BOOL WINAPI ReadFile(HANDLE, void *, DWORD, DWORD *, void *);
IMP BOOL WINAPI WriteFile(HANDLE, const void *, DWORD, DWORD *, void *);
IMP BOOL WINAPI CloseHandle(HANDLE);
IMP HANDLE WINAPI CreateThread(void *, uintptr_t, DWORD (WINAPI *)(void *), void *, DWORD, DWORD *);
IMP DWORD WINAPI WaitForSingleObject(HANDLE, DWORD);
IMP DWORD WINAPI GetLastError(void);
IMP void WINAPI GetLocalTime(SYSTEMTIME *);
IMP uint64_t WINAPI GetTickCount64(void);
IMP DWORD WINAPI QueryDosDeviceW(const WCHAR *, WCHAR *, DWORD);
/* つながっている COM ポートの製品名を読む（機械には何も送らない） */
typedef struct { DWORD a; WORD b, c; BYTE d[8]; } GUID;
typedef struct { DWORD cbSize; GUID cls; DWORD devInst; uintptr_t reserved; } SP_DEVINFO_DATA;
IMP HANDLE WINAPI SetupDiGetClassDevsW(const GUID *, const WCHAR *, HWND, DWORD);
IMP BOOL WINAPI SetupDiEnumDeviceInfo(HANDLE, DWORD, SP_DEVINFO_DATA *);
IMP BOOL WINAPI SetupDiGetDeviceRegistryPropertyW(HANDLE, SP_DEVINFO_DATA *, DWORD, DWORD *, BYTE *, DWORD, DWORD *);
IMP BOOL WINAPI SetupDiDestroyDeviceInfoList(HANDLE);
/* ホタルの覚え書き（plugins\\hotaru.ini） */
IMP DWORD WINAPI GetModuleFileNameW(HINSTANCE, WCHAR *, DWORD);
IMP UINT WINAPI GetPrivateProfileIntW(const WCHAR *, const WCHAR *, int, const WCHAR *);
IMP DWORD WINAPI GetPrivateProfileStringW(const WCHAR *, const WCHAR *, const WCHAR *, WCHAR *, DWORD, const WCHAR *);
IMP BOOL WINAPI WritePrivateProfileStringW(const WCHAR *, const WCHAR *, const WCHAR *, const WCHAR *);
IMP BOOL WINAPI GetCommState(HANDLE, DCB *);
IMP BOOL WINAPI SetCommState(HANDLE, DCB *);
IMP BOOL WINAPI SetCommTimeouts(HANDLE, COMMTIMEOUTS *);

#define RGB(r, g, b) ((COLORREF)((r) | ((g) << 8) | ((b) << 16)))
#define LOWORD(x) ((WORD)((uintptr_t)(x) & 0xFFFF))
#define INVALID_HANDLE ((HANDLE)(intptr_t)-1)

#define WM_CREATE 0x0001
#define WM_DESTROY 0x0002
#define WM_PAINT 0x000F
#define WM_CLOSE 0x0010
#define WM_SETFONT 0x0030
#define WM_COMMAND 0x0111
#define WM_TIMER 0x0113
#define WM_CTLCOLORSTATIC 0x0138
#define CB_ADDSTRING 0x0143
#define CB_SETDROPPEDWIDTH 0x0160
#define CB_GETCURSEL 0x0147
#define CB_RESETCONTENT 0x014B
#define CB_SETITEMDATA 0x0151
#define CB_GETITEMDATA 0x0150
#define CB_SETCURSEL 0x014E
#define WS_TOP 0x00CA0000u   /* CAPTION | SYSMENU | MINIMIZEBOX */
#define WS_CLIPCHILDREN 0x02000000u
#define WS_CHILD 0x40000000u
#define WS_VISIBLE 0x10000000u
#define WS_DISABLED 0x08000000u
#define WS_TABSTOP 0x00010000u
#define WS_VSCROLL 0x00200000u
#define WS_EX_CLIENTEDGE 0x00000200u
#define BS_DEFPUSHBUTTON 0x1u
#define ES_MULTILINE 0x4u
#define ES_AUTOHSCROLL 0x80u
#define ES_READONLY 0x800u
#define CBS_DROPDOWNLIST 0x3u
#define CW_USEDEFAULT ((int)0x80000000)
#define SW_SHOW 5
#define SW_HIDE 0
#define SS_NOPREFIX 0x80u     /* 名前の「&」を、そのまま出す */
#define MB_ICONERROR 0x10u
#define MB_YESNO_ASK 0x24u     /* YESNO | ICONQUESTION */
#define MB_DEFBUTTON2 0x100u   /* 「いいえ」が先に選ばれている */
#define IDYES 6
#define EM_SETSEL 0x00B1
#define EN_CHANGE 0x0300
#define CBN_SELCHANGE 1
#define BS_AUTOCHECKBOX 0x3u
#define BM_GETCHECK 0x00F0
#define BM_SETCHECK 0x00F1
#define HIWORD(l) ((WORD)(((uint64_t)(l) >> 16) & 0xffff))
#define EM_GETMODIFY 0x00B8
#define EM_SETMODIFY 0x00B9
#define EM_LIMITTEXT 0x00C5
#define ES_WANTRETURN 0x1000u
#define DT_VCENTER_SINGLE 0x24u
#define IDC_ARROW ((const WCHAR *)(uintptr_t)32512)
#define IDCANCEL 2
#define OFN_FLAGS 0x0008080Eu   /* EXPLORER | PATHMUSTEXIST | NOCHANGEDIR | HIDEREADONLY | OVERWRITEPROMPT */
#endif
