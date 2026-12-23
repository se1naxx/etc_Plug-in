/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
 * etc_Plug-in: MusashiGB の公式プラグイン集 / official plugins for MusashiGB */
/* hotaru_port.h — Uno の COM ポート。書くのは、使う人が「実機に送る」を押した時の行だけ */
#ifndef HOTARU_PORT_H
#define HOTARU_PORT_H
#include <stdint.h>
int      hotaru_port_exists(int n);           /* COM<n> があるか。開かない */
/* 製品名（「USB-SERIAL CH340」など）。(COMn) は除く。分からなければ空。名前を調べるだけで、ポートは開かない */
void hotaru_port_name(int n, uint16_t *out, int cap);
uint32_t hotaru_port_open(int n);             /* 0 = 開けた。ほかは Windows のエラー番号 */
int      hotaru_port_read(uint8_t *b, uint32_t cap);   /* 来ている分。-1 = 読めない（抜けたなど） */
/* 1 行を書く。1 = 全部書けた。**呼ぶのは hotaru_ui.c の post_line だけ**（相手がホタルだと分かってから） */
int      hotaru_port_write(const char *line, uint32_t n);
void     hotaru_port_close(void);
#endif
