*[English below](#english)*

**最新版は v1.4.0（MusashiGB 0.9.1 用、バディ 0.2.2・ロージー 0.4.1・ホタル 0.8.2・チビ 0.8.3・ムッピー 0.5.4）です。**

**新しい子を、二匹お迎えしました。**

- **[バディ](plugins/buddy/README.md)**（ビーグル）：A ボタンと B ボタンを、押している間だけ連射にします。しっぽを振る回数が、連射の回数です。
- **[ロージー](plugins/rosie/README.md)**（コッカースパニエル）：音が決めた線をこえそうな時に、音量を下げて耳を守ります。

二匹とも、**MusashiGB 0.9.1 が要ります。** 「プラグイン」メニューに出ない時は、[MusashiGB](https://github.com/se1naxx/MusashiGB/releases) を新しくしてください。

**お知らせ（2026-12-19）：吸い出し機 GBxCart RW v1.3（チビ）での吸い出しと、GB メモリカートリッジへの書き込み（ムッピー）を、実機で確かめました。**
**吸い出しはチビ・ムサシダンパー、書き込みはムッピーを使ってください。吸い出しと書き込みは、自分で持っているカートの研究とバックアップ、遊ぶためだけに使ってください。**

# etc_Plug-in — MusashiGB の公式プラグイン集

[MusashiGB](https://github.com/se1naxx/MusashiGB)（MusashiGB Project）の公式プラグインと、プラグインの作り方です。

## 入っているプラグイン

| DLL | 名前 | すること | 版 |
|---|---|---|---|
| `cart_mbc7.dll` | ジャイロ操作 | コロコロカービィ（MBC7、カートの種類 `$22`）を、傾きセンサーつきで遊べるようにする。DualShock 4 の傾きで操作できる | 1.0 |
| `cart_mmm01.dll` | 何本入りカート | 桃太郎コレクション2 など MMM01（カートの種類 `$0B`〜`$0D`）を、メニューから遊べるようにする | 1.0 |
| `dumper_musashi.dll` | ムサシダンパー（表示名 MusashiDumper。1.4 までの名前は `dumper_cheapdumperjp.dll`） | 吸い出し機 CheapDumperJP・MusashiRipper で、ゲームボーイ / カラーの ROM・セーブ・時計を吸い出す（セーブの書き戻しは、書き戻しに対応したファームウェアが必要。対応ファームウェアで、MBC7 と通常のセーブの書き戻しを実機で確認済み。1.3 から MusashiRipper にも対応。MusashiRipper 1.0.0 では、ROM のみ・MBC1M・MBC5・MBC30（時計を含む）・MBC7・TAMA5・HuC1・HuC3・MMM01 の吸い出しを 2026-12-07〜11 に実機で確認、書き戻しは実機確認前） | 2.1 |
| `filter_battery.dll` | リアル電池 | ゲームを進めた時間で電池が減って、最後は画面が薄くなって消え、横線が出る（見た目だけ。早送りすると電池も速く減る）。MusashiGB 0.8.7 以降で電池が減る（古い本体ではそのままの絵） | 1.2 |

`cart_mbc7.dll` と `dumper_musashi.dll` は MusashiGB 0.8.3 以降、`filter_battery.dll` は 0.8.7 以降で使えます。

ほかに、次のプラグインも入っています。

| DLL | 名前 | すること |
|---|---|---|
| `cart_gbmem.dll` | GB メモリカートリッジ | ニンテンドウパワーの GB メモリカートリッジ（本家のメニューと Muppi メニュー）を、メニューから遊べるようにする |
| `dumper_chibi.dll` | チビ | **吸い出し専用。** 吸い出し機 GBxCart RW v1.3 で、ROM・セーブを吸い出す（GB メモリカートリッジへの書き込みは、ムッピーから頼まれたときの「手」として動くだけ） |
| `muppi.dll` | ムッピー | **書き込み専用。** GB メモリカートリッジに、ゲームを書く・メニューに登録する・消す・入れ替える・控えから戻す（本体の「プラグイン」メニューから開く） |
| `filter_lcd.dll` | 液晶フィルター | 画面を液晶らしく見せる |
| `tool_hotaru.dll` | [ホタル](plugins/hotaru/README.md) | 赤外線つきカートと、KISS MAIL の手紙をやり取りする（ロボットポンコッツで確認）。ポケモンピンボールの点のこうかんと、本物のリモコンの光を渡すこともできる。実機やリモコンと話すには、Arduino で作る [ハチ（MusashiIR）](https://github.com/se1naxx/MusashiIR) が要る |
| `tool_buddy.dll` | [バディ](plugins/buddy/README.md) | A・B を押している間だけ連射にする。通信プレイ中は使えない。MusashiGB 0.9.1 から |
| `tool_rosie.dll` | [ロージー](plugins/rosie/README.md) | 音が決めた線をこえそうな時に、音量を下げる。はじめは切れていて、使う人が入れる。MusashiGB 0.9.1 から |

### 配布の版（v1.4.0、MusashiGB 0.9.1 用）

etc_Plug-in の配布は、前の v1.1 の続きの **v1.2.0** として、MusashiGB v0.9.0 といっしょに出しました（MusashiGB 0.9.0 用）。
**v1.2.0a** は、チビで時計も吸い出せるようにした版です（MusashiGB 0.9.0a 用）。MBC3（ポケモン金・銀・クリスタルなど）は 0.9.0 でも写ります。HuC-3（ロボポン）と TAMA5（たまごっち 3）は 0.9.0a が要ります。
**v1.3.0** は、ホタル（`tool_hotaru.dll`）を入れた版です。ほかのプラグインの動きは、v1.2.0a と同じです。
**v1.4.0** は、バディとロージーをお迎えした版です。ホタルは 0.5.4 から 0.8.2 になりました。
zip の中の DLL の版の番号は、それぞれの開発の版のままです（バディ 0.2.2、ロージー 0.4.1、ホタル 0.8.2、チビ 0.8.3、ムッピー 0.5.4 など）。配布の版と、中身の開発の版は別のものです。

### チビで吸い出したときの時計（v1.2.0a）

| カート | 時計 |
|---|---|
| MBC3（ポケモン金・銀・クリスタルなど） | カートの時刻をセーブといっしょに写します（MusashiGB 0.9.0 から） |
| HuC-3（ロボポン）、TAMA5（たまごっち 3） | **MusashiGB 0.9.0a が要ります。** 0.9.0a なら、カートの時刻をセーブといっしょに写します。0.9.0 では写らず、遊び始めると時計は 0 から始まります |

HuC-3 の時計は答えが遅いので、写すのに少し時間がかかります。時計が答えないときは、セーブだけ保存されます（カートを抜き差しして、もう一度試してください）。

### 本体とプラグインの分け方（2026-12-19 から）

MusashiGB の配布物には、本体（exe）とコア（`gb.dll`）だけが入ります。カート・吸い出し機・ムッピー・画面フィルターのプラグインは、このリポジトリの配布物（GitHub Actions の成果物 `etc-plugins-windows`、または Releases の zip）から入れてください。
桃太郎コレクション2 など MMM01 のカートを遊ぶには、`cart_mmm01.dll` が要ります。

## 使い方

配る zip（`etc_Plug-in-v*.zip`）は [Releases](../../releases) にあります。

1. 展開する前に、zip を右クリック →「プロパティ」→「許可する」にチェック →「OK」。
2. zip を展開します。
3. 出てきた `plugins` フォルダを、MusashiGB のフォルダに上書きします。同じ名前の DLL だけが新しくなり、ほかのファイル（`gb.dll` やセーブ）は消えません。
4. MusashiGB を起動して、「プラグイン」→「プラグイン情報」に `cart_mbc7.dll` と `dumper_musashi.dll` が出ていれば完了です（古い `dumper_cheapdumperjp.dll` が残っていたら消してください）。

くわしい使い方は、上の表のそれぞれの説明書にあります。

## プラグインを作りたい人へ

[docs/PLUGIN_GUIDE.md](docs/PLUGIN_GUIDE.md) から読んでください。カート（`cart_*.dll`）、吸い出し機（`dumper_*.dll`）、画面フィルター（`filter_*.dll`）の作り方、雛形、見本があります。

## ソースからビルドする

clang・lld・llvm-dlltool があれば、Windows SDK なしで作れます（Linux / macOS / Windows）。

```
sh plugins/cart_mbc7/build.sh              # cart_mbc7.dll を作り、テスト（61 項目）を動かす
sh plugins/cart_mmm01/build.sh             # cart_mmm01.dll を作り、テスト（36 項目）を動かす
sh plugins/dumper_musashi/build.sh   # dumper_musashi.dll を作り、テストを動かす
sh plugins/filter_battery/build.sh         # filter_battery.dll（リアル電池）を作り、テスト（63 項目）を動かす
sh plugins/filter_lcd/build.sh             # 画面フィルターの見本（まだ配っていません）。テスト（70 項目）を動かす
sh tools/make_release.sh 1.2       # dist/etc_Plug-in-v1.2.zip を作る
```

同じソースからは、毎回まったく同じ DLL ができます（`/Brepro`）。

## 開発について

etc_Plug-in のプラグインは、作者が AI アシスタント（Claude、Muse など）と一緒に開発しています。実機での確認は作者が行い、採用する変更は作者が決めています。

### Copyright & AI-Assisted Development Notice

本プロジェクトの設計・仕様策定・デバッグ・動作検証は開発者（se1naxx）が行っていますが、ソースコードの実装には AI によるコード生成（Claude / Muse 等）を活用しています。人間による創作的寄与が認められる範囲については MIT License の下で著作権を保有・許諾し、AI 生成により著作権が発生しない部分についても、MIT License と同様の条件（無保証・自由な利用および改変の許可）で扱うものとします。

While the architecture design, specification, debugging, and hardware verification of this project were conducted by the developer (se1naxx), AI code generation tools (such as Claude and Muse) were utilized during implementation. For portions where human creative contribution is recognized, copyright is retained and licensed under the MIT License. For portions generated by AI that may not be eligible for copyright protection, they are likewise dedicated and permitted for free use, modification, and distribution under the same terms (including the "AS IS" disclaimer of warranty) as the MIT License.

### AI学習・自動収集・リバースエンジニアリングについて

etc_Plug-in の内容を AI／機械学習モデルの学習、データセット作成、そのための自動収集（スクレイピング）、および複製・クローン目的のリバースエンジニアリングに利用することに、著作権者は同意せず、許可しません。詳しくは [AI_USE_NOTICE.md](AI_USE_NOTICE.md) を参照してください（`robots.txt` と `.well-known/tdmrep.json` でも権利留保を明示しています）。なお、本明記は MIT License が付与する通常の利用・改変・再配布の権利を変更するものではありません。

The copyright holder does not consent to, and does not authorize, using the contents of etc_Plug-in for AI/machine-learning model training, dataset creation, automated collection (scraping) for such purposes, or reverse engineering aimed at cloning this project. See [AI_USE_NOTICE.md](AI_USE_NOTICE.md). This notice does not change the ordinary rights granted by the MIT License.

## ライセンスとお願い

- **ライセンス：** MIT（[LICENSE](LICENSE)）。Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
- **お願い：** このソフトを悪いことに使わないでください。プラグインを作る場合は、MusashiGBProject の表記を入れてください。
- **ROM について：** ROM は入っていません。自分で持っているカートリッジから吸い出したものを使ってください。
- **美咲フォント：** ムッピーのメニューの名前の絵には、門真なむさんの美咲フォントの字の形を使っています（自由に利用・改変・再配布できるフォント）。くわしくは [CREDITS.md](CREDITS.md)。
- **CheapDumperJP のファームウェア**（吸い出し機の中のプログラム）は、このリポジトリには入っていません。ファームウェアのライセンスは GPL-3.0 です。このプラグインは、ファームウェアと USB の通信で話すだけで、ファームウェアのコードは含んでいません。
- **安全について：** プラグインは MusashiGB の中で、本体と同じ権限で動くプログラムです。信頼できる配布元の DLL だけを入れてください。

## 商標について

ゲームボーイ（GAME BOY）は任天堂株式会社の登録商標です。本プロジェクトは個人が作ったもので、任天堂株式会社とは無関係であり、同社の公認・推薦を受けたものではありません。

---

<a id="english"></a>

# etc_Plug-in: official plugins for MusashiGB

**Latest is v1.4.0 (for MusashiGB 0.9.1; Buddy 0.2.2, Rosie 0.4.1, Hotaru 0.8.2, Chibi 0.8.3, Muppi 0.5.4).**

**Two new dogs have joined the family.**

- **[Buddy](plugins/buddy/README_EN.md)** (a beagle): rapid fire while you hold A or B. He wags his tail as many times as the button is pressed.
- **[Rosie](plugins/rosie/README_EN.md)** (a cocker spaniel): turns the volume down when the sound would go over a line you set, to protect your ears.

Both need **MusashiGB 0.9.1**. If they do not appear in the Plugins menu, get the new [MusashiGB](https://github.com/se1naxx/MusashiGB/releases).

**Update (December 19, 2026):** Dumping with a GBxCart RW v1.3 (using Chibi) and writing to Nintendo Power GB Memory cartridges (using Muppi) have both been tested on real hardware.
Use Chibi or MusashiDumper to dump cartridges, and Muppi to write them. Please only dump or write cartridges you own, for research, backups, and play.

This repository holds the official plugins for [MusashiGB](https://github.com/se1naxx/MusashiGB) (MusashiGB Project), plus a guide to making your own.

## What's included

| File | Name | What it does | Version |
|---|---|---|---|
| `cart_mbc7.dll` | Tilt control | Lets you play Kirby Tilt 'n' Tumble (MBC7, cartridge type `$22`) using its tilt sensor. You can tilt a DualShock 4 to steer. | 1.0 |
| `cart_mmm01.dll` | Multi-game carts | Lets you play MMM01 multi-game carts such as Momotarou Collection 2 (cartridge types `$0B`-`$0D`) from their menu. | 1.0 |
| `dumper_musashi.dll` | MusashiDumper (called `dumper_cheapdumperjp.dll` up to version 1.4) | Dumps Game Boy and Game Boy Color ROMs, saves, and clocks with a CheapDumperJP or MusashiRipper dumper. Writing a save back to a cartridge needs firmware that supports it. | 2.1 |
| `filter_battery.dll` | Real battery | Makes the battery run down as you play. When it runs out, the screen fades and a dark line flickers across it. This is only a visual effect. Needs MusashiGB 0.8.7 or later. | 1.2 |
| `cart_gbmem.dll` | GB Memory cartridges | Lets you play Nintendo Power GB Memory cartridges from their menu (both the original store menu and the Muppi menu). | |
| `dumper_chibi.dll` | Chibi | **For dumping only.** Dumps ROMs, saves, and clocks with a GBxCart RW v1.3 (firmware L1). The only time it writes to a cartridge is when Muppi asks it to write a GB Memory cartridge. | |
| `muppi.dll` | Muppi | **For writing only.** Writes games to a GB Memory cartridge: add games, put them in the menu, delete or replace them, or restore the cartridge from a backup. Open it from MusashiGB's Plugins menu. | |
| `filter_lcd.dll` | LCD filter | Makes the screen look like a real LCD. | |
| `tool_hotaru.dll` | [Hotaru](plugins/hotaru/README_EN.md) | Exchanges KISS MAIL letters with infrared cartridges (tested with Robot Ponkottsu), exchanges Pokemon Pinball scores, and passes on the light of a real remote control. To talk to real hardware you need [Hachi (MusashiIR)](https://github.com/se1naxx/MusashiIR), which you build with an Arduino. | 0.8.2 |
| `tool_buddy.dll` | [Buddy](plugins/buddy/README_EN.md) | Rapid fire while you hold A or B. Not available during link play. Needs MusashiGB 0.9.1. | 0.2.2 |
| `tool_rosie.dll` | [Rosie](plugins/rosie/README_EN.md) | Turns the volume down when the sound would go over a line you set. Off until you turn it on. Needs MusashiGB 0.9.1. | 0.4.1 |

More details on MusashiDumper: with supporting firmware, writing saves back to MBC7 and regular battery-save carts has been tested on real hardware. Since version 1.3 it also works with MusashiRipper. With MusashiRipper 1.0.0, dumping ROM-only, MBC1M, MBC5, MBC30 (including the clock), MBC7, TAMA5, HuC1, HuC3, and MMM01 carts was tested on real hardware from December 7 to 11, 2026. Writing saves back with MusashiRipper has not been tested on real hardware yet.

`cart_mbc7.dll` and `dumper_musashi.dll` need MusashiGB 0.8.3 or later. `filter_battery.dll` needs 0.8.7 or later.

### Which release is this? (v1.4.0, for MusashiGB 0.9.1)

etc_Plug-in v1.2.0 came out together with MusashiGB v0.9.0. It follows the earlier v1.1.
**v1.2.0a** adds clock dumping to Chibi and is meant for MusashiGB 0.9.0a. MBC3 clocks (Pokemon Gold, Silver, Crystal, and others) also work with MusashiGB 0.9.0. HuC-3 (Robopon) and TAMA5 (Tamagotchi 3) clocks need 0.9.0a.
**v1.3.0** adds Hotaru (`tool_hotaru.dll`). The other plugins behave the same as in v1.2.0a.
**v1.4.0** welcomes Buddy and Rosie. Hotaru goes from 0.5.4 to 0.8.2.
Each plugin inside the zip keeps its own version number (for example Buddy 0.2.2, Rosie 0.4.1, Hotaru 0.8.2, Chibi 0.8.3, Muppi 0.5.4). These are separate from the release number.

### Cartridge clocks when dumping with Chibi (v1.2.0a)

| Cartridge | Clock |
|---|---|
| MBC3 (Pokemon Gold, Silver, Crystal, and others) | The time on the cartridge is copied along with the save (MusashiGB 0.9.0 or later). |
| HuC-3 (Robopon), TAMA5 (Tamagotchi 3) | **Needs MusashiGB 0.9.0a.** With 0.9.0a, the time on the cartridge is copied along with the save. With 0.9.0 it is not copied, and the in-game clock starts from zero. |

The HuC-3 clock is slow to respond, so copying it takes a little while. If the clock doesn't respond, only the save is kept. Take the cartridge out, put it back in, and try again.

### What goes where (since December 19, 2026)

The MusashiGB download contains only the program (the .exe) and its core (`gb.dll`). All plugins, including cartridge support, dumpers, Muppi, and screen filters, come from this repository's Releases.
To play MMM01 carts such as Momotarou Collection 2, you need `cart_mmm01.dll`.

## How to install

Download the zip (`etc_Plug-in-v*.zip`) from [Releases](../../releases).

1. Before you extract it, right-click the zip, choose Properties, check "Unblock", and click OK.
2. Extract the zip.
3. Copy the `plugins` folder into your MusashiGB folder, replacing files when asked. Only plugins with the same names are replaced. Your other files, such as `gb.dll` and your saves, are not touched.
4. Start MusashiGB and open Plugins → Plugin info. If you see `cart_mbc7.dll` and `dumper_musashi.dll` in the list, you're done. If an old `dumper_cheapdumperjp.dll` is still there, delete it.

## Making your own plugin

Start with [docs/PLUGIN_GUIDE_EN.md](docs/PLUGIN_GUIDE_EN.md). It explains how to make cartridge plugins (`cart_*.dll`), dumper plugins (`dumper_*.dll`), and screen filters (`filter_*.dll`), with templates and examples.

## Building from source

You can build everything with clang, lld, and llvm-dlltool, on Linux, macOS, or Windows, without the Windows SDK. The commands are listed in the Japanese section above: `sh plugins/<name>/build.sh` builds each plugin and runs its tests.
Building the same source always produces exactly the same files (`/Brepro`).

## About development

The plugins are developed by the author together with AI assistants (Claude, Muse, and others). The author tests them on real hardware and decides which changes go in.
The copyright notice and the notice about AI training, scraping, and reverse engineering appear in English in the Japanese section above. See also [AI_USE_NOTICE.md](AI_USE_NOTICE.md).

## License and requests

- **License:** MIT ([LICENSE](LICENSE)). Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
- **Misaki font:** Muppi uses glyphs from the Misaki font by Num Kadoma to draw game titles for its menu. The font is free to use, modify, and share. See [CREDITS.md](CREDITS.md).
- **Please:** don't use this software for anything harmful. If you make a plugin, please credit MusashiGBProject.
- **ROMs:** no ROMs are included. Use ROMs dumped from cartridges you own.
- **CheapDumperJP firmware** (the program that runs inside the dumper) is not part of this repository and is licensed under GPL-3.0. MusashiDumper only talks to it over USB and contains none of its code.
- **Safety:** plugins run inside MusashiGB with the same permissions as MusashiGB itself. Only install plugins from sources you trust.

## Trademarks

Game Boy is a registered trademark of Nintendo Co., Ltd. This is a personal project and is not affiliated with or endorsed by Nintendo Co., Ltd.
