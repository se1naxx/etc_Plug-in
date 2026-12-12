/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 KuroiLoliko (MusashiGBProject) */
/* muppi_write.c — 書き込みの計画（MuppiWritePlan）を確かめる。libc なし */
#include "../include/muppi_write.h"

int muppi_write_check_w1(const MuppiWritePlan *p) {
    if (!p || p->version != MUPPI_WRITE_VERSION
        || p->structSize < offsetof(MuppiWritePlan, title) + sizeof(p->title)) return MUPPI_WE_FORMAT;
    if (p->flags & (MUPPI_W_HAS_MAP | MUPPI_W_HAS_DIR)) return MUPPI_WE_FUTURE;
    if (p->flags) return MUPPI_WE_FORMAT;                    /* 知らない印も断る */
    if (!p->data || !p->title || p->flashLen == 0) return MUPPI_WE_FORMAT;
    if ((p->flashStart % MUPPI_W_PAGE) || (p->flashLen % MUPPI_W_PAGE)) return MUPPI_WE_RANGE;
    if (p->flashStart < MUPPI_W_MIN || p->flashStart >= MUPPI_W_END || p->flashLen > MUPPI_W_END - p->flashStart)
        return MUPPI_WE_RANGE;
    uint32_t first = p->flashStart / MUPPI_W_BLOCK;
    uint32_t last = (p->flashStart + p->flashLen - 1) / MUPPI_W_BLOCK;
    if (p->firstBlock != first || p->blockCount != last - first + 1) return MUPPI_WE_MISMATCH;
    return MUPPI_WE_OK;
}
