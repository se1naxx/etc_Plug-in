#!/bin/sh
# dumper_cheapdumperjp.dll（ダンパー：CheapDumperJP、吸い出し機プラグインの口 v1）を clang + lld で作る。
# libc なし。OS の機能は kernel32.dll の 11 個だけ（import ライブラリは .def から作る）。
# 古いファームウェア（CheapDumperJP、500,000 baud）と MusashiRipper（MRP1、1,000,000 baud）の両方と話せる。
# /Brepro で、同じソースからは毎回同じ DLL ができる。出力先は OUT（省略すると ../dist/plugins）。
set -e
cd "$(dirname "$0")"
OUT=${OUT:-../dist/plugins}
mkdir -p "$OUT"
TMP=$(mktemp -d)
llvm-dlltool -m i386:x86-64 -d kernel32_min.def -l "$TMP/kernel32_min.lib"
clang --target=x86_64-pc-windows-msvc -O2 -ffreestanding -fno-builtin -nostdlib -fuse-ld=lld -shared \
      -mno-stack-arg-probe -Wall -Wextra -Werror -I../include -Wl,/entry:_DllMainCRTStartup -Wl,/Brepro \
      -o "$OUT/dumper_cheapdumperjp.dll" cdj_plugin.c cdj_proto.c cdj_mrp1.c mrp1_client.c cdj_port_win32.c "$TMP/kernel32_min.lib"
rm -rf "$TMP" "$OUT/dumper_cheapdumperjp.lib"
# テスト（Linux / macOS）：偽の CheapDumperJP と話させる。実機も ROM も要らない。
if command -v cc >/dev/null 2>&1; then
  cc -std=c11 -O1 -Wall -Wextra -Werror -pthread -I../include -I. -o /tmp/cdj_test \
     cdj_test.c cdj_plugin.c cdj_proto.c cdj_mrp1.c mrp1_client.c cdj_port_test.c
  /tmp/cdj_test
  # MusashiRipper のファームウェアと話させるテスト（MUSASHIRIPPER に MusashiRipper リポジトリの場所を入れたときだけ）
  if [ -n "$MUSASHIRIPPER" ]; then
    MR=$MUSASHIRIPPER
    cc -std=c11 -O1 -Wall -Wextra -Werror -pthread -I../include -I. -I"$MR/firmware/src" -I"$MR/test" -o /tmp/cdj_mrp1_test \
       cdj_mrp1_test.c cdj_plugin.c cdj_proto.c cdj_mrp1.c mrp1_client.c cdj_port_test.c \
       "$MR/firmware/src/mrp1.c" "$MR/firmware/src/gb.c" "$MR/test/fake_cart.c"
    /tmp/cdj_mrp1_test
  fi
fi
