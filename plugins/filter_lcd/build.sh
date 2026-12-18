#!/bin/sh
# filter_lcd.dll（液晶フィルター、画面フィルタープラグインの口 v1）を clang + lld で作る。
# import なし・libc なし。/Brepro で、同じソースからは毎回同じ DLL ができる。
# 出力先は OUT（省略すると ../../dist/plugins）。
set -e
cd "$(dirname "$0")"
OUT=${OUT:-../../dist/plugins}
mkdir -p "$OUT"
clang --target=x86_64-pc-windows-msvc -O2 -ffreestanding -fno-builtin -nostdlib -fuse-ld=lld -shared \
      -mno-stack-arg-probe -Wall -Wextra -Werror -I../../include -Wl,/entry:_DllMainCRTStartup -Wl,/Brepro \
      -o "$OUT/filter_lcd.dll" filter_lcd.c
rm -f "$OUT/filter_lcd.lib"
# テスト（Linux / macOS）：偽の本体で 68 項目。ROM は要らない。
# PREVIEW=フォルダ を付けると、作った絵で見た目の確認用の PPM を書く。
if command -v cc >/dev/null 2>&1; then
  cc -std=c11 -O1 -Wall -Wextra -Werror -I../../include -o /tmp/filter_lcd_test filter_lcd_test.c filter_lcd.c && /tmp/filter_lcd_test
fi
