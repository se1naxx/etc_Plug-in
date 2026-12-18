/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
 * etc_Plug-in: MusashiGB の公式プラグイン集 / official plugins for MusashiGB */
/* chibi_gbx.c — GBxCart RW v1.3（L1 ファームウェア）と話す層。説明は chibi_gbx.h */
#include "chibi_gbx.h"

#define WAIT_QUERY_MS 200u
#define WAIT_READ_MS  1000u

/* 来た分を捨てる（前のセッションの残り） */
static void drain(const GbxIo *io) {
    uint8_t junk[64];
    for (int i = 0; i < 64; i++)
        if (io->read(io->ctx, junk, sizeof junk, 0) <= 0) return;
}

static int send(const GbxIo *io, const uint8_t *b, uint32_t n) {
    return io->write(io->ctx, b, n) == 0 ? GBX_OK : GBX_E_IO;
}
static int send1(const GbxIo *io, uint8_t c) { return send(io, &c, 1); }

/* ちょうど n バイト受け取る。waitMs を過ぎたら TIMEOUT */
static int recv_exact(const GbxIo *io, uint8_t *b, uint32_t n, uint32_t waitMs) {
    uint64_t end = io->now(io->ctx) + waitMs;
    while (n) {
        uint64_t t = io->now(io->ctx);
        if (t > end) return GBX_E_TIMEOUT;
        /* 待ち時間はいつも同じ値で渡す（Windows の層が設定をし直さずに済む） */
        int r = io->read(io->ctx, b, n, 50);
        if (r < 0) return GBX_E_IO;
        b += r; n -= (uint32_t)r;
    }
    return GBX_OK;
}

static void be32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v; }

int gbx_query(const GbxIo *io, GbxInfo *out) {
    uint8_t b[8];
    int r;
    for (uint32_t i = 0; i < sizeof *out; i++) ((uint8_t *)out)[i] = 0;
    drain(io);
    if ((r = send1(io, GBX_CMD_OFW_PCB_VER))) return r;
    if ((r = recv_exact(io, b, 1, WAIT_QUERY_MS))) return r;
    out->pcb = b[0];
    if ((r = send1(io, GBX_CMD_OFW_FW_VER))) return r;
    if ((r = recv_exact(io, b, 1, WAIT_QUERY_MS))) return r;
    out->ofw = b[0];
    if (out->pcb < 5 && out->ofw > 0) return GBX_OK;   /* 公式ファーム（R）。ここで止める */
    if ((r = send1(io, GBX_CMD_QUERY_FW_INFO))) return r;
    if ((r = recv_exact(io, b, 1, WAIT_QUERY_MS))) return r;
    if (b[0] != 8) return GBX_E_BADREPLY;
    if ((r = recv_exact(io, b, 8, WAIT_QUERY_MS))) return r;
    out->cfwId = (char)b[0];
    out->fwVer = (uint16_t)(b[1] << 8 | b[2]);
    if (b[3] != out->pcb) return GBX_E_BADREPLY;
    out->fwTs = (uint32_t)b[4] << 24 | (uint32_t)b[5] << 16 | (uint32_t)b[6] << 8 | b[7];
    return GBX_OK;
}

int gbx_info_supported(const GbxInfo *inf) {
    return inf->pcb == 4 && inf->ofw == 0 && inf->cfwId == 'L' && inf->fwVer == 1;
}

int gbx_set_var(const GbxIo *io, uint8_t size, uint32_t key, uint32_t val) {
    uint8_t b[10];
    b[0] = GBX_CMD_SET_VARIABLE; b[1] = size;
    be32(b + 2, key); be32(b + 6, val);
    return send(io, b, sizeof b);
}

/* カートの MBC を初めの状態に戻す（カートのリセットの線）。これだけは返事を待つ（FlashGBX も待つ） */
int gbx_mbc_reset(const GbxIo *io) {
    uint8_t ack;
    int r = send1(io, GBX_CMD_DMG_MBC_RESET);
    if (!r) r = recv_exact(io, &ack, 1, WAIT_READ_MS);
    if (r) return r;
    return (ack == 0x01 || ack == 0x03) ? GBX_OK : GBX_E_BADREPLY;
}

int gbx_mode_dmg_only(const GbxIo *io) { return send1(io, GBX_CMD_SET_MODE_DMG); }

int gbx_mode_dmg(const GbxIo *io) {
    int r;
    if ((r = send1(io, GBX_CMD_SET_MODE_DMG))) return r;
    if ((r = send1(io, GBX_CMD_SET_VOLTAGE_5V))) return r;
    if ((r = gbx_set_var(io, 1, GBX_VAR8_DMG_READ_METHOD, 1))) return r;
    if ((r = gbx_set_var(io, 1, GBX_VAR8_CART_MODE, 1))) return r;
    if ((r = gbx_set_var(io, 4, GBX_VAR32_ADDRESS, 0))) return r;
    if ((r = gbx_mbc_reset(io))) return r;
    if ((r = gbx_set_var(io, 1, GBX_VAR8_DMG_READ_CS, 0))) return r;
    return gbx_set_var(io, 1, GBX_VAR8_DMG_WRITE_CS, 0);
}

int gbx_cart_write(const GbxIo *io, uint32_t addr, uint8_t v) {
    uint8_t b[6];
    b[0] = GBX_CMD_DMG_CART_WRITE; be32(b + 1, addr); b[5] = v;
    return send(io, b, sizeof b);
}

int gbx_sram_write(const GbxIo *io, uint32_t addr, uint8_t v) {
    int r;
    uint8_t ack;
    if ((r = gbx_set_var(io, 1, GBX_VAR8_DMG_WRITE_CS, 1))) return r;
    if ((r = gbx_set_var(io, 4, GBX_VAR32_ADDRESS, addr))) return r;
    if ((r = gbx_set_var(io, 2, GBX_VAR16_TRANSFER_SIZE, 1))) return r;
    if ((r = send1(io, GBX_CMD_DMG_CART_WRITE_SRAM))) return r;
    if ((r = send1(io, v))) return r;
    if ((r = recv_exact(io, &ack, 1, WAIT_READ_MS))) return r;
    return (ack == 0x01 || ack == 0x03) ? GBX_OK : GBX_E_BADREPLY;
}

/* 途中まで来たら、来た分の数を返す（読み直しの判断に使う） */
static int recv_some(const GbxIo *io, uint8_t *b, uint32_t n, uint32_t waitMs, uint32_t *got) {
    uint64_t end = io->now(io->ctx) + waitMs;
    *got = 0;
    while (*got < n) {
        if (io->now(io->ctx) > end) return GBX_E_TIMEOUT;
        int r = io->read(io->ctx, b + *got, n - *got, 50);
        if (r < 0) return GBX_E_IO;
        *got += (uint32_t)r;
    }
    return GBX_OK;
}

GbxReadStat gbx_stat;

static int read_setup(const GbxIo *io, uint32_t addr, uint8_t mode, uint32_t chunk) {
    int r;
    if ((r = gbx_set_var(io, 2, GBX_VAR16_TRANSFER_SIZE, chunk))) return r;
    if ((r = gbx_set_var(io, 4, GBX_VAR32_ADDRESS, addr))) return r;
    return gbx_set_var(io, 1, GBX_VAR8_DMG_ACCESS_MODE, mode);
}

/* 番地を決めて、0x100 ずつ読む（番地は機械の側で進む）。
 * 途中で足りなかったら、FlashGBX と同じ考え方で立て直す：
 * 残りを捨てて少し待ち、読む量を半分（64 まで）にして、足りなかった所から決め直す。 */
static int read_run(const GbxIo *io, uint32_t addr, uint8_t mode, uint8_t *buf, uint32_t len) {
    int r;
    uint32_t chunk = len < gbx_stat.chunkMax ? len : gbx_stat.chunkMax;
    if ((r = read_setup(io, addr, mode, chunk))) return r;
    while (len) {
        uint32_t n = len < chunk ? len : chunk, got = 0;
        if (n != chunk) {
            chunk = n;
            if ((r = gbx_set_var(io, 2, GBX_VAR16_TRANSFER_SIZE, chunk))) return r;
        }
        if ((r = send1(io, GBX_CMD_DMG_CART_READ))) return r;
        r = recv_some(io, buf, n, WAIT_READ_MS, &got);
        if (r == GBX_E_TIMEOUT) {
            gbx_stat.lastAddr = addr; gbx_stat.lastWant = n; gbx_stat.lastGot = got;
            if (gbx_stat.retries >= GBX_READ_LIVES) return r;
            gbx_stat.retries++;
            uint64_t t = io->now(io->ctx) + 300;
            while (io->now(io->ctx) < t) drain(io);
            drain(io);
            if (gbx_stat.chunkMax > GBX_READ_MIN) gbx_stat.chunkMax >>= 1;
            chunk = len < gbx_stat.chunkMax ? len : gbx_stat.chunkMax;
            if ((r = read_setup(io, addr, mode, chunk))) return r;
            continue;
        }
        if (r) return r;
        buf += n; len -= n; addr += n;
    }
    return GBX_OK;
}

void gbx_stat_reset(void) {
    gbx_stat.chunkMax = GBX_READ_CHUNK;
    gbx_stat.retries = 0; gbx_stat.lastAddr = 0; gbx_stat.lastWant = 0; gbx_stat.lastGot = 0;
}

int gbx_rom_read(const GbxIo *io, uint32_t addr, uint8_t *buf, uint32_t len) {
    return read_run(io, addr, GBX_ACCESS_ROM_READ, buf, len);
}

/* way：0 = 32 バイトずつ・番地は最初に一度（FlashGBX と同じ）
 *      1 = 2 バイト（1 語）ずつ・番地は最初に一度
 *      2 = 32 バイトずつ・毎回バイトの番地を決め直す
 *      3 = 32 バイトずつ・毎回語の番地（バイトの半分）を決め直す
 *      4 = 16 バイトずつ・番地は最初に一度 */
int gbx_mbc7_eeprom_read_way(const GbxIo *io, int way, uint8_t *buf, uint32_t len) {
    int r;
    uint32_t step = way == 1 ? 2 : way == 4 ? 16 : 32;
    if ((r = gbx_set_var(io, 2, GBX_VAR16_TRANSFER_SIZE, step))) return r;
    if ((r = gbx_set_var(io, 4, GBX_VAR32_ADDRESS, 0))) return r;
    for (uint32_t o = 0; o < len; o += step) {
        if (way == 2 && (r = gbx_set_var(io, 4, GBX_VAR32_ADDRESS, o))) return r;
        if (way == 3 && (r = gbx_set_var(io, 4, GBX_VAR32_ADDRESS, o / 2))) return r;
        if ((r = send1(io, GBX_CMD_DMG_MBC7_READ_EEPROM))) return r;
        if ((r = recv_exact(io, buf + o, step, WAIT_READ_MS + step * 20))) return r;
    }
    return GBX_OK;
}

int gbx_mbc7_eeprom_read(const GbxIo *io, uint8_t *buf, uint32_t len) {
    return gbx_mbc7_eeprom_read_way(io, 0, buf, len);
}

int gbx_ram_read(const GbxIo *io, uint32_t addr, uint8_t *buf, uint32_t len) {
    int r = gbx_set_var(io, 1, GBX_VAR8_DMG_READ_CS, 1);
    if (r) return r;
    r = read_run(io, 0xA000u + addr, GBX_ACCESS_RAM_READ, buf, len);
    int r2 = gbx_set_var(io, 1, GBX_VAR8_DMG_READ_CS, 0);
    return r ? r : r2;
}

int gbx_mmsa_write(const GbxIo *io, const uint8_t *data, uint32_t n) {
    int r;
    uint8_t ack;
    if ((r = send1(io, GBX_CMD_DMG_MMSA_WRITE))) return r;
    if ((r = send(io, data, n))) return r;
    if ((r = recv_exact(io, &ack, 1, WAIT_READ_MS))) return r;
    return (ack == 0x01 || ack == 0x03) ? GBX_OK : GBX_E_BADREPLY;
}
