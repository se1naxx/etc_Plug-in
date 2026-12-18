#!/bin/sh
# cart_mmm01.dll（MMM01：桃太郎コレクション2 などの何本入りカート、cart API v1）を clang + lld で作る。
# import なし・libc なし。/Brepro で、同じソースからは毎回同じ DLL ができる。
# 出力先は OUT（省略すると ../../dist/plugins）。
set -e
cd "$(dirname "$0")"
OUT=${OUT:-../../dist/plugins}
mkdir -p "$OUT"
clang --target=x86_64-pc-windows-msvc -O2 -ffreestanding -fno-builtin -nostdlib -fuse-ld=lld -shared \
      -mno-stack-arg-probe -Wall -Wextra -I../../include -Wl,/entry:_DllMainCRTStartup -Wl,/Brepro \
      -o "$OUT/cart_mmm01.dll" cart_mmm01.c
rm -f "$OUT/cart_mmm01.lib"
# テスト（Linux / macOS）：偽のコアで 36 項目。ROM は要らない。
if command -v cc >/dev/null 2>&1; then
  cc -O1 -I../../include -o /tmp/cart_mmm01_test cart_mmm01_test.c && /tmp/cart_mmm01_test
fi
