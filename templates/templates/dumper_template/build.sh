#!/bin/sh
# dumper_template.dll を clang + lld で作り、テストを動かす（Linux / macOS）。
# 自分のプラグインでは、ファイル名を dumper_<名前> に変えてください。
set -e
cd "$(dirname "$0")"
clang --target=x86_64-pc-windows-msvc -O2 -ffreestanding -fno-builtin -nostdlib -fuse-ld=lld -shared \
      -mno-stack-arg-probe -Wall -Wextra -Wl,/entry:_DllMainCRTStartup -Wl,/Brepro \
      -o dumper_template.dll dumper_template.c
rm -f dumper_template.lib
if command -v cc >/dev/null 2>&1; then
  cc -O1 -Wall -Wextra -o /tmp/dumper_template_test dumper_template_test.c && /tmp/dumper_template_test
fi
