#!/bin/sh
# dumper_cheapdumperjp.dll（ダンパー：CheapDumperJP、吸い出し機プラグインの口 v1）を clang + lld で作る。
# libc なし。OS の機能は kernel32.dll の 10 個だけ（import ライブラリは .def から作る）。
# /Brepro で、同じソースからは毎回同じ DLL ができる。出力先は OUT（省略すると ../dist/plugins）。
set -e
cd "$(dirname "$0")"
OUT=${OUT:-../dist/plugins}
mkdir -p "$OUT"
TMP=$(mktemp -d)
llvm-dlltool -m i386:x86-64 -d kernel32_min.def -l "$TMP/kernel32_min.lib"
clang --target=x86_64-pc-windows-msvc -O2 -ffreestanding -fno-builtin -nostdlib -fuse-ld=lld -shared \
      -mno-stack-arg-probe -Wall -Wextra -Werror -I../include -Wl,/entry:_DllMainCRTStartup -Wl,/Brepro \
      -o "$OUT/dumper_cheapdumperjp.dll" cdj_plugin.c cdj_proto.c cdj_port_win32.c "$TMP/kernel32_min.lib"
rm -rf "$TMP" "$OUT/dumper_cheapdumperjp.lib"
# テスト（Linux / macOS）：偽の CheapDumperJP と話させる（84 項目）。実機も ROM も要らない。
if command -v cc >/dev/null 2>&1; then
  cc -std=c11 -O1 -Wall -Wextra -Werror -pthread -I../include -o /tmp/cdj_test \
     cdj_test.c cdj_plugin.c cdj_proto.c cdj_port_test.c
  /tmp/cdj_test
fi
