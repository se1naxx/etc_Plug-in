# ホタル — 作る人のためのメモ

使い方は [README.md](README.md)（英語は [README_EN.md](README_EN.md)）にあります。

## しくみ

```
ゲームボーイ実機 ⇄（赤外線）⇄ ハチ（Arduino Uno）⇄（USB）⇄ tool_hotaru.dll の窓
```

赤外線の会話は、100 万分の 1 秒の単位で進みます。USB では間に合わないので、**会話は全部 Uno がします。**
送る時も同じで、プラグインは手紙を Uno に預けるだけです。

ポートへ書く関数は `hotaru_port_write` の 1 つで、呼ぶのは `hotaru_ui.c` の `post_line` だけです。相手が「HOTARU」と名乗り、`@V,SEND,1` で送れると言い、使う人が「実機に送る」を押した時の行だけを書きます。

「MusashiGBに渡す」は、本体の口（`include/tool_plugin.h` の `send_kiss_mail_letter`）を呼ぶだけです。会話は MusashiGB の側がします。

本体なしで試すときは `rundll32 tool_hotaru.dll,HotaruOpen`。

## 確かめたこと（2026-12-23）

`Hotaru_Uno.ino` は、いまのハチ（`Hachi.ino`）の古い名前です。

| したこと | 結果 |
|---|---|
| 同じ会話のしかたの試作（MusashiIR_MAIL 0.2.3）で、DMG 実機のロボポンから受け取る | 1 回成功（153 文字全部、確かめ算も一致） |
| **ホタル 0.2.2 と `Hotaru_Uno.ino` 0.3.2 で、DMG 実機のロボポンから受け取る**（Windows、MusashiGB のメニューから開く） | 1 回成功。窓に英語の題名と本文が出て、ファイルにも保存できた |
| ホタル 0.3.0 で、DMG 実機の手紙を MusashiGB の中のロボポンへ渡す（Windows、MusashiGB PR #98 の組み立て） | 2 回成功。2 回目は、本文にひらがなを足した手紙で、窓とゲームの両方に同じ文が出た |
| ゲームが待っていない画面（KISS メニュー、送信中）で「中のゲームへ渡す」（いまの「MusashiGBに渡す」）を押す | 渡さずに、理由を出した |
| 渡し役の会話を、本物のコアとロボポンでくり返す（Linux） | 120 回中 120 回成功 |
| ホタルを開いたまま MusashiGB を閉じる | 成功（リコの Windows） |
| `Hotaru_Uno.ino` そのものを、MusashiGB の中のロボポンと話させる | 英語と日本語の手紙を受け取れた |
| **ホタル 0.4.0 と `Hotaru_Uno.ino` 0.4.0 で、DMG 実機のロボポンへ手紙を送る**（Windows） | 1 回成功（題名「ホタルテスト」、本文「こんにちは」） |
| `Hotaru_Uno.ino` 0.4.0 そのもので、待っている中のロボポンへ送る（Linux） | 60 回中 60 回成功。光を 5000 回に 1 回落とすと、30 回中 29 回 |
| 行の読み書きと文字の表のテスト | 508 項目 OK |

**まだ確かめていないこと**
- 0.2.3 で足した 2 つの案内（光が見えない時、手紙ではない通信の時）の、Windows での見た目
- 距離を変えること、カタカナや記号の手紙を実機から受け取ること
- 送る途中の「やめる」、相手がいない時の終わり方（Windows）
- 英語の画面
- ロボポン以外のカート、ゲームボーイカラー本体

## 数字の根拠

赤外線の数字と相手の見分け方は、[MusashiIR の docs/PROTOCOL.md](https://github.com/se1naxx/MusashiIR/blob/main/docs/PROTOCOL.md) にあります。ホタルの側の数字は次の 2 つで、どちらも試して選んだものです。

| 数字 | 今の値 | わけ |
|---|---|---|
| 名乗りを待つ | 6 秒 | Uno の起動 1〜2 秒に余裕を足した |
| Uno の返事を待つ | 0.5 秒を 12 回 | Uno が光を見ている 0.2 秒は、返事ができない |

## 組み立て

`./build.sh`（clang、lld、llvm-dlltool）。同じソースからは、毎回同じ DLL ができます。

| ファイル | 中身 |
|---|---|
| `hotaru_ui.c` | 窓と、本体から開く口（`include/tool_plugin.h`） |
| `hotaru_port.c` | COM ポート（書く所は 1 つだけ） |
| `hotaru_proto.c` | Uno から来る行と、文字の表 |
