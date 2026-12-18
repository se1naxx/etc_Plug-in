#!/bin/sh
# filter_battery.dll（リアル電池、画面フィルタープラグインの口 v1）を clang + lld で作る。
# import なし・libc なし。/Brepro で、同じソースからは毎回同じ DLL ができる。
# 出力先は OUT（省略すると ../../dist/plugins）。MusashiGB 0.8.7 以降で電池が減る（古い本体ではそのままの絵）。
set -e
cd "$(dirname "$0")"
OUT=${OUT:-../../dist/plugins}
mkdir -p "$OUT"
clang --target=x86_64-pc-windows-msvc -O2 -ffreestanding -fno-builtin -nostdlib -fuse-ld=lld -shared \
      -mno-stack-arg-probe -Wall -Wextra -Werror -I../../include -Wl,/entry:_DllMainCRTStartup -Wl,/Brepro \
      -o "$OUT/filter_battery.dll" filter_battery.c
rm -f "$OUT/filter_battery.lib"
# テスト（Linux / macOS）：偽の本体で確かめる。ROM は要らない。
if command -v cc >/dev/null 2>&1; then
  cc -std=c11 -O1 -Wall -Wextra -Werror -I../../include -o /tmp/filter_battery_test filter_battery_test.c filter_battery.c && /tmp/filter_battery_test
fi
