# チビ（GBxCart RW v1.3 用の吸い出し機プラグイン）

市販の吸い出し機 GBxCart RW v1.3（L1 ファームウェア）を、MusashiGB の吸い出し機として使うためのプラグインです。
いまは読むだけです（ROM、セーブ、GB メモリの隠れた地図）。書き込みはまだできません。

## 使い方

1. `dumper_chibi.dll` を MusashiGB の `plugins` フォルダに入れます。
2. FlashGBX を閉じます（同じ COM ポートは、二つのアプリから同時には使えません）。
3. MusashiGB の吸い出しで「チビ（GBxCart RW v1.3）」を選び、GBxCart RW の COM ポートを選びます。

## できること

- GBxCart RW の版を確かめる（v1.3 の L1 ファームだけを相手にします。ほかは断ります）
- ヘッダーのチェックサムを確かめる（合わなければ、差し込みを確かめてくださいと出して止まります）
- ROM の吸い出し（MBC なし、MBC1、MBC2、MBC3、MBC5、GB メモリの 1MB まるごと）
- セーブの吸い出し（MBC1、MBC2、MBC3、MBC5。GB メモリのセーブはまだ）
- GB メモリの隠れた地図（256 バイト）を読む

## 約束

- 読み込まれただけでは、機械に何も送りません。開いたときに送るのは、版の問い合わせだけです。
- カートに送るのは、バンクの切り替えと、GB メモリの窓の命令（読むためのもの）だけです。
- GBxCart RW での結果は、ムサシダンパーの結果と分けて記録してください。

## ファイル

```
  chibi_plugin.c   口（dumper_plugin.h）とカートの読み方
  chibi_gbx.c/.h   GBxCart RW（L1）と話す層
  chibi_test.c     偽の GBxCart RW と偽のカートでのテスト
  build.sh         ビルド（clang + lld）とテスト。COM ポートの層は ../dumper_musashi のものを使う
  DESIGN.md        設計（段階の分け方、まだわからないこと）
  SOURCES.md       読んだもの（出所）
```

通信のしかたは FlashGBX（GPLv3）を読んで理解し、コードは自分で書いています。
FlashGBX のコードは写していません。読んだものは SOURCES.md にあります。
ライセンスは MIT です。
