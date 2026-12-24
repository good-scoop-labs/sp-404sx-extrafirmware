/* The arithmetic of the normalize add-on (norm.c includes this file): integer only, no division but one.
   Host test: gcc -O2 -fsanitize=undefined -DNORM_CORE_TEST norm_core.c -lm && ./a.out
   peak = the largest |sample| between the pad's start and end points, 1..32768.
   A sample outside those points may be louder than the peak: it is held at the peak BEFORE the multiply, so nothing
   overflows 32 bits and nothing wraps. */
#ifdef NORM_CORE_TEST
#define R_DIV(a, b) ((a) / (b))
#elif !defined R_DIV
#define R_DIV ((int (*)(int a, int b))0x0C0F48AC)
#endif
#define FULL 32767
__attribute__((unused)) static int norm_gain(int peak) { return R_DIV(FULL << 15, peak); }              /* Q15 */
static int norm_one(int s, int peak, int g) {
    if (s > peak) s = peak;
    if (s < -peak) s = -peak;
    return (s * g + (1 << 14)) >> 15;
}
/* Whole decibels the gain adds, rounded down, for the display: 1 dB = 36766 / 32768. */
static int norm_db(int peak) {
    int n = 0;
    while (peak <= 29204) { peak = (peak * 36766 + (1 << 14)) >> 15; n++; if (n == 99) break; }
    return n;
}
/* One buffer of 16-bit samples: big = the file's byte order is the CPU's (AIFF), else each is swapped (WAV). */
static int norm_peak(const unsigned char *b, int n, int big, int peak) {
    int hi = big ? 0 : 1, s;
    for (; n > 0; n -= 2, b += 2) {
        s = (signed char)b[hi] * 256 + b[hi ^ 1];
        if (s < 0) s = -s;
        if (s > peak) peak = s;
    }
    return peak;
}
__attribute__((unused)) static void norm_apply(unsigned char *b, int n, int big, int peak, int g) {
    int hi = big ? 0 : 1, s;
    for (; n > 0; n -= 2, b += 2) {
        s = norm_one((signed char)b[hi] * 256 + b[hi ^ 1], peak, g);
        b[hi] = (unsigned char)(s >> 8);
        b[hi ^ 1] = (unsigned char)s;
    }
}
#ifdef NORM_CORE_TEST
#include <stdio.h>
#include <math.h>
#include <stdlib.h>
int main(void) {
    int p, s, bad = 0, dbbad = 0; double worst = 0;
    for (p = 1; p <= 32768; p++) {
        int g = norm_gain(p), step = p < 2000 ? 1 : 37;
        if (norm_one(p > 32767 ? 32767 : p, p, g) < 32766 || norm_one(-p, p, g) > -32766) bad++;
        for (s = -32768; s <= 32767; s += step) {
            int o = norm_one(s, p, g), c = s > p ? p : s < -p ? -p : s; double e = fabs(o - c * 32767.0 / p);
            if (o > 32767 || o < -32768) bad++;
            if (e > worst) worst = e;
        }
        if (abs(norm_db(p) - (int)floor(20 * log10(32767.0 / p) + 1e-9)) > (p == 32768 ? 1 : 0)) { if (dbbad++ < 6) printf("dB peak %d: %d vs %.3f\n", p, norm_db(p), 20 * log10(32767.0 / p)); }
    }
    { unsigned char w[4] = { 0x00, 0x40, 0x00, 0xC0 }, a[4] = { 0x40, 0x00, 0xC0, 0x00 };   /* +-16384, WAV and AIFF */
      int pk = norm_peak(w, 4, 0, 0), pa = norm_peak(a, 4, 1, 0);
      norm_apply(w, 4, 0, pk, norm_gain(pk)); norm_apply(a, 4, 1, pa, norm_gain(pa));
      if (pk != 16384 || pa != 16384 || w[0] != a[1] || w[1] != a[0] || w[1] != 0x7F || w[0] != 0xFF) bad++; }
    printf("bad %d, worst error %.3f LSB, dB display off by one at %d peaks of 32768\n", bad, worst, dbbad);
    return bad != 0;
}
#endif
