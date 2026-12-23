/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
 * etc_Plug-in: MusashiGB の公式プラグイン集 / official plugins for MusashiGB */
/* hotaru_port.c — Uno の COM ポート。
 * 書く関数は hotaru_port_write の 1 つだけ。まちがえてダンパーを選んでも何も送らないように、
 * 相手が「HOTARU」と名乗り、使う人が「実機に送る」を押した時にしか呼ばない（hotaru_ui.c の post_line）。 */
#include "hotaru_port.h"
#include "hotaru_win32.h"

#define GENERIC_READ_WRITE 0xC0000000u   /* 速さの設定（SetCommState）に両方が要る */
#define OPEN_EXISTING 3u
#define MAXDWORD 0xFFFFFFFFu

static HANDLE g_h;

int hotaru_port_exists(int n) {
    WCHAR name[16], dev[512];
    wsprintfW(name, L"COM%d", n);
    return QueryDosDeviceW(name, dev, 512) != 0;   /* 名前を調べるだけで、開かない */
}

uint32_t hotaru_port_open(int n) {
    if (g_h) return 0xFFFFFFFFu;
    WCHAR name[24];
    wsprintfW(name, L"\\\\.\\COM%d", n);
    HANDLE h = CreateFileW(name, GENERIC_READ_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    if (h == INVALID_HANDLE || !h) { DWORD e = GetLastError(); return e ? e : 1; }
    DCB d;
    for (uint32_t i = 0; i < sizeof d; i++) ((BYTE *)&d)[i] = 0;
    d.DCBlength = sizeof d;
    int ok = GetCommState(h, &d);
    if (ok) {
        d.BaudRate = 115200; d.ByteSize = 8; d.Parity = 0; d.StopBits = 0;      /* 8N1 */
        d.fBinary = 1; d.fParity = 0; d.fOutxCtsFlow = 0; d.fOutxDsrFlow = 0; d.fDsrSensitivity = 0;
        d.fOutX = 0; d.fInX = 0; d.fErrorChar = 0; d.fNull = 0; d.fAbortOnError = 0;
        d.fDtrControl = 1; d.fRtsControl = 1;                                    /* Uno はここで最初からやり直して名乗る */
        ok = SetCommState(h, &d);
    }
    if (ok) {
        COMMTIMEOUTS t = { MAXDWORD, 0, 0, 0, 1000 };                            /* 来ている分だけ、待たずに返す */
        ok = SetCommTimeouts(h, &t);
    }
    if (!ok) { DWORD e = GetLastError(); CloseHandle(h); return e ? e : 1; }
    g_h = h;
    return 0;
}

int hotaru_port_read(uint8_t *b, uint32_t cap) {
    DWORD got = 0;
    if (!g_h || !ReadFile(g_h, b, cap, &got, 0)) return -1;
    return (int)got;
}

int hotaru_port_write(const char *line, uint32_t n) {
    DWORD done = 0;
    return g_h && WriteFile(g_h, line, n, &done, 0) && done == n;
}

void hotaru_port_close(void) {
    if (g_h) CloseHandle(g_h);
    g_h = 0;
}
