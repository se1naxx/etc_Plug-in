# filter_lcd 1.0 — 液晶フィルター

ゲームボーイの液晶の見た目（マス目・にじみ）を再現する画面フィルターです。

> **まだ配っていません。** 今は画面フィルターの見本です。色まで扱えるようにする口の拡張（`FILTER_CAP_COLOR`、MusashiGB 0.8.7 予定）のあとで作り直して配ります。

MusashiGB 0.8.6 以降の「画面フィルタープラグインの口 v1」用です。「表示」→「フィルター」に「液晶：自動」などで出ます。

## 種類
| 種類 | 見た目 |
|---|---|
| 自動 | 初代の画面なら「初代」、カラーの画面なら「カラー」 |
| 初代 | 暗いドットの間に明るい筋（本物と同じく、明るい背景ではマス目が見えない）、にじみ強め、ドットの影 |
| ポケット | 初代より筋が控えめ、にじみ弱め |
| カラー | 色のドットの間に細いすき間、にじみごく少し（速いスクロールでもぶれにくい） |
| にじみなし | 自動と同じマス目で、にじみを付けない（スクロールの速いゲーム向け） |

- 色は MusashiGB 本体のパレット・色補正のまま使います。フィルターは形だけを変えます。
- にじみはフィルターが自分でかけるので、使っている間は本体の残像（ghost=）は止まります。
- スーパーゲームボーイの画面には使えません（メニューで灰色になります）。

## 作り方
`sh build.sh`（clang と lld が要ります）。Windows の機能を1つも使わない DLL ができます（import なし）。
同じソースからは、毎回同じ DLL ができます。

## ライセンス
MIT。Copyright (c) 2026 KuroiLoliko (MusashiGBProject)。ほかのエミュレーターのコードは使っていません。

---

# filter_lcd 1.0 — LCD filter

A screen filter that recreates the look of the Game Boy LCD (pixel grid and ghosting).
**Not distributed yet**: for now it is the sample filter plugin. It will be reworked and released after the
API gains color handling (`FILTER_CAP_COLOR`, planned for MusashiGB 0.8.7).
For MusashiGB 0.8.6 or later (screen filter plugin API v1). It appears under View -> Filter as "液晶：自動" and so on.

Variants: Auto (DMG screen → DMG, Color screen → Color), DMG (light seams between dark pixels
like the real LCD, invisible on the light background; strong ghosting, pixel shadow), Pocket (fainter seams, light ghosting), Color (thin gaps, very light ghosting so fast scrolling stays clear),
No ghosting (same grid as Auto, no ghosting, for fast-scrolling games).
Colors come from MusashiGB's own palette and color correction; the filter only changes the shape.
The filter does its own ghosting, so the host's ghost= is turned off while it is in use.
Super Game Boy screens are not supported.

Build with `sh build.sh` (needs clang and lld). The DLL imports nothing from Windows,
and the same source always gives the same DLL. MIT license; no code from other emulators.
