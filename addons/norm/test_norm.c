/* Host test of NORM (norm.c), step N1: the pad's peak between its start and end points, the gain it leaves, and that
   every way out gives everything back. Roland's side is a mock: one pad file on a card, a clock, a heap. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#define XAD_ROLAND107_H                              /* (this file stands in for sdk/roland107.h) */
typedef signed char s8; typedef short s16; typedef unsigned short u16; typedef unsigned int u32;
struct page { void *vt; int mode, f8, f12; };
struct event { int type; unsigned char id; s8 val; };
static int bad, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { bad++; printf("FAIL "); printf(__VA_ARGS__); printf("\n"); } } while (0)

static unsigned char info[120 * 32], *ptrs[120], other[32], *file;
static int flen, fpos, isopen, locked, wrong, cardin, blocks, opens, nomem, shortat, seekfail, reads, biggest, cur, led[80], ms_read;
static u32 clk; static char shown[4], path[64];
static int get(int id, int pad) { return id == 52 ? cur : 0; }
static int dv(int a, int b) { if (!b) abort(); return a / b; }
static void shs(const char *s, int f) { if (!f) wrong++; memcpy(shown, s, 3); }
static void setled(int l, int v) { led[l] = v; }
static void lk(int n) { if (n != 14 || locked) wrong++; locked = 1; }
static void ulk(int n) { if (n != 14 || !locked) wrong++; locked = 0; }
static int ok(void) { return cardin; }
static void pf(char *b, int pad) { sprintf(b, "PAD%d", pad); }
static int op(const char *p, int m) { opens++; strcpy(path, p); if (!locked || m != 1 || isopen) wrong++; if (!file || !cardin) return -1; isopen = 1; fpos = 0; return 7; }
static int sk(int f, int o, int a, int w) { if (f != 7 || !isopen || !locked || a || w) wrong++; if (seekfail) return -1; fpos = o; return o; }
static int rd(int f, void *b, int n) {
    if (f != 7 || !isopen || !locked) wrong++;
    clk += 24 * ms_read; reads++; if (n > biggest) biggest = n;
    if (!cardin) return -1;
    if (n > flen - fpos) n = flen - fpos;
    if (shortat && reads == shortat) n /= 2;
    memcpy(b, file + fpos, n); fpos += n; return n;
}
static void cl(int f) { if (f != 7 || !isopen || !locked) wrong++; isopen = 0; }
static void *ma(unsigned n) { if (nomem) return 0; blocks++; return malloc(n); }       /* (exact size: the sanitizer sees an overrun) */
static void fr(void *p) { blocks--; free(p); }
#define R_GET get
#define P_CURPAD 52
#define R_DIV dv
#define R_SHOWS shs
#define R_LED setled
#define LED_RSM 17
#define LED_REC 64
#define BTN_CANCEL 34
#define PADINFO ((const unsigned char *)info)
#define PADPTR ptrs
#define R_LOCK lk
#define R_UNLOCK ulk
#define R_CARDOK ok
#define R_PADFILE pf
#define R_OPEN op
#define R_SEEK sk
#define R_READ rd
#define R_CLOSE cl
#define R_MALLOC ma
#define R_FREE fr
#define R_CLOCK clk
#define section(x) unused
#include "norm.c"

static struct page pg;
static int t_tick(void) { return addon_main(H_TICK, 100, 0); }
static int draw(void) { return addon_main(H_REFRESH, (long)&pg, 0); }
static int t_pad(int kind) { return addon_main(H_PAD, kind << 8 | 3, 100); }
static int ev(int id, int v) { struct event e = {0, id, v}; return addon_main(H_EVENT, (long)&pg, (long)&e); }
static int is(const char *s) { draw(); return !memcmp(shown, s, 3); }

/* pad n: frames of the wave v(channel, frame), start and end in bytes of audio (-1: the end) */
static int (*wave)(int c, int f);
static void sample(int n, int wav, int ch, int frames, int s, int e) {
    int *q = (int *)(info + n * 32), f, c; unsigned char *p;
    free(file); flen = 512 + frames * ch * 2; file = malloc(flen); memset(file, 0x7F, 512);          /* (a loud header) */
    for (p = file + 512, f = 0; f < frames; f++) for (c = 0; c < ch; c++, p += 2) { int v = wave(c, f); p[wav] = v; p[!wav] = v >> 8; if (wav) { p[0] = v; p[1] = v >> 8; } else { p[0] = v >> 8; p[1] = v; } }
    memset(q, 0, 32); q[0] = 512; q[1] = flen; q[2] = 512 + s; q[3] = e < 0 ? flen : 512 + e;
    info[n * 32 + 21] = wav; info[n * 32 + 22] = ch; ptrs[n] = info + n * 32; cur = n;
}
static void fresh(void) {
    t_tick(); wrong = opens = nomem = shortat = seekfail = reads = biggest = 0; cardin = 1; ms_read = 4;
    CHECK(!isopen && !blocks && !locked, "something is left from before (file %d, blocks %d)", isopen, blocks);
}
static int t_run(void) { int n = 0; CHECK(addon_main(H_OPEN, (long)&pg, 0) > 0, "open takes the focus"); while (n < 5000 && (t_tick(), draw(), led[17] == 2)) n++; return n; }
static void done(const char *want, const char *what) {
    CHECK(is(want), "%s: shows %.3s, not %s", what, shown, want);
    CHECK(!isopen && !blocks && !locked && !wrong, "%s: file %d, blocks %d, lock %d, wrong calls %d", what, isopen, blocks, locked, wrong);
    CHECK(led[17] == 1 && led[64] == 0, "%s: RESAMPLE steady, REC dark", what);
    CHECK(ev(BTN_CANCEL, 1) < 0 && led[17] == 0, "%s: CANCEL closes", what);
}
static int A, B, at, L1; static int two(int c, int f) { return (c ? B : A) * (f & 1 ? 1 : -1); }
static int one(int c, int f) { return f == at && c == L1 ? A : f & 1 ? 50 : -50; }        /* one loud value in a quiet file */
static void gain(int peak, char *t) { int d = (int)floor(20 * log10(32767.0 / peak) + 1e-9); if (d < 0) d = 0; sprintf(t, "G%2d", d); }

int main(void) {
    char t[8], w[80]; int wav, ch, i, k;
    static const int peaks[] = {50, 1000, 2000, 8191, 16384, 23170, 29000, 32767}, bytes = 16384;
    cardin = 1; ms_read = 4;
    CHECK(addon_main(H_INIT, 0, 0) == 0 && t_tick() == 0, "before it is opened: nothing");
    for (wav = 0; wav < 2; wav++) for (ch = 1; ch < 3; ch++) for (i = 0; i < 8; i++) {
        fresh(); wave = two; A = peaks[i]; B = 40; sample(3, wav, ch, 30011, 0, -1); t_run(); gain(A, t);
        sprintf(w, "%s, %d channels, peak %d", wav ? "WAV" : "AIFF", ch, A); done(t, w);
        CHECK(!strcmp(path, "PAD3"), "the last pad's file");
    }
    fresh(); A = 40; B = 8000; sample(0, 1, 2, 5000, 0, -1); t_run(); gain(8000, t); done(t, "the right side is the louder one");
    fresh(); A = -32768; B = 0; wave = one; at = 77; L1 = 0; sample(0, 1, 1, 999, 0, -1); t_run(); done("G 0", "-32768");

    /* the points: a loud value just outside them doesn't count, just inside it does; also around the pieces' borders */
    for (ch = 1; ch < 3; ch++) for (wav = 0; wav < 2; wav++) {
        int fb = 2 * ch, s = 1001 * fb, e = s + 3 * bytes + 6 * fb, in[] = {s / fb, e / fb - 1, (s + bytes) / fb - 1, (s + bytes) / fb, (s + 3 * bytes) / fb};
        A = 16384; wave = one;
        for (L1 = 0; L1 < ch; L1++) {
            for (k = 0; k < 5; k++) { fresh(); at = in[k]; sample(5, wav, ch, 60000, s, e); t_run(); sprintf(w, "ch %d wav %d: loud at frame %d, inside", ch, wav, at); done("G 6", w); }
            for (k = 0; k < 2; k++) { fresh(); at = k ? e / fb : s / fb - 1; sample(5, wav, ch, 60000, s, e); t_run(); gain(50, t); sprintf(w, "ch %d wav %d: loud at frame %d, outside", ch, wav, at); done(t, w); }
        }
        fresh(); L1 = 0; at = 1001; sample(5, wav, ch, 60000, s + 1, e + 1); t_run(); done("G 6", "points between two bytes: the whole frame counts");
        CHECK(biggest == bytes, "pieces of 16 KB (%d)", biggest);
        fresh(); at = e / fb; sample(5, wav, ch, 60000, s + 1, e + 1); t_run(); done("G 6", "an end point inside a frame: that frame counts");
    }
    fresh(); wave = two; A = 2000; B = 1; sample(1, 1, 1, 3, 0, -1); t_run(); done("G24", "three frames");
    fresh(); sample(1, 1, 1, 3000, 0, -1); ((int *)(info + 32))[3] = flen + 4000; t_run(); done("G24", "an end point beyond the data: up to the data's end");

    /* refused: --- */
    fresh(); A = B = 0; sample(2, 1, 2, 4000, 0, -1); t_run(); done("---", "silence");
    fresh(); A = 9; sample(2, 1, 2, 4000, 0, -1); ((int *)(info + 64))[1] = 512; t_run(); done("---", "an empty pad"); CHECK(!opens, "an empty pad: no file is opened");
    fresh(); sample(2, 1, 2, 4000, 400, 400); t_run(); done("---", "start = end");
    fresh(); sample(2, 1, 2, 4000, 0, -1); memcpy(other, info + 64, 32); ptrs[2] = other; t_run(); done("---", "a chop slice"); CHECK(!opens, "a slice: no file is opened");
    fresh(); sample(2, 1, 2, 4000, 0, -1); info[64 + 22] = 0; t_run(); done("---", "no channels");
    fresh(); sample(2, 1, 2, 4000, 0, -1); info[64 + 22] = 3; t_run(); done("---", "three channels"); CHECK(!opens, "three channels: no file is opened");
    fresh(); sample(2, 1, 2, 4000, 0, -1); cur = 120; t_run(); done("---", "no such pad");
    fresh(); sample(2, 1, 2, 4000, 0, -1); cur = -1; t_run(); done("---", "no pad yet");

    /* failures: Err */
    fresh(); sample(2, 1, 2, 60000, 0, -1); nomem = 1; t_run(); done("ERR", "no memory");
    fresh(); free(file); file = 0; t_run(); done("ERR", "no file");
    fresh(); sample(2, 1, 2, 60000, 0, -1); seekfail = 1; t_run(); done("ERR", "a seek fails");
    fresh(); shortat = 3; t_run(); done("ERR", "a short read");
    fresh(); addon_main(H_OPEN, (long)&pg, 0); t_tick(); ms_read = 45; t_tick(); cardin = 0; for (i = 0; i < 3; i++) t_tick(); done("ERR", "the card is pulled while it measures");
    fresh(); cardin = 0; t_run(); done("ERR", "no card");

    /* time, progress, pads */
    fresh(); wave = two; A = 16384; sample(4, 1, 2, 400000, 0, -1); addon_main(H_OPEN, (long)&pg, 0); CHECK(is("  0"), "progress starts at 0 (%.3s)", shown);
    for (i = 0, k = -1; i < 500; i++) {
        u32 c = clk; int r0 = reads, v;
        t_tick(); draw(); if (led[17] != 2) break;
        CHECK(clk - c <= 44 * 24, "a tick reads for 40 ms and the piece under way at most (%u ms)", (clk - c) / 24);
        CHECK(reads - r0 <= 10, "%d pieces in a tick", reads - r0);
        v = atoi(shown); CHECK(v >= k && v <= 99 && shown[2] >= '0', "progress %.3s after %d", shown, k); k = v;
        CHECK(t_pad(6) > 0 && t_pad(3) > 0 && t_pad(2) > 0, "pads are silent while it measures");
        CHECK(led[64] == 0 && ev(32, 1) == 1, "REC does nothing");
    }
    CHECK(i > 5 && i < 20 && k > 80, "%d ticks, last progress %d", i, k);
    CHECK(t_pad(6) == 0 && t_pad(3) == 0 && t_pad(2) == 0, "pads play again at the result");
    CHECK(ev(BTN_CANCEL, 0) == 1 && ev(5, 1) == 1, "a release of CANCEL and other buttons: open still"); done("G 6", "a long sample");

    fresh(); sample(4, 1, 2, 400000, 1200000, -1); addon_main(H_OPEN, (long)&pg, 0); t_tick(); t_tick(); draw();
    CHECK(led[17] == 2 && shown[0] == ' ' && shown[1] >= '1' && shown[1] <= '4' && shown[2] >= '0' && shown[2] <= '9', "progress counts from the start point (%.3s)", shown); t_run(); done("G 6", "a start point far in");

    /* every way out at every stage, then the next one measures right */
    for (k = 0; k < 3; k++) for (i = 0; i < 14; i++) {
        int n; fresh(); wave = two; A = 16384; sample(4, 1, 2, 400000, 0, -1); addon_main(H_OPEN, (long)&pg, 0);
        for (n = 0; n < i; n++) t_tick();
        if (k == 0) CHECK(ev(BTN_CANCEL, 1) < 0, "CANCEL"); else CHECK(addon_main(H_CLOSE, k == 1, 0) < 0, "close");
        CHECK(led[17] == 0, "lights off");
        if (i & 1) { A = 2000; sample(4, 1, 2, 9000, 0, -1); t_run(); done("G24", "opened again at once"); }     /* (before the tick cleaned up) */
        t_tick(); CHECK(!isopen && !blocks && !wrong, "way out %d after %d ticks: file %d, blocks %d", k, i, isopen, blocks);
        n = opens; t_tick(); t_tick(); CHECK(opens == n, "closed: the tick does nothing");
    }
    CHECK(addon_main(H_MSG, 0, 0) == 0 && addon_main(99, 0, 0) == 0, "hooks it doesn't know: 0");
    free(file); printf("%d checks, %d failures\n", checks, bad);
    return bad != 0;
}
