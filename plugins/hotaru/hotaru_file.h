/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
 * etc_Plug-in: MusashiGB の公式プラグイン集 / official plugins for MusashiGB */
/* hotaru_file.h — KISS メニューの「受信」で待っているゲームに、手紙のファイルを渡す（OS に関係ない部分）。
 * 運ぶのは手紙だけ。大きさか頭の印がちがうファイルは、ハチもここも断る。 */
#ifndef HOTARU_FILE_H
#define HOTARU_FILE_H
#include <stdint.h>
#include "../../include/tool_plugin.h"

/* ハチが送ってくる形：[0] 名前の長さ、[1..14] 名前（印 2 文字 + 題名）、[15..60] 見出しの続き、[61..196] 本文、[197] しめくくり */
#define FILE_NAME_MAX 14
#define FILE_HEAD     46
#define FILE_BODY     136
#define FILE_AT_HEAD  15
#define FILE_AT_BODY  61
#define FILE_AT_LAST  197
#define FILE_BYTES    198

/* 手紙のファイルの形をしていれば 1 */
int file_is_letter(const uint8_t *file);
/* 窓に出す手紙（題名 17 + 本文 136 = 153 文字）にする */
void file_to_mail(const uint8_t *file, uint8_t *mail);

enum { FILE_E_OTHER = -40, FILE_E_HAVE, FILE_E_CUT };   /* 受信で待っていない / 同じ名前のファイルがもうある / 途中で切れた */
/* ToolTalk.talk。user = 198 文字のファイル。できたら COMMIT、できなければ負（ゲームは元に戻る） */
int32_t file_talk(void *user, const ToolLight *l);
#endif
