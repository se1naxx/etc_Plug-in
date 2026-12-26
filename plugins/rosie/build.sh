#!/bin/sh
# tool_rosie.dll（ロージー：耳まもり）を clang + lld で作る。作り方はホタルと同じ。libc なし、/Brepro。
# 出力先は OUT（省略すると ../../dist/plugins）。絵を変えた時は、先に art/draw.py を動かす。
set -e
cd "$(dirname "$0")"
OUT=${OUT:-../../dist/plugins}
mkdir -p "$OUT"
TMP=$(mktemp -d)
for d in user32 gdi32 kernel32; do llvm-dlltool -m i386:x86-64 -d ${d}_min.def -l "$TMP/${d}_min.lib"; done
clang --target=x86_64-pc-windows-msvc -O2 -ffreestanding -fno-builtin -nostdlib -fuse-ld=lld -shared \
      -mno-stack-arg-probe -Wall -Wextra -Werror -Wl,/entry:_DllMainCRTStartup -Wl,/Brepro -Wl,/subsystem:windows \
      -o "$OUT/tool_rosie.dll" rosie_ui.c "$TMP/user32_min.lib" "$TMP/gdi32_min.lib" "$TMP/kernel32_min.lib"
rm -rf "$TMP" "$OUT/tool_rosie.lib"
# テスト（Linux / macOS）：目もりと線の計算、絵のデータ。窓は Windows で見る。
if command -v cc >/dev/null 2>&1; then
  cc -std=c11 -O1 -Wall -Wextra -Werror -o /tmp/rosie_test rosie_test.c && /tmp/rosie_test
fi
