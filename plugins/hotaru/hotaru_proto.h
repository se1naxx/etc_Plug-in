/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
 * etc_Plug-in: MusashiGB の公式プラグイン集 / official plugins for MusashiGB */
/* hotaru_proto.h — Uno と話す行を読み書きする所と、手紙の文字を直す所（OS に関係ない部分）。
 * 行の形は MusashiIR の firmware/Hachi/Hachi.ino の頭に書いてある。 */
#ifndef HOTARU_PROTO_H
#define HOTARU_PROTO_H
#include <stdint.h>

#define HOTARU_MAIL     153   /* 題名 17 + 本文 17 字 x 8 行 */
#define HOTARU_FILE     198   /* ハチが預かる手紙のファイル。中身の並びは hotaru_file.h */
#define HOTARU_COLS     17
#define HOTARU_TITLE    12    /* ゲームで題名に書ける文字の数 */
#define HOTARU_ROWS     8     /* 本文の行 */
#define HOTARU_PROTO    1     /* 話し方の版 */

enum { HT_NONE, HT_HELLO, HT_METER, HT_LIGHT, HT_GO, HT_DATA, HT_RESULT, HT_CAP, HT_ACK, HT_SENT, HT_TRADED, HT_AGAIN, HT_BURST, HT_FILE };

typedef struct {
    char     line[96];
    uint32_t n;
    int      over;             /* 長すぎる行。次の改行まで捨てる */
    /* 名乗り */
    int      hello;            /* 1 = ホタルだと分かった、-1 = ホタルだが話し方の版がちがう */
    char     fw[12];
    /* つながり具合 */
    int      heard, reached, light;
    /* 手紙 */
    uint8_t  mail[HOTARU_MAIL];
    uint8_t  have[HOTARU_MAIL];
    /* 結果 */
    int      result, steps, fixed, count;
    int      complete;         /* 1 = 153 文字がそろい、Uno も「受け取れた」と言っている */
    /* 実機へ送る（Uno 0.4.0 から） */
    int      canSend;          /* 1 = この Uno は手紙を送れる */
    int      ack;              /* 最後に Uno が「預かった」と言った番号 */
    int      sent;             /* 送った結果（HS_*） */
    /* ピンボールの点のこうかん（ハチ 0.6.0 から） */
    int      canTrade;         /* 1 = このハチは、点をこうかんできる */
    int      canGift;          /* 1 = このハチは、ふしぎなおくりものを運べる（0.8.0 から） */
    int      traded;           /* 結果（HQ_*） */
    int      way;              /* ハチが使う光の長さの番号（@U = 次に試す、@W = うまくいった）。-1 = まだない */
    /* リモコンの光（ハチ 0.7.0 から） */
    int      canBurst;         /* 1 = このハチは、光のついた時刻と長さを送れる */
    int      bursts;           /* 最後の行に入っていた光の数 */
    uint32_t at[8], len[8];    /* ついた時刻（ハチの時計）と、光っていた長さ。us */
    /* KISS メニューの「送信」（ハチ 0.8.0 から） */
    int      canFile;          /* 1 = このハチは、手紙のファイルを預かれる */
    uint8_t  file[HOTARU_FILE], fileHave[HOTARU_FILE];
    int      fileResult;       /* 0 = 終わりまで預かった。ほかは、途中でやめた理由（result と同じ番号） */
    int      fileComplete;     /* 1 = 198 文字がそろい、ハチも「預かった」と言っている */
    uint32_t bad;              /* 壊れていて捨てた行の数 */
} Hotaru;

void hotaru_init(Hotaru *h);
/* 1 文字ずつ渡す。行がそろって意味が分かったら HT_* を返す */
int  hotaru_feed(Hotaru *h, uint8_t c);

/* これから来る中身（@D）を、前のものとまぜない */
void hotaru_clear(Hotaru *h);
/* 中身の先頭 n 文字が、全部そろっていれば 1 */
int  hotaru_have(const Hotaru *h, int n);

/* 手紙の n 文字を UTF-16 にする。行の終わりの空白は落とす。返り値 = 文字数（out は n+1 以上） */
int  hotaru_text(const uint8_t *src, int n, uint16_t *out);

/* 書いた文字（UTF-16、行は \r\n）を、手紙の 153 文字にする。長い行は次の行へ送る。
 * 使えない文字があれば HE_CHAR を返し、その文字を *bad に入れる */
enum { HE_OK, HE_EMPTY, HE_TITLE, HE_BODY, HE_CHAR };
int  hotaru_encode(const uint16_t *title, const uint16_t *body, uint8_t *mail, uint16_t *bad);

/* ---- 手紙を Uno に預けて、送らせる ---- */
enum { HS_SENT, HS_NOBODY, HS_NOTMAIL, HS_BROKEN, HS_STOPPED };   /* Uno の @E の番号 */
enum { HQ_DONE, HQ_NOBODY, HQ_STOPPED = 4, HQ_UNSURE };                 /* Uno の @Q の番号 */
enum { HP_IDLE, HP_LOAD, HP_START, HP_RUN, HP_STOP };
#define HOTARU_OUT 64          /* 1 行の長さは、これより短い */
typedef struct {
    int      state, at, tries;
    uint64_t due;              /* 次に送りなおす時刻(ms)。0 = いますぐ */
    uint8_t  mail[HOTARU_MAIL];
    char     go;               /* 始める行。'S' = 手紙を送る、'P' = 点をこうかんする、'O' = おくりものを運ぶ */
} HotaruPost;
void hotaru_post_begin(HotaruPost *p, const uint8_t *mail);
/* data の n 文字（153 まで）を預けて、点のこうかんを始めさせる */
void hotaru_trade_begin(HotaruPost *p, const uint8_t *data, int n);
void hotaru_gift_begin(HotaruPost *p, const uint8_t *data, int n);
void hotaru_post_stop(HotaruPost *p);
/* Uno がいま聞いている（@M のすぐ後）。「やめる」を、待たずに送る */
void hotaru_post_listening(HotaruPost *p);
void hotaru_post_ack(HotaruPost *p, int v);
/* いま Uno へ書く 1 行を out に作る。返り値 = 長さ、0 = いまは書かない、-1 = Uno の返事がないのであきらめた */
int  hotaru_post_next(HotaruPost *p, uint64_t now, char *out);
#endif
