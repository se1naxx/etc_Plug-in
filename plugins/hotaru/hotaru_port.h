/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
 * etc_Plug-in: MusashiGB の公式プラグイン集 / official plugins for MusashiGB */
/* hotaru_port.h — Uno の COM ポート（読むだけ） */
#ifndef HOTARU_PORT_H
#define HOTARU_PORT_H
#include <stdint.h>
int      hotaru_port_exists(int n);           /* COM<n> があるか。開かない */
uint32_t hotaru_port_open(int n);             /* 0 = 開けた。ほかは Windows のエラー番号 */
int      hotaru_port_read(uint8_t *b, uint32_t cap);   /* 来ている分。-1 = 読めない（抜けたなど） */
void     hotaru_port_close(void);
#endif
