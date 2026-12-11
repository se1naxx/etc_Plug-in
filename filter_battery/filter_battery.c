/* filter_battery.c — リアル電池 1.2（MusashiGB 画面フィルタープラグインの口 v1）
 *
 * 2026-12-06 Claude（MusashiGBProject）。MIT。ほかのコードは写していない。
 * 考えたのはリコ（電池切れで画面が消えていく、早送りでは電池も速く減る）。
 *
 * しくみ
 *   本体（0.8.7 から）が渡す totalFrame ＝「ゲームが実際に進めたフレームの通し番号」で電池を数える。
 *   totalFrame は MusashiGB を閉じるまで 0 に戻らず、リセット・ステートロード・ROM 交換・巻き戻しでも
 *   減らない。早送りでは速く増え、一時停止中は増えない。なので：
 *     ・早送りしても、1 本の電池で進められるゲームの量は実機と同じ（ずるができない）
 *     ・電池を新しくする方法は、MusashiGB を閉じて開き直すことだけ
 *   電池の持ち（任天堂の公式の目安、アルカリ電池・連続使用）
 *     初代の画面（白黒）… 約 35 時間 ／ カラーの画面 … 約 20 時間
 *   最後の「消えていく時間」（持ちの 10%、ただし最長 60 分）で、画面がゆっくり薄くなり、最後は消える。
 *     初代：液晶の地の色（今までに見たいちばん明るい色）に向かって薄くなる
 *     カラー：暗い灰色（電源の切れた液晶）に向かって暗くなる   ※どちらも見た目の推定
 *   消え方は、はじめゆっくり、終わりほど速い（電池の電圧が最後に急に下がる感じ）。点滅はさせない。
 *   1.1：薄くなるのに合わせて、液晶の反応が鈍くなる（残像）。後半はドットが少しにじむ。
 *        元気なあいだは残像もにじみもなし（本体の「液晶の残像」設定はそのまま使える）。
 *   1.2：消えきった瞬間、暗い横線が 1 本出て、約 1 秒でスッと消える（実機で電源が落ちたときの線）。
 *        線の高さは毎回ちがう（その瞬間の画面から決める）。上のほうに出やすい（平均で上から約 1/4）。
 *
 * 種類（variants）＝電池の持ち
 *   0 実機どおり … 初代 35 時間 ／ カラー 20 時間
 *   1 1 時間
 *   2 10 分（おためし）
 *
 * 守ること
 *   ・画面の見た目を変えるだけ。セーブ・音・ゲームの進みには触らない（触れない）。
 *   ・古い本体（totalFrame を渡さない）では、何もしない（そのままの絵を出す）。
 *   ・スーパーゲームボーイの画面は対象外（SGB はスーパーファミコンの電源で動くので、電池がない）。
 *   ・電池は「MusashiGB を起動してから」の量。途中でこのフィルターを選んでも、それまでに進めた分は減っている。
 *
 * import なし・libc なし。状態は静的な場所に 2 つまで（通信プレイの 2 画面）。残像のために前の画面を覚える。
 */
#include "filter_plugin.h"

#define W 160
#define H 144
#define NSESS 2

/* 1 秒あたりのフレーム数 = 4194304 / 70224 ≈ 59.7275。整数のまま、秒 × 4194304 / 70224 で計算する */
#define CLK 4194304ull
#define FRAME_T 70224ull
#define SEC(s) ((uint64_t)(s) * CLK / FRAME_T)   /* s 秒ぶんのフレーム数 */

#define OFF_CGB 0x1C1C1Cu   /* 電源の切れたカラーの液晶（推定） */

struct FilterSession {
    int      used;
    uint32_t k, system, variant;
    uint32_t light;          /* 初代：今までに見たいちばん明るい色（液晶の地の色） */
    uint32_t lightLuma;
    int      haveLight;
    int      haveLast;
    int      lineY;          /* 電源が落ちたときの線の行（-1 = まだ決めていない） */
    uint64_t lastTotal;      /* 前に出したときの totalFrame（一時停止中の再描画を見分ける） */
    uint32_t prev[W * H];    /* 前に出した画面（残像に使う） */
    uint32_t tmp[W * H];     /* 作業場所 */
    uint32_t work[W * H];    /* 作業場所（にじみ） */
};
static struct FilterSession g_s[NSESS];

static uint32_t luma(uint32_t c) { return ((c >> 16 & 0xFF) * 77 + (c >> 8 & 0xFF) * 150 + (c & 0xFF) * 29) >> 8; }

/* cur から to へ a/256 だけ寄せる */
static uint32_t toward(uint32_t cur, uint32_t to, uint32_t a) {
    uint32_t o = 0;
    for (int sh = 0; sh <= 16; sh += 8) {
        int c = (int)((cur >> sh) & 0xFF), t = (int)((to >> sh) & 0xFF);
        int v = c + (t - c) * (int)a / 256;
        o |= (uint32_t)v << sh;
    }
    return o;
}

/* 電池の持ち（フレーム） */
static uint64_t battery_life(uint32_t variant, uint32_t system) {
    if (variant == 1) return SEC(60 * 60);
    if (variant == 2) return SEC(10 * 60);
    return system == FILTER_SYS_CGB ? SEC(20 * 3600) : SEC(35 * 3600);
}

/* 消えていく時間（フレーム）：持ちの 10%、最長 60 分 */
static uint64_t fade_window(uint64_t life) {
    uint64_t w = life / 10, max = SEC(60 * 60);
    return w > max ? max : w;
}

/* 薄くなる量（0〜256）。256 で完全に消えている */
uint32_t battery_fade(uint64_t total, uint32_t variant, uint32_t system) {
    uint64_t life = battery_life(variant, system), win = fade_window(life);
    uint64_t start = life - win;
    if (total <= start) return 0;
    if (total >= life) return 256;
    uint64_t t = (total - start) * 256 / win;   /* 0〜255 */
    return (uint32_t)(t * t / 256);             /* はじめゆっくり、終わりほど速い */
}

static int f_open(const FilterOpen *o, FilterSession **out) {
    if (!o || !out || o->structSize < sizeof(FilterOpen)) return FILTER_E_PARAM;
    if (o->variant > 2 || o->scale < 1 || o->scale > 8) return FILTER_E_PARAM;
    if (o->system != FILTER_SYS_DMG && o->system != FILTER_SYS_CGB) return FILTER_E_UNSUPPORTED;
    if (o->width != W || o->height != H) return FILTER_E_PARAM;
    for (int i = 0; i < NSESS; i++) if (!g_s[i].used) {
        FilterSession *s = &g_s[i];
        s->used = 1; s->k = o->scale; s->system = o->system; s->variant = o->variant;
        s->haveLight = 0; s->light = 0; s->lightLuma = 0; s->haveLast = 0; s->lineY = -1;
        *out = s; return FILTER_OK;
    }
    return FILTER_E_NOMEM;
}
static void f_close(FilterSession *s) { if (s) s->used = 0; }
static void f_reset(FilterSession *s) { if (s) s->haveLast = 0; }

#define LINE_FRAMES 60u   /* 線が消えるまで（約 1 秒） */

/* 線の行を決める：その瞬間の画面と totalFrame から作った数で、上に寄せて選ぶ。
   u を 0〜1 として 行 = 4 + u² × 100（平均で約 37 行目 ≒ 上から 1/4、いちばん下でも 104 行目） */
uint32_t battery_line_row(uint32_t seed) {
    seed ^= seed >> 16; seed *= 0x7FEB352Du; seed ^= seed >> 15; seed *= 0x846CA68Bu; seed ^= seed >> 16;
    uint32_t u = seed & 0xFFFFu;                         /* 0〜65535 */
    return 4 + (uint32_t)((uint64_t)u * u * 100 >> 32);
}
static uint32_t frame_seed(const FilterFrame *f, uint64_t total) {
    uint32_t h = 2166136261u ^ (uint32_t)total ^ (uint32_t)(total >> 32);
    for (uint32_t y = 0; y < H; y += 3)
        for (uint32_t x = 0; x < W; x += 5) { h ^= f->src[y * f->srcStride + x]; h *= 16777619u; }
    return h;
}

/* 残像の強さ（/256）：薄くなるのに合わせて強くなる。最大 200（前の画面を 78% 残す） */
static uint32_t ghost_of(uint32_t a) { return a * 200 / 256; }
/* にじみの強さ（/256）：後半（a が 128 を超えてから）だけ。最大 96 */
static uint32_t blur_of(uint32_t a) { return a <= 128 ? 0 : (a - 128) * 96 / 128; }

static uint32_t avg4(uint32_t p, uint32_t q, uint32_t r, uint32_t t) {
    uint32_t o = 0;
    for (int sh = 0; sh <= 16; sh += 8)
        o |= ((((p >> sh) & 0xFF) + ((q >> sh) & 0xFF) + ((r >> sh) & 0xFF) + ((t >> sh) & 0xFF)) / 4) << sh;
    return o;
}

/* 古い本体の FilterFrame（totalFrame なし）の大きさ */
#define FRAME_V1_SIZE (offsetof(FilterFrame, frame) + sizeof(uint32_t))

static int f_apply(FilterSession *s, const FilterFrame *f) {
    if (!s || !s->used || !f || f->structSize < FRAME_V1_SIZE || !f->src || !f->dst ||
        f->srcStride < W || f->dstStride < W * s->k) return FILTER_E_PARAM;
    uint32_t k = s->k;

    uint32_t a = FILTER_FRAME_HAS(f, totalFrame) ? battery_fade(f->totalFrame, s->variant, s->system) : 0;

    uint32_t off = OFF_CGB;
    if (s->system == FILTER_SYS_DMG) {
        /* 液晶の地の色を覚える（消えかけの画面では明るい色が減るので、今までの最大を使う） */
        if (a == 0 || !s->haveLight)
            for (uint32_t y = 0; y < H; y++)
                for (uint32_t x = 0; x < W; x++) {
                    uint32_t c = f->src[y * f->srcStride + x] & 0xFFFFFFu, l = luma(c);
                    if (!s->haveLight || l > s->lightLuma) { s->light = c; s->lightLuma = l; s->haveLight = 1; }
                }
        off = s->light;
    }

    /* 一時停止中の再描画（totalFrame が同じ）：前と同じ絵をそのまま出す（残像を重ねない） */
    int same = FILTER_FRAME_HAS(f, totalFrame) && s->haveLast && f->totalFrame == s->lastTotal;
    if (same) goto out;

    /* 1) 薄くする */
    for (uint32_t y = 0; y < H; y++)
        for (uint32_t x = 0; x < W; x++) {
            uint32_t c = f->src[y * f->srcStride + x] & 0xFFFFFFu;
            s->tmp[y * W + x] = a == 0 ? c : (a >= 256 ? off : toward(c, off, a));
        }
    /* 2) にじみ（上下左右の平均に寄せる） */
    uint32_t *img = s->tmp;
    uint32_t bl = blur_of(a);
    if (bl && a < 256) {
        for (uint32_t y = 0; y < H; y++)
            for (uint32_t x = 0; x < W; x++) {
                uint32_t c = s->tmp[y * W + x];
                uint32_t l = x ? s->tmp[y * W + x - 1] : c, r = x + 1 < W ? s->tmp[y * W + x + 1] : c;
                uint32_t u = y ? s->tmp[(y - 1) * W + x] : c, d = y + 1 < H ? s->tmp[(y + 1) * W + x] : c;
                s->work[y * W + x] = toward(c, avg4(l, r, u, d), bl);
            }
        img = s->work;
    }
    /* 3) 残像（前に出した画面に寄せる）。消えきったら残像なし */
    uint32_t g = ghost_of(a);
    for (uint32_t i = 0; i < W * H; i++) {
        uint32_t v = img[i];
        if (g && s->haveLast && a < 256) v = toward(v, s->prev[i], g);
        s->prev[i] = v;
    }
    /* 4) 電源が落ちたときの線（消えきってから LINE_FRAMES のあいだ） */
    if (a >= 256 && FILTER_FRAME_HAS(f, totalFrame)) {
        uint64_t life = battery_life(s->variant, s->system);
        if (f->totalFrame >= life && f->totalFrame - life < LINE_FRAMES) {
            if (s->lineY < 0) s->lineY = (int)battery_line_row(frame_seed(f, f->totalFrame));
            uint32_t left = LINE_FRAMES - (uint32_t)(f->totalFrame - life);   /* LINE_FRAMES〜1 */
            uint32_t dark = toward(off, 0x000000u, 220);
            uint32_t v = toward(off, dark, left * 256 / LINE_FRAMES);
            for (uint32_t x = 0; x < W; x++) s->prev[(uint32_t)s->lineY * W + x] = v;
        }
    }
    s->haveLast = 1;
    s->lastTotal = FILTER_FRAME_HAS(f, totalFrame) ? f->totalFrame : 0;

out:
    /* 5) k 倍にして出す */
    for (uint32_t y = 0; y < H; y++) {
        for (uint32_t x = 0; x < W; x++) {
            uint32_t v = s->prev[y * W + x];
            uint32_t *row = f->dst + (size_t)y * k * f->dstStride + (size_t)x * k;
            for (uint32_t j = 0; j < k; j++, row += f->dstStride)
                for (uint32_t i = 0; i < k; i++) row[i] = v;
        }
    }
    return FILTER_OK;
}

static const FilterInfo g_info = {
    FILTER_API_VERSION, sizeof(FilterInfo), "リアル電池", "1.2",
    FILTER_CAP_HISTORY,
    FILTER_SYS_BIT(FILTER_SYS_DMG) | FILTER_SYS_BIT(FILTER_SYS_CGB),
    0x1FEu,   /* 1〜8 倍 */
    "実機どおり\n1時間\n10分（おためし）",
};
static const FilterApi g_api = { FILTER_API_VERSION, sizeof(FilterApi), f_open, f_close, f_apply, f_reset };

FILTER_EXPORT uint32_t filter_api_version(void) { return FILTER_API_VERSION; }
FILTER_EXPORT const FilterInfo *filter_info(void) { return &g_info; }
FILTER_EXPORT const FilterApi *filter_api(void) { return &g_api; }

#ifdef _WIN32
int __stdcall _DllMainCRTStartup(void *h, unsigned long r, void *p) { (void)h; (void)r; (void)p; return 1; }
#endif
