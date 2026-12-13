/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
 * etc_Plug-in: MusashiGB の公式プラグイン集 / official plugins for MusashiGB */
/* cdj_mrp1.h — MusashiRipper（MRP1）のファームウェアと話す部分。
 * mrp1_defs.h・mrp1_client.c/.h は MusashiRipper リポジトリの firmware/src・host と同じもの。 */
#ifndef CDJ_MRP1_H
#define CDJ_MRP1_H
#include "mrp1_client.h"
#include "dumper_plugin.h"

int mr_dump_rom(Mrp1Client *c, const DumperHost *h, uint8_t *buf, uint32_t cap, uint32_t *size);
int mr_dump_save(Mrp1Client *c, const DumperHost *h, uint8_t *buf, uint32_t cap, uint32_t *size);
int mr_dump_clock(Mrp1Client *c, const DumperHost *h, uint8_t *buf, uint32_t cap, uint32_t *size);
int mr_restore(Mrp1Client *c, const DumperHost *h, const uint8_t *data, uint32_t size, uint32_t *written);
int mr_dump_map(Mrp1Client *c, const DumperHost *h, uint8_t *buf, uint32_t cap, uint32_t *size);
int mr_write_flash(Mrp1Client *c, const DumperHost *h, uint32_t start, const uint8_t *data, uint32_t size, uint32_t *written);
int mr_write_map(Mrp1Client *c, const DumperHost *h, const uint8_t *data, uint32_t size, uint32_t *written);

#endif
