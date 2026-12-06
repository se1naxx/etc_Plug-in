# dumper_cheapdumperjp — ダンパー（CheapDumperJP）/ dumper plugin for CheapDumperJP

```
dumper_cheapdumperjp v1.2 — 吸い出し機 CheapDumperJP のプラグイン
MusashiGB 0.8.3 以降用（吸い出し機プラグインの口 v1）

■ これは何
  吸い出し機 CheapDumperJP（Arduino を使ったカートリッジリーダー）で、ゲームボーイ / ゲームボーイカラーの
  カートリッジから、次のことができるようにするプラグインです。
    ・ROM の吸い出し
    ・セーブの吸い出し（MBC6 の 1 MB 超のセーブ、MBC7 の 256/512 バイトの EEPROM を含む）
    ・時計の吸い出し（MBC3 の時計つきカート）
    ・セーブの書き戻し（MBC6 は未対応）
      ※ 書き戻しには、書き戻しに対応したファームウェアが必要です。対応ファームウェアで、
        MBC7（256 バイト）と通常のセーブ（8 KB）の書き戻しを実機で確かめてあります（2026-12-06）。
        対応していないファームウェアでは、約 15 秒で「ファームウェアが書き戻しに対応していない可能性があります」と出て止まり、
        カートには何も書かれません（実機で確認済み）。
  ROM は入っていません。ご自分で持っているカートリッジに使ってください。

■ 必要なもの
  ・CheapDumperJP と、セーブの吸い出し・書き戻しに対応したファームウェア
    （ファームウェアは GPL-3.0 で、このリポジトリには入っていません）
  ・MusashiGB 0.8.3 以降

■ 入れ方と確かめ方
  1. dumper_cheapdumperjp.dll を、MusashiGB の plugins フォルダにコピーします。
  2. MusashiGB を起動すると、logs\musashigb.log に次の行が出ます。
       dumper plugin: CheapDumperJP 1.2 (API v1)
     「プラグイン」→「プラグイン情報」の「吸い出し機」の欄にも出ます。
  3. 「ROM吸い出し」メニューの「CheapDumperJP（プラグイン）...」から使います。

■ セーブを守る仕組み
  ROM・セーブのファイルを書く、書き戻す前にセーブを退避する（.sav.bak）、書き戻したあとに読み直して
  全バイトを比べる（.verify）、といったことは MusashiGB 本体がします。このプラグインは、吸い出し機と
  話してデータを受け渡すだけです。

■ このフォルダの中身
  cdj_plugin.c        口（dumper_plugin.h）の関数
  cdj_proto.c / .h    CheapDumperJP との通信（包み・流れ・時間切れ・MBC6/MBC7・書き戻しのやり直し）
                      MusashiGB 0.8.2 の組み込みの処理（dumpproto.go）を C に移したもの
  cdj_port.h          COM ポートの層の約束
  cdj_port_win32.c    Windows の COM ポート（500000 baud、8N1、DTR/RTS オン）
  cdj_port_test.c     テスト用のポート（Linux / macOS）
  cdj_test.c          テスト（偽の CheapDumperJP と話す、82 項目。実機も ROM も要らない）
  kernel32_min.def    使う Windows の関数（10 個）。import ライブラリを作るため
  build.sh            ビルド（clang + lld + llvm-dlltool）とテスト。DLL は ../dist/plugins にできます
  同じソースからは、毎回同じ DLL（md5 2ab485d8…）ができます。

■ 吸い出し機のプラグインの作り方
  ../docs/dumper_plugin_guide.md を読んでください。このプラグインが見本です。
```

---

```
dumper_cheapdumperjp v1.2 — plugin for the CheapDumperJP dumper
For MusashiGB 0.8.3 or later (dumper plugin API v1)

What it is
  With the CheapDumperJP dumper (an Arduino-based cartridge reader), this plugin lets MusashiGB
  read from Game Boy / Game Boy Color cartridges:
    - ROM dumps
    - save dumps (including MBC6 saves over 1 MB and MBC7 256/512-byte EEPROMs)
    - clock dumps (MBC3 carts with a clock)
    - save restores (not for MBC6)
      Note: restore needs firmware that supports it. With such firmware, restores to MBC7 (256 bytes)
      and a normal 8 KB save were verified on hardware (2026-12-06).
      With firmware that does not support it, it stops after about 15 seconds with a message that
      the firmware may not support restore, and nothing is written to the cartridge (confirmed on hardware).
  No ROMs are included. Use it with cartridges you own.

Requirements
  - CheapDumperJP with firmware that supports save dump and restore
    (the firmware is GPL-3.0 and is not in this repository)
  - MusashiGB 0.8.3 or later

Install and check
  1. Copy dumper_cheapdumperjp.dll into MusashiGB's plugins folder.
  2. Start MusashiGB. logs\musashigb.log shows:
       dumper plugin: CheapDumperJP 1.2 (API v1)
     It is also listed under "Dumper" in Plugins > Plugin info.
  3. Use it from "CheapDumperJP (plugin)..." in the Dump ROM menu.

Save protection
  Writing the ROM and save files, backing up the save before a restore (.sav.bak), and reading it
  back to compare every byte after a restore (.verify) are done by MusashiGB itself. This plugin
  only talks to the dumper and passes the data.

Files in this folder
  cdj_plugin.c        the dumper API functions
  cdj_proto.c / .h    the CheapDumperJP protocol (packets, flow, timeouts, MBC6/MBC7, restore retries),
                      ported to C from MusashiGB 0.8.2's built-in code (dumpproto.go)
  cdj_port.h          the COM port layer contract
  cdj_port_win32.c    the Windows COM port (500000 baud, 8N1, DTR/RTS on)
  cdj_port_test.c     the test port (Linux / macOS)
  cdj_test.c          test against a fake CheapDumperJP (82 checks, no hardware or ROM needed)
  kernel32_min.def    the 10 Windows functions used, for building the import library
  build.sh            build (clang + lld + llvm-dlltool) and test; the DLL goes to ../dist/plugins
  The same source always gives the same DLL (md5 2ab485d8...).

Writing a dumper plugin
  See ../docs/dumper_plugin_guide_EN.md. This plugin is the sample.
```
