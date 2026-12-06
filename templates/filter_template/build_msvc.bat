@echo off
rem "x64 Native Tools Command Prompt for VS" で実行します。C ランタイムを使わない DLL を作ります。
cl /nologo /O2 /GS- /W3 /c filter_template.c
link /nologo /DLL /NODEFAULTLIB /ENTRY:_DllMainCRTStartup /OUT:filter_template.dll filter_template.obj
