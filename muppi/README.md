# muppi — ムッピー / Muppi（G-MMC1 書き込み、準備中）

```
muppi v0.2（ムッピー）— ニンテンドウパワー GB メモリカートリッジ（G-MMC1）の書き込みプラグイン（準備中）

■ 0.2 は「画面だけ」のプレビューです
  吸い出し機とはまだ話さず、カートには何も書きません。画面の形と動きを確かめるための版です。

■ 使い方
  ・MusashiGB（ムッピー対応版）：muppi.dll を plugins フォルダに入れ、プラグインのメニューから開く。
    ムッピーの窓が開いているあいだ、サイドバーの ROM をムッピーの窓に放すと、書き込みの計画に入る。
  ・単体で試す：rundll32 muppi.dll,MuppiPreview

■ 本体との口
  ・MuppiPreview(本体の窓)：ムッピーの窓を開き、閉じるまで戻らない。窓はどれも本体の窓が持ち主の
    トップレベルの窓（クラス名 MuppiMain・MuppiPlanner・MuppiWriter）。本体の窓は止めない
  ・muppi_add_rom(UTF-16 のパス)：1 = 計画に入った、0 = 受け付けない（理由は計画の画面に出す）、-1 = 窓が開いていない
  ・muppi_version()：版（UTF-8）

■ 画面（デザインの画面案のとおり）
  1. メイン：カートの情報、8 個のブロック（メニュー＋最大 7 タイトル）、セーブの帯、ボタン、ログ
     ゲームのブロックを右クリックすると、そのゲームだけを吸い出すメニューが出る（プレビューではログに出るだけ）
  2. 書き込みの計画：書き方（メニューつき / 8 ブロック全部で 1 本）、ゲームを足す・外す・前へ・次へ、
     メニューに出す名前、大きさ、カートの種類の判定、ヘッダーのチェックサムを直すか、書けない理由
  3. 確認と書き込み中：確認のあと、保存 → 消す → 書く → 確かめる の 4 段（プレビューは見せかけ）

■ メニューの名前の絵（muppi_title.c）
  ・8×8 の字 × 7（56×8 ドット）。英数字は全角にする。8 字目からは使わない
  ・字の形は美咲フォント（作者：門真なむ／Num Kadoma）。自由に利用・改変・再配布できるフォント。CREDITS.md を見てください

■ 決まり（muppi_plan.c、テスト 32 項目）
  ・1 ブロック = 128 KB、全 8 ブロック。メニューに 1 ブロック、ゲームは最大 7 本
  ・8 ブロックのゲームは、メニューなしの直接起動で 1 本だけ
  ・セーブは 128 KB（8 KB × 16）まで
  ・ROM のみ・MBC1・MBC2・MBC5 は書ける。MBC3 は時計が動かない注意つき。振動つき MBC5 は要確認。
    HuC1・HuC3・TAMA5・MMM01・MBC6・MBC7・カメラは書けない（リコの一覧の決まりと同じ）
  ・大きさと判定は、カートが届いたら実物で確かめて直します
```

## English

`muppi.dll` 0.2 is a UI-only preview of Muppi, the writer for Nintendo Power GB Memory cartridges (G-MMC1).
It does not talk to a dumper and never writes to a cartridge. MusashiGB opens it with `MuppiPreview(hwnd)` and passes ROMs dropped from its sidebar with
`muppi_add_rom(path)`; it can also be run alone with `rundll32 muppi.dll,MuppiPreview`. The plan rules (8 × 128 KiB blocks, menu + up to 7 titles, an 8-block
title boots directly, 128 KiB of save, which mappers can be written) are in `muppi_plan.c` with a 32-check test.
