#!/bin/sh
# filter_template.dll を clang + lld で作り、テストを動かす（Linux / macOS）。
# 自分のプラグインでは、ファイル名を filter_<名前> に変えてください（全部小文字）。
set -e
cd "$(dirname "$0")"
clang --target=x86_64-pc-windows-msvc -O2 -ffreestanding -fno-builtin -nostdlib -fuse-ld=lld -shared \
      -mno-stack-arg-probe -Wall -Wextra -Wl,/entry:_DllMainCRTStartup -Wl,/Brepro \
      -o filter_template.dll filter_template.c
rm -f filter_template.lib
if command -v cc >/dev/null 2>&1; then
  cc -O1 -Wall -Wextra -o /tmp/filter_template_test filter_template_test.c && /tmp/filter_template_test
fi
