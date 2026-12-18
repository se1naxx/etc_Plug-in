# チビが読んだもの（出所の記録）

チビの通信のしかたは、ここに書いたものを読んで理解し、コードは自分で書いています。
読んだものを増やしたら、ここに足します。
コードをそのまま写したところはありません。

## FlashGBX（Lesserkuma、GPLv3）

- 置き場所：https://github.com/Lesserkuma/FlashGBX
- 版：main の c82c65a2ca65cfd0e0bfc6dc2f3e99c46eb8ebaa（2026-12-08）
  - `FlashGBX/hw_GBxCartRW.py`：つなぎ方、版の問い合わせ、v1.3 の通信速度と一度に送る大きさ
  - `FlashGBX/LK_Device.py`：命令と変数の表、送り方と受け方、返事の待ち方、ゲームボーイのモードへの切り替え、ヘッダーの読み方、カートの読み書き、セーブの読み書き、フラッシュの ID の見分け方、GB メモリの書き方の選び分け
  - `FlashGBX/Mapper.py`：MBC1・MBC1M・MBC5・MMM01・HuC-1・G-MMC1（GB メモリ）のバンクの切り替え、GB メモリの窓の命令、ROM 全体を見せる形、地図の読み方
  - `FlashGBX/RomFileDMG.py`：詰め合わせのカート（MBC1M など）をどう見分けているか。チビはタイトルの一覧ではなく、ロゴの欄を比べて見分ける
  - `FlashGBX/Flashcart.py`：GB メモリに書く前の準備（UnlockForWriting）と、消し方の位置（チビは消す所を使っていない）
  - `FlashGBX/LK_Device.py` の WriteROM_GBMEMORY と、書く前の変数の決め方：L1 で GB メモリに 128 バイトずつ書く手順
  - `FlashGBX/GBMemory.py`：地図を作り直すときに、古い地図から引き継ぐもの
  - `FlashGBX/config/fc_DMG_GB_Memory.txt`：フラッシュの ID と地図を読むときの命令の並び
- 版：3.37 のタグ 8ba45ad140239a19a1d232df57a6fedc6061a73a（2024-03-01。v1.3 に本体が対応していた最後の版）
  - `FlashGBX/hw_GBxCartRW.py`、`FlashGBX/hw_GBxCartRW_ofw.py`、`FlashGBX/Flashcart.py`、`FlashGBX/fw_GBxCartRW_v1_3.py`、`FlashGBX/config/fc_DMG_GB_Memory.txt`：ファームウェアの種類ごとの違いと、GB メモリの書き込みの順番

## flashgbx-rescue（ChisLightyear）

- 置き場所：https://github.com/ChisLightyear/flashgbx-rescue
- 解説：https://www.chiscart.com/blog/FlashGBX5.2.1-Rescue/
- 版：a0b0a0a1af8226cbb40c266179b6d35488710968（2026-12-11）
  - `README.md`、`CHANGELOG.md`、`gbxcart_rw_v13.py`：FlashGBX 5.2.1 で v1.3（L1 ファーム）を使う方法
- ライセンスのファイルがないので、読むだけにして、何も写していません。

## GBxCart RW（insideGadgets）

- 置き場所：https://github.com/insidegadgets/GBxCart-RW
- ライセンスが CC BY-NC-SA 4.0 であることだけを確かめました。ソースは開いていません。

## 開かないもの

- CartReader の系統と WriteBoy は開きません（リコとの約束）。
