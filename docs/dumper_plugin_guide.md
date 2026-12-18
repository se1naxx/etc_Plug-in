# 吸い出し機プラグインの作り方（吸い出し機プラグインの口 v1）

MusashiGB 0.8.3 以降は、`plugins` フォルダに置く DLL（`dumper_*.dll`）で、カートリッジ吸い出し機を使えます。
この文書は、自分の吸い出し機のプラグインを作るための手引きです。

English: [dumper_plugin_guide_EN.md](dumper_plugin_guide_EN.md)

- 約束（API）：`include/dumper_plugin.h`
- 雛形：`templates/dumper_template/`（このままビルドすると、読み込まれてメニューに出る最小の DLL）
- 見本：`plugins/dumper_musashi/`（CheapDumperJP。COM ポート、時間切れ、中止、MBC6/MBC7、書き戻しのやり直しまで）

---

## 1. 分担：DLL がすること・本体がすること

いちばん大事な約束です。**DLL は「機械と話して、生のバイトを返す」ことだけをします。**

| DLL がすること | 本体（MusashiGB）がすること |
|---|---|
| 機械（COM ポートや USB）を開く・閉じる | 吸い出し機を選ぶメニューと画面、ポートの一覧 |
| 機械に命令を送り、返ってきたバイトを受け取る | ROM のヘッダーが正しいかの確認、大きさの確認 |
| 時間切れ・中止・失敗の理由を伝える | ファイル名を決めて ROM・.sav を書く（表のスレッドで） |
| 進み具合を伝える | セーブのロック、書き戻し前の退避（.sav.bak）、書き戻し後の読み直しと比較（.verify） |
| | 時計の未使用ビットを消して、.sav の末尾を作る |

本体がこれだけのことをするので、DLL を作る人は**セーブを守る仕組みを自分で書く必要がありません**。逆に、DLL の中でファイルを書いたり、データを勝手に直したりしないでください。

## 2. 始め方

1. `templates/dumper_template` を丸ごとコピーします。
2. `dumper_template.c` を `dumper_<名前>.c` に名前を変えます。**DLL の名前は必ず `dumper_` で始め、全部小文字にしてください。**
3. 「1. 名前とできること」で、名前・版・対応する機種（`systems`）・できること（`caps`）を決めます。
4. 「2. 機械と話す部分」の TODO を書きます（`dev_open`・`dev_close`・`dev_read_rom`・`dev_read_save`）。
5. 時計や書き戻しもできる機械なら、`dumpClock`・`restoreSave` を書いて、表と `caps` に足します。
6. テストを自分の機械に合わせて直し、通します（5章）。
7. ビルドして、できた DLL を MusashiGB の `plugins` に置きます。

## 3. 関数の説明

DLL が出す関数は3つです。

```c
uint32_t          dumper_api_version(void);   /* DUMPER_API_VERSION（1）を返す */
const DumperInfo *dumper_info(void);          /* 名前・版・できること・対応する機種 */
const DumperApi  *dumper_api(void);           /* 関数の表 */
```

### DumperInfo

| 欄 | 中身 |
|---|---|
| `apiVersion` / `structSize` | `DUMPER_API_VERSION` と `sizeof(DumperInfo)`。このまま書く |
| `name` | メニューに出る名前（UTF-8）。本体が「（プラグイン）」を付けて出す |
| `version` | プラグインの版 |
| `caps` | できること。`ROM`・`SAVE`・`CLOCK`（時計）・`RESTORE`（書き戻し）・`PORT`（ポートの選択が要る）。ないものはボタンが出ない |
| `systems` | 対応する機種。ゲーム機のプラグインと同じ名前をカンマで（例：`"gb,gbc"`、`"md"`）。今の機種と重なるときだけ、メニューで選べる（重ならなければ灰色） |

### 表（DumperApi）の関数

どれも、成功なら 0、失敗なら負の値（`DUMPER_E_*`）を返します。**失敗するときは、先に `host->log` で理由を1行送ってください。** 本体は、失敗の直前に来たログの1行を、そのままメッセージに出します。

| 関数 | すること |
|---|---|
| `open(host, port, &session)` | 機械を開き、使えるまで待つ（Arduino のリセット待ちなど）。`PORT` がなければ `port` は NULL |
| `close(session)` | 閉じる。NULL を渡されても、2回呼ばれても、必ず戻る |
| `dumpRom(session, host, cart, buf, cap, &size)` | ROM を読む。`cart->header` は NULL（まだ分からない） |
| `dumpSave(session, host, cart, buf, cap, &size)` | セーブを読む。`cart->saveSize` は本体がヘッダーから出した大きさ（目安） |
| `dumpClock(session, host, cart, buf, cap, &size)` | カートの時計を読む（任意）。形は機種ごと。gb の MBC3 は5バイト |
| `restoreSave(session, host, cart, data, size, &written)` | セーブを書き戻す（任意）。`written` に本当に書いた大きさ |

本体は、1回開いたまま、いくつかの関数を続けて呼びます。
- セーブ：`open` → `dumpSave` →（時計つきなら）`dumpClock` → `close`
- 書き戻し：`open` → `dumpSave`（退避）→ `restoreSave` → `dumpSave`（確認）→ `close`

### DumperCart（本体が渡すカートの情報）

| 欄 | 中身 |
|---|---|
| `system` | 機種（`systems` のうちの1つ）。対応しない機種なら、**機械に何も送らずに** `DUMPER_E_UNSUPPORTED` |
| `header` / `headerSize` | 読み込んでいるゲームの ROM の先頭。gb/gbc は 0x150 バイト。ROM の吸い出しでは NULL |
| `saveSize` | セーブの大きさの目安。0 ならセーブなし |

`structSize` で、欄があるかを確かめてから読みます（雛形の `cart_ok`・`cart_header`・`cart_save_size` がそのまま使えます）。

### 失敗の種類

| 値 | いつ |
|---|---|
| `DUMPER_E_NO_DEVICE` | ポートが開けない、機械が答えない |
| `DUMPER_E_NO_CART` | カートが挿さっていない、読めない |
| `DUMPER_E_NO_SAVE` | このカートにセーブがない |
| `DUMPER_E_CANCELLED` | `host->cancelled` が 1 を返したので止めた |
| `DUMPER_E_TIMEOUT` | 機械が決まった時間答えなかった |
| `DUMPER_E_TOO_SMALL` | 本体が用意した場所が足りない。`*size` に要る大きさを入れる |
| `DUMPER_E_DEVICE` | そのほか機械の側の失敗 |
| `DUMPER_E_UNSUPPORTED` | この機種・このカートではできない |

## 4. 守ること

| 規則 | 理由 |
|---|---|
| **時間切れは DLL が持つ。** 機械が黙っても、決まった時間で必ず戻る | DLL が戻らないと、本体の吸い出しの画面も閉じられない |
| **長い処理の中で、時々 `host->cancelled` を見る。** 1 なら機械を止めて `DUMPER_E_CANCELLED` | 「中止」ボタンを効かせるため。50 ミリ秒ごとくらいが目安 |
| **`host` の3つの道具は、本体に呼ばれている間だけ使う。** 取っておいて、別のスレッドから呼ばない | 本体は DLL を裏のスレッドから呼び、道具もそのスレッドの上で動く |
| **`log` に渡した文字列は、本体がすぐ写す。** DLL 側では、使い終わったら捨ててよい | — |
| **データは本体が用意した `buf` に書く。** DLL がメモリを確保して返さない | 足りなければ `DUMPER_E_TOO_SMALL` と要る大きさ |
| **同時に開くのは1つだけ。** 2回目の `open` は断る | 状態は静的に1つ持てばよく、メモリの確保が要らない |
| **ファイルを書かない。** ROM・.sav・ログのファイルは本体が書く | セーブを守る仕組みを、本体の1か所にまとめるため |
| **OS の機能は使ってよい**（COM ポートなど）。ただし libc には頼らない | 配る DLL が、ほかのファイルなしで動くように |

## 5. テスト

吸い出し機のプラグインは、機械がないと試せない部分が多いので、**偽の機械を相手にするテスト**を作るのがおすすめです。

- **見本：** `plugins/dumper_musashi/cdj_test.c`（82 項目）。機械と話す部分を「通信（ポートの読み書き）」と「処理（包み・流れ・時間切れ）」に分けて、Linux では socketpair の向こうに偽の CheapDumperJP を置いています。Windows で動く部分と違うのは、COM ポートの層だけです。
- **最低限、確かめること：**
  - 成功（ROM・セーブ。進み具合が最後まで行く）
  - 機械が答えない（`DUMPER_E_NO_DEVICE` / `DUMPER_E_TIMEOUT`、決まった時間で戻る）
  - 中止（すぐ戻り、機械に止まるよう伝えている）
  - 機械がエラーを返す（理由がログの最後の1行に出る）
  - 場所が足りない（`DUMPER_E_TOO_SMALL` と要る大きさ）
  - 対応しない機種（機械に何も送らない）
  - 1回開いたまま、続けて呼んでも動く（退避 → 書き戻し → 確認）
- **わざと壊して確かめる：** テストが通ったら、コードをわざと1か所壊して、テストが失敗するかを見てください。失敗しなければ、そのテストは何も確かめていません。
- **本体の側：** MusashiGB 本体のリポジトリの `src/host/testdata/dumper/` には、本体の動きを確かめるための偽のプラグイン（版違い・表が短い・関数が足りない・DLL ではない、など）があります。

## 6. ビルド

C ランタイムをつながないのが要点です。

- **Linux / macOS（clang + lld）：** `build.sh`。Windows 用の DLL を作って、テストも動かします。
- **Visual Studio：** 「x64 Native Tools Command Prompt for VS」で `build_msvc.bat`。
- **MinGW-w64：** `build_mingw.bat`。

OS の機能（`CreateFileW` など）を使う場合、Visual Studio と MinGW は `kernel32.lib` をつなげば足ります。clang + lld で Windows SDK がない場合は、見本の `kernel32_min.def` のように、使う関数だけを書いた .def から `llvm-dlltool` で import ライブラリを作れます。

## 7. MusashiGB で確かめる

`plugins` に DLL を置いて起動します。

| 見る場所 | 読み込めたとき |
|---|---|
| `logs\musashigb.log` | `dumper plugin: <名前> <版> (API v1)` |
| 「プラグイン」→「プラグイン情報」 | 「吸い出し機」の欄に名前と対応機種が出る |
| 「ROM吸い出し」メニュー | `<名前>（プラグイン）...` が出る（今の機種と `systems` が重ならないときは灰色） |

読み込めなかったときは、「プラグイン情報」の「読み込まなかったもの」とログに理由が出ます。よくある理由：
- 3つの関数のどれかが出ていない
- `apiVersion` が 1 ではない
- `DumperInfo` に `systems` がない（古い下書きの形）
- 名前が `dumper_` で始まっていない、大文字が混ざっている

## 8. 配る前に

- **ROM は同梱しないでください。** テストのデータも、自分で作ったものだけにしてください。
- **説明書に書くこと：** 対応する吸い出し機（とファームウェアの版）、対応する機種、必要な MusashiGB の版。**MusashiGBProject** の表記も入れてください。
- **吸い出し機のファームウェアのライセンスに気をつけてください。** たとえば CheapDumperJP のファームウェアは GPL-3.0 です。DLL がファームウェアと通信で話すだけなら影響はありませんが、ファームウェアのコードを DLL に写したり、ファームウェアを直した差分を一緒に配ったりする場合は、そのライセンスに従う必要があります。
- **安全について：** DLL は MusashiGB の中で本体と同じ権限で動きます。ソースを一緒に公開し、DLL の md5 などを書いておくと、使う人が確かめやすくなります。
