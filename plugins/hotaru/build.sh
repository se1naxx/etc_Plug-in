#!/bin/sh
# tool_hotaru.dll（ホタル：MusashiIR、実機の赤外線の手紙を受け取る）を clang + lld で作る。作り方はムッピーと同じ。
# libc なし。/Brepro で、同じソースからは毎回同じ DLL ができる。出力先は OUT（省略すると ../../dist/plugins）。
# 試し方（Windows）：rundll32 tool_hotaru.dll,HotaruOpen
set -e
cd "$(dirname "$0")"
OUT=${OUT:-../../dist/plugins}
mkdir -p "$OUT"
TMP=$(mktemp -d)
for d in user32 gdi32 comdlg32 kernel32 setupapi; do llvm-dlltool -m i386:x86-64 -d ${d}_min.def -l "$TMP/${d}_min.lib"; done
clang --target=x86_64-pc-windows-msvc -O2 -ffreestanding -fno-builtin -nostdlib -fuse-ld=lld -shared \
      -mno-stack-arg-probe -Wall -Wextra -Werror -Wl,/entry:_DllMainCRTStartup -Wl,/Brepro -Wl,/subsystem:windows \
      -o "$OUT/tool_hotaru.dll" hotaru_ui.c hotaru_port.c hotaru_proto.c hotaru_pinball.c hotaru_gift.c hotaru_file.c hotaru_games.c \
      "$TMP/user32_min.lib" "$TMP/gdi32_min.lib" "$TMP/comdlg32_min.lib" "$TMP/kernel32_min.lib" "$TMP/setupapi_min.lib"
rm -rf "$TMP" "$OUT/tool_hotaru.lib"
# テスト（Linux / macOS）：行の読み方と文字の表。窓は Windows で見る。
if command -v cc >/dev/null 2>&1; then
  cc -std=c11 -O1 -Wall -Wextra -Werror -o /tmp/hotaru_proto_test hotaru_proto_test.c hotaru_proto.c hotaru_pinball.c hotaru_gift.c hotaru_file.c hotaru_games.c && /tmp/hotaru_proto_test
fi
