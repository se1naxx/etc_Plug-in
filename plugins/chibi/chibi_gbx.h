/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
 * etc_Plug-in: MusashiGB の公式プラグイン集 / official plugins for MusashiGB */
/* chibi_gbx.h — GBxCart RW v1.3（L1 ファームウェア）と話す層
 *
 * 命令の形は FlashGBX（GPLv3）を読んで理解したもの。コードは写していない（出所は SOURCES.md）。
 * L1 は古い版なので、FlashGBX が fw_ver 1 のときに使う道だけを使う：
 *   - 返事（ACK）を待つのは、待つと決まっている命令だけ
 *   - 一度に読むのは 0x100 バイトまで（1,000,000 baud のとき）
 */
#ifndef CHIBI_GBX_H
#define CHIBI_GBX_H
#include <stdint.h>

#define GBX_BAUD        1000000u
#define GBX_READ_CHUNK  0x100u
#define GBX_READ_MIN    0x40u
#define GBX_READ_LIVES  20u

/* 読み取りの立て直しの記録（ログに出す。中身のバイトは持たない） */
typedef struct GbxReadStat {
    uint32_t chunkMax, retries, lastAddr, lastWant, lastGot;
} GbxReadStat;
extern GbxReadStat gbx_stat;
void gbx_stat_reset(void);

/* 送り方・受け方（COM ポートの層を差し込む） */
typedef struct GbxIo {
    void *ctx;
    int  (*write)(void *ctx, const uint8_t *b, uint32_t n);                  /* 0 = 成功 */
    int  (*read)(void *ctx, uint8_t *b, uint32_t cap, uint32_t waitMs);      /* 来たバイト数、-1 = 失敗 */
    uint64_t (*now)(void *ctx);
} GbxIo;

typedef struct GbxInfo {
    uint8_t  pcb;       /* 4 = v1.3 */
    uint8_t  ofw;       /* 公式ファームの版。L ファームなら 0 */
    char     cfwId;     /* 'L' */
    uint16_t fwVer;     /* 1 = L1 */
    uint32_t fwTs;      /* ファームを作った時刻 */
} GbxInfo;

#define GBX_OK            0
#define GBX_E_IO         -1   /* 送れない・受け取れない */
#define GBX_E_TIMEOUT    -2   /* 返事が来ない */
#define GBX_E_BADREPLY   -3   /* 返事の形が違う */

/* 版を問い合わせる。機械には問い合わせしか送らない。 */
int gbx_query(const GbxIo *io, GbxInfo *out);
/* v1.3 で L1 ならば 1 */
int gbx_info_supported(const GbxInfo *inf);

/* ゲームボーイのモード（5V）にして、読み書きの準備をする */
int gbx_mode_dmg(const GbxIo *io);
/* カートの MBC を初めの状態に戻す（返事を待つ） */
int gbx_mbc_reset(const GbxIo *io);
/* カートの番地に 1 バイト書く（MBC の切り替えなど） */
int gbx_cart_write(const GbxIo *io, uint32_t addr, uint8_t v);
/* ROM の側（0x0000〜0x7FFF）を読む */
int gbx_rom_read(const GbxIo *io, uint32_t addr, uint8_t *buf, uint32_t len);
/* RAM の側（0xA000〜0xBFFF）を読む。addr は 0xA000 からのずれ */
/* MBC7 の EEPROM を 32 バイトずつ読む（読むだけ。書く命令は使わない） */
/* モードの命令だけを送る（FlashGBX のセーブの準備と同じ） */
int gbx_mode_dmg_only(const GbxIo *io);
/* RAM 側（0xA000〜）へ、CS の線を出しながら 1 バイト書く（TAMA5 の命令の口）。返事を待つ */
int gbx_sram_write(const GbxIo *io, uint32_t addr, uint8_t v);
int gbx_mbc7_eeprom_read(const GbxIo *io, uint8_t *buf, uint32_t len);
int gbx_mbc7_eeprom_read_way(const GbxIo *io, int way, uint8_t *buf, uint32_t len);
int gbx_ram_read(const GbxIo *io, uint32_t addr, uint8_t *buf, uint32_t len);

/* 機械の変数を決める（size は 1・2・4） */
int gbx_set_var(const GbxIo *io, uint8_t size, uint32_t key, uint32_t val);
/* GB メモリのフラッシュに、機械の側から n バイト（128 まで）を書かせる。
 * 番地（ADDRESS）と長さ（TRANSFER_SIZE）は先に決めておく。返事（01 か 03）を待つ */
int gbx_mmsa_write(const GbxIo *io, const uint8_t *data, uint32_t n);

/* テスト用：命令の番号（偽の機械が使う） */
enum {
    GBX_CMD_QUERY_FW_INFO   = 0xA1,
    GBX_CMD_SET_MODE_DMG    = 0xA3,
    GBX_CMD_SET_VOLTAGE_5V  = 0xA5,
    GBX_CMD_SET_VARIABLE    = 0xA6,
    GBX_CMD_DMG_CART_READ   = 0xB1,
    GBX_CMD_DMG_CART_WRITE  = 0xB2,
    GBX_CMD_DMG_CART_WRITE_SRAM = 0xB3,
    GBX_CMD_DMG_MBC_RESET   = 0xB4,
    GBX_CMD_DMG_MBC7_READ_EEPROM = 0xB5,
    GBX_CMD_DMG_MMSA_WRITE  = 0xB7,
    GBX_CMD_OFW_FW_VER      = 0x56,
    GBX_CMD_OFW_PCB_VER     = 0x68,
};
/* 変数（大きさ、番号） */
enum {
    GBX_VAR32_ADDRESS        = 0x00,
    GBX_VAR16_TRANSFER_SIZE  = 0x00,
    GBX_VAR8_CART_MODE       = 0x00,
    GBX_VAR8_DMG_ACCESS_MODE = 0x01,
    GBX_VAR8_FLASH_WE_PIN    = 0x04,
    GBX_VAR8_FLASH_PULSE_RESET = 0x05,
    GBX_VAR8_FLASH_CMDS_BANK1  = 0x06,
    GBX_VAR8_FLASH_DOUBLE_DIE  = 0x0A,
    GBX_VAR8_DMG_READ_CS     = 0x08,
    GBX_VAR8_DMG_WRITE_CS    = 0x09,
    GBX_VAR8_DMG_READ_METHOD = 0x0B,
};
#define GBX_ACCESS_ROM_READ 1
#define GBX_ACCESS_RAM_READ 3

#endif
