# cart_mmm01 — 何本入りカート / multi-game carts

```
cart_mmm01 v1.0 — MMM01 カートリッジ拡張
MusashiGB 0.9.0 以降用（cart API v1。最後の 32 KB のヘッダーを読む本体が必要）

■ これは何
  何本かのゲームを 1 本に入れた MMM01 カートリッジ（ヘッダー $0147 = $0B・$0C・$0D）を動かす
  拡張です。起動するとメニューが出て、選んだゲームが始まります。
  確かめたソフト：桃太郎コレクション2（MusashiRipper で吸い出した 1 MB）。メニュー、電撃2、
  外伝（セーブのつづき）まで動くことを確かめました（2026-12-11）。
  ROM は入っていません。ご自分のカートリッジから吸い出した ROM をお使いください。

■ 本体に必要なこと
  MMM01 の本当のヘッダーは ROM の最後の 32 KB の中（大きさ − 32 KB ＋ $100）にあり、
  先頭のヘッダーは 1 本目のゲーム（MBC1 に見える）のものです。本体（コアとホスト）が
  最後の 32 KB のヘッダーからカートの種類を読む版で使えます。

■ しくみ（Pan Docs の MMM01 のとおり）
  ・電源を入れたときとリセットのときは、最後の 32 KB（メニュー）が $0000-7FFF に見える
  ・メニューが $0000 の bit 6 を書くと「切り替え」、上のほうのバンクの線は次のリセットまで固定
  ・そのあとは MBC1 と同じ。ROM バンクのマスク、マルチプレクス、RAM バンクのマスクも扱う
  ・セーブ（.sav）は、メニューのヘッダーの RAM の大きさ（$0149）の生のバイト列

■ テスト
  sh build.sh で DLL を作り、偽のコアで 36 項目を確かめます。
```

## English

`cart_mmm01.dll` runs MMM01 multi-game cartridges (header `$0147` = `$0B`, `$0C`, `$0D`): the
menu comes up at power-on and reset, and the chosen game starts. Written from Pan Docs (MMM01).
The real header is in the last 32 KiB, so it needs a MusashiGB host and core that read the
cartridge type from there; until then the extension is not used. `sh build.sh` builds the DLL and
runs the 36-check unit test.
