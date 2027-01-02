#!/bin/sh
# chibi_blank.exe（まっさらカートの控え）と chibi_flashid.exe（フラッシュの名前を聞く）と chibi_write.exe（消して書く）を clang + lld で作る。libc なし。
# チビと話す層と COM ポートの層は、チビとムサシダンパーのものをそのまま使う。
set -e
cd "$(dirname "$0")"
OUT=${OUT:-../../dist/tools}
CH=../../plugins/chibi
MD=../../plugins/dumper_musashi
mkdir -p "$OUT"
if command -v cc >/dev/null 2>&1; then
  T=$(mktemp -d)
  cc -std=c11 -O1 -g -fsanitize=address,undefined -Wall -Wextra -Werror -I"$CH" -o "$T/t" blank_test.c blank_core.c "$CH/chibi_gbx.c"
  "$T/t"
  cc -std=c11 -O1 -g -fsanitize=address,undefined -Wall -Wextra -Werror -I"$CH" -o "$T/i" flash_id_test.c flash_id.c "$CH/chibi_gbx.c"
  "$T/i"
  cc -std=c11 -O2 -g -fsanitize=address,undefined -Wall -Wextra -Werror -I"$CH" -o "$T/w" flash_write_test.c flash_write.c blank_core.c "$CH/chibi_gbx.c"
  "$T/w"
  rm -rf "$T"
fi
TMP=$(mktemp -d)
llvm-dlltool -m i386:x86-64 -d kernel32_min.def -l "$TMP/k.lib"
clang --target=x86_64-pc-windows-msvc -O2 -ffreestanding -fno-builtin -nostdlib -fuse-ld=lld \
      -mno-stack-arg-probe -Wall -Wextra -Werror -I../../include -I"$CH" -I"$MD" -Wl,/entry:start -Wl,/subsystem:console -Wl,/Brepro \
      -o "$OUT/chibi_blank.exe" chibi_blank.c blank_core.c "$CH/chibi_gbx.c" "$MD/cdj_port_win32.c" "$MD/cdj_proto.c" "$TMP/k.lib"
clang --target=x86_64-pc-windows-msvc -O2 -ffreestanding -fno-builtin -nostdlib -fuse-ld=lld \
      -mno-stack-arg-probe -Wall -Wextra -Werror -I../../include -I"$CH" -I"$MD" -Wl,/entry:start -Wl,/subsystem:console -Wl,/Brepro \
      -o "$OUT/chibi_flashid.exe" chibi_flashid.c flash_id.c "$CH/chibi_gbx.c" "$MD/cdj_port_win32.c" "$MD/cdj_proto.c" "$TMP/k.lib"
llvm-dlltool -m i386:x86-64 -d ../../plugins/muppi/comdlg32_min.def -l "$TMP/c.lib"
clang --target=x86_64-pc-windows-msvc -O2 -ffreestanding -fno-builtin -nostdlib -fuse-ld=lld \
      -mno-stack-arg-probe -Wall -Wextra -Werror -fshort-wchar -I../../include -I"$CH" -I"$MD" -Wl,/entry:start -Wl,/subsystem:console -Wl,/Brepro \
      -o "$OUT/chibi_write.exe" chibi_write.c flash_write.c flash_id.c blank_core.c "$CH/chibi_gbx.c" "$MD/cdj_port_win32.c" "$MD/cdj_proto.c" "$TMP/k.lib" "$TMP/c.lib"
rm -rf "$TMP"
