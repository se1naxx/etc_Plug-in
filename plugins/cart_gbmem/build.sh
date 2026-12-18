#!/bin/sh
# cart_gbmem.dll（GB メモリカートリッジ G-MMC1、cart API v1 ＋ 2026-12-11 の追加）を clang + lld で作る。
# import なし・libc なし。/Brepro で、同じソースからは毎回同じ DLL ができる。
# 出力先は OUT（省略すると ../../dist/plugins）。
# ★ emu_cart.h は、ミューズの案（2026-12-11）の写しをこのフォルダーに置いている。本物の sdk に入ったら消す。
set -e
cd "$(dirname "$0")"
OUT=${OUT:-../../dist/plugins}
mkdir -p "$OUT"
clang --target=x86_64-pc-windows-msvc -O2 -ffreestanding -fno-builtin -nostdlib -fuse-ld=lld -shared \
      -mno-stack-arg-probe -Wall -Wextra -I. -I../../include -Wl,/entry:_DllMainCRTStartup -Wl,/Brepro \
      -o "$OUT/cart_gbmem.dll" cart_gbmem.c
rm -f "$OUT/cart_gbmem.lib"
# テスト（Linux / macOS）：偽のコアと、作りものの 1 MB。ROM は要らない。
# GBMEM_ROM に本物の吸い出し（1 MB）を入れると、メニューから 1 本目のゲームを起動するところまで確かめる（研究用）。
if command -v cc >/dev/null 2>&1; then
  cc -O1 -Wall -Wextra -I. -I../../include -o /tmp/cart_gbmem_test cart_gbmem_test.c && /tmp/cart_gbmem_test
fi
