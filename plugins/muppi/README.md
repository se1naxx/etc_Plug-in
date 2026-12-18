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
  ・muppi_progress(done, total, stageUtf8)：本体が任意で呼ぶ進捗表示（total = 0 は不定表示）

■ 画面（デザインの画面案のとおり）
  1. メイン：カートの情報、8 個のブロック（メニュー＋最大 7 タイトル）、セーブの帯、ボタン、ログ
     ゲームのブロックを右クリックすると、そのゲームだけを吸い出すメニューが出る（プレビューではログに出るだけ）
  2. 書き込みの計画：書き方（メニューつき / 8 ブロック全部で 1 本）、ゲームを足す・外す・前へ・次へ、
     メニューに出す名前、大きさ、カートの種類の判定、ヘッダーのチェックサムを直すか、書けない理由
  3. 確認と書き込み中：確認のあと、保存 → 消す → 書く → 確かめる の 4 段（プレビューは見せかけ）

■ メニュー未登録ブロックと進捗メーター（0.5.2、2026-12-19）
  ・「地図に登録」は、地図の項目と名前一覧（ディレクトリ）の欄の両方を作って渡す
    （flags = HAS_MAP|HAS_DIR）。地図だけだとメニューに出ない
  ・メニュー未登録のブロックもクリックで選べて、右クリックとメインのボタンから
    「地図に登録」「このブロックを消す…」「このブロックを入れ替える…」ができる。
    消す・入れ替えるは dirSlot = 0 の形で本体に渡す（欄はないため）
  ・メイン窓に進捗メーター（段階の言葉つき）を付けた。本体は書き込み・バックアップの途中で
    muppi_progress(done, total, stageUtf8) を呼ぶとメーターが動く（total = 0 は不定表示、呼ばなくてもよい）。
    バックアップの各段と、本体に頼む前後でも出す

■ メニューに出す名前は 16 字まで（0.5.1、2026-12-19）
  ・本家の GB メモリのメニューは、名前の絵の頭 16 字を出して、残りは切る（ムサシで本家のメニューを動かして確かめた）。
    ムッピーも名前の絵を 16 字（256 バイト、欄の 3F〜13E）まで作る。Muppi メニューも 16 字まで出す

■ 自作のメニューを書く（0.5.0、2026-12-19）
  ・相手は、元のメニューがない GB メモリカートリッジ（8 ブロック全部で 1 本など）。
    「更新」で読むと「メニューがないカート」と出て、計画の画面でゲームを並べると、
    ブロック 0 に自作のメニュー（Muppi メニュー、tools/muppi_menu）を置いた
    フラッシュ全部と地図を組み立てて、本体に渡す
  ・本体は控え（rom・sav・map の 3 点セット）を取って確認画面を出し、
    カートをまるごと消して書き直す（吸い出し機の rewriteAll）。今の中身は消えるが、控えから戻せる。
    セーブ（SRAM）には触らない
  ・メニューの言葉は本体の言語設定に従う（日本語／英語）
  ・ロゴ（$0104〜$0133）はメニューの ROM では 0 のままで、書き込む先のカートから写す。
    本体と吸い出し機が、消す前にロゴの一致を確かめる
  ・メニューに出す名前には「(M)」のような印を付けない。自作のメニューそのものが目印になるため。
    ディレクトリの記録の MUPPI001 と、地図の書き込み記録は今までどおり入る
  ・元のメニューがあるカートには書かない（元のメニューは上書きしない）。
    自作のメニューがもうあるカートでは、ふつうの書き込み・消す・入れ替えるを使う
  ・地図が読めないカートには書かない。地図が読めることが、GB メモリカートリッジである証拠になる

■ ムッピーの印（W3 でディレクトリに書くとき）
  ・ムッピーがメニューに登録したゲームには、ディレクトリの記録の欄に「書いた日時 + MUPPI001」を入れる。
    お店の書き込み機は、同じ場所に日時とお店の記録を入れていた。ムッピーはそこに、いつも MUPPI001 を入れる（変える設定はない）
  ・ねらい：ムッピーで書いたカートと、お店で書いたカートを、うっかり見分けられなくなることを防ぐ。
    違法に手に入れたデータを書き込んで、本物のように売る（転売する）ことへの対策のひとつ
  ・「更新」でカートを読むと、ムッピーの印があるゲームの数をログに出す
  ・限界（正直に書きます）：
    - 印は暗号でも電子署名でもない。ただの文字なので、コードを直せば外せるし、まねもできる
    - 書いた日時は、書いたときのパソコンの時計の日時。パソコンの時計を変えれば変わる
    - メニュー自身の欄（欄 0）の記録は書き換えない（ブロック 0 を消さないため）。欄 0 の日時が最後の登録と合わないことも、
      見分ける手がかりになるが、これも決め手ではない
    - 印は「ムッピーで書いた」ことの目印で、データを正しく手に入れたかどうかは示さない。
      吸い出しと書き込みは、自分で持っているカートの研究とバックアップのためだけに使ってください

■ メニューの名前の絵（muppi_title.c）
  ・8×8 の字 × 16（128×8 ドット、256 バイト）。英数字は全角にする。17 字目からは使わない（本家・自作どちらのメニューも頭の 16 字まで出す）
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

Since 0.5.0 (2026-12-19) Muppi can write its own menu (MUPPI MENU, from `tools/muppi_menu`)
onto a GB Memory cartridge that has no menu: it builds the whole flash and map, and the host
keeps a rom/sav/map backup, asks, then erases and rewrites the whole cart (the dumper's
`rewriteAll`); the SRAM is not touched. The menu language follows the host setting. The logo
area is zero in the menu ROM and is copied from the target cartridge. Game names on the custom
menu carry no "(M)" mark -- the custom menu itself is the mark -- while the MUPPI001 directory
record and the map write stamp stay. A cart with the original menu is never overwritten.


`muppi.dll` 0.2 is a UI-only preview of Muppi, the writer for Nintendo Power GB Memory cartridges (G-MMC1).
It does not talk to a dumper and never writes to a cartridge. MusashiGB opens it with `MuppiPreview(hwnd)` and passes ROMs dropped from its sidebar with
`muppi_add_rom(path)`; it can also be run alone with `rundll32 muppi.dll,MuppiPreview`. The plan rules (8 × 128 KiB blocks, menu + up to 7 titles, an 8-block
title boots directly, 128 KiB of save, which mappers can be written) are in `muppi_plan.c` with a 32-check test.
