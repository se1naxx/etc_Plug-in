/* SPDX-License-Identifier: MIT */
#include "rosie_logic.h"
#include "rosie_art.h"
#include <stdio.h>
static int bad;
#define OK(c) do { if (!(c)) { printf("NG %d: %s\n", __LINE__, #c); bad++; } } while (0)
static uint8_t a[ART_W * ART_H];
int main(void) {
    for (int w = 150; w < 700; w += 41) {
        for (int d = DB_MIN; d <= 0; d++) OK(line_at(bar_at(d * 10, w), w) == d);
        OK(line_at(-9, w) == DB_MIN && line_at(w + 9, w) == 0);
        OK(bar_at(-960, w) == 0 && bar_at(5, w) == w);
    }
    for (int t = -599; t <= 0; t++) { int l = line_over(t); OK(l <= 0 && (l == 0 || (l * 10 > t && l * 10 <= t + 20))); }
    OK(line_over(-960) == 1 && line_over(0) == 0 && line_over(-200) == -19 && line_over(-205) == -19);
    OK(line_kept(-20) == -20 && line_kept(0) == 0 && line_kept(DB_MIN) == DB_MIN);
    OK(line_kept(1) == LINE_FIRST && line_kept(DB_MIN - 1) == LINE_FIRST && line_kept(-2147483647) == LINE_FIRST);
    OK(round_db(-204) == -20 && round_db(-205) == -21 && round_db(64) == 6 && round_db(65) == 7);
    OK(unpack(a, sizeof a, ART_LISTEN, sizeof ART_LISTEN) == sizeof a);
    OK(unpack(a, sizeof a, ART_GUARD, sizeof ART_GUARD) == sizeof a);
    OK(unpack(a, sizeof a, ART_NAP, sizeof ART_NAP) == sizeof a);
    for (size_t i = 0; i < sizeof a; i++) OK(a[i] < 64);
    puts(bad ? "rosie: NG" : "rosie: OK");
    return bad != 0;
}
