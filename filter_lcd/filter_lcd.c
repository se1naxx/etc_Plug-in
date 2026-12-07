/* filter_lcd.c — 液晶フィルター 1.0（MusashiGB 画面フィルタープラグインの口 v1）
 *
 * 2026-12-06 Claude（MusashiGBProject）。MIT。ほかのコードは写していない（マス目・にじみ・影は一から）。
 *
 * 色は本体（パレット・色補正）に任せる。このフィルターは「形」だけ：
 *   にじみ … 前に出した画面と混ぜる（出す = 今 + (前 − 今) × a）。割り算は 0 に向けて切るので、必ず今の色に着く
 *   マス目 … 1 つのドット（k×k）の右と下にすき間を入れる。
 *            初代・ポケット：すき間は「液晶の地の色」（その画面でいちばん明るい色）に寄せる。
 *              本物と同じく、明るい背景ではほとんど見えず、暗いドットの間に明るい筋として見える。
 *            カラー：すき間を少し暗くする（カラーの液晶はドットの間が暗い）。
 *   影     … 初代だけ。左上のドットが暗いと、そのドットの上と左の縁に少し影が落ちる（奥に沈む感じ）
 *
 * 種類（variants）
 *   0 自動   … 初代の画面なら「初代」、カラーなら「カラー」
 *   1 初代   … マス目くっきり・にじみ強め・影あり
 *   2 ポケット … マス目細く薄め・にじみ弱め
 *   3 カラー  … 細いすき間・にじみごく少し（速く動くゲームでぶれないように）
 *   4 にじみなし … 自動と同じマス目で、にじみを付けない（スクロールの速いゲーム向け）
 *
 * import なし・libc なし。状態は静的な場所に 2 つまで（通信プレイの 2 画面）。
 */
#include "filter_plugin.h"

#define W 160
#define H 144
#define NSESS 2

typedef struct Look {
    uint32_t ghost;     /* にじみ a（/256）。0 = なし */
    uint32_t gapLift;   /* >0：すき間を地の色に寄せる割合（/256）。0：gapMul で暗くする */
    uint32_t gapMul;    /* すき間の明るさ（/256、gapLift が 0 のとき） */
    uint32_t gapDiv;    /* すき間の太さ = max(1, k / gapDiv)。0 = 1 */
    uint32_t gapMinK;   /* この倍率より小さいと、すき間を薄く（明るさを半分戻す） */
    uint32_t shadow;    /* 影の強さ（/256）。0 = なし */
} Look;

static const Look LOOKS[3] = {
    /* 初代 */     { 128, 110,   0, 4, 3, 72 },
    /* ポケット */ {  72,  80,   0, 0, 3,  0 },
    /* カラー */   {  24,   0, 232, 0, 3,  0 },
};

struct FilterSession {
    int      used;
    uint32_t k, haveLast, noGhost;
    const Look *look;
    uint32_t last[W * H];   /* にじみのあとの画面（次のフレームで使う） */
};
static struct FilterSession g_s[NSESS];

static uint32_t mul(uint32_t c, uint32_t m) {   /* 色を m/256 倍 */
    uint32_t r = ((c >> 16) & 0xFF) * m >> 8, g = ((c >> 8) & 0xFF) * m >> 8, b = (c & 0xFF) * m >> 8;
    return r << 16 | g << 8 | b;
}
static uint32_t toward(uint32_t cur, uint32_t prev, uint32_t a) {   /* cur + (prev − cur)·a/256、0 に向けて切る */
    uint32_t o = 0;
    for (int sh = 0; sh <= 16; sh += 8) {
        int c = (int)((cur >> sh) & 0xFF), p = (int)((prev >> sh) & 0xFF);
        int v = c + (p - c) * (int)a / 256;
        o |= (uint32_t)v << sh;
    }
    return o;
}
static uint32_t luma(uint32_t c) { return ((c >> 16 & 0xFF) * 77 + (c >> 8 & 0xFF) * 150 + (c & 0xFF) * 29) >> 8; }

static int f_open(const FilterOpen *o, FilterSession **out) {
    if (!o || !out || o->structSize < sizeof(FilterOpen)) return FILTER_E_PARAM;
    if (o->variant > 4 || o->scale < 2 || o->scale > 8) return FILTER_E_PARAM;
    if (o->system != FILTER_SYS_DMG && o->system != FILTER_SYS_CGB) return FILTER_E_UNSUPPORTED;
    if (o->width != W || o->height != H) return FILTER_E_PARAM;
    uint32_t v = (o->variant >= 1 && o->variant <= 3) ? o->variant - 1 : (o->system == FILTER_SYS_CGB ? 2 : 0);
    for (int i = 0; i < NSESS; i++) if (!g_s[i].used) {
        FilterSession *s = &g_s[i];
        s->used = 1; s->k = o->scale; s->haveLast = 0; s->look = &LOOKS[v]; s->noGhost = o->variant == 4;
        *out = s; return FILTER_OK;
    }
    return FILTER_E_NOMEM;
}
static void f_close(FilterSession *s) { if (s) s->used = 0; }
static void f_reset(FilterSession *s) { if (s) s->haveLast = 0; }

static int f_apply(FilterSession *s, const FilterFrame *f) {
    if (!s || !s->used || !f || f->structSize < offsetof(FilterFrame, frame) + sizeof(f->frame) || !f->src || !f->dst ||
        f->srcStride < W || f->dstStride < W * s->k) return FILTER_E_PARAM;
    const Look *L = s->look;
    uint32_t k = s->k;

    /* 1) にじみ */
    for (uint32_t y = 0; y < H; y++)
        for (uint32_t x = 0; x < W; x++) {
            uint32_t c = f->src[y * f->srcStride + x] & 0xFFFFFFu;
            if (L->ghost && !s->noGhost && s->haveLast) c = toward(c, s->last[y * W + x], L->ghost);
            s->last[y * W + x] = c;
        }
    s->haveLast = 1;

    /* 2) マス目と影 */
    uint32_t gap = L->gapDiv ? k / L->gapDiv : 1;
    if (gap < 1) gap = 1;
    uint32_t gm = L->gapMul, gl = L->gapLift;
    if (k < L->gapMinK) { gm = (gm + 256) / 2; gl /= 2; }   /* 小さい倍率ではすき間が目立ちすぎるので薄く */
    uint32_t bg = 0, bgl = 0;                          /* 液晶の地の色＝この画面でいちばん明るい色 */
    if (gl) for (uint32_t i = 0; i < W * H; i++) { uint32_t l = luma(s->last[i]); if (l >= bgl) { bgl = l; bg = s->last[i]; } }
    int shadowOn = L->shadow && k >= 3;

    for (uint32_t y = 0; y < H; y++) {
        for (uint32_t x = 0; x < W; x++) {
            uint32_t c = s->last[y * W + x];
            uint32_t g = gl ? toward(c, bg, gl) : mul(c, gm);
            uint32_t sc = c;                            /* 影の落ちた縁の色 */
            if (shadowOn && x > 0 && y > 0) {
                uint32_t ul = s->last[(y - 1) * W + (x - 1)];
                uint32_t lc = luma(c), lu = luma(ul);
                if (lu < lc) sc = toward(c, mul(c, 256 - (lc - lu)), L->shadow);
            }
            uint32_t *row = f->dst + (size_t)y * k * f->dstStride + (size_t)x * k;
            for (uint32_t j = 0; j < k; j++, row += f->dstStride)
                for (uint32_t i = 0; i < k; i++) {
                    uint32_t v;
                    if (i >= k - gap || j >= k - gap) v = g;
                    else if (shadowOn && (i == 0 || j == 0)) v = sc;
                    else v = c;
                    row[i] = v;
                }
        }
    }
    return FILTER_OK;
}

static const FilterInfo g_info = {
    FILTER_API_VERSION, sizeof(FilterInfo), "液晶", "1.0",
    FILTER_CAP_HISTORY | FILTER_CAP_NO_GHOST,
    FILTER_SYS_BIT(FILTER_SYS_DMG) | FILTER_SYS_BIT(FILTER_SYS_CGB),
    0x1FCu,   /* 2〜8 倍 */
    "自動\n初代\nポケット\nカラー\nにじみなし",
};
static const FilterApi g_api = { FILTER_API_VERSION, sizeof(FilterApi), f_open, f_close, f_apply, f_reset };

FILTER_EXPORT uint32_t filter_api_version(void) { return FILTER_API_VERSION; }
FILTER_EXPORT const FilterInfo *filter_info(void) { return &g_info; }
FILTER_EXPORT const FilterApi *filter_api(void) { return &g_api; }

#ifdef _WIN32
int __stdcall _DllMainCRTStartup(void *h, unsigned long r, void *p) { (void)h; (void)r; (void)p; return 1; }
#endif
