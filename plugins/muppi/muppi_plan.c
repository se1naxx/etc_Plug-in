/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
 * etc_Plug-in: MusashiGB の公式プラグイン集 / official plugins for MusashiGB */
/* muppi_plan.c — ムッピーの計画の決まり（muppi_plan.h）。
 * カートの種類の判定は、リコの「GB メモリカートリッジに入る国内タイトル一覧」（2026-12-09）の決まりと同じ：
 *   ROM のみ・MBC1・MBC2・MBC5 は書ける。MBC3 は書けるが時計は動かない。
 *   MBC1M（何本入り）・振動つき MBC5 は要確認。HuC1・HuC3・TAMA5・MMM01・MBC6・MBC7・カメラは書けない。
 * どれも G-MMC1 の実物で確かめるまでは「予定」。 */
#include "muppi_plan.h"
#include "muppi_lang.h"

int muppi_en;   /* 0 = 日本語、1 = 英語（本体の設定。ムッピーの窓を開くときに決める） */

static uint32_t ram_size(uint8_t c) {
    switch (c) { case 1: return 2048; case 2: return 8192; case 3: return 32768; case 4: return 131072; case 5: return 65536; default: return 0; }
}

static void judge(MuppiRom *r) {
    uint8_t t = r->type;
    r->compat = MUPPI_OK; r->note = "";
    switch (t) {
    case 0x00: case 0x08: case 0x09: r->mapper = TR("ROM のみ", "ROM only"); break;
    case 0x01: case 0x02: case 0x03: r->mapper = "MBC1"; break;
    case 0x05: case 0x06:            r->mapper = "MBC2"; break;
    case 0x0F: case 0x10: case 0x11: case 0x12: case 0x13:
        r->mapper = "MBC3";
        if (t == 0x0F || t == 0x10) { r->compat = MUPPI_WARN; r->note = TR("時計は動きません", "The clock won't run"); }
        break;
    case 0x19: case 0x1A: case 0x1B: r->mapper = "MBC5"; break;
    case 0x1C: case 0x1D: case 0x1E:
        r->mapper = TR("MBC5＋振動", "MBC5 + rumble"); r->compat = MUPPI_WARN; r->note = TR("振動はしません（動くかは要確認）", "No rumble (whether it runs needs checking)"); break;
    case 0x0B: case 0x0C: case 0x0D: r->mapper = "MMM01"; r->compat = MUPPI_NG; r->note = TR("何本入りのカートは書けません", "Multi-game carts can't be written"); break;
    case 0x20: r->mapper = "MBC6"; r->compat = MUPPI_NG; r->note = TR("G-MMC1 では動かせません", "Won't run on a G-MMC1"); break;
    case 0x22: r->mapper = "MBC7"; r->compat = MUPPI_NG; r->note = TR("傾きセンサーのカートは書けません", "Tilt-sensor carts can't be written"); break;
    case 0xFC: r->mapper = TR("カメラ", "Camera"); r->compat = MUPPI_NG; r->note = TR("G-MMC1 では動かせません", "Won't run on a G-MMC1"); break;
    case 0xFD: r->mapper = "TAMA5"; r->compat = MUPPI_NG; r->note = TR("G-MMC1 では動かせません", "Won't run on a G-MMC1"); break;
    case 0xFE: r->mapper = "HuC3"; r->compat = MUPPI_NG; r->note = TR("G-MMC1 では動かせません", "Won't run on a G-MMC1"); break;
    case 0xFF: r->mapper = "HuC1"; r->compat = MUPPI_NG; r->note = TR("G-MMC1 では動かせません", "Won't run on a G-MMC1"); break;
    default:   r->mapper = TR("不明", "Unknown"); r->compat = MUPPI_NG; r->note = TR("知らないカートの種類です", "Unknown cartridge type"); break;
    }
}

int muppi_rom_info(const uint8_t *rom, uint32_t size, MuppiRom *out) {
    for (unsigned i = 0; i < sizeof *out; i++) ((uint8_t *)out)[i] = 0;
    if (!rom || size < 0x8000) return 0;
    const uint8_t *h = rom + 0x100;
    uint8_t x = 0;
    for (int i = 0x34; i <= 0x4C; i++) x = (uint8_t)(x - h[i] - 1);
    out->headerOk = x == h[0x4D];
    out->cgb = (h[0x43] & 0x80) != 0;
    int len = out->cgb ? 15 : 16, n = 0;
    for (int i = 0; i < len; i++) {
        uint8_t c = h[0x34 + i];
        if (c < 0x20 || c >= 0x7F) break;
        out->title[n++] = (char)c;
    }
    while (n && out->title[n - 1] == ' ') n--;
    out->title[n] = 0;
    out->type = h[0x47];
    out->romSize = size;
    out->ramSize = out->type == 0x05 || out->type == 0x06 ? 512 : ram_size(h[0x49]);
    out->blocks = (uint8_t)((size + MUPPI_BLOCK_SIZE - 1) / MUPPI_BLOCK_SIZE);
    if (!out->blocks) out->blocks = 1;
    out->saveUnits = (uint8_t)((out->ramSize + MUPPI_SAVE_UNIT - 1) / MUPPI_SAVE_UNIT);
    judge(out);
    return 1;
}

void muppi_fix_header(uint8_t *rom) {
    uint8_t *h = rom + 0x100, x = 0;
    for (int i = 0x34; i <= 0x4C; i++) x = (uint8_t)(x - h[i] - 1);
    h[0x4D] = x;
}

static void name_from_title(char *dst, const char *title) {
    int i = 0;
    for (; title[i] && i < 32; i++) dst[i] = title[i];
    dst[i] = 0;
}

int muppi_plan_add(MuppiPlan *p, const MuppiRom *r) {
    if (p->count >= MUPPI_MAX_TITLES) return 0;
    p->games[p->count] = *r; p->at[p->count] = 0; p->muppi[p->count] = 0;
    name_from_title(p->names[p->count], r->title[0] ? r->title : "GAME");
    p->count++;
    return 1;
}

void muppi_plan_remove(MuppiPlan *p, int i) {
    if (i < 0 || i >= p->count) return;
    for (int k = i; k + 1 < p->count; k++) {
        p->games[k] = p->games[k + 1]; p->at[k] = p->at[k + 1]; p->muppi[k] = p->muppi[k + 1];
        for (int c = 0; c < (int)sizeof p->names[0]; c++) p->names[k][c] = p->names[k + 1][c];
    }
    p->count--;
    p->at[p->count] = 0; p->muppi[p->count] = 0;
}

void muppi_plan_move(MuppiPlan *p, int i, int to) {
    if (i < 0 || i >= p->count || to < 0 || to >= p->count || i == to) return;
    MuppiRom g = p->games[i]; char nm[sizeof p->names[0]]; uint8_t mu = p->muppi[i];
    for (int c = 0; c < (int)sizeof p->names[0]; c++) nm[c] = p->names[i][c];
    int step = to > i ? 1 : -1;
    for (int k = i; k != to; k += step) {
        p->games[k] = p->games[k + step]; p->muppi[k] = p->muppi[k + step];
        for (int c = 0; c < (int)sizeof p->names[0]; c++) p->names[k][c] = p->names[k + step][c];
    }
    p->games[to] = g; p->muppi[to] = mu;
    for (int c = 0; c < (int)sizeof p->names[0]; c++) p->names[to][c] = nm[c];
    for (int k = 0; k < MUPPI_MAX_TITLES; k++) p->at[k] = 0;   /* 並べ替えたら全部を置き直す（書き直す） */
}

void muppi_layout(const MuppiPlan *p, MuppiLayout *o) {
    for (unsigned i = 0; i < sizeof *o; i++) ((uint8_t *)o)[i] = 0;
    int first = p->mode == MUPPI_MODE_MENU ? 1 : 0;
    int b = first, s = 0;
    int useRes = p->mode == MUPPI_MODE_MENU;   /* メニューに未登録のブロックは飛ばす（消す命令がないので上に書けない） */
    for (int g = 0; g < p->count; g++) {
        if (useRes && p->at[g] && p->at[g] >= b) { b = p->at[g]; goto placed; }   /* カートで読んだゲーム：本当の場所 */
        for (;;) {   /* g が入る、未登録を含まない続いたブロックを探す */
            int ok = 1;
            for (int k = 0; k < p->games[g].blocks && b + k < MUPPI_BLOCKS; k++) if (useRes && p->reserved[b + k]) { ok = 0; b = b + k + 1; break; }
            if (ok) break;
        }
    placed:
        o->blockOf[g] = (uint8_t)b;
        b += p->games[g].blocks;
        s += p->games[g].saveUnits;
    }
    o->usedBlocks = b;
    o->freeBlocks = MUPPI_BLOCKS - b;
    if (useRes) for (int k = b; k < MUPPI_BLOCKS; k++) if (p->reserved[k]) o->freeBlocks--;
    o->usedSaveUnits = s;
    o->freeSaveUnits = MUPPI_SAVE_UNITS - s;
    for (int g = 0; g < p->count; g++)
        if (p->games[g].compat == MUPPI_NG) { o->error = TR("書けないカートの種類のゲームがあります", "A game uses a cartridge type that can't be written"); return; }
    if (p->count == 0) { o->error = TR("ゲームがありません", "No games"); return; }
    if (p->mode == MUPPI_MODE_DIRECT && p->count != 1) { o->error = TR("直接起動は 1 本だけです", "Direct start takes only one game"); return; }
    if (p->mode == MUPPI_MODE_MENU && p->count > MUPPI_MAX_TITLES) { o->error = TR("メニューに入るのは 7 本までです", "The menu holds up to 7 games"); return; }
    if (o->freeBlocks < 0) {
        o->error = p->mode == MUPPI_MODE_MENU && p->count == 1 && p->games[0].blocks == 8
                 ? TR("8 ブロックのゲームは「8 ブロック全部で 1 本」で書いてください", "Write an 8-block game with \"One game using all 8 blocks\"")
                 : TR("ブロックが足りません", "Not enough blocks");
        return;
    }
    if (o->freeSaveUnits < 0) { o->error = TR("セーブの場所（128 KB）が足りません", "Not enough save space (128 KB)"); return; }
    for (int g = 0; g < p->count; g++) {
        if (!p->games[g].headerOk) { o->warning = TR("ヘッダーのチェックサムが合わないゲームがあります（書くときに直せます）", "A game's header checksum doesn't match (it can be fixed when writing)"); break; }
        if (p->games[g].compat == MUPPI_WARN) { o->warning = p->games[g].note; break; }
    }
}

static int title_is(const uint8_t *f, const char *t) {
    for (int i = 0; t[i]; i++) if (f[0x134 + i] != (uint8_t)t[i]) return 0;
    return 1;
}

int muppi_flash_menu_kind(const uint8_t *f, uint32_t size) {
    if (!f || size != MUPPI_BLOCKS * MUPPI_BLOCK_SIZE) return MUPPI_MENU_NONE;
    if (title_is(f, "NP M-MENU")) return MUPPI_MENU_STORE;
    if (title_is(f, "MUPPI MENU")) return MUPPI_MENU_CUSTOM;
    return MUPPI_MENU_NONE;
}

int muppi_cart_from_flash(const uint8_t *f, uint32_t size, MuppiPlan *p) {
    for (unsigned i = 0; i < sizeof *p; i++) ((uint8_t *)p)[i] = 0;
    p->mode = MUPPI_MODE_MENU;
    p->menuKind = (uint8_t)muppi_flash_menu_kind(f, size);
    if (p->menuKind == MUPPI_MENU_NONE) return -1;
    int next = 1;
    for (int n = 1; n <= MUPPI_MAX_TITLES; n++) {
        const uint8_t *slot = f + 0x1C000 + 0x200 * n;
        if (slot[0] != n) continue;                      /* 空き（FF）の欄 */
        int blk = slot[1], cnt = slot[3];
        /* すき間（前のゲームのあとを飛ばす）はメニューが受け付ける（2026-12-12 ミューズのシミュレーション）。重なり・逆戻りは断る */
        if (blk < next || cnt < 1 || blk + cnt > MUPPI_BLOCKS) return -2;
        MuppiRom r;
        if (!muppi_rom_info(f + (uint32_t)blk * MUPPI_BLOCK_SIZE, (uint32_t)cnt * MUPPI_BLOCK_SIZE, &r)) return -2;
        int g = p->count;
        p->games[g] = r; p->at[g] = (uint8_t)blk;
        int k = 0; for (; r.title[k] && k < 32; k++) p->names[g][k] = r.title[k];
        p->names[g][k] = 0;
        p->count++;
        next = blk + cnt;
    }
    {   /* ディレクトリにないのに FF ではないブロック（すき間も、最後のゲームのあとも） */
        uint8_t used[MUPPI_BLOCKS] = { 1 };
        for (int n = 1; n <= MUPPI_MAX_TITLES; n++) {
            const uint8_t *slot = f + 0x1C000 + 0x200 * n;
            if (slot[0] != n) continue;
            for (int k = 0; k < slot[3]; k++) used[slot[1] + k] = 1;
        }
        for (int b = 1; b < MUPPI_BLOCKS; b++) {
            if (used[b]) continue;
            for (uint32_t i = 0; i < MUPPI_BLOCK_SIZE; i++) if (f[(uint32_t)b * MUPPI_BLOCK_SIZE + i] != 0xFF) { p->reserved[b] = 1; break; }
        }
    }
    return p->count;
}
