/* muppi_lang.h — ムッピーの画面の言葉（日本語／英語）。
 * 本体の言語の設定（MuppiWriter.language：0 = 日本語、1 = 英語）で切り替える。
 * TR(日本語, 英語)：muppi_en が 0 なら日本語、1 なら英語。L"" どうし、"" どうしで使う。
 * 英語の言葉は README とリリースノートにそろえる（Muppi、Chibi、MusashiDumper、backup、For writing only）。 */
#ifndef MUPPI_LANG_H
#define MUPPI_LANG_H
extern int muppi_en;
#define TR(ja, en) (muppi_en ? (en) : (ja))
#endif
