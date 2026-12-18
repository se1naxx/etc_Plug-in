# cart_mbc7 — ジャイロ操作 / tilt control

```
cart_mbc7 v1.1 — MBC7（傾きセンサー＋EEPROM）カートリッジ拡張
MusashiGB 0.8.1 以降用（cart API v1）

■ これは何
  MusashiGB 本体が扱わない MBC7 カートリッジ（ヘッダー $0147 = $22）を動かす拡張です。
  対応ソフト：コロコロカービィ（Kirby Tilt 'n' Tumble）、コマンドマスター など。
  ROM は入っていません。ご自分のカートリッジから吸い出した ROM をお使いください。

■ 入れ方
  1. cart_mbc7.dll を、MusashiGB の plugins フォルダにコピーします（gb.dll と同じ場所）。
     etc_Plug-in の zip を使う場合は、zip の README_etc_Plug-in.txt の手順のとおりです。
  2. MusashiGB を起動して、MBC7 の ROM を開きます。
  確かめ方：logs フォルダの記録に次の2行が出ていれば読み込まれています。
     cart extension: cart_mbc7.dll (API v1)
     cart: cart_mbc7.dll attached for type $22

■ 傾きの操作
  ・DualShock 4（PS4 コントローラー）を USB でつなぐと、本体を傾けた向きがそのまま
    ゲームに伝わります。Bluetooth 接続では傾きのデータが届かないため、USB を使ってください。
  ・DualShock 4 がないときは、Xbox などのコントローラーの右スティックで代わりに操作できます。
  ・最初に「エミュレーション > 傾きの校正...」で、水平 → 右に傾ける → 上側を奥に倒す の
    3手順を行ってください。結果は config.ini の [tilt] に保存されます。
  ・ゲーム中にタッチパッドを短く押すと、今の持ち方を「水平」として取り直します。
    約1秒長押しすると、校正の画面を開きます。

■ セーブとステート
  ・セーブ（.sav）は 256 バイトの EEPROM そのもので、2 バイトの組は上位のバイトが先です。
    mGBA や、FlashGBX・チビで実物のカートから吸い出した .sav と同じ形です。
    v1.0 で作った .sav は 2 バイトの組の前後が逆なので、そのままでは「データなし」になります。
  ・etc_ver（gb.dll 差し替え版）で保存したステートも、そのまま読み込めます。
  ・cart_mbc7.dll がない状態で MBC7 のステートを読み込もうとすると、本体が読み込みを断り、
    案内を表示します（壊れた状態で動くことはありません）。

■ etc_ver から移るとき
  ・etc_ver（gb.dll を差し替える版）は引退です。0.8.1 からは、MusashiGB に付いてくる gb.dll を
    そのまま使い、etc_ver の gb.dll で上書きしないでください（上書きするとコアが古い版に戻ります）。
  ・plugins フォルダに残っている mbc7_tilt.ini は使われません。消してかまいません。
  ・傾きの設定（mbc7_tilt.ini の値）は引き継がれません。「エミュレーション > 傾きの校正...」を
    1回行ってください。
  ・.sav とステートは、そのまま使えます。

■ このフォルダの中身
  cart_mbc7.c               ソース
  cart_mbc7_test.c          単体テスト（コアのふりをする台で 61 項目。ROM 不要）
  build.sh                  ビルド（clang + lld）とテスト。DLL は ../../dist/plugins にできます
  ../../include/emu_cart.h     cart API v1 のヘッダー（MusashiGB の sdk/emu_cart.h と同じ）
  同じソースからは、毎回同じ DLL（md5 7b474532…、4,608 バイト、import なし）ができます。

■ カートのプラグインの作り方
  ../../docs/cart_plugin_guide.md を読んでください。このプラグインが見本です。

■ 版について
  cart_mbc7 は API の版 1（EMU_CART_API_VERSION 1）で作られています。MusashiGB の版が
  0.8.1 より上がっても、API の版が 1 のままなら、この DLL はそのまま使えます。

■ 作り方の出典
  Pan Docs（MBC7）と 93LC56 のデータシートから書いています。ほかのエミュレータのコードは
  使っていません。
```

---

```
cart_mbc7 v1.1 — MBC7 (accelerometer + EEPROM) cartridge extension
For MusashiGB 0.8.1 or later (cart API v1)

What it is
  Runs MBC7 cartridges (header $0147 = $22), which the MusashiGB core does not handle:
  Kirby Tilt 'n' Tumble, Command Master. No ROMs are included; dump your own cartridge.

Install
  Copy cart_mbc7.dll into MusashiGB's plugins folder (next to gb.dll), or follow
  README_etc_Plug-in_EN.txt in the etc_Plug-in zip. Then open
  an MBC7 ROM. The log shows "cart extension: cart_mbc7.dll (API v1)" and
  "cart: cart_mbc7.dll attached for type $22" when it is in use.

Tilt
  - A DualShock 4 connected by USB: tilt the controller. Bluetooth does not deliver motion
    data, so use USB.
  - Without a DualShock 4, an XInput pad's right stick works instead.
  - Run Emulation > Calibrate tilt... once (level, tilt right, top away). The result is saved
    in config.ini under [tilt].
  - During play, touchpad short press: re-level. Hold about 1 s: open calibration.

Saves and states
  - The .sav is the 256-byte EEPROM, the same layout as other emulators and etc_ver.
  - Save states made with etc_ver (the replacement gb.dll) load unchanged.
  - Without cart_mbc7.dll, MusashiGB refuses an MBC7 state and tells you why.

Moving from etc_ver
  - etc_ver (the replacement gb.dll) is retired. From 0.8.1 on, use the gb.dll that comes with
    MusashiGB; do not overwrite it with the etc_ver gb.dll (that would bring back an old core).
  - mbc7_tilt.ini in the plugins folder is no longer used; you may delete it.
  - Its tilt settings are not carried over: run Emulation > Calibrate tilt... once.
  - .sav files and save states carry over unchanged.

Files in this folder
  cart_mbc7.c            source
  cart_mbc7_test.c       unit test with a fake core (61 checks, no ROM needed)
  build.sh               build (clang + lld) and test; the DLL goes to ../../dist/plugins
  ../../include/emu_cart.h  cart API v1 header (identical to MusashiGB's sdk/emu_cart.h)
  The same source always gives the same DLL (md5 7b474532..., 4,608 bytes, no imports).
  How to write a cartridge plugin: ../../docs/cart_plugin_guide_EN.md (this plugin is the sample).

Version
  Built for cart API version 1. It keeps working with later MusashiGB releases as long as
  the API version stays 1.

Sources
  Written from Pan Docs (MBC7) and the 93LC56 data sheet; no code from other emulators.
```
