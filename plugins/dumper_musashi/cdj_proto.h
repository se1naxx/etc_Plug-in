/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
 * etc_Plug-in: MusashiGB の公式プラグイン集 / official plugins for MusashiGB */
/* cdj_proto.h — CheapDumperJP の通信（OS に依存しない部分）
 *
 * MusashiGB 0.8.2 の dumpproto.go を C に移したもの（同じ MusashiGB のコード）。
 * 包みの形、流れ、時間切れ、MBC6/MBC7 の扱い、古いファームの見分け、
 * 書き戻しのやり直しは dumpproto.go と同じ。
 */
#ifndef CDJ_PROTO_H
#define CDJ_PROTO_H

#include <stdint.h>
#include "dumper_plugin.h"   /* ../../include/dumper_plugin.h (MusashiGB sdk と同じもの) */

/* 通信の口。OS ごとの層（cdj_port_*.c）が用意する。 */
typedef struct CdjIo {
    void *user;
    /* 全部書けたら 0、失敗なら負 */
    int (*write)(void *user, const uint8_t *p, uint32_t n);
    /* 最大 waitMs 待って、来た分だけ読む。読めたバイト数（0 = まだ来ない）、失敗なら負 */
    int (*read)(void *user, uint8_t *p, uint32_t cap, uint32_t waitMs);
    uint64_t (*nowMs)(void *user);
} CdjIo;

/* 時間（ミリ秒）。dumpproto.go と同じ値。テストだけが短くする。 */
typedef struct CdjTimeouts {
    uint32_t openDelay;       /* 2000：ポートを開くと Arduino がリセットする */
    uint32_t handshake;       /* 5000：IDENTIFY → HANDSHAKE */
    uint32_t stall;           /* 15000：包みが1つも来ない */
    uint32_t overall;         /* 300000：吸い出し全体 */
    uint32_t restoreOverall;  /* 60000：書き戻し全体 */
} CdjTimeouts;
extern CdjTimeouts cdj_timeouts;

typedef struct CdjSess {
    CdjIo io;
    const DumperHost *h;
    uint8_t  rx[4096];
    uint32_t rxPos, rxLen;
    uint8_t  pay[65536 + 1];   /* +1：文字列として読むときの終端 */
    uint32_t payLen;
    uint8_t  typ;
    uint8_t  tx[1100];
    char     err[768];
    /* 書き戻しのやり直しの判断に使う */
    int      sizeMismatch, smHost, smDevice, retriable;
} CdjSess;

void cdj_sess_init(CdjSess *s, const CdjIo *io);

int cdj_dump_rom(CdjSess *s, uint8_t *buf, uint32_t cap, uint32_t *size);
int cdj_dump_save(CdjSess *s, const uint8_t *hdr, uint32_t expected,
                  uint8_t *buf, uint32_t cap, uint32_t *size);
int cdj_dump_rtc(CdjSess *s, uint8_t rtc5[5]);
int cdj_restore(CdjSess *s, const uint8_t *hdr, const uint8_t *data, uint32_t size,
                uint32_t *written);

/* 小さな文字列の道具（DLL は libc を使わない） */
typedef struct CdjStr { char *p; uint32_t cap, len; } CdjStr;
void cdj_str_init(CdjStr *b, char *p, uint32_t cap);
void cdj_str_s(CdjStr *b, const char *s);
void cdj_str_n(CdjStr *b, const char *s, uint32_t n);
void cdj_str_u(CdjStr *b, uint64_t v);

/* 吸い出した ROM の線の見張り（2026-12-07、実機で A12 が届かず、半分が写しになった ROM ができた）。
   返す値：ビット 0〜13 = その住所の線（A0〜A13）を変えても、ROM 全体でどのバイトも変わらない。
           ビット 16〜23 = そのデータの線（D0〜D7）が、ROM 全体でずっと同じ（0 か 1 に張り付き）。
   どちらも、本物のゲームではまず起きない。32 KB より小さい ROM は見ない（0 を返す）。 */
uint32_t cdj_rom_line_check(const uint8_t *rom, uint32_t size);
/* 見つかったら、ログに 1 行書く文を作る（見つからなければ何もしない）。書いたら 1 */
int cdj_rom_line_text(uint32_t bad, char *out, uint32_t cap);

#endif
