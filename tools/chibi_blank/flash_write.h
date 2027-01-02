/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
 * etc_Plug-in: MusashiGB の公式プラグイン集 / official plugins for MusashiGB */
/* flash_write.h — W29GL032CB（4MB、下からの形）を消して書く部分（窓やファイルはない）
 *
 * 命令の出どころ：Winbond W29GL032C のデータシート、x8（バイト）の命令の表
 *   1 バイト書く　：AAA←AA、555←55、AAA←A0、番地←値（ふつう 6us、最大 200us）
 *   1 区画を消す　：AAA←AA、555←55、AAA←80、AAA←AA、555←55、区画←30（ふつう 0.15 秒、最大 2 秒）
 *   もどる　　　　：どこかへ F0
 * 全部を一度に消す命令は使わない。区画の保護や、一度きりの場所に触る命令も使わない。
 * ゆっくり：1 つの命令ごとに 2ms ほど空くので、1 バイトの書きこみは、次の命令の前に終わっている。
 * はやい　：8 バイト分の命令をまとめてチビへ送る。1 バイトごとに F0 をはさみ、次の命令まで 0.12ms 空ける（ふつう 6us で終わる）。
 * 　　　　　まれに間に合わなかったバイトは、0x100 ごとの読みくらべで見つけて、ゆっくり書きなおす。
 * 　　　　　書きなおすページが FW_FAST_BAD を超えたら、残りは全部ゆっくりにする。 */
#ifndef FLASH_WRITE_H
#define FLASH_WRITE_H
#include "blank_core.h"
#include "flash_id.h"

#define FW_SECTORS 71u                       /* 8KB が 8 つ、そのあと 64KB が 63 */
uint32_t fw_sector_addr(uint32_t n);
uint32_t fw_sector_size(uint32_t n);

/* 書くゲームを、消す前に見る */
enum { FW_GAME_OK, FW_GAME_SIZE, FW_GAME_HEADER, FW_GAME_MAPPER, FW_GAME_RAM };
typedef struct FwGame { int why; uint8_t type, ramCode; uint32_t romHeader; int logoBlank, logoSame; char title[17]; } FwGame;
void fw_game_look(const uint8_t *game, uint32_t len, const uint8_t *cart, FwGame *o);

/* 今の中身と控えをくらべる。SAME だけが、ふつうに進んでよい形。
 * PART は、どのバイトも「控え・空き（FF）・これから書く値」のどれか（前の回が途中で止まった跡） */
enum { FW_NOW_SAME, FW_NOW_PART, FW_NOW_OTHER };
int fw_compare_now(const uint8_t *now, const uint8_t *backup, const uint8_t *want);

/* できあがりの形（4MB）。消す区画は、今 FF でない所がある区画だけ。want と違わない区画には触らない */
void fw_make_want(uint8_t *want, const uint8_t *game, uint32_t len);
uint32_t fw_plan(const uint8_t *now, const uint8_t *want, uint8_t erase[FW_SECTORS], uint8_t write[FW_SECTORS]);

#define FW_E_ERASE  -20   /* 消しおわらない、または消したあとに FF でない */
#define FW_E_VERIFY -21   /* 書いた値と、読んだ値が違う（3 回書きなおしても） */
extern uint32_t fw_where, fw_again;          /* 失敗した番地、書きなおしたバイトの数 */
#define FW_FAST_BAD 8u
extern int fw_fast;                          /* 1 = はやい。fw_run の中で 0 になることがある */
/* stage：0 = 消す、1 = 書く。どこで失敗しても F0 を送ってみて、RAM の鍵を閉じる */
int fw_run(const GbxIo *io, const uint8_t *want, const uint8_t erase[FW_SECTORS], const uint8_t write[FW_SECTORS],
           void (*tick)(int stage, uint32_t done, uint32_t total));
#endif
