#!/bin/sh
# muppi.dll（ムッピー：G-MMC1 書き込み、0.1 は画面だけのプレビュー）を clang + lld で作る。
# libc なし。OS の機能は user32・gdi32・comdlg32・kernel32 の決まった関数だけ（import ライブラリは .def から作る）。
# /Brepro で、同じソースからは毎回同じ DLL ができる。出力先は OUT（省略すると ../../dist/plugins）。
# 試し方（Windows）：rundll32 muppi.dll,MuppiPreview
set -e
cd "$(dirname "$0")"
OUT=${OUT:-../../dist/plugins}
mkdir -p "$OUT"
TMP=$(mktemp -d)
for d in user32 gdi32 comdlg32 kernel32; do llvm-dlltool -m i386:x86-64 -d ${d}_min.def -l "$TMP/${d}_min.lib"; done
clang --target=x86_64-pc-windows-msvc -O2 -ffreestanding -fno-builtin -nostdlib -fuse-ld=lld -shared \
      -mno-stack-arg-probe -Wall -Wextra -Werror -Wl,/entry:_DllMainCRTStartup -Wl,/Brepro -Wl,/subsystem:windows \
      -o "$OUT/muppi.dll" muppi_ui.c muppi_plan.c muppi_write.c muppi_title.c muppi_custom.c \
      "$TMP/user32_min.lib" "$TMP/gdi32_min.lib" "$TMP/comdlg32_min.lib" "$TMP/kernel32_min.lib"
rm -rf "$TMP" "$OUT/muppi.lib"
# テスト（Linux / macOS）：計画の決まり。画面は Windows で見る。
if command -v cc >/dev/null 2>&1; then
  cc -std=c11 -O1 -Wall -Wextra -Werror -o /tmp/muppi_plan_test muppi_plan_test.c muppi_plan.c && /tmp/muppi_plan_test
  cc -std=c11 -O1 -Wall -Wextra -Werror -o /tmp/muppi_write_test muppi_write_test.c muppi_write.c && /tmp/muppi_write_test
  cc -std=c11 -O1 -Wall -Wextra -Werror -o /tmp/muppi_title_test muppi_title_test.c muppi_title.c && /tmp/muppi_title_test >/dev/null && echo "muppi_title_test: OK"
  cc -std=c11 -O1 -Wall -Wextra -Werror -o /tmp/muppi_custom_test muppi_custom_test.c muppi_custom.c muppi_plan.c muppi_write.c && /tmp/muppi_custom_test
fi
