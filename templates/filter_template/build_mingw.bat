@echo off
rem MinGW-w64 で、C ランタイムを使わない DLL を作ります。
gcc -O2 -shared -nostdlib -ffreestanding -fno-builtin -o filter_template.dll filter_template.c -Wl,-e,_DllMainCRTStartup
