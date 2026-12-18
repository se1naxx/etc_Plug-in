# dumper_musashi — ムサシダンパー / MusashiDumper (dumper plugin for MusashiRipper and CheapDumperJP)

```
dumper_musashi v2.1（ムサシダンパー）— 吸い出し機 CheapDumperJP / MusashiRipper のプラグイン
MusashiGB 0.8.3 以降用（吸い出し機プラグインの口 v1）

■ 2.1 の新しいところ（MusashiRipper 1.1.0 といっしょに）
  ・ロボットポンコッツ（HuC3）とたまごっち 3（TAMA5）の時計を吸い出せます（MusashiGB の .sav にそのまま付きます）。
  ・GB メモリカートリッジ（G-MMC1）のフラッシュ 1 MB とセーブ 128 KB を吸い出せます（読むだけ）。
  ・カートが読めないとき、読んだヘッダーと見当（空っぽ・端子など）をログに出します。
  ・カートを抜くときは、先に USB を抜いて吸い出し機の電源を切ってください（電源が入ったまま抜くと、セーブが崩れることがあります）。

■ 2.0 の新しいところ（MusashiRipper 1.0.0 といっしょに）
  ・MusashiRipper 1.0.0 で、HuC1（ポケモンカードGB など）・HuC3（ロボットポンコッツ など）・
    MMM01（桃太郎コレクション2 など）・TAMA5（たまごっち）の ROM とセーブを吸い出せます（2026-12-11、実機で確認）。
    MMM01 の ROM を開くには、MMM01 に対応した MusashiGB と cart_mmm01.dll が必要です。
  ・MBC3 の時計を、正しく進んだ値で吸い出せます（MusashiRipper 1.0.0。クリスタルで、64 秒の間に時計も 64 秒進むことを確認）。
  ・つないだとき、ログに「カート：タイトル（基板）ROM ○ KB・セーブ ○ バイト」と 1 行出します。
  ・まだ書き戻しに対応していない基板（HuC1・HuC3・MMM01・TAMA5）では、書き戻しを始める前に
    「まだ対応していません」と伝えて、カートには何も書きません。

■ 名前が変わりました（1.5）
  1.4 までの dumper_cheapdumperjp.dll は、1.5 から dumper_musashi.dll（ムサシダンパー）になりました。
  MusashiRipper の決まり（MRP1）で話すので、CheapDumperJP 以外の吸い出し機（GBxCart RW v1.3 のチビなど）にも
  使えるようにするためです。入れ替えるときは、plugins フォルダの古い dumper_cheapdumperjp.dll を必ず消してください
  （残っていると、吸い出し機が 2 つ並びます）。ROM吸い出しメニューの名前も「MusashiDumper」に変わります（海外の人も読めるように、表示はローマ字です）。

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

■ 1.5 の新しいところ：吸い出した ROM の線の見張り
  カートの端子が汚れていて住所の線が 1 本届かないと、ROM の半分が別の場所の写しになり、ゲームが動きません
  （2026-12-07、実機のボンバーマンコレクションで A12 が届かず、画面が白いままになりました）。
  1.5 は、吸い出したあとに ROM を調べて、住所の線（A0〜A13）やデータの線（D0〜D7）がおかしいと、
  「注意：…A12 の線が届いていないようです…」とログに出します。そのときは、端子をふいて吸い出し直してください。
  ファームウェアの新旧どちらでも働きます。実機で吸い出した 10 本の正しい ROM では、注意は出ませんでした。

■ 1.4 の直したところ：MusashiRipper を実機で見つけられなかった
  1.3 は、ポートを開いてすぐ MusashiRipper に呼びかけ続けました。Arduino Mega は、ポートを開くと
  リセットされて、しばらく書き込み用のプログラム（ブートローダー）が動きます。ブートローダーは何か届くたびに
  待ち直すので、呼びかけ続けると終わらず、MusashiRipper が起動できませんでした（2026-12-07、実機で
  「HANDSHAKE タイムアウト」）。1.4 は、開いたあと約 2 秒黙って待ってから呼びかけます。
  これまでのファームウェアでは、開くのが 1.3 よりさらに約 2 秒遅くなります。
  また、MusashiRipper との速さを 1,000,000 から 500,000 baud に下げました。CheapDumperJP の USB 変換チップ
  （CH340）が、1,000,000 では長く続けて送るとバイトを落としたためです。MusashiRipper も同じく 500,000 に
  します（MusashiRipper PR #4）。500,000 で、テトリスの吸い出しとゲームの起動を実機で確かめました（2026-12-07）。
  答えが来ないときは、受け取ったバイトを「通信の記録」としてログに出します。

■ 1.3 の新しいところ：MusashiRipper にも対応
  吸い出し機に入っているファームウェアを、開くときに自動で見分けます。
    ・MusashiRipper（MusashiGB の新しいファームウェア、MIT、500,000 baud、MRP1）
    ・これまでのファームウェア（500,000 baud）
  まず MusashiRipper として最長 3 秒呼びかけ、答えがなければ、速さを変えて吸い出し機をもう一度リセットし、
  これまでのやり取りで続けます（これまでのファームウェアでは、開くのが約 3 秒遅くなります）。
  MusashiRipper の v0.1 は、PC 上の偽のカートでのテストだけを通しています。実機での確認はこれからです。

■ 必要なもの
  ・CheapDumperJP と、セーブの吸い出し・書き戻しに対応したファームウェア
    （ファームウェアは GPL-3.0 で、このリポジトリには入っていません）
  ・MusashiGB 0.8.3 以降

■ 入れ方と確かめ方
  1. dumper_musashi.dll を、MusashiGB の plugins フォルダにコピーします（古い dumper_cheapdumperjp.dll は消します）。
  2. MusashiGB を起動すると、logs\musashigb.log に次の行が出ます。
       dumper plugin: MusashiDumper 2.1 (API v1)
     「プラグイン」→「プラグイン情報」の「吸い出し機」の欄にも出ます。
  3. 「ROM吸い出し」メニューの「MusashiDumper...」から使います。

■ セーブを守る仕組み
  ROM・セーブのファイルを書く、書き戻す前にセーブを退避する（.sav.bak）、書き戻したあとに読み直して
  全バイトを比べる（.verify）、といったことは MusashiGB 本体がします。このプラグインは、吸い出し機と
  話してデータを受け渡すだけです。

■ このフォルダの中身
  cdj_plugin.c        口（dumper_plugin.h）の関数
  cdj_proto.c / .h    CheapDumperJP との通信（包み・流れ・時間切れ・MBC6/MBC7・書き戻しのやり直し）
                      MusashiGB 0.8.2 の組み込みの処理（dumpproto.go）を C に移したもの
  cdj_port.h          COM ポートの層の約束
  cdj_mrp1.c / .h     MusashiRipper（MRP1）との通信を、口の関数につなぐ部分
  mrp1_client.c / .h  MRP1 の PC 側（MusashiRipper リポジトリの host/ と同じもの）
  mrp1_defs.h         MRP1 の決まり（MusashiRipper リポジトリの firmware/src と同じもの）
  cdj_port_win32.c    Windows の COM ポート（8N1、DTR/RTS オン。速さと、DTR によるリセットし直し）
  cdj_port_test.c     テスト用のポート（Linux / macOS。速さが違うと届かないことにする）
  cdj_test.c          テスト（偽の CheapDumperJP と話す。実機も ROM も要らない）
  cdj_mrp1_test.c     テスト（MusashiRipper のファームウェアを偽のカートで動かして話す。
                      MUSASHIRIPPER にリポジトリの場所を入れると build.sh が走らせる）
  kernel32_min.def    使う Windows の関数（11 個）。import ライブラリを作るため
  build.sh            ビルド（clang + lld + llvm-dlltool）とテスト。DLL は ../../dist/plugins にできます

■ 吸い出し機のプラグインの作り方
  ../../docs/dumper_plugin_guide.md を読んでください。このプラグインが見本です。
```

---

```
dumper_musashi v2.1 (MusashiDumper) — plugin for the CheapDumperJP / MusashiRipper dumpers
For MusashiGB 0.8.3 or later (dumper plugin API v1)

New in 2.1 (with MusashiRipper 1.1.0)
  - Dumps the clock of HuC3 (Robopon) and TAMA5 (Tamagotchi 3) carts; MusashiGB appends it to the .sav.
  - Dumps the GB Memory cartridge (G-MMC1): the whole 1 MiB flash and 128 KiB save (read only).
  - When a cart cannot be read, logs the header bytes it saw and a hint (blank, contacts).
  - Unplug USB (power off the dumper) before removing a cart; pulling a powered cart can corrupt its save.

New in 2.0 (with MusashiRipper 1.0.0)
  - With MusashiRipper 1.0.0, ROMs and saves of HuC1 (Pokemon Card GB, ...), HuC3 (Robopon, ...), MMM01
    (Momotarou Collection 2, ...) and TAMA5 (Tamagotchi) carts can be dumped (checked on hardware, 2026-12-11).
    Opening an MMM01 ROM needs an MMM01-aware MusashiGB and cart_mmm01.dll.
  - MBC3 clocks are dumped with the right, advancing value (MusashiRipper 1.0.0; on Pokemon Crystal the clock
    advanced 64 seconds in 64 seconds).
  - On connect, one log line names the cart: title (mapper), ROM size and save size.
  - Carts whose save restore is not supported yet (HuC1, HuC3, MMM01, TAMA5) are refused before anything is
    written, with a message saying so.

Renamed in 1.5
  dumper_cheapdumperjp.dll (up to 1.4) is now dumper_musashi.dll (MusashiDumper / ムサシダンパー). It speaks
  MusashiRipper's protocol (MRP1), so it can serve dumpers other than CheapDumperJP (such as the Chibi build
  for GBxCart RW v1.3). When you switch, delete the old dumper_cheapdumperjp.dll from the plugins folder
  (otherwise two dumpers are listed). The Dump ROM menu entry becomes "MusashiDumper".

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

New in 1.5: checking the address and data lines of a dumped ROM
  When a dirty contact keeps one address line from reaching the cartridge, half of the ROM becomes a copy
  of another part and the game does not run (2026-12-07: on hardware, A12 of Bomberman Collection did not
  reach the cart and the screen stayed white). After a dump, 1.5 checks the ROM and, if an address line
  (A0-A13) or a data line (D0-D7) looks wrong, logs a warning naming it. Clean the contacts and dump again.
  It works with both the new and the earlier firmware. Ten correct ROMs dumped on hardware raised no warning.

Fixed in 1.4: MusashiRipper was not found on hardware
  1.3 started calling out to MusashiRipper right after opening the port. Opening the port resets the
  Arduino Mega, and its bootloader runs for a while; the bootloader restarts its wait whenever a byte
  arrives, so the repeated calls kept it running and MusashiRipper never started (2026-12-07, "HANDSHAKE
  timeout" on hardware). 1.4 waits about 2 seconds in silence before calling out. With the earlier
  firmware, opening takes about 2 seconds longer than in 1.3.
  The speed for MusashiRipper also drops from 1,000,000 to 500,000 baud: CheapDumperJP's USB-serial chip
  (CH340) lost bytes on long transfers at 1,000,000. MusashiRipper moves to 500,000 too (MusashiRipper PR #4).
  At 500,000, dumping Tetris and booting the game were checked on hardware (2026-12-07).
  When a reply does not arrive, the received bytes are written to the log as a "communication record".

New in 1.3: MusashiRipper support
  When opening, the plugin tells the firmware apart by itself:
    - MusashiRipper (MusashiGB's new firmware, MIT, 500,000 baud, MRP1)
    - the earlier firmware (500,000 baud)
  It first calls out as MusashiRipper for up to 3 seconds. With no answer, it changes the speed,
  resets the dumper again, and continues with the earlier protocol (opening takes about 3 seconds longer).
  MusashiRipper v0.1 has only passed tests against a fake cartridge on a PC. Hardware checks come next.

Requirements
  - CheapDumperJP with firmware that supports save dump and restore
    (the firmware is GPL-3.0 and is not in this repository)
  - MusashiGB 0.8.3 or later

Install and check
  1. Copy dumper_musashi.dll into MusashiGB's plugins folder (delete the old dumper_cheapdumperjp.dll).
  2. Start MusashiGB. logs\musashigb.log shows:
       dumper plugin: MusashiDumper 2.1 (API v1)
     It is also listed under "Dumper" in Plugins > Plugin info.
  3. Use it from "MusashiDumper..." in the Dump ROM menu.

Save protection
  Writing the ROM and save files, backing up the save before a restore (.sav.bak), and reading it
  back to compare every byte after a restore (.verify) are done by MusashiGB itself. This plugin
  only talks to the dumper and passes the data.

Files in this folder
  cdj_plugin.c        the dumper API functions
  cdj_proto.c / .h    the CheapDumperJP protocol (packets, flow, timeouts, MBC6/MBC7, restore retries),
                      ported to C from MusashiGB 0.8.2's built-in code (dumpproto.go)
  cdj_port.h          the COM port layer contract
  cdj_mrp1.c / .h     connects MusashiRipper (MRP1) to the dumper API functions
  mrp1_client.c / .h  the PC side of MRP1 (same as host/ in the MusashiRipper repository)
  mrp1_defs.h         the MRP1 rules (same as firmware/src in the MusashiRipper repository)
  cdj_port_win32.c    the Windows COM port (8N1, DTR/RTS on; speed, and reset again through DTR)
  cdj_port_test.c     the test port (Linux / macOS; a wrong speed means nothing arrives)
  cdj_test.c          test against a fake CheapDumperJP (no hardware or ROM needed)
  cdj_mrp1_test.c     test against the MusashiRipper firmware running on a fake cartridge
                      (build.sh runs it when MUSASHIRIPPER points at the repository)
  kernel32_min.def    the 11 Windows functions used, for building the import library
  build.sh            build (clang + lld + llvm-dlltool) and test; the DLL goes to ../../dist/plugins

Writing a dumper plugin
  See ../../docs/dumper_plugin_guide_EN.md. This plugin is the sample.
```
