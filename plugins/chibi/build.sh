#!/bin/sh
# dumper_chibi.dll（チビ：GBxCart RW v1.3 用、吸い出し機プラグインの口 v1）を clang + lld で作る。
# libc なし。COM ポートの層はムサシダンパーのもの（../dumper_musashi/）を使う。
# /Brepro で、同じソースからは毎回同じ DLL ができる。出力先は OUT（省略すると ../../dist/plugins）。
set -e
cd "$(dirname "$0")"
OUT=${OUT:-../../dist/plugins}
MD=../dumper_musashi
mkdir -p "$OUT"
TMP=$(mktemp -d)
llvm-dlltool -m i386:x86-64 -d "$MD/kernel32_min.def" -l "$TMP/kernel32_min.lib"
clang --target=x86_64-pc-windows-msvc -O2 -ffreestanding -fno-builtin -nostdlib -fuse-ld=lld -shared \
      -mno-stack-arg-probe -Wall -Wextra -Werror -I../../include -I"$MD" -Wl,/entry:_DllMainCRTStartup -Wl,/Brepro \
      -o "$OUT/dumper_chibi.dll" chibi_plugin.c chibi_gbx.c "$MD/cdj_port_win32.c" "$MD/cdj_proto.c" "$TMP/kernel32_min.lib"
rm -rf "$TMP" "$OUT/dumper_chibi.lib"
# テスト（Linux / macOS）：偽の GBxCart RW（L1）と偽のカートで確かめる。実機も ROM も要らない。
if command -v cc >/dev/null 2>&1; then
  cc -std=c11 -O1 -Wall -Wextra -Werror -pthread -I../../include -I. -I"$MD" -o /tmp/chibi_test \
     chibi_test.c chibi_plugin.c chibi_gbx.c "$MD/cdj_port_test.c"
  /tmp/chibi_test
fi
