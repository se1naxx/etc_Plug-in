/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
 * etc_Plug-in: MusashiGB の公式プラグイン集 / official plugins for MusashiGB */
/* cdj_port.h — COM ポートの層（OS ごと）
 *   MusashiRipper（MRP1）は 1,000,000 baud、古いファームウェアは 500,000 baud。
 *   cdj_port_win32.c：Windows（DLL に入る）
 *   cdj_port_test.c ：Linux のテスト用（"fd:<番号>" をポートとして扱う）
 */
#ifndef CDJ_PORT_H
#define CDJ_PORT_H
#include <stdint.h>

typedef struct CdjPort CdjPort;

/* 開けなければ NULL。理由を err に入れる（UTF-8）。開くと Arduino はリセットする。 */
CdjPort *cdj_port_open(const char *name, uint32_t baud, char *err, uint32_t errCap);
/* 速さを変えて、DTR を落として上げ直す（Arduino をもう一度リセットする）。成功なら 0 */
int      cdj_port_reset(CdjPort *p, uint32_t baud);
void     cdj_port_close(CdjPort *p);
int      cdj_port_write(void *p, const uint8_t *b, uint32_t n);
int      cdj_port_read(void *p, uint8_t *b, uint32_t cap, uint32_t waitMs);
uint64_t cdj_port_now_ms(void *p);
void     cdj_port_sleep_ms(uint32_t ms);

#endif
