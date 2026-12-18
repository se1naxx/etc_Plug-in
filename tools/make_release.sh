#!/bin/sh
# 配る zip を作る：dist/etc_Plug-in-v<版>.zip
#   中身：README_etc_Plug-in.txt / README_etc_Plug-in_EN.txt（zip を開くとすぐ見える）と plugins/*.dll
#   使い方：sh tools/make_release.sh 1.2            （ジャイロ操作＋ダンパー）
#           sh tools/make_release.sh 1.2 --no-dumper（ダンパーなし）
# README の改行は Windows 用（CRLF）、文字は UTF-8（BOM 付き）にする。
set -e
cd "$(dirname "$0")/.."
VER=${1:?版を指定してください（例：1.0）}
DUMPER=1; [ "$2" = "--no-dumper" ] && DUMPER=0
NAME=etc_Plug-in-v$VER
STAGE=$(mktemp -d)/$NAME
mkdir -p "$STAGE/plugins" dist
OUT="$STAGE/plugins" sh plugins/cart_mbc7/build.sh
[ $DUMPER = 1 ] && OUT="$STAGE/plugins" sh plugins/dumper_musashi/build.sh
MD5_CART=$(md5sum "$STAGE/plugins/cart_mbc7.dll" | cut -d' ' -f1)
MD5_CDJ=$([ $DUMPER = 1 ] && md5sum "$STAGE/plugins/dumper_musashi.dll" | cut -d' ' -f1 || echo -)
for f in README_etc_Plug-in.txt README_etc_Plug-in_EN.txt; do
  if [ $DUMPER = 1 ]; then FILTER='s/^#DUMPER#//'; else FILTER='/^#DUMPER#/d'; fi
  { printf '\357\273\277'; sed -e "$FILTER" -e "s/@VERSION@/$VER/" -e "s/@MD5_CART@/$MD5_CART/" -e "s/@MD5_CDJ@/$MD5_CDJ/" "tools/release/$f" | sed 's/$/\r/'; } > "$STAGE/$f"
done
rm -f "dist/$NAME.zip"
(cd "$STAGE" && TZ=UTC touch -t 202601010000 README_etc_Plug-in*.txt plugins plugins/*.dll && zip -q -X -r "$OLDPWD/dist/$NAME.zip" README_etc_Plug-in.txt README_etc_Plug-in_EN.txt plugins)
rm -rf "$(dirname "$STAGE")"
echo "dist/$NAME.zip"; unzip -l "dist/$NAME.zip"; md5sum "dist/$NAME.zip"
