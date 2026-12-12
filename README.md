# etc_Plug-in — MusashiGB の公式プラグイン集

[MusashiGB](https://github.com/se1naxx/MusashiGB)（MusashiGBProject）の公式プラグインと、プラグインの作り方です。

English: [README_EN.md](README_EN.md)

## 入っているプラグイン

| DLL | 名前 | すること | 版 |
|---|---|---|---|
| `cart_mbc7.dll` | ジャイロ操作 | コロコロカービィ（MBC7、カートの種類 `$22`）を、傾きセンサーつきで遊べるようにする。DualShock 4 の傾きで操作できる | 1.0 |
| `cart_mmm01.dll` | 何本入りカート | 桃太郎コレクション2 など MMM01（カートの種類 `$0B`〜`$0D`）を、メニューから遊べるようにする | 1.0 |
| `dumper_musashi.dll` | ムサシダンパー（表示名 MusashiDumper。1.4 までの名前は `dumper_cheapdumperjp.dll`） | 吸い出し機 CheapDumperJP・MusashiRipper で、ゲームボーイ / カラーの ROM・セーブ・時計を吸い出す（セーブの書き戻しは、書き戻しに対応したファームウェアが必要。対応ファームウェアで、MBC7 と通常のセーブの書き戻しを実機で確認済み。1.3 から MusashiRipper にも対応。MusashiRipper 1.0.0 では、ROM のみ・MBC1M・MBC5・MBC30（時計を含む）・MBC7・TAMA5・HuC1・HuC3・MMM01 の吸い出しを 2026-12-07〜11 に実機で確認、書き戻しは実機確認前） | 2.0 |
| `filter_battery.dll` | リアル電池 | ゲームを進めた時間で電池が減って、最後は画面が薄くなって消え、横線が出る（見た目だけ。早送りすると電池も速く減る）。MusashiGB 0.8.7 以降で電池が減る（古い本体ではそのままの絵） | 1.2 |

`cart_mbc7.dll` と `dumper_musashi.dll` は MusashiGB 0.8.3 以降、`filter_battery.dll` は 0.8.7 以降で使えます。

## 使い方

配る zip（`etc_Plug-in-v*.zip`）は [Releases](../../releases) にあります。

1. 展開する前に、zip を右クリック →「プロパティ」→「許可する」にチェック →「OK」。
2. zip を展開します。
3. 出てきた `plugins` フォルダを、MusashiGB のフォルダに上書きします。同じ名前の DLL だけが新しくなり、ほかのファイル（`gb.dll` やセーブ）は消えません。
4. MusashiGB を起動して、「プラグイン」→「プラグイン情報」に `cart_mbc7.dll` と `dumper_musashi.dll` が出ていれば完了です（古い `dumper_cheapdumperjp.dll` が残っていたら消してください）。

くわしくは、zip の中の `README_etc_Plug-in.txt` を読んでください。

## プラグインを作りたい人へ

[docs/PLUGIN_GUIDE.md](docs/PLUGIN_GUIDE.md) から読んでください。カート（`cart_*.dll`）、吸い出し機（`dumper_*.dll`）、画面フィルター（`filter_*.dll`）の作り方、雛形、見本があります。

## ソースからビルドする

clang・lld・llvm-dlltool があれば、Windows SDK なしで作れます（Linux / macOS / Windows）。

```
sh cart_mbc7/build.sh              # cart_mbc7.dll を作り、テスト（61 項目）を動かす
sh cart_mmm01/build.sh             # cart_mmm01.dll を作り、テスト（36 項目）を動かす
sh dumper_musashi/build.sh   # dumper_musashi.dll を作り、テストを動かす
sh filter_battery/build.sh         # filter_battery.dll（リアル電池）を作り、テスト（63 項目）を動かす
sh filter_lcd/build.sh             # 画面フィルターの見本（まだ配っていません）。テスト（70 項目）を動かす
sh tools/make_release.sh 1.2       # dist/etc_Plug-in-v1.2.zip を作る
```

同じソースからは、毎回まったく同じ DLL ができます（`/Brepro`）。

## 開発について

etc_Plug-in のプラグインは、作者が AI アシスタント（Claude、Muse など）と一緒に開発しています。実機での確認は作者が行い、採用する変更は作者が決めています。

## ライセンスとお願い

- **ライセンス：** MIT（[LICENSE](LICENSE)）。Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
- **お願い：** このソフトを悪いことに使わないでください。プラグインを作る場合は、MusashiGBProject の表記を入れてください。
- **ROM について：** ROM は入っていません。自分で持っているカートリッジから吸い出したものを使ってください。
- **美咲フォント：** ムッピーのメニューの名前の絵には、門真なむさんの美咲フォントの字の形を使っています（自由に利用・改変・再配布できるフォント）。くわしくは [CREDITS.md](CREDITS.md)。
- **CheapDumperJP のファームウェア**（吸い出し機の中のプログラム）は、このリポジトリには入っていません。ファームウェアのライセンスは GPL-3.0 です。このプラグインは、ファームウェアと USB の通信で話すだけで、ファームウェアのコードは含んでいません。
- **安全について：** プラグインは MusashiGB の中で、本体と同じ権限で動くプログラムです。信頼できる配布元の DLL だけを入れてください。
