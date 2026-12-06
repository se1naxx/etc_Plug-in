/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
 * etc_Plug-in: MusashiGB の公式プラグイン集 / official plugins for MusashiGB */
/* cdj_port_win32.c — Windows の COM ポート（dumper_cheapdumperjp.dll に入る）
 *
 * windows.h を使わず、必要な宣言だけを書く（libc なしでビルドするため）。
 * 設定は 0.8.2 の組み込み（go.bug.st/serial の既定）に合わせる：
 *   8N1、フロー制御なし、DTR と RTS を ON（Arduino はこれでリセットする）。
 *   速さは呼ぶ側が決める（MusashiRipper は 1,000,000、古いファームウェアは 500,000）。
 */
#include "cdj_port.h"
#include "cdj_proto.h"

typedef void *HANDLE;
typedef uint32_t DWORD;
typedef int BOOL;
typedef uint16_t WORD;
typedef uint8_t BYTE;

typedef struct {
    DWORD DCBlength;
    DWORD BaudRate;
    DWORD fBinary : 1, fParity : 1, fOutxCtsFlow : 1, fOutxDsrFlow : 1, fDtrControl : 2,
          fDsrSensitivity : 1, fTXContinueOnXoff : 1, fOutX : 1, fInX : 1, fErrorChar : 1,
          fNull : 1, fRtsControl : 2, fAbortOnError : 1, fDummy2 : 17;
    WORD wReserved, XonLim, XoffLim;
    BYTE ByteSize, Parity, StopBits;
    char XonChar, XoffChar, ErrorChar, EofChar, EvtChar;
    WORD wReserved1;
} DCB;
_Static_assert(sizeof(DCB) == 28, "DCB layout");

typedef struct {
    DWORD ReadIntervalTimeout, ReadTotalTimeoutMultiplier, ReadTotalTimeoutConstant,
          WriteTotalTimeoutMultiplier, WriteTotalTimeoutConstant;
} COMMTIMEOUTS;

#define WINAPI __stdcall
__declspec(dllimport) HANDLE WINAPI CreateFileW(const uint16_t *, DWORD, DWORD, void *, DWORD, DWORD, HANDLE);
__declspec(dllimport) BOOL WINAPI CloseHandle(HANDLE);
__declspec(dllimport) BOOL WINAPI ReadFile(HANDLE, void *, DWORD, DWORD *, void *);
__declspec(dllimport) BOOL WINAPI WriteFile(HANDLE, const void *, DWORD, DWORD *, void *);
__declspec(dllimport) BOOL WINAPI GetCommState(HANDLE, DCB *);
__declspec(dllimport) BOOL WINAPI SetCommState(HANDLE, DCB *);
__declspec(dllimport) BOOL WINAPI SetCommTimeouts(HANDLE, COMMTIMEOUTS *);
__declspec(dllimport) DWORD WINAPI GetLastError(void);
__declspec(dllimport) uint64_t WINAPI GetTickCount64(void);
__declspec(dllimport) void WINAPI Sleep(DWORD);
__declspec(dllimport) BOOL WINAPI EscapeCommFunction(HANDLE, DWORD);
#define SETDTR 5u
#define CLRDTR 6u

#define INVALID_HANDLE ((HANDLE)(intptr_t)-1)
#define GENERIC_READ_WRITE 0xC0000000u
#define OPEN_EXISTING 3u
#define MAXDWORD 0xFFFFFFFFu
#define WRITE_TIMEOUT_MS 5000u

struct CdjPort {
    HANDLE h;
    DWORD  curWait;   /* 今 SetCommTimeouts に入っている待ち時間 */
};
static struct CdjPort P;

static void err_code(char *err, uint32_t cap, const char *what, DWORD code) {
    CdjStr b; cdj_str_init(&b, err, cap);
    cdj_str_s(&b, what); cdj_str_s(&b, "（Windows のエラー "); cdj_str_u(&b, code); cdj_str_s(&b, "）");
    if (code == 2 || code == 3) cdj_str_s(&b, "。そのポートは見つかりません。吸い出し機の接続を確認してください");
    else if (code == 5) cdj_str_s(&b, "。ほかのアプリがそのポートを使っている可能性があります");
}

static int set_timeouts(DWORD waitMs) {
    if (waitMs == 0) waitMs = 1;
    if (P.curWait == waitMs) return 1;
    /* MAXDWORD/MAXDWORD/定数：来ている分はすぐ返し、何もなければ最大 waitMs 待つ */
    COMMTIMEOUTS t = { MAXDWORD, MAXDWORD, waitMs, 0, WRITE_TIMEOUT_MS };
    if (!SetCommTimeouts(P.h, &t)) return 0;
    P.curWait = waitMs;
    return 1;
}

CdjPort *cdj_port_open(const char *name, uint32_t baud, char *err, uint32_t errCap) {
    CdjStr b;
    if (P.h) { cdj_str_init(&b, err, errCap); cdj_str_s(&b, "すでに開いています"); return 0; }
    /* "\\.\COM12" の形にする（COM10 以上はこの形でないと開けない） */
    uint16_t w[48];
    const char *pre = "\\\\.\\";
    uint32_t n = 0;
    for (const char *q = pre; *q; q++) w[n++] = (uint8_t)*q;
    for (const char *q = name; *q; q++) {
        if ((uint8_t)*q < 0x21 || (uint8_t)*q > 0x7E || n >= 46) {
            cdj_str_init(&b, err, errCap); cdj_str_s(&b, "ポートの名前が正しくありません"); return 0;
        }
        w[n++] = (uint8_t)*q;
    }
    w[n] = 0;
    HANDLE h = CreateFileW(w, GENERIC_READ_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    if (h == INVALID_HANDLE || h == 0) { err_code(err, errCap, "開けません", GetLastError()); return 0; }

    DCB d;
    for (uint32_t i = 0; i < sizeof d; i++) ((uint8_t *)&d)[i] = 0;
    d.DCBlength = sizeof d;
    if (!GetCommState(h, &d)) { err_code(err, errCap, "設定を読めません", GetLastError()); CloseHandle(h); return 0; }
    d.BaudRate = baud;
    d.ByteSize = 8; d.Parity = 0; d.StopBits = 0;          /* 8N1 */
    d.fBinary = 1; d.fParity = 0;
    d.fOutxCtsFlow = 0; d.fOutxDsrFlow = 0; d.fDsrSensitivity = 0;
    d.fOutX = 0; d.fInX = 0; d.fErrorChar = 0; d.fNull = 0; d.fAbortOnError = 0;
    d.fDtrControl = 1;   /* DTR_CONTROL_ENABLE */
    d.fRtsControl = 1;   /* RTS_CONTROL_ENABLE */
    d.fTXContinueOnXoff = 1;
    d.XonLim = 2048; d.XoffLim = 512; d.XonChar = 17; d.XoffChar = 19;
    if (!SetCommState(h, &d)) { err_code(err, errCap, "速さ（baud）を設定できません", GetLastError()); CloseHandle(h); return 0; }

    P.h = h; P.curWait = 0;
    if (!set_timeouts(50)) { err_code(err, errCap, "時間切れを設定できません", GetLastError()); CloseHandle(h); P.h = 0; return 0; }
    return &P;
}

int cdj_port_reset(CdjPort *p, uint32_t baud) {
    if (p != &P || !P.h) return -1;
    DCB d;
    for (uint32_t i = 0; i < sizeof d; i++) ((uint8_t *)&d)[i] = 0;
    d.DCBlength = sizeof d;
    if (!GetCommState(P.h, &d)) return -1;
    d.BaudRate = baud;
    if (!SetCommState(P.h, &d)) return -1;
    /* DTR を落として上げ直すと、Arduino はリセットする */
    if (!EscapeCommFunction(P.h, CLRDTR)) return -1;
    Sleep(100);
    if (!EscapeCommFunction(P.h, SETDTR)) return -1;
    return 0;
}

void cdj_port_close(CdjPort *p) {
    if (p != &P || !P.h) return;
    CloseHandle(P.h);
    P.h = 0; P.curWait = 0;
}

int cdj_port_write(void *p, const uint8_t *b, uint32_t n) {
    if (p != &P || !P.h) return -1;
    while (n) {
        DWORD done = 0;
        if (!WriteFile(P.h, b, n, &done, 0) || done == 0) return -1;
        b += done; n -= done;
    }
    return 0;
}

int cdj_port_read(void *p, uint8_t *b, uint32_t cap, uint32_t waitMs) {
    if (p != &P || !P.h) return -1;
    if (!set_timeouts(waitMs)) return -1;
    DWORD got = 0;
    if (!ReadFile(P.h, b, cap, &got, 0)) return -1;
    return (int)got;
}

uint64_t cdj_port_now_ms(void *p) { (void)p; return GetTickCount64(); }
void cdj_port_sleep_ms(uint32_t ms) { Sleep(ms); }

/* libc なしで動かすための最低限 */
void *memset(void *d, int c, size_t n);
void *memcpy(void *d, const void *s, size_t n);
void *memset(void *d, int c, size_t n) { uint8_t *p = d; while (n--) *p++ = (uint8_t)c; return d; }
void *memcpy(void *d, const void *s, size_t n) { uint8_t *p = d; const uint8_t *q = s; while (n--) *p++ = *q++; return d; }
int __stdcall _DllMainCRTStartup(void *inst, DWORD reason, void *reserved);
int __stdcall _DllMainCRTStartup(void *inst, DWORD reason, void *reserved) { (void)inst; (void)reason; (void)reserved; return 1; }
