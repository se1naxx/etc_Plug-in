cart_gbmem v0.1（試し）— GB メモリカートリッジ（G-MMC1、ニンテンドウパワー）

■ できること
  ・吸い出した 1 MB の .gbc（メニューのタイトル「NP M-MENU」）を開くと、メニューが動きます。
  ・メニューでゲームを選ぶと、本物と同じく、チップが地図を切り替えてゲームボーイをリセットし、
    そのゲームが起動します（MBC1・MBC2・MBC3・MBC5）。リセットしても、どのゲームかは残ります。
    MusashiGB のリセットを押すと、電源を入れ直したのと同じで、メニューに戻ります。
  ・セーブ（.sav）は SRAM 128 KB 全部。ムサシダンパーで吸い出した .sav をそのまま使えます。
  ・メニューの隠しテスト画面（GBMC チェック）も、本物と同じく OK になります。
  ・フラッシュへの書き込みはしません（読むだけ）。

■ 地図（どのブロックがどのゲームか）
  ・ROM と同じフォルダーに <ROM 名>.map（隠れた場所の 256 バイトそのまま）があれば、それを使います。
  ・なければ、メニューの中の一覧と各ゲームのヘッダーから地図を作ります（推測。本体のログに出ます）。
    セーブの場所は一覧の順に並べるので、セーブのあるゲームが複数のときは .map があるほうが正確です。

■ 要るもの
  ・MusashiGB の、cart API v1 に 2026-12-11 の 4 つ（cart_handles_rom・wantReset・setMap・romRead）
    を足した本体とコア。古い本体では付かず、ふつうの MBC5 としてメニューだけが動きます。

■ 置き方
  plugins\cart_gbmem.dll

■ 出典
  リコが吸い出したメニューの中のメニュー自身の手順（バンク 0 の $0DDF〜$0E36・$130E〜$1397・
  $1536〜$15B0）、公開されている資料、リコの実機の吸い出し（2026-12-11）。ほかの吸い出し機の
  コードは見ていません。

------------------------------------------------------------------------------------------------
cart_gbmem v0.1 (trial) — GB Memory Cartridge (G-MMC1, Nintendo Power)

Opens a 1 MiB dump whose menu title is "NP M-MENU"; the menu runs, and picking a game makes the
chip switch its map and reset the Game Boy, as on the real cart (MBC1/2/3/5). The .sav is the whole
128 KiB SRAM. The hidden GBMC check passes. Flash writes are not emulated (read only).
Map: <ROM name>.map (the raw 256-byte hidden sector) next to the ROM if present, otherwise rebuilt
from the menu's list and each game's header (a guess; the host logs it).
Needs a MusashiGB build with the 2026-12-11 cart API additions (cart_handles_rom, wantReset,
setMap, romRead). Sources: the menu's own routines in Riko's dump, public write-ups, Riko's dumps.
