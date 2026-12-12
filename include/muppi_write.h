/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
 * etc_Plug-in: MusashiGB の公式プラグイン集 / official plugins for MusashiGB */
/* muppi_write.h — ムッピーが本体に渡す「書き込みの計画」（★下書き v1、2026-12-12 Claude、ミューズと合意した形）
 *
 * 流れ：Muppi が計画を作る → 本体が確かめる（控え・確認画面）→ ダンパーの writeFlash → ファーム（MusashiRipper）。
 * 三層の境界：
 *   - Muppi は計画するだけ。「書いていいカートだ」という主張は持たない（カートの見分けは本体とダンパーとファームがする）
 *   - 本体は、控え（.gbc・.sav・.map）があるかを確かめ、確認画面を出してから writeFlash を呼ぶ
 *   - ダンパーとファームは、範囲と書いてよいカートかを、それぞれもう一度確かめる
 * 版と大きさ：version と structSize を先頭に置き、伸ばすときは末尾に足す（ダンパーの口と同じ流儀）。
 * W1 の本体は、W2・W3 の印（flags）が立っていたら断る。将来の欄を黙って無視しないため。
 * libc を使わない。 */
#ifndef MUPPI_WRITE_H
#define MUPPI_WRITE_H
#include <stdint.h>
#include <stddef.h>

#define MUPPI_WRITE_VERSION 1

#define MUPPI_W_HAS_MAP 0x01u   /* W2：地図の項目を足す（W1 の本体は、立っていたら断る） */
#define MUPPI_W_HAS_DIR 0x02u   /* W3：ディレクトリの欄を書く（W1 の本体は、立っていたら断る） */

#define MUPPI_W_BLOCK   0x20000u   /* 128 KB */
#define MUPPI_W_PAGE    128u
#define MUPPI_W_MIN     0x60000u   /* ブロック 3。W1 で書けるのはここから（MusashiRipper の MRP1_FLASH_MIN と同じ） */
#define MUPPI_W_END     0x100000u

typedef struct MuppiWritePlan {
    uint32_t version;      /* = MUPPI_WRITE_VERSION */
    uint32_t structSize;   /* = sizeof(MuppiWritePlan)。後ろに足した欄はこれで確かめる */
    uint32_t flags;        /* MUPPI_W_HAS_*。W1 だけなら 0 */

    /* W1：本体（ゲームのデータ）を空きブロックに書く */
    uint32_t flashStart;   /* フラッシュの番地（128 の倍数、MUPPI_W_MIN 以上） */
    uint32_t flashLen;     /* 長さ（128 の倍数） */
    const uint8_t *data;   /* flashLen バイト */
    uint32_t firstBlock;   /* 確認画面用。flashStart から出した値と違えば本体が断る */
    uint32_t blockCount;   /* 確認画面用。flashStart・flashLen から出した値と違えば本体が断る */
    const char *title;     /* 確認画面に出すゲームの名前（UTF-8） */

    /* W2（今は使わない。flags に MUPPI_W_HAS_MAP がなければ見ない） */
    uint32_t mapIndex;     /* 項目番号（1〜7） */
    uint8_t  mapEntry[3];  /* 項目の 3 バイト */
    uint8_t  reserved0;

    /* W3（今は使わない。flags に MUPPI_W_HAS_DIR がなければ見ない） */
    uint32_t dirSlot;      /* 欄の番号（1〜7） */
    const uint8_t *dirRecord;   /* 512 バイト。+0x1BF〜の 26 バイトに日時と MUPPI001 の印 */
} MuppiWritePlan;

/* 計画の形と W1 の範囲を確かめる（本体が使う。ダンパー・ファームの確認とは別に、本体の段で断るため）。
   0 = W1 として受け付けてよい。それ以外は断る理由（下の MUPPI_WE_*）。 */
enum {
    MUPPI_WE_OK = 0,
    MUPPI_WE_FORMAT,      /* 版・大きさ・NULL がおかしい */
    MUPPI_WE_FUTURE,      /* W2・W3 の印が立っている（この本体はまだ書けない） */
    MUPPI_WE_RANGE,       /* 範囲の外・128 の倍数でない */
    MUPPI_WE_MISMATCH     /* firstBlock・blockCount が番地と合わない */
};
int muppi_write_check_w1(const MuppiWritePlan *p);

#endif
