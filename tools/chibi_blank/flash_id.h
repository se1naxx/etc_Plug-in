/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
 * etc_Plug-in: MusashiGB の公式プラグイン集 / official plugins for MusashiGB */
/* flash_id.h — フラッシュに「名前（ID）」だけを聞く。消す命令と書く命令は、ここには無い。
 *
 * 命令の出どころ：Winbond W29GL032C のデータシート、x8（バイト）の命令の表
 *   ID を聞く：AAA←AA、555←55、AAA←90。ID は 00・02・1C・1E 番地に出る。
 *   もどる　　：どこかへ F0。
 * 基板でデータ線の D0 と D1 が入れ替わっている形もあるので、答えなければ、その形でも一度だけ聞く。 */
#ifndef FLASH_ID_H
#define FLASH_ID_H
#include "chibi_gbx.h"
#define FLASH_ID_LEN 0x40u

enum { FLASH_ID_NONE, FLASH_ID_OTHER, FLASH_ID_W29GL032CB };
typedef struct FlashId {
    int     kind;                       /* 名前がぴったり合った時だけ FLASH_ID_W29GL032CB */
    int     swapped;                    /* D0 と D1 が入れ替わった形で答えた */
    int     restored;                   /* 聞く前と後で、先頭の中身が同じ */
    uint8_t before[FLASH_ID_LEN];
    uint8_t raw[2][FLASH_ID_LEN];       /* ふつうの形、入れ替えた形で聞いた時に見えたもの */
    uint8_t id[4];                      /* 00・02・1C・1E 番地（入れ替えは直したあと） */
} FlashId;

uint8_t flash_swap01(uint8_t v);
/* 途中で失敗しても、もどす命令（F0）は必ず送ってみる */
int flash_id_read(const GbxIo *io, FlashId *o);
#endif
