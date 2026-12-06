/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
 * etc_Plug-in: MusashiGB の公式プラグイン集 / official plugins for MusashiGB */
/* cdj_port_test.c — テスト用の「COM ポート」（Linux / macOS）
 * ポート名 "fd:<番号>" を、その番号のファイル記述子（socketpair の片側）として扱う。
 * Windows の層（cdj_port_win32.c）と同じ約束で動く：read は最大 waitMs 待って、来た分だけ返す。
 */
#define _POSIX_C_SOURCE 200809L
#include "cdj_port.h"
#include <poll.h>
#include <unistd.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

struct CdjPort { int fd; };
static struct CdjPort P = { -1 };
int cdj_test_port_opens;   /* テストが数える */
int cdj_test_port_resets;
uint32_t cdj_test_baud;       /* PC 側の今の速さ */
uint32_t cdj_test_dev_baud;   /* 偽の機械の速さ（0 = どの速さでも通じる）。違えば、送ったものも届いたものも捨てる */
static int baud_ok(void) { return cdj_test_dev_baud == 0 || cdj_test_dev_baud == cdj_test_baud; }

CdjPort *cdj_port_open(const char *name, uint32_t baud, char *err, uint32_t errCap) {
    if (strncmp(name, "fd:", 3) != 0) { snprintf(err, errCap, "テストのポートではありません"); return NULL; }
    if (P.fd >= 0) { snprintf(err, errCap, "すでに開いています"); return NULL; }
    P.fd = atoi(name + 3);
    cdj_test_port_opens++;
    cdj_test_baud = baud;
    return &P;
}
int cdj_port_reset(CdjPort *p, uint32_t baud) {
    if (p != &P || P.fd < 0) return -1;
    cdj_test_baud = baud; cdj_test_port_resets++;
    return 0;
}
void cdj_port_close(CdjPort *p) { if (p == &P && P.fd >= 0) { close(P.fd); P.fd = -1; } }

int cdj_port_write(void *p, const uint8_t *b, uint32_t n) {
    if (p != &P || P.fd < 0) return -1;
    if (!baud_ok()) return 0;   /* 速さが違う：相手にはゴミにしか見えないので、届かなかったことにする */
    while (n) {
        ssize_t w = write(P.fd, b, n);
        if (w < 0 && errno == EINTR) continue;
        if (w <= 0) return -1;
        b += w; n -= (uint32_t)w;
    }
    return 0;
}

int cdj_port_read(void *p, uint8_t *b, uint32_t cap, uint32_t waitMs) {
    if (p != &P || P.fd < 0) return -1;
    struct pollfd pf = { P.fd, POLLIN, 0 };
    int r = poll(&pf, 1, (int)waitMs);
    if (r < 0) return errno == EINTR ? 0 : -1;
    if (r == 0) return 0;
    ssize_t n = read(P.fd, b, cap);
    if (n < 0) return errno == EINTR ? 0 : -1;
    if (n == 0) return -1;   /* 相手が閉じた */
    if (!baud_ok()) return 0;
    return (int)n;
}

uint64_t cdj_port_now_ms(void *p) {
    (void)p;
    struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000 + (uint64_t)t.tv_nsec / 1000000;
}
void cdj_port_sleep_ms(uint32_t ms) { struct timespec t = { ms / 1000, (long)(ms % 1000) * 1000000L }; nanosleep(&t, NULL); }
