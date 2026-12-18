#!/bin/sh
# cart_mbc7.dll（ジャイロ操作：コロコロカービィの MBC7、cart API v1）を clang + lld で作る。
# import なし・libc なし。/Brepro で、同じソースからは毎回同じ DLL ができる。
# 出力先は OUT（省略すると ../../dist/plugins）。
set -e
cd "$(dirname "$0")"
OUT=${OUT:-../../dist/plugins}
mkdir -p "$OUT"
clang --target=x86_64-pc-windows-msvc -O2 -ffreestanding -fno-builtin -nostdlib -fuse-ld=lld -shared \
      -mno-stack-arg-probe -Wall -Wextra -I../../include -Wl,/entry:_DllMainCRTStartup -Wl,/Brepro \
      -o "$OUT/cart_mbc7.dll" cart_mbc7.c
rm -f "$OUT/cart_mbc7.lib"
# テスト（Linux / macOS）：偽のコアで 61 項目。ROM は要らない。
if command -v cc >/dev/null 2>&1; then
  cc -O1 -I../../include -o /tmp/cart_mbc7_test cart_mbc7_test.c && /tmp/cart_mbc7_test
fi
