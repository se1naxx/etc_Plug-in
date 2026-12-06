etc_Plug-in v@VERSION@ — MusashiGB の公式プラグイン集（MusashiGBProject）
MusashiGB 0.8.3 以降用

■ 入っているもの
  plugins\cart_mbc7.dll              ジャイロ操作（コロコロカービィ、MBC7）     版 1.0  md5 @MD5_CART@
#DUMPER#  plugins\dumper_musashi.dll         ムサシダンパー（CheapDumperJP・MusashiRipper） 版 1.5  md5 @MD5_CDJ@
  ROM は入っていません。ご自分で持っているカートリッジから吸い出したものを使ってください。

■ 入れ方
  1. 展開する前に、zip を右クリック →「プロパティ」→「許可する」にチェック →「OK」を押します。
  2. zip を展開します。
  3. 出てきた plugins フォルダを、MusashiGB のフォルダに上書きします。
     同じ名前の DLL だけが新しくなり、ほかのファイル（gb.dll やセーブ）は消えません。
  4. MusashiGB を起動して、「プラグイン」→「プラグイン情報」を開きます。
     次の名前が出ていれば完了です。
       カート      cart_mbc7.dll
#DUMPER#       吸い出し機  dumper_musashi.dll  MusashiDumper 1.5
     出ていないときは、「読み込まなかったもの」に理由が出ます。
     Windows やウイルス対策ソフトが DLL を止めた場合も、ここに理由が出ます。

■ ジャイロ操作（cart_mbc7.dll）
  ・コロコロカービィなど、カートの種類が MBC7（$22）のゲームで使われます。
  ・DualShock 4（PS4 コントローラー）を USB でつなぐと、傾きで操作できます。
    Bluetooth では傾きのデータが届かないので、USB を使ってください。
  ・最初に「エミュレーション」→「傾きの校正...」を1回してください。
  ・ゲーム中にタッチパッドを短く押すと、今の持ち方を「水平」として取り直します。

#DUMPER#■ ムサシダンパー（dumper_musashi.dll）
#DUMPER#  ・1.4 までの名前は dumper_cheapdumperjp.dll です。入れ替えるときは、古い dumper_cheapdumperjp.dll を消してください。
#DUMPER#  ・吸い出し機 CheapDumperJP（これまでのファームウェア・MusashiRipper）で、ROM・セーブ・時計を吸い出し、セーブを書き戻せます。
#DUMPER#  ・「ROM吸い出し」メニューの「MusashiDumper...」から使います。
#DUMPER#  ・ROM とセーブの吸い出しは、実機で確かめてあります。
#DUMPER#  ・セーブの書き戻しには、書き戻しに対応したファームウェアが必要です。
#DUMPER#    対応ファームウェアで、コロコロカービィ（MBC7、256 バイト）と通常のセーブ（8 KB）の書き戻しを実機で確かめてあります。
#DUMPER#    対応していないファームウェアでは、約 15 秒で「ファームウェアが書き戻しに対応していない可能性があります」と出て止まり、
#DUMPER#    カートには何も書かれません。
#DUMPER#  ・書き戻す前のセーブは .sav.bak に残り、書き戻したあとは読み直して確かめます（MusashiGB 本体の機能）。
#DUMPER#
■ 安全について
  プラグインは MusashiGB の中で、本体と同じ権限で動くプログラムです。
  上の md5 と、手元の DLL の md5 が同じかを確かめると安心です（PowerShell で
  Get-FileHash plugins\*.dll -Algorithm MD5）。信頼できる配布元の DLL だけを入れてください。

■ ライセンスとお願い
  MIT ライセンス。Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
  お願い：このソフトを悪いことに使わないでください。
          プラグインを作る場合は、MusashiGBProject の表記を入れてください。
  ソースとプラグインの作り方は、GitHub の etc_Plug-in にあります。
