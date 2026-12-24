/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
 * etc_Plug-in: MusashiGB の公式プラグイン集 / official plugins for MusashiGB */
/* hotaru_ui.c — ホタル（Hotaru）の窓。MusashiIR プロジェクト、1 段目：実機の手紙を受け取って見せる。
 * 光の会話は全部 Uno がする。ここは COM ポートを読んで、窓に出すだけ。
 * 本体からは include/tool_plugin.h（道具プラグインの口 v1）で開く。
 * 本体なしで試す（Windows）：rundll32 tool_hotaru.dll,HotaruOpen      英語：rundll32 tool_hotaru.dll,HotaruOpen en */
#include "hotaru_win32.h"
#include "hotaru_port.h"
#include "hotaru_proto.h"
#include "../../include/tool_plugin.h"

#define VERSION_A "0.5.4"
#define VERSION_W L"0.5.4"

static int g_en;
#define TR(ja, en) (g_en ? (en) : (ja))

static HINSTANCE g_inst;
static HFONT g_font, g_bold, g_small, g_mail;
static HBRUSH g_face, g_track, g_green, g_yellow, g_mid, g_needle;

void *memset(void *d, int c, size_t n);
void *memcpy(void *d, const void *s, size_t n);
void *memset(void *d, int c, size_t n) { uint8_t *p = d; while (n--) *p++ = (uint8_t)c; return d; }
void *memcpy(void *d, const void *s, size_t n) { uint8_t *p = d; const uint8_t *q = s; while (n--) *p++ = *q++; return d; }
BOOL WINAPI _DllMainCRTStartup(HINSTANCE h, DWORD reason, void *r);
BOOL WINAPI _DllMainCRTStartup(HINSTANCE h, DWORD reason, void *r) { (void)r; if (reason == 1) g_inst = h; return 1; }

enum { ID_PORT = 101, ID_CONNECT, ID_REFRESH, ID_SAVE, ID_GIVE, ID_POST, ID_TAKE, ID_BODY, ID_CLOSE, ID_AUTO, ID_TIMER };
enum { ST_CLOSED, ST_ASKING, ST_READY };
#define BLIND_MS      10000u    /* [仮] つないでから光がまったく来ない時に、リモコンで試す案内を出すまで */
#define POST_QUIET_MS 15000u   /* [仮] 送る会話はふつう 1 秒。呼びなおしを入れても、これより短い */
#define HELLO_WAIT_MS 6000u    /* [仮] 名乗りを待つ長さ。Uno は最初の 1〜2 秒、起動の準備をしている */
/* 光のメーター。ゲームのいちばん短い間かくは 110us。光が 0 なら見えず、110 なら次の光とつながって読めない。
   だから、まんなかの 55 がいちばん余裕のある所になる（リコの案、2026-12-23） */
#define LIGHT_FULL    110      /* [決] */
#define LIGHT_MID     (LIGHT_FULL / 2)
#define LIGHT_BAND    20       /* [仮] まんなかから、ここまでを「いい感じ」とする。実機では 74us で送れた。90us では通りにくかった */

static struct {
    HWND hw, port, autoBox, connect, refresh, status, title, body, save, give, post;
    int state, portNo;
    int dumperNo;              /* 本体が教えてくれた、吸い出し機のポート。0 = 分からない */
    uint64_t openedAt, meterAt, postAt;
    uint64_t blindAt;                     /* 0 でなければ、つないでから光を 1 度も見ていない（始めた時刻） */
    int busy;                  /* 1 = 会話の途中（動かさないで） */
    int got;                   /* 受け取った手紙の数 */
    int host;                  /* 1 = MusashiGB から開かれた（MusashiGB のボタンを出す） */
    int32_t (*send)(const uint8_t *, uint32_t);   /* 本体の「中のゲームへ渡す」口。0 = 本体が対応していない */
    int32_t (*take)(uint8_t *, uint32_t);         /* 本体の「中のゲームから受け取る」口。0 = 本体が対応していない */
    int fixing;                /* 1 = 改行を直している途中 */
    HotaruPost po;             /* Uno に手紙を預けて、実機へ送らせる */
    int asking;                /* 1 = 書きかけの手紙をどうするか、聞いている */
    WCHAR titleW[64], bodyW[512];       /* 窓の文字を読んだもの */
    SYSTEMTIME when;
    WCHAR shown[256];
    Hotaru h;
} G;

static void set_status(const WCHAR *s) {
    int same = 1, i = 0;
    for (;; i++) { if (G.shown[i] != s[i]) { same = 0; break; } if (!s[i]) break; }
    if (same) return;
    for (i = 0; s[i] && i < 255; i++) G.shown[i] = s[i];
    G.shown[i] = 0;
    SetWindowTextW(G.status, G.shown);
}

static int light_side(void) { return G.h.light < LIGHT_MID - LIGHT_BAND ? -1 : G.h.light > LIGHT_MID + LIGHT_BAND ? 1 : 0; }

static const RECT METER = { 16, 142, 444, 232 };

static void bar(HDC dc, int y, const WCHAR *name, int v) {
    WCHAR t[32];
    RECT n = { 16, y, 96, y + 24 }, all = { 100, y + 5, 370, y + 19 }, fill = all, num = { 380, y, 444, y + 24 };
    DrawTextW(dc, name, -1, &n, DT_VCENTER_SINGLE);
    FillRect(dc, &all, g_track);
    fill.right = fill.left + (all.right - all.left) * v / 25;
    if (v) FillRect(dc, &fill, v == 25 ? g_green : g_yellow);
    wsprintfW(t, L"%d/25", v);
    DrawTextW(dc, t, -1, &num, DT_VCENTER_SINGLE);
}

static void paint(HWND hw) {
    PAINTSTRUCT ps; HDC dc = BeginPaint(hw, &ps);
    HGDIOBJ old = SelectObject(dc, g_font);
    SetBkMode(dc, 1); SetTextColor(dc, RGB(30, 40, 55));
    FillRect(dc, &METER, g_face);
    bar(dc, 142, TR(L"聞く", L"Hearing"), G.h.heard);
    bar(dc, 170, TR(L"届く", L"Reaching"), G.h.reached);
    /* 光：まんなかの緑に、針を合わせる */
    WCHAR t[48];
    int L = G.h.light, x0 = 100, w = 220;
    RECT a = { 16, 198, 96, 222 }, b = { 330, 198, 444, 222 }, all = { x0, 203, x0 + w, 217 };
    RECT good = { x0 + w * (LIGHT_MID - LIGHT_BAND) / LIGHT_FULL, 203, x0 + w * (LIGHT_MID + LIGHT_BAND) / LIGHT_FULL, 217 };
    RECT mid = { x0 + w / 2, 200, x0 + w / 2 + 1, 220 };
    DrawTextW(dc, TR(L"光", L"Light"), -1, &a, DT_VCENTER_SINGLE);
    FillRect(dc, &all, g_track);
    FillRect(dc, &good, L ? g_green : g_mid);
    FillRect(dc, &mid, g_needle);
    if (L) {
        int x = x0 + w * (L > LIGHT_FULL ? LIGHT_FULL : L) / LIGHT_FULL;
        RECT n = { x - 3, 198, x + 3, 222 };
        FillRect(dc, &n, g_needle);
        wsprintfW(t, L"%d %s", L, light_side() < 0 ? TR(L"弱い", L"Weak") : light_side() > 0 && G.h.heard < 25 ? TR(L"まぶしい", L"Too bright") : TR(L"いい感じ", L"Good"));
        DrawTextW(dc, t, -1, &b, DT_VCENTER_SINGLE);
    }
    SelectObject(dc, old);
    EndPaint(hw, &ps);
}

static int g_okNo;             /* 前に「HOTARU」と名乗ったポート。0 = まだない */
static int g_auto = 1;         /* 1 = 窓を開いたら、g_okNo に自動でつなぐ */

/* 覚え書き。DLL と同じフォルダの hotaru.ini に、名乗ったポートの番号と製品名、自動でつなぐかを置く。
 * 書けない場所なら、覚えないだけで、ほかは同じに動く */
static WCHAR g_ini[300], g_okName[96];

static int same_text(const WCHAR *a, const WCHAR *b) {
    while (*a && *a == *b) { a++; b++; }
    return *a == *b;
}

static void ini_load(void) {
    int n = (int)GetModuleFileNameW(g_inst, g_ini, 280), k = n;
    g_ini[k = n > 0 && n < 280 ? n : 0] = 0;
    while (k > 0 && g_ini[k - 1] != '\\') k--;
    if (!k) { g_ini[0] = 0; return; }
    const WCHAR *f = L"hotaru.ini";
    for (int i = 0; i < 11; i++) g_ini[k + i] = f[i];
    int port = (int)GetPrivateProfileIntW(L"hotaru", L"port", 0, g_ini);
    g_okNo = port >= 1 && port <= 99 ? port : 0;
    g_auto = GetPrivateProfileIntW(L"hotaru", L"auto", 1, g_ini) != 0;
    GetPrivateProfileStringW(L"hotaru", L"name", L"", g_okName, 96, g_ini);
}

static void ini_save(void) {
    WCHAR t[16];
    if (!g_ini[0]) return;
    wsprintfW(t, L"%d", g_okNo);
    WritePrivateProfileStringW(L"hotaru", L"port", t, g_ini);
    WritePrivateProfileStringW(L"hotaru", L"name", g_okName, g_ini);
    WritePrivateProfileStringW(L"hotaru", L"auto", g_auto ? L"1" : L"0", g_ini);
}

/* 相手が HOTARU と名乗った時だけ呼ぶ */
static void remember_port(void) {
    WCHAR name[96];
    hotaru_port_name(G.portNo, name, 96);
    if (g_okNo == G.portNo && same_text(name, g_okName)) return;
    g_okNo = G.portNo;
    for (int i = 0; i < 96; i++) g_okName[i] = name[i];
    ini_save();
}

/* 自動で開いてよいのは、前に名乗ったポートだけ。吸い出し機のポートや、別の製品に変わったポートは開かない */
static int auto_port(void) {
    WCHAR name[96];
    if (!g_auto || !g_okNo || g_okNo == G.dumperNo || !hotaru_port_exists(g_okNo)) return 0;
    hotaru_port_name(g_okNo, name, 96);
    return same_text(name, g_okName) ? g_okNo : 0;
}

/* 番号を先に書く。箱がせまくても、番号は見える */
static void list_ports(void) {
    WCHAR t[160], name[96];
    SendMessageW(G.port, CB_RESETCONTENT, 0, 0);
    int sel = -1, k = 0;
    for (int n = 1; n <= 99; n++) {
        if (!hotaru_port_exists(n)) continue;
        hotaru_port_name(n, name, 96);
        wsprintfW(t, name[0] ? L"COM%d — %s%s" : L"COM%d%s%s", n, name,
                  n == G.dumperNo ? TR(L"（吸い出し機）", L" (dumper)") : n == g_okNo ? TR(L"（ホタル）", L" (Hotaru)") : L"");
        LRESULT i = SendMessageW(G.port, CB_ADDSTRING, 0, (LPARAM)t);
        if (i < 0) continue;
        SendMessageW(G.port, CB_SETITEMDATA, (WPARAM)i, n);
        if (n == G.portNo) sel = k;
        k++;
    }
    /* 前に自分でつなげたポートがあるときだけ選んでおく。勝手には選ばない */
    SendMessageW(G.port, CB_SETCURSEL, (WPARAM)(LRESULT)sel, 0);
}

static void post_button(void) {
    SetWindowTextW(G.post, G.po.state == HP_IDLE ? TR(L"実機に送る", L"Send to GB") : TR(L"やめる", L"Stop"));
}

/* Uno へ書くのは、ここだけ。相手がホタルだと名乗っていて、使う人が「実機に送る」を押した時の行だけを書く */
static void post_line(void) {
    char line[HOTARU_OUT];
    if (G.state != ST_READY || G.h.hello != 1 || !G.h.canSend) return;
    int n = hotaru_post_next(&G.po, GetTickCount64(), line);
    if (n > 0) hotaru_port_write(line, (uint32_t)n);
    else if (n < 0) {
        post_button();
        set_status(TR(L"Uno が手紙を預かってくれませんでした。\r\n一度切って、つなぎなおしてください。", L"The Uno did not take the letter.\r\nDisconnect and connect again."));
    }
}

static void set_state(int st) {
    G.state = st;
    SetWindowTextW(G.connect, st == ST_CLOSED ? TR(L"つなぐ", L"Connect") : TR(L"切る", L"Disconnect"));
}

static void disconnect(const WCHAR *why) {
    if (G.po.state != HP_IDLE) { hotaru_post_stop(&G.po); post_line(); }      /* 「やめる」を置いていく */
    hotaru_port_close();
    hotaru_init(&G.h);
    G.busy = 0; G.po.state = HP_IDLE;
    post_button();
    set_state(ST_CLOSED);
    set_status(why);
    InvalidateRect(G.hw, &METER, 0);
}

static void connect_port(void) {
    LRESULT i = SendMessageW(G.port, CB_GETCURSEL, 0, 0);
    if (i < 0) { set_status(TR(L"Uno の COM ポートを選んでください。\r\n吸い出し機のポートは選ばないでください。", L"Choose the Uno's COM port.\r\nDo not choose your dumper's port.")); return; }
    int n = (int)SendMessageW(G.port, CB_GETITEMDATA, (WPARAM)i, 0);
    if (n < 1 || n == G.dumperNo) {         /* 本体が吸い出し機のために覚えているポートは、開かない */
        WCHAR t[200];
        wsprintfW(t, TR(L"COM%d は、吸い出し専用です。ホタルは開きません。\r\nUno のポートを選んでください。", L"COM%d is only for your dumper. Hotaru will not open it.\r\nChoose the Uno's port."), n);
        set_status(t);
        return;
    }
    uint32_t e = hotaru_port_open(n);
    if (e) {
        WCHAR t[200];
        wsprintfW(t, TR(L"COM%d を開けません（Windows のエラー %d）。\r\n%s", L"Cannot open COM%d (Windows error %d).\r\n%s"), n, (int)e,
                  e == 5 ? TR(L"Arduino IDE など、ほかのソフトが使っていないか見てください。", L"Check that no other program, such as the Arduino IDE, is using it.")
                         : TR(L"Uno がつながっているか見てください。", L"Check that the Uno is plugged in."));
        set_status(t);
        return;
    }
    hotaru_init(&G.h);
    G.portNo = n; G.openedAt = GetTickCount64(); G.meterAt = 0; G.busy = 0; G.blindAt = 0;
    set_state(ST_ASKING);
    set_status(TR(L"相手がホタルか確かめています…（まだ何も書きません）", L"Checking that this is Hotaru... Nothing is written yet."));
}

/* つないだまま、別の COM を選んだ時（ホタルを 2 つ持っている人など）。
 * 矢印キーで動かしただけでも来るので、切るだけにして、開くのは「つなぐ」を押した時だけ */
static void pick_port(void) {
    LRESULT i = SendMessageW(G.port, CB_GETCURSEL, 0, 0);
    if (G.state == ST_CLOSED || i < 0) return;
    int n = (int)SendMessageW(G.port, CB_GETITEMDATA, (WPARAM)i, 0);
    if (n == G.portNo) return;
    if (G.busy || G.po.state != HP_IDLE) {                 /* 会話の途中では変えない */
        for (LRESULT k = 0; k < 99; k++)
            if ((int)SendMessageW(G.port, CB_GETITEMDATA, (WPARAM)k, 0) == G.portNo) { SendMessageW(G.port, CB_SETCURSEL, (WPARAM)k, 0); break; }
        return;
    }
    disconnect(TR(L"前の COM を切りました。\r\n選んだ COM につなぐには「つなぐ」を押してください。", L"Disconnected the previous port.\r\nPress Connect to use the port you chose."));
}

static void waiting(void) {
    set_status(TR(L"手紙を待っています。\r\nゲームの KISS MAIL で「そうしんする」を選び、赤外線の窓を近づけてください。",
                  L"Waiting for a letter.\r\nIn KISS MAIL, choose そうしんする (Send), then bring the infrared window close."));
}

static int edited(void) { return SendMessageW(G.title, EM_GETMODIFY, 0, 0) || SendMessageW(G.body, EM_GETMODIFY, 0, 0); }

static void read_edits(void) {
    GetWindowTextW(G.title, G.titleW, 64);
    GetWindowTextW(G.body, G.bodyW, 512);
}

/* 窓の文字を手紙にする。だめなら理由を出して 0 */
static int make_mail(uint8_t *mail) {
    WCHAR t[200]; uint16_t bad = 0;
    read_edits();
    switch (hotaru_encode(G.titleW, G.bodyW, mail, &bad)) {
    case HE_OK: return 1;
    case HE_EMPTY: set_status(TR(L"手紙が空です。題名か本文を書いてください。", L"The letter is empty. Write a title or some text.")); break;
    case HE_TITLE: set_status(TR(L"題名が長すぎます。12 文字までにしてください。", L"The title is too long. Use up to 12 characters.")); break;
    case HE_BODY: set_status(TR(L"本文が長すぎます。17 文字 × 8 行までにしてください。", L"The text is too long. Use up to 8 lines of 17 characters.")); break;
    default:
        wsprintfW(t, TR(L"「%c」は、ゲームの手紙では使えません。\r\nひらがな・カタカナ・英数字・記号だけで書いてください。", L"The letter cannot use \"%c\".\r\nUse kana, English letters, digits and symbols only."), bad);
        set_status(t);
    }
    return 0;
}

/* 手紙を窓に出す */
static void put_mail(const uint8_t *mail) {
    G.got++;
    hotaru_text(mail, HOTARU_COLS, G.titleW);
    int o = 0, last = 0;
    for (int r = 0; r < 8; r++) {
        int k = hotaru_text(mail + HOTARU_COLS * (r + 1), HOTARU_COLS, G.bodyW + o);
        o += k;
        if (k) last = o;
        if (r < 7) { G.bodyW[o++] = '\r'; G.bodyW[o++] = '\n'; }
    }
    G.bodyW[last] = 0;                      /* 後ろの空の行は出さない */
    GetLocalTime(&G.when);
    SetWindowTextW(G.title, G.titleW);
    SetWindowTextW(G.body, G.bodyW);
    SendMessageW(G.title, EM_SETMODIFY, 0, 0); SendMessageW(G.body, EM_SETMODIFY, 0, 0);
}

/* 書きかけの手紙を、だまって消さない。1 = 入れかえてよい */
static int may_replace(const WCHAR *ask) {
    if (!edited()) return 1;
    G.asking = 1;
    int yes = MessageBoxW(G.hw, ask, TR(L"ホタル", L"Hotaru"), MB_YESNO_ASK) == IDYES;
    G.asking = 0;
    if (!yes) set_status(TR(L"書きかけの手紙を残しました。", L"Kept the letter you are writing."));
    return yes;
}

static void show_mail(void) {
    if (!may_replace(TR(L"手紙が届きました。\r\n書きかけの手紙と入れかえますか？（「いいえ」なら、届いた手紙は消えます）", L"A letter has arrived.\r\nReplace the letter you are writing? (With No, the received letter is lost.)"))) return;
    put_mail(G.h.mail);
    set_status(TR(L"手紙が届きました！\r\nゲームのほうにも、終わりの知らせが出ているか見てください。",
                  L"A letter has arrived!\r\nCheck that the game also says it has finished."));
}

/* 改行のしるしが \n だけの文を貼ると、窓では行がつながって見える。\r\n に直す（トワが見つけた、2026-12-23） */
static void fix_lines(void) {
    static WCHAR in[512], out[1024];
    int n = GetWindowTextW(G.body, in, 512), o = 0, bad = 0;
    for (int i = 0; i < n; i++) {
        if (in[i] == '\n' && (i == 0 || in[i - 1] != '\r')) { out[o++] = '\r'; bad = 1; }
        out[o++] = in[i];
    }
    if (!bad || G.fixing) return;
    out[o] = 0;
    G.fixing = 1;
    SetWindowTextW(G.body, out);
    SendMessageW(G.body, EM_SETSEL, (WPARAM)o, o);
    SendMessageW(G.body, EM_SETMODIFY, 1, 0);
    G.fixing = 0;
}

static void on_result(void) {
    static const WCHAR *ja[] = { L"", L"", L"あいさつが続きませんでした", L"始まりの印が読めませんでした", L"文字を聞きのがしました", L"確かめ算が合いませんでした", L"KISS MAIL ではない通信です（KISS メニューの「送信」にはまだ対応していません）", L"呼びかけに返事がありませんでした" };
    static const WCHAR *en[] = { L"", L"", L"The greeting stopped", L"Could not read the start mark", L"Missed some characters", L"The checksum did not match", L"This is not KISS MAIL (sending from the KISS menu is not supported yet)", L"No answer to our call" };
    WCHAR t[256];
    G.busy = 0;
    if (G.h.complete) { show_mail(); return; }
    int r = G.h.result;
    if (r == 6) {                                 /* 同じ所から送りなおしても届かないので、送る場所を案内する */
        set_status(TR(L"KISS MAIL の手紙ではない通信でした。\r\nKISS メニューの「送信」ではなく、KISS MAIL を開いて「そうしんする」を選んでください。",
                      L"This was not a KISS MAIL letter.\r\nOpen KISS MAIL and choose そうしんする (Send), not the send item of the KISS menu."));
        return;
    }
    const WCHAR *why = r == 0 ? TR(L"手紙は届きましたが、パソコンへ送る途中で欠けました", L"The letter arrived, but part of it was lost on the way to the PC")
                     : r >= 2 && r <= 7 ? TR(ja[r], en[r]) : TR(L"分からない結果です", L"Unknown result");
    wsprintfW(t, TR(L"途中で切れました：%s（%d 文字まで）。\r\n動かさずに、もう一度送ってください。", L"Stopped: %s (%d characters).\r\nSend again and keep it still."), why, G.h.count);
    set_status(t);
}

/* 実機へ送っている間の、つながり具合の言葉 */
static void post_meter(void) {
    /* 全部読めていれば、まぶしくても困らない（実機で 83〜86us でも送れた） */
    if (G.h.heard == 25) set_status(TR(L"いい感じです。そのまま動かさないでください。", L"Good. Keep it still."));
    else if (light_side() > 0) set_status(TR(L"光がまぶしすぎます。少し遠ざけてください。", L"The light is too bright. Move a little away."));
    else if (G.h.heard) set_status(TR(L"ゲームが答えています。両方が 25 になる場所を探してください。", L"The game answers. Find the spot where both bars reach 25."));
    else set_status(TR(L"実機を呼んでいます。\r\nゲームの KISS MAIL で「じゅしんする」を選び、赤外線の窓を近づけてください。", L"Calling the Game Boy.\r\nIn KISS MAIL, choose じゅしんする (Receive), then bring the infrared window close."));
}

static void on_sent(void) {
    if (G.po.state == HP_IDLE) return;                         /* 同じ知らせは 2 回来る */
    G.po.state = HP_IDLE; G.busy = 0;
    post_button();
    switch (G.h.sent) {
    case HS_SENT: set_status(TR(L"実機に手紙を送りました！\r\nゲームに「つうしんがしゅうりょうしました」と出ているか見てください。残すには、ゲームの「セーブする」を選びます。", L"The letter was sent to the Game Boy!\r\nCheck that the game says it has finished. To keep it, choose セーブする (Save) in the game.")); break;
    case HS_NOBODY: set_status(TR(L"実機が見つかりませんでした。\r\nKISS MAIL の「じゅしんする」で待たせてから、もう一度押してください。", L"No Game Boy answered.\r\nChoose じゅしんする (Receive) in KISS MAIL, then press again.")); break;
    case HS_NOTMAIL: set_status(TR(L"相手が KISS MAIL ではなかったので、送りませんでした。", L"The other side is not KISS MAIL, so nothing was sent.")); break;
    case HS_STOPPED: set_status(TR(L"送るのをやめました。", L"Sending was stopped.")); break;
    default: set_status(TR(L"途中で切れました。\r\nゲームをもう一度「じゅしんする」にして、動かさずに送りなおしてください。", L"It was cut off.\r\nChoose じゅしんする (Receive) again and resend, keeping it still.")); break;
    }
}

static void tick(void) {
    if (G.state == ST_CLOSED || G.asking) return;
    uint8_t b[512];
    for (int round = 0; round < 8; round++) {
        int n = hotaru_port_read(b, sizeof b);
        if (n < 0) { disconnect(TR(L"Uno との線が切れました。USB を確かめて、もう一度つないでください。", L"Lost the Uno. Check the USB cable and connect again.")); return; }
        for (int i = 0; i < n; i++) {
            switch (hotaru_feed(&G.h, b[i])) {
            case HT_HELLO:
                if (G.h.hello < 0) { disconnect(TR(L"Uno のプログラムの版が合いません。ハチ（Hachi.ino）を新しくしてください。", L"The Uno sketch version does not match. Please update Hachi.ino.")); return; }
                if (G.state == ST_ASKING) { remember_port(); set_state(ST_READY); waiting(); G.blindAt = GetTickCount64(); }
                break;
            case HT_METER:
                G.blindAt = 0;
                G.meterAt = GetTickCount64();
                InvalidateRect(G.hw, &METER, 0);
                if (G.po.state != HP_IDLE) { G.postAt = G.meterAt; hotaru_post_listening(&G.po); if (G.po.state == HP_RUN) post_meter(); break; }
                if (light_side() > 0 && G.h.heard < 25) set_status(TR(L"光がまぶしすぎて、点めつが読みにくくなっています。\r\n少し遠ざけてください。", L"The light is too bright to read the blinking.\r\nMove a little away."));
                else if (light_side() < 0 && G.h.heard < 25) set_status(TR(L"光が弱いです。もう少し近づけてください。", L"The light is weak. Move a little closer."));
                else if (G.h.heard == 25 && G.h.reached == 25) set_status(TR(L"いい感じです。そのまま動かさないでください。", L"Good. Keep it still."));
                else if (G.h.heard < 25) set_status(TR(L"ゲームの光が見えています。「聞く」が 25 になる場所を探してください。", L"The game's light is visible. Find the spot where Hearing reaches 25."));
                else set_status(TR(L"よく聞こえています。「届く」が 25 になるように、LED のほうへ寄せてください。", L"Hearing is good. Move toward the LED until Reaching is 25."));
                break;
            case HT_LIGHT:
                G.blindAt = 0;
                set_status(TR(L"光は見えましたが、手紙ではありません（リモコンなど）。\r\nゲームのときは、向きと距離を変えてみてください。", L"Light seen, but not a letter (a TV remote, for example).\r\nIf it is the game, change the angle or distance."));
                break;
            case HT_ACK:
                hotaru_post_ack(&G.po, G.h.ack);
                G.postAt = GetTickCount64();
                if (G.po.state == HP_IDLE) post_button();
                break;
            case HT_SENT:
                on_sent();
                break;
            case HT_GO:
                G.busy = 1;
                G.postAt = GetTickCount64();
                set_status(TR(L"つながりました！ 動かさないでください…", L"Connected! Keep it still..."));
                break;
            case HT_RESULT:
                on_result();
                break;
            }
        }
        if (n < (int)sizeof b) break;
    }
    uint64_t now = GetTickCount64();
    post_line();
    if (G.po.state == HP_RUN && now - G.postAt > POST_QUIET_MS) {   /* 結果の行が来ない（途中で消えた、Uno がやり直した） */
        G.po.state = HP_IDLE; G.busy = 0;
        post_button();
        set_status(TR(L"Uno から結果が来ませんでした。\r\nゲームの画面で、届いたか見てください。", L"The Uno did not report a result.\r\nCheck the game screen to see whether it arrived."));
    }
    if (G.state == ST_ASKING && now - G.openedAt > HELLO_WAIT_MS) {
        disconnect(TR(L"ホタルが見つかりません。何も書いていません。\r\nポートの番号、配線、Uno のプログラム（ハチ）を確かめてください。",
                      L"Hotaru was not found. Nothing was written.\r\nCheck the port, the wiring and the Uno sketch (Hachi)."));
        return;
    }
    if (G.po.state != HP_IDLE) G.blindAt = 0;
    if (G.state == ST_READY && G.blindAt && now - G.blindAt > BLIND_MS) {
        G.blindAt = 0;
        set_status(TR(L"まだ光が 1 つも見えていません。テレビのリモコンを黒い部品に向けて、ボタンを押してみてください。それでも変わらなければ、部品の足と線を見てください。",
                      L"No light seen yet. Point a TV remote at the black part and press a button. If nothing changes, check its legs and wires."));
    }
    if (G.meterAt && !G.busy && now - G.meterAt > 3000) {      /* 光が離れた */
        G.meterAt = 0; G.h.heard = G.h.reached = G.h.light = 0;
        InvalidateRect(G.hw, &METER, 0);
    }
}

static int put(WCHAR *o, int n, const WCHAR *s) { while (*s) o[n++] = *s++; o[n] = 0; return n; }

static void save_mail(void) {
    static WCHAR path[1024], text[800];
    static char utf8[2600];
    uint8_t mail[HOTARU_MAIL]; uint16_t bad; int own = edited() || !G.got;       /* own = 自分で書いた（直した）手紙 */
    read_edits();
    if (hotaru_encode(G.titleW, G.bodyW, mail, &bad) == HE_EMPTY) { set_status(TR(L"手紙が空です。", L"The letter is empty.")); return; }
    if (own) GetLocalTime(&G.when);
    const SYSTEMTIME *w = &G.when;
    wsprintfW(path, L"hotaru_%04d%02d%02d_%02d%02d%02d.txt", w->wYear, w->wMonth, w->wDay, w->wHour, w->wMinute, w->wSecond);
    OPENFILENAMEW of; memset(&of, 0, sizeof of);
    of.lStructSize = sizeof of; of.hwndOwner = G.hw; of.lpstrFile = path; of.nMaxFile = 1024;
    of.lpstrFilter = L"Text (*.txt)\0*.txt\0"; of.lpstrDefExt = L"txt"; of.Flags = OFN_FLAGS;
    of.lpstrTitle = TR(L"手紙を保存", L"Save the letter");
    if (!GetSaveFileNameW(&of)) return;
    WCHAR d[64];
    wsprintfW(d, L"%04d-%02d-%02d %02d:%02d:%02d\r\n\r\n", w->wYear, w->wMonth, w->wDay, w->wHour, w->wMinute, w->wSecond);
    int n = put(text, 0, TR(L"題名：", L"Title: ")); n = put(text, n, G.titleW); n = put(text, n, L"\r\n");
    n = put(text, n, own ? TR(L"書いた日時：", L"Written: ") : TR(L"受け取った日時：", L"Received: ")); n = put(text, n, d);
    n = put(text, n, G.bodyW); n = put(text, n, L"\r\n");
    int k = WideCharToMultiByte(65001, 0, text, n, utf8, sizeof utf8, 0, 0);
    HANDLE f = CreateFileW(path, 0x40000000u, 0, 0, 2u /* CREATE_ALWAYS */, 0x80u, 0);
    DWORD done = 0; int ok = k > 0 && f != INVALID_HANDLE;
    if (ok) ok = WriteFile(f, utf8, (DWORD)k, &done, 0) && done == (DWORD)k;
    if (f != INVALID_HANDLE) CloseHandle(f);
    if (!ok) MessageBoxW(G.hw, TR(L"保存できませんでした。場所を変えて、もう一度試してください。", L"Could not save. Please try another place."), TR(L"ホタル", L"Hotaru"), MB_ICONERROR);
    else set_status(TR(L"手紙を保存しました。", L"The letter was saved."));
}

/* 窓に出ている手紙を、Uno から実機へ送る。押されたときだけ */
static void post_mail(void) {
    uint8_t mail[HOTARU_MAIL];
    if (G.po.state != HP_IDLE) {
        if (G.busy) return;                                    /* 会話が始まったら、終わるまで待つ */
        hotaru_post_stop(&G.po); post_line();
        set_status(TR(L"やめています…", L"Stopping..."));
        return;
    }
    if (G.state != ST_READY) { set_status(TR(L"先に、Uno とつないでください。", L"Connect to the Uno first.")); return; }
    if (!G.h.canSend) { set_status(TR(L"この Uno のプログラムは、まだ送れません。\r\n新しいハチ（Hachi.ino、0.4.0 から）を書き込んでください。", L"This Uno sketch cannot send yet.\r\nPlease write the new Hachi.ino (0.4.0 or later).")); return; }
    if (G.busy || !make_mail(mail)) return;
    hotaru_post_begin(&G.po, mail);
    G.postAt = GetTickCount64();
    post_button();
    set_status(TR(L"手紙を Uno に預けています…", L"Handing the letter to the Uno..."));
    post_line();
}

/* 渡せない・受け取れない理由 */
static void show_why(int32_t code, int take) {
    const WCHAR *t;
    switch (code) {
    case TOOL_LETTER_E_NO_GAME:
        t = TR(L"MusashiGB でゲームが動いていません。\r\n先にゲームを開いてください。", L"No game is running in MusashiGB.\r\nOpen a game first."); break;
    case TOOL_LETTER_E_NO_IR:
        t = TR(L"このゲームのカートには、赤外線がありません。", L"This game's cartridge has no infrared."); break;
    case TOOL_LETTER_E_WAITING:
        t = !take ? TR(L"MusashiGB のゲームが、手紙を待っていません。\r\nKISS MAIL の「じゅしんする」で待たせてから、押してください。（KISS メニューの「受信」は別のものです）",
               L"The game is not waiting for a letter.\r\nChoose じゅしんする (Receive) in KISS MAIL first (not 受信 in the KISS menu), then press again.")
                  : TR(L"MusashiGB のゲームが、手紙を送っていないか、手紙ではないものを送っています。\r\nKISS MAIL の「そうしんする」で待たせてください。",
                       L"The game is not sending a letter.\r\nChoose そうしんする (Send) in KISS MAIL first (not 送信 in the KISS menu), then press again."); break;
    case TOOL_LETTER_E_BROKEN:
        t = TR(L"途中で切れました。ゲームは、始める前に戻しました。\r\nもう一度押してください。", L"It was cut off. The game was put back as it was.\r\nPlease press again."); break;
    case TOOL_LETTER_E_BUSY:
        t = TR(L"いまはできません。\r\n一時停止や 2P の通信をやめてから、もう一度押してください。", L"Not possible right now.\r\nEnd the pause or 2P link play, then press again."); break;
    case TOOL_LETTER_E_TIMEOUT:
        t = TR(L"MusashiGB の答えがありませんでした。\r\n開いているメニューや設定の窓を閉じて、もう一度押してください。", L"MusashiGB did not answer.\r\nClose any open menu or dialog, then press again."); break;
    case TOOL_LETTER_E_BACKUP:
        t = TR(L"セーブの控えを取れなかったので、渡しませんでした。\r\nディスクの空きを見てください。", L"The save data could not be backed up, so nothing was given.\r\nCheck the free disk space."); break;
    default:
        t = TR(L"できませんでした。", L"It could not be done."); break;
    }
    set_status(t);
}

/* 開いた MusashiGB に、その口がない。ボタンを消すと「どこ？」と迷うので、押した時にわけを出す */
static void too_old(void) {
    set_status(TR(L"この MusashiGB では、まだ使えません。\r\n新しい MusashiGB にすると使えます。", L"This MusashiGB does not support it yet.\r\nPlease use a newer MusashiGB."));
}

/* 窓の手紙を、MusashiGB の中のゲームへ渡す。押されたときだけ */
static void give_mail(void) {
    uint8_t mail[HOTARU_MAIL];
    if (!G.send) { too_old(); return; }
    if (!make_mail(mail)) return;
    set_status(TR(L"MusashiGB の中のゲームへ渡しています…", L"Giving the letter to the game in MusashiGB..."));
    UpdateWindow(G.status);
    int32_t code = G.send(mail, HOTARU_MAIL);
    if (code != TOOL_LETTER_OK) { show_why(code, 0); return; }
    set_status(TR(L"MusashiGB のゲームに渡しました！\r\nゲームの画面を見てください。手紙を残すには、ゲームの「セーブする」を選びます。",
                  L"The game has the letter!\r\nLook at the game screen. To keep it, choose セーブする (Save) in the game."));
}

/* MusashiGB の中のゲームが「そうしんする」で待っている手紙を、窓に受け取る。押されたときだけ */
static void take_mail(void) {
    uint8_t mail[HOTARU_MAIL];
    if (!G.take) { too_old(); return; }
    if (!may_replace(TR(L"書きかけの手紙と入れかえますか？", L"Replace the letter you are writing?"))) return;
    set_status(TR(L"MusashiGB の中のゲームから受け取っています…", L"Receiving the letter from the game in MusashiGB..."));
    UpdateWindow(G.status);
    int32_t code = G.take(mail, HOTARU_MAIL);
    if (code != TOOL_LETTER_OK) { show_why(code, 1); return; }
    put_mail(mail);
    set_status(TR(L"MusashiGB のゲームから手紙を受け取りました！\r\n「実機に送る」で、このままゲームボーイへ送れます。",
                  L"Received the letter from the game in MusashiGB!\r\nPress Send to GB to send it on to a real Game Boy."));
}

static HWND child(const WCHAR *cls, const WCHAR *text, DWORD style, DWORD ex, int x, int y, int w, int h, int id, HFONT f) {
    HWND c = CreateWindowExW(ex, cls, text, WS_CHILD | WS_VISIBLE | style, x, y, w, h, G.hw, (HMENU)(uintptr_t)id, g_inst, 0);
    SendMessageW(c, WM_SETFONT, (WPARAM)f, 1);
    return c;
}

static LRESULT CALLBACK proc(HWND hw, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_CREATE: {
        G.hw = hw;
        child(L"STATIC", TR(L"COM ポート", L"COM port"), 0, 0, 16, 18, 84, 22, 0, g_font);
        G.port = child(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, 0, 100, 14, 160, 240, ID_PORT, g_font);
        SendMessageW(G.port, CB_SETDROPPEDWIDTH, 330, 0);      /* 開いた時は、製品名まで見えるように広げる */
        G.connect = child(L"BUTTON", L"", BS_DEFPUSHBUTTON | WS_TABSTOP, 0, 266, 13, 84, 28, ID_CONNECT, g_bold);
        G.refresh = child(L"BUTTON", TR(L"一覧を更新", L"Refresh"), WS_TABSTOP, 0, 356, 13, 88, 28, ID_REFRESH, g_font);
        G.status = child(L"STATIC", L"", 0, 0, 16, 50, 428, 64, 0, g_font);
        child(L"STATIC", TR(L"つながり具合", L"Connection"), 0, 0, 16, 120, 200, 22, 0, g_bold);
        G.autoBox = child(L"BUTTON", TR(L"開いたら自動でつなぐ", L"Connect automatically"), BS_AUTOCHECKBOX | WS_TABSTOP, 0, 250, 118, 194, 24, ID_AUTO, g_font);
        SendMessageW(G.autoBox, BM_SETCHECK, (WPARAM)g_auto, 0);
        child(L"STATIC", TR(L"手紙", L"Letter"), 0, 0, 16, 236, 200, 22, 0, g_bold);
        G.title = child(L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP, WS_EX_CLIENTEDGE, 16, 260, 428, 30, 0, g_mail);
        G.body = child(L"EDIT", L"", ES_MULTILINE | ES_WANTRETURN | WS_TABSTOP, WS_EX_CLIENTEDGE, 16, 296, 428, 196, ID_BODY, g_mail);
        G.save = child(L"BUTTON", TR(L"保存...", L"Save..."), WS_TABSTOP, 0, 16, 502, 76, 28, ID_SAVE, g_font);
        G.post = child(L"BUTTON", L"", WS_TABSTOP, 0, 234, 502, 104, 28, ID_POST, g_bold);
        child(L"BUTTON", TR(L"閉じる", L"Close"), WS_TABSTOP, 0, 368, 502, 76, 28, ID_CLOSE, g_font);
        if (G.host) child(L"BUTTON", TR(L"MusashiGBから受け取る", L"Take from MusashiGB"), WS_TABSTOP, 0, 16, 538, 210, 28, ID_TAKE, g_font);
        if (G.host) G.give = child(L"BUTTON", TR(L"MusashiGBに渡す", L"Give to MusashiGB"), WS_TABSTOP, 0, 234, 538, 210, 28, ID_GIVE, g_font);
        post_button();
        SendMessageW(G.title, EM_LIMITTEXT, 40, 0); SendMessageW(G.body, EM_LIMITTEXT, 400, 0);
        child(L"STATIC", TR(L"Uno へ書くのは「実機に送る」を押した時だけです。", L"Writes to the Uno only when you press Send to GB."), 0, 0, 16, G.host ? 576 : 540, 428, 20, 0, g_small);
        set_state(ST_CLOSED);
        int ok = auto_port();
        if (ok) G.portNo = ok;
        list_ports();
        set_status(TR(L"Uno の COM ポートを選んで「つなぐ」を押してください。\r\n吸い出し機のポートは選ばないでください。", L"Choose the Uno's COM port and press Connect.\r\nDo not choose your dumper's port."));
        if (ok) connect_port();
        SetTimer(hw, ID_TIMER, 30, 0);
        return 0;
    }
    case WM_TIMER: tick(); return 0;
    case WM_PAINT: paint(hw); return 0;
    case WM_CTLCOLORSTATIC: {
        SetBkColor((HDC)w, RGB(245, 246, 248));
        SetTextColor((HDC)w, RGB(30, 40, 55));
        return (LRESULT)g_face;
    }
    case WM_COMMAND:
        switch (LOWORD(w)) {
        case ID_CONNECT:
            if (G.state == ST_CLOSED) connect_port();
            else disconnect(TR(L"切りました。", L"Disconnected."));
            break;
        case ID_REFRESH: list_ports(); break;
        case ID_PORT: if (HIWORD(w) == CBN_SELCHANGE) pick_port(); break;
        case ID_AUTO: g_auto = SendMessageW(G.autoBox, BM_GETCHECK, 0, 0) == 1; ini_save(); break;
        case ID_SAVE: save_mail(); break;
        case ID_GIVE: give_mail(); break;
        case ID_TAKE: take_mail(); break;
        case ID_BODY: if (HIWORD(w) == EN_CHANGE) fix_lines(); break;
        case ID_POST: post_mail(); break;
        case ID_CLOSE: DestroyWindow(hw); break;               /* Esc（IDCANCEL）では閉じない。書きかけの手紙が消えるため */
        }
        return 0;
    case WM_CLOSE: DestroyWindow(hw); return 0;
    case WM_DESTROY:
        KillTimer(hw, ID_TIMER);
        if (G.po.state != HP_IDLE) { hotaru_post_stop(&G.po); post_line(); }
        hotaru_port_close();
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hw, m, w, l);
}

/* 窓を開き、閉じるまで戻らない */
static int run(HWND parent, int host, int dumperNo, int32_t (*send)(const uint8_t *, uint32_t), int32_t (*take)(uint8_t *, uint32_t)) {
    if (G.hw) return TOOL_E_WINDOW;                            /* もう開いている */
    int lastPort = G.portNo;
    memset(&G, 0, sizeof G);
    G.portNo = lastPort == dumperNo ? 0 : lastPort;
    G.dumperNo = dumperNo;
    G.host = host;
    G.send = send;
    G.take = take;
    ini_load();
    g_face = CreateSolidBrush(RGB(245, 246, 248));
    g_track = CreateSolidBrush(RGB(218, 222, 228)); g_green = CreateSolidBrush(RGB(120, 190, 60)); g_yellow = CreateSolidBrush(RGB(232, 190, 60));
    g_mid = CreateSolidBrush(RGB(196, 214, 178)); g_needle = CreateSolidBrush(RGB(30, 40, 55));
    g_font = CreateFontW(-15, 0, 0, 0, 400, 0, 0, 0, 1, 0, 0, 5, 0, L"Yu Gothic UI");
    g_bold = CreateFontW(-15, 0, 0, 0, 700, 0, 0, 0, 1, 0, 0, 5, 0, L"Yu Gothic UI");
    g_small = CreateFontW(-13, 0, 0, 0, 400, 0, 0, 0, 1, 0, 0, 5, 0, L"Yu Gothic UI");
    g_mail = CreateFontW(-18, 0, 0, 0, 400, 0, 0, 0, 1, 0, 0, 5, 0, L"BIZ UDGothic");
    WNDCLASSEXW wc; memset(&wc, 0, sizeof wc);
    wc.cbSize = sizeof wc; wc.lpfnWndProc = proc; wc.hInstance = g_inst;
    wc.hCursor = LoadCursorW(0, IDC_ARROW); wc.hbrBackground = g_face; wc.lpszClassName = L"HotaruMain";
    RegisterClassExW(&wc);
    RECT r = { 0, 0, 460, host ? 604 : 568 };
    AdjustWindowRectEx(&r, WS_TOP, 0, 0);
    HWND w = CreateWindowExW(0, L"HotaruMain", TR(L"ホタル（プラグイン） — MusashiGB  [" VERSION_W L"]", L"Hotaru (plugin) — MusashiGB  [" VERSION_W L"]"),
                             WS_TOP | WS_CLIPCHILDREN, CW_USEDEFAULT, CW_USEDEFAULT, r.right - r.left, r.bottom - r.top, parent, 0, g_inst, 0);
    if (w) {
        ShowWindow(w, SW_SHOW); SetForegroundWindow(w); UpdateWindow(w);
        MSG msg;
        while (GetMessageW(&msg, 0, 0, 0) > 0) {
            if (IsDialogMessageW(w, &msg)) continue;
            TranslateMessage(&msg); DispatchMessageW(&msg);
        }
    }
    /* FreeLibrary のあとに何も残らないように、全部片づける */
    G.hw = 0;
    UnregisterClassW(L"HotaruMain", g_inst);
    DeleteObject(g_font); DeleteObject(g_bold); DeleteObject(g_small); DeleteObject(g_mail);
    DeleteObject(g_face); DeleteObject(g_track); DeleteObject(g_green); DeleteObject(g_yellow);
    DeleteObject(g_mid); DeleteObject(g_needle);
    return w ? TOOL_OK : TOOL_E_WINDOW;
}

/* "COM6" → 6。ほかの形なら 0 */
static int com_number(const char *s) {
    if (!s || (s[0] | 32) != 'c' || (s[1] | 32) != 'o' || (s[2] | 32) != 'm') return 0;
    int n = 0, k = 0;
    for (s += 3; *s >= '0' && *s <= '9' && k < 4; s++, k++) n = n * 10 + (*s - '0');
    return *s ? 0 : n;
}

/* ------------------------------------------------------------------ 道具プラグインの口 v1（include/tool_plugin.h） */

__declspec(dllexport) uint32_t tool_api_version(void);
__declspec(dllexport) uint32_t tool_api_version(void) { return TOOL_API_VERSION; }

__declspec(dllexport) const ToolInfo *tool_info(void);
__declspec(dllexport) const ToolInfo *tool_info(void) {
    static const ToolInfo info = {
        TOOL_API_VERSION, sizeof(ToolInfo), "ホタル", "Hotaru", VERSION_A,
        "ホタル（赤外線の手紙）...", "Hotaru (infrared letters)...",
    };
    return &info;
}

__declspec(dllexport) int32_t tool_open(const ToolHost *h);
__declspec(dllexport) int32_t tool_open(const ToolHost *h) {
    if (!h || h->structSize < offsetof(ToolHost, send_kiss_mail_letter)) return TOOL_E_PARAM;
    g_en = h->language == TOOL_LANG_EN;
    /* 前の本体には、手紙を渡す口がない。ボタンは出しておき、押した時にわけを出す */
    int has = h->structSize >= offsetof(ToolHost, send_kiss_mail_letter) + sizeof h->send_kiss_mail_letter;
    return run((HWND)h->window, 1, com_number(h->dumperPort), has ? h->send_kiss_mail_letter : 0,
               h->structSize >= offsetof(ToolHost, take_kiss_mail_letter) + sizeof h->take_kiss_mail_letter ? h->take_kiss_mail_letter : 0);
}

/* 本体が終わるとき、別のスレッドから呼ばれる。待たずに戻る */
__declspec(dllexport) void tool_request_close(void);
__declspec(dllexport) void tool_request_close(void) {
    HWND w = G.hw;
    if (w) PostMessageW(w, WM_CLOSE, 0, 0);
}

/* 本体なしで試すため（rundll32）。"en" を付けると英語 */
__declspec(dllexport) void CALLBACK HotaruOpen(HWND parent, HINSTANCE inst, char *cmd, int show);
__declspec(dllexport) void CALLBACK HotaruOpen(HWND parent, HINSTANCE inst, char *cmd, int show) {
    (void)inst; (void)show;
    g_en = cmd && cmd[0] == 'e' && cmd[1] == 'n';
    run(parent, 0, 0, 0, 0);
}
