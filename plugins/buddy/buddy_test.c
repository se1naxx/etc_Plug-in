/* SPDX-License-Identifier: MIT */
#include "buddy_logic.h"
#include "buddy_art.h"
#include <stdio.h>
#include <string.h>
static int bad;
#define OK(c) do { if (!(c)) { printf("NG %d: %s\n", __LINE__, #c); bad++; } } while (0)
static uint8_t a[ART_W * ART_H], b[ART_W * ART_H];
int main(void) {
    for (int w = 100; w < 700; w += 37) {
        for (int r = 1; r <= RATE_MAX; r++) OK(rate_at(knob_at(r, w), w) == r);
        OK(rate_at(-50, w) == 1); OK(rate_at(w + 500, w) == RATE_MAX);
    }
    for (int r = 1; r <= RATE_MAX; r++) {          /* しっぽは 1 秒に r 回 */
        int n = 0, was = 0, lo = 99, hi = -1;
        for (int ms = 0; ms < 10000; ms++) {
            int t = tail_at((uint64_t)ms, r, ART_TAILS), right = t > ART_TAILS / 2;
            if (ms == 0) { OK(t == ART_TAILS / 2); was = 0; }
            if (right && !was) n++;
            was = right; if (t < lo) lo = t; if (t > hi) hi = t;
        }
        OK(n == r * 10); OK(lo == 0 && hi == ART_TAILS - 1);
    }
    OK(unpack(a, sizeof a, ART_REST, sizeof ART_REST) == sizeof a);
    OK(unpack(a, sizeof a, ART_NAP, sizeof ART_NAP) == sizeof a);
    OK(unpack(a, sizeof a, ART_WAG, sizeof ART_WAG) == sizeof a);
    for (int i = 0; i < ART_TAILS; i++) OK(unpack(b, sizeof b, ART_TAIL[i].p, ART_TAIL[i].n) == ART_TW * ART_TH);
    for (size_t i = 0; i < sizeof a; i++) OK(a[i] < 64);
    OK(unpack(b, 10, ART_REST, sizeof ART_REST) == 10);
    OK(rate_kept(1) == 1 && rate_kept(16) == 16 && rate_kept(0) == RATE_FIRST && rate_kept(17) == RATE_FIRST && rate_kept(-5) == RATE_FIRST);
    OK(buttons_kept(3) == 3 && buttons_kept(0) == 0 && buttons_kept(4) == 1 && buttons_kept(-1) == 1);
    OK(gray_of(0xFFFFFF) == 0xFFFFFF && gray_of(0) == 0 && gray_of(0x222222) == 0x222222);
    OK(gray_of(0x0F6E56) == 0x4F4F4F || gray_of(0x0F6E56) == 0x4E4E4E);
    puts(bad ? "buddy: NG" : "buddy: OK");
    return bad != 0;
}
