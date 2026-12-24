/* Host test of NORM (norm.c). Step N2 (the copy) is in the second half: every byte written, every failure, Roland's import.
   Step N1: the pad's peak between its start and end points, the gain it leaves, and that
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
static int bank, prot[10], pset[12][64], psets, curset, loop_on = 1, dots, posting, stops, asked_cmd, asked_pad, asked_name, ptn, shift;
static int get(int id, int pad) { return id == 52 ? cur : id == 53 ? bank : id >= 5 && id < 15 ? prot[id - 5] : 0; }
static void set(int id, int v, int p) { if (id == 46) asked_name = v; else if (id == 61) asked_pad = v; else if (id == 52) curset = v; else if (id >= 31 && id <= 44) { psets++; pset[0][id] = id == 32 || id == 33 ? v + 512 : v; if (p != asked_pad) wrong++; } else wrong++; }
static void post(int cmd, int to, int b2, int w6, int w8) { if (cmd == 0 && to == 1) stops++; else if (to == 6 && posting) { asked_cmd = cmd; if (shown[0] < 65) wrong++; } else wrong++; }
static void posts(int on) { posting = on; }
static void bsel(int b) { bank = bank == b ? b + 5 : b; }
static int runs(int a, int b) { if (a || b) wrong++; return ptn; }
static void loff(void) { loop_on = 0; } static void lon(void) { loop_on = 1; }
static void don(void) { dots = 1; } static void doff(void) { dots = 0; }
static int hd(int id) { return id == 20 && shift; }
static int dv(int a, int b) { if (!b) abort(); return a / b; }
static void shs(const char *s, int f) { if (!f) wrong++; memcpy(shown, s, 3); }
static void setled(int l, int v) { led[l] = v; }
static void lk(int n) { if (n != 14 || locked) wrong++; locked = 1; }
static void ulk(int n) { if (n != 14 || !locked) wrong++; locked = 0; }
static int t_ok(void) { return cardin; }
/* our temporary files (AIF, WAV); room: bytes the card still takes; failat: this write fails; wtouch: a write anywhere else */
static struct { unsigned char *d; int len, there; } tmp[2];
static int nodir, room = 1 << 30, writes, failat, wopen = -1, deletes, mkdirs, nocreate, wtouch;
static int which(const char *p) { return !strcmp(p, "/ROLAND/IMPORT/XNORM.AIF") ? 0 : !strcmp(p, "/ROLAND/IMPORT/XNORM.WAV") ? 1 : -1; }
static int ex(const char *p) { if (!locked) wrong++; return !strcmp(p, "/ROLAND/IMPORT") ? !nodir : which(p) >= 0 && tmp[which(p)].there; }
static int mk(const char *p) { if (!locked || strcmp(p, "/ROLAND/IMPORT")) wrong++; nodir = 0; mkdirs++; return 0; }
static int del(const char *p) { int i = which(p); if (!locked || i < 0 || wopen == i) { wrong++; return -1; } deletes++; tmp[i].there = 0; return 0; }
static int cr(const char *p) { int i = which(p); if (!locked || i < 0 || nodir || wopen >= 0) { wtouch++; return -1; } if (nocreate || !cardin) return -1; free(tmp[i].d); tmp[i].d = malloc(4000000); tmp[i].len = 0; tmp[i].there = 1; wopen = i; return 9; }
static int wr(int f, const void *b, int n) {
    if (f != 9 || wopen < 0 || !locked) { wtouch++; return -1; }
    clk += 24 * ms_read; writes++; if (!cardin || writes == failat) return -1;
    if (n > room) n = room; room -= n;
    memcpy(tmp[wopen].d + tmp[wopen].len, b, n); tmp[wopen].len += n; return n;
}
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
static void cl(int f) { if (f == 9) { if (wopen < 0 || !locked) wrong++; wopen = -1; return; } if (f != 7 || !isopen || !locked) wrong++; isopen = 0; }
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
#define R_CARDOK t_ok
#define R_PADFILE pf
#define R_OPEN op
#define R_SEEK sk
#define R_READ rd
#define R_CLOSE cl
#define R_MALLOC ma
#define R_FREE fr
#define R_CLOCK clk
#define R_EXISTS ex
#define R_MKDIR mk
#define R_DELETE del
#define R_CREATE cr
#define R_WRITE wr
#define R_PSET set
#define R_POST post
#define R_POSTING posts
#define R_STOPALL() R_POST(0, 1, 0, 0, 0)
#define R_LOOP_OFF loff
#define R_LOOP_ON lon
#define R_DOTS_ON don
#define R_DOTS_OFF doff
#define R_BANKSEL bsel
#define R_PTNRUNS runs
#define R_HELD hd
#define BTN_SHIFT 20
#define BTN_REC 32
#define BTN_BANK 15
#define LED_PAD1 49
#define P_BANK 53
#define P_PROTECT 5
#define P_NAME 46
#define P_DEST 61
#define T_FILE 6
#define CMD_IMPWAV 34
#define CMD_IMPAIF 35
#define P_START 32
#define P_END 33
#define P_LOFI 36
#define P_GATE 38
#define P_LOOP 39
#define P_REV 40
#define P_LEVEL 41
#define P_ORIG 42
#define P_SYNC 43
#define P_MOD 44
static int has(int p) { return ptrs[p] && ((int *)ptrs[p])[1] > 512; }
#define R_HAS has
#define section(x) unused
#include "norm.c"

static struct page pg;
static int t_tick(void) { if (!loop_on) return 0; return addon_main(H_TICK, 100, 0); }
static int t_draw(void) { return addon_main(H_REFRESH, (long)&pg, 0); }
static int t_pad(int kind) { return addon_main(H_PAD, kind << 8 | 3, 100); }
static int ev(int id, int v) { struct event e = {0, id, v}; return addon_main(H_EVENT, (long)&pg, (long)&e); }
static int is(const char *s) { t_draw(); return !memcmp(shown, s, 3); }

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
    t_tick(); wrong = opens = deletes = writes = failat = psets = stops = nomem = shortat = seekfail = reads = biggest = 0; cardin = 1; ms_read = 4; bank = shift = ptn = nocreate = nodir = 0; memset(prot, 0, sizeof prot); room = 1 << 30; curset = asked_cmd = -1;
    CHECK(loop_on && !dots && wopen < 0 && !tmp[0].there && !tmp[1].there && !wtouch, "card or loop not as before (loop %d, dots %d, our files %d %d)", loop_on, dots, tmp[0].there, tmp[1].there);
    CHECK(!isopen && !blocks && !locked, "something is left from before (file %d, blocks %d)", isopen, blocks);
}
static int t_run(void) { int n = 0; CHECK(addon_main(H_OPEN, (long)&pg, 0) > 0, "open takes the focus"); while (n < 5000 && (t_tick(), t_draw(), led[17] == 2)) n++; return n; }
static void done(const char *want, const char *what) {
    CHECK(is(want), "%s: shows %.3s, not %s", what, shown, want);
    CHECK(!isopen && !blocks && !locked && !wrong, "%s: file %d, blocks %d, lock %d, wrong calls %d", what, isopen, blocks, locked, wrong);
    CHECK(led[17] == 1 && led[64] == 0, "%s: RESAMPLE steady, REC dark", what);
    CHECK(ev(BTN_CANCEL, 1) < 0 && led[17] == 0, "%s: CANCEL closes", what);
}
static int A, B, at, L1; static int two(int c, int f) { return (c ? B : A) * (f & 1 ? 1 : -1); }
static int one(int c, int f) { return f == at && c == L1 ? A : f & 1 ? 50 : -50; }        /* one loud value in a quiet file */
static void t_gain(int peak, char *t) { int d = (int)floor(20 * log10(32767.0 / peak) + 1e-9); if (d < 0) d = 0; sprintf(t, "G%2d", d); }

/* ---- the copy (step N2) */
static unsigned rdn(const unsigned char *p, int n, int bigend) { unsigned v = 0; int i; for (i = 0; i < n; i++) v |= (unsigned)p[i] << 8 * (bigend ? n - 1 - i : i); return v; }
static int measure(int n, int wav, int ch, int frames, int s, int e) {                 /* a loud value inside, a louder one outside the points */
    int *q; fresh(); sample(n, wav, ch, frames, s, e); q = (int *)(info + n * 32);
    info[n * 32 + 16] = 100; info[n * 32 + 17] = 1; info[n * 32 + 18] = 2; info[n * 32 + 19] = 3; info[n * 32 + 20] = 4; info[n * 32 + 23] = 2; q[6] = 973; q[7] = 1205;
    bank = n / 12; return t_run();
}
static int until(int v) { int i; for (i = 0; i < 3000 && view != v; i++) { t_tick(); t_draw(); } return view == v; }
static int reply(int ok, int why) { unsigned char m[16] = {0xA4, 1, ok, asked_cmd, why}; return addon_main(H_MSG, (long)&pg, (long)m); }
static void press(int id) { CHECK(ev(id, 1) == 1 && ev(id, 0) == 1, "button %d: open still", id); t_draw(); }
static void imported(void) {                         /* Roland's job when it works: the entry as phase 0 read it, our file deleted */
    int *q = (int *)(info + asked_pad * 32); memset(q, 0, 32); q[0] = q[2] = 512; q[1] = q[3] = ((int *)(info + pad * 32))[1];
    info[asked_pad * 32 + 21] = asked_cmd == 34; info[asked_pad * 32 + 22] = info[pad * 32 + 22]; ptrs[asked_pad] = (unsigned char *)q; tmp[asked_cmd == 34].there = 0;
}
static void empty(int p) { memset(info + p * 32, 0, 32); ((int *)(info + p * 32))[1] = 512; ptrs[p] = info + p * 32; }
static int src0(int c, int f) { return f < 100 ? (c ? -30000 : 31000) : f == 5000 ? (c ? -11000 : 12000) : (f * 37 + c * 11) % 8001 - 4000; }

static void copy_tests(void) {
    int wav, ch, i, k; char w[90];
    for (i = 0; i < 120; i++) empty(i);
    wave = src0;
    for (wav = 0; wav < 2; wav++) for (ch = 1; ch < 3; ch++) {
        int frames = 50001, fb = 2 * ch, f, off = 0, wrongs = 0, data = frames * fb; const unsigned char *t; unsigned char *before;
        empty(16); measure(14, wav, ch, frames, 200 * fb, 40000 * fb); sprintf(w, "%s, %d ch", wav ? "WAV" : "AIFF", ch);
        CHECK(is("G 8"), "%s: G 8 between the points (%.3s)", w, shown);
        CHECK(led[49 + 2] == 0 && led[49 + 3] == 2 && led[49] == 2 && led[64] == 0, "free pads blink, the source's doesn't, REC dark");
        before = malloc(flen); memcpy(before, file, flen);
        press(5); CHECK(is("B 5") && led[49 + 4] == 1 && led[49 + 3] == 0 && led[64] == 2 && led[17] == 1, "%s: the pad chosen: B 5, lit, REC blinks (%.3s)", w, shown);
        CHECK(t_pad(6) == 0 && !writes && !stops, "pads still play, nothing written");
        press(32); CHECK(stops == 1 && led[17] == 2 && t_pad(6) > 0 && t_pad(2) > 0 && t_pad(3) > 0, "%s: REC: all sound stops, pads silent", w);
        for (i = 0, k = -1; i < 500 && view == WRITING; i++) { u32 c = clk; int v; t_tick(); CHECK(clk - c <= 48 * 24, "a tick writes %u ms", (clk - c) / 24); t_draw(); if (view == WRITING) { v = atoi(shown); CHECK(v >= k && v < 100 && shown[2] >= '0', "progress %.3s after %d", shown, k); k = v; } }
        CHECK(view == IMPORTING && !loop_on && dots && !posting && stops == 2, "%s: the import, loop off, dots on", w);
        CHECK(asked_cmd == (wav ? 34 : 35) && asked_pad == 16 && asked_name == (int)(long)(temp[wav] + 15) && !strcmp(temp[wav] + 15, wav ? "XNORM.WAV" : "XNORM.AIF"), "%s: job, pad and name", w);
        CHECK(!isopen && wopen < 0 && !blocks, "%s: files closed, memory back before the import", w);
        CHECK(is("B 5") && addon_main(H_CLOSE, 1, 0) > 0 && ev(BTN_CANCEL, 1) == 1 && view == IMPORTING && t_pad(6) > 0, "%s: busy while it imports", w);
        t = tmp[wav].d;                              /* the file: read as any program would */
        if (wav) { CHECK(!memcmp(t, "RIFF", 4) && rdn(t + 4, 4, 0) == tmp[1].len - 8 && !memcmp(t + 8, "WAVEfmt ", 8) && rdn(t + 16, 4, 0) == 16 && rdn(t + 20, 2, 0) == 1 && rdn(t + 22, 2, 0) == ch && rdn(t + 24, 4, 0) == 44100 && rdn(t + 28, 4, 0) == 44100 * fb && rdn(t + 32, 2, 0) == fb && rdn(t + 34, 2, 0) == 16 && !memcmp(t + 36, "data", 4) && rdn(t + 40, 4, 0) == data, "WAV header"); off = 44; }
        else { static const unsigned char r[10] = {0x40, 0x0E, 0xAC, 0x44}; CHECK(!memcmp(t, "FORM", 4) && rdn(t + 4, 4, 1) == tmp[0].len - 8 && !memcmp(t + 8, "AIFFCOMM", 8) && rdn(t + 16, 4, 1) == 18 && rdn(t + 20, 2, 1) == ch && rdn(t + 22, 4, 1) == frames && rdn(t + 26, 2, 1) == 16 && !memcmp(t + 28, r, 10) && !memcmp(t + 38, "SSND", 4) && rdn(t + 42, 4, 1) == data + 8 && rdn(t + 46, 4, 1) == 0 && rdn(t + 50, 4, 1) == 0, "AIFF header"); off = 54; }
        CHECK(tmp[wav].len == off + data, "%s: length %d", w, tmp[wav].len);
        for (f = 0; f < frames; f++) for (i = 0; i < ch; i++) {
            short v = (short)rdn(t + off + f * fb + 2 * i, 2, !wav); double e = src0(i, f) * 32767.0 / 12000; if (e > 32767) e = 32767; if (e < -32767) e = -32767;
            if (fabs(v - e) > 1.6) wrongs++;
        }
        CHECK(!wrongs, "%s: %d samples aren't the source's times the gain", w, wrongs);
        CHECK(!memcmp(before, file, flen) && !wtouch, "%s: the source is untouched", w); free(before);
        imported(); CHECK(reply(1, 0) < 0 && loop_on && !dots, "%s: done: it closes, loop on, dots off", w);
        CHECK(pset[0][32] == 512 + 200 * fb && pset[0][33] == 512 + 40000 * fb && pset[0][41] == 100 && pset[0][36] == 1 && pset[0][39] == 2 && pset[0][38] == 3 && pset[0][40] == 4 && pset[0][42] == 973 && pset[0][44] == 1205 && pset[0][43] == 2, "%s: the source's settings", w);
        CHECK(curset == 16, "the copy is the current pad");
        for (i = 49; i < 61; i++) CHECK(!led[i], "pad lights off"); CHECK(!led[64] && !led[17], "lights off");
    }
    /* refused, and stepping back */
    empty(16); measure(14, 1, 2, 9000, 0, -1); CHECK(is("G 0") && !led[49] && ev(5, 1) == 1 && view == RESULT && ev(32, 1) == 1 && view == RESULT, "G 0 (31000): no copy"); addon_main(H_CLOSE, 1, 0);
    empty(16); measure(14, 1, 2, 9000, 400, -1);
    press(3); CHECK(view == RESULT, "a pad that has a sample can't be chosen"); press(32); CHECK(view == RESULT, "REC without a pad: nothing");
    shift = 1; press(5); CHECK(view == RESULT, "SHIFT + pad: nothing"); shift = 0;
    prot[1] = 1; t_draw(); CHECK(led[49] == 0, "protected: no pad blinks"); press(5); CHECK(is("PRT") && view == RESULT, "protected bank"); prot[1] = 0;
    prot[2] = 1; press(17); CHECK(bank == 2 && is("PRT"), "a protected bank says so"); prot[2] = 0; press(18); CHECK(bank == 3 && is("G 8") && led[49 + 2] == 2, "another bank (%.3s)", shown);
    press(12); CHECK(is("D12"), "D12 (%.3s)", shown); press(18); CHECK(bank == 8 && view == RESULT && led[60] == 2, "a bank button: the choice is gone"); press(1); CHECK(is("I 1"), "I 1");
    ptn = 1; press(32); CHECK(is("PTN") && view == CHOSEN && !stops && !writes, "a pattern plays: Ptn, nothing happens"); clk += 1501 * 24; CHECK(is("I 1"), "the text goes after 1.5 s"); ptn = 0;
    CHECK(ev(BTN_CANCEL, 1) == 1 && view == RESULT && is("G 8"), "CANCEL: back to the result"); CHECK(ev(BTN_CANCEL, 1) < 0, "CANCEL: closed");
    /* the pad or its bank changes while the copy is written; the source changes */
    for (k = 0; k < 2; k++) { empty(16); measure(14, 1, 2, 90000, 400, -1); press(5); press(32); t_tick(); t_tick(); if (k) prot[1] = 1; else ((int *)(info + 16 * 32))[1] = 9000; until(CHOSEN); CHECK(asked_cmd == -1 && is(k ? "PRT" : "ERR") && loop_on, "%s before the import: refused", k ? "protected" : "no longer free"); addon_main(H_CLOSE, 1, 0); }
    empty(16); measure(14, 1, 2, 9000, 400, -1); press(5); ((int *)(info + 14 * 32))[2] += 4; press(32); until(CHOSEN); CHECK(is("ERR") && !writes, "the source isn't what was measured"); addon_main(H_CLOSE, 1, 0);
    /* a failure at every write, a card that fills up, pulled, no memory: our file is gone, the message right, and it can be tried again */
    for (k = 0; k < 2; k++) for (i = 1; i < 24; i++) {      /* the header and 22 pieces */
        empty(16); measure(14, k, 2, 90000, 400, -1); press(5); failat = i; press(32); until(CHOSEN);
        CHECK(view == CHOSEN && is("FUL") && asked_cmd == -1 && !tmp[k].there && !isopen && wopen < 0 && !blocks, "write %d fails: FUL, nothing left (%.3s)", i, shown); if (writes < i) { bad++; printf("write %d never came\n", i); }
        CHECK(led[17] == 1 && led[64] == 2 && t_pad(6) == 0, "  and it can be tried again");
        failat = 0; if (i % 6 == 1) { press(32); CHECK(until(IMPORTING), "  the second try works"); imported(); reply(1, 0); } else addon_main(H_CLOSE, 1, 0);
    }
    for (i = 0; i < 400000; i += 33333) { empty(16); measure(14, 1, 2, 90000, 400, -1); press(5); room = i; press(32); if (i > 360044) CHECK(until(IMPORTING), "just enough room"); else { until(CHOSEN); CHECK(is("FUL") && !tmp[1].there, "a card with %d bytes left", i); } if (view == IMPORTING) { imported(); reply(1, 0); } else addon_main(H_CLOSE, 1, 0); }
    empty(16); measure(14, 1, 2, 9000, 400, -1); press(5); nocreate = 1; press(32); until(CHOSEN); CHECK(is("FUL"), "the file can't be made"); addon_main(H_CLOSE, 1, 0);
    empty(16); measure(14, 1, 2, 9000, 400, -1); press(5); nomem = 1; press(32); until(CHOSEN); CHECK(is("ERR"), "no memory"); addon_main(H_CLOSE, 1, 0);
    empty(16); measure(14, 1, 2, 9000, 400, -1); nodir = 1; mkdirs = 0; press(5); press(32); CHECK(until(IMPORTING) && mkdirs == 1, "no import folder: made"); imported(); reply(1, 0);
    for (i = 0; i < 6; i++) { empty(16); measure(14, 1, 2, 90000, 400, -1); press(5); press(32); for (k = 0; k < i; k++) t_tick(); if (view == WRITING) { cardin = 0; until(CHOSEN); CHECK(is("EJC") && !isopen && wopen < 0 && !blocks, "the card pulled after %d ticks (%.3s)", i, shown); addon_main(H_CLOSE, 1, 0); t_tick(); tmp[1].there = 0; /* (gone with the card) */ } }
    /* CANCEL, SHIFT + RESAMPLE, the page gone, at every stage of the writing */
    for (k = 0; k < 3; k++) for (i = 0; i < 7; i++) { int n; empty(16); measure(14, 1, 2, 90000, 400, -1); press(5); press(32); for (n = 0; n < i; n++) t_tick();
        if (k == 0) { CHECK(ev(BTN_CANCEL, 1) == 1 && is("B 5") && t_pad(6) == 0, "CANCEL while it writes: back to the pad"); t_tick(); CHECK(is("B 5") && !tmp[1].there && !blocks, "  our file is gone"); CHECK(ev(BTN_CANCEL, 1) == 1 && is("G 8") && led[17] == 1, "  back to the result at once (%.3s)", shown); }
        CHECK(addon_main(H_CLOSE, k != 2, 0) < 0, "closed"); t_tick(); CHECK(!tmp[1].there && !isopen && wopen < 0 && !blocks && asked_cmd == -1, "way out %d after %d ticks", k, i); }
    /* the import fails, never answers, or the page goes */
    { static const int why[] = {4, 19, 20, 1, 28}; static const char *const t[] = {"UNS", "EJC", "PRT", "FUL", "FUL"};
      for (i = 0; i < 5; i++) { empty(16); measure(14, 1, 2, 9000, 400, -1); press(5); press(32); until(IMPORTING); CHECK(reply(i & 1 ? 2 : 4, why[i]) > 0 && is(t[i]) && loop_on && !dots && !psets && curset == -1, "import failed, %d: %s", why[i], t[i]); t_tick(); CHECK(!tmp[1].there && view == CHOSEN, "  our file is gone"); addon_main(H_CLOSE, 1, 0); } }
    empty(16); measure(14, 1, 2, 9000, 400, -1); press(5); CHECK(reply(1, 0) == 0, "a message that isn't our job's: Roland's"); press(32); until(IMPORTING);
    k = asked_cmd; asked_cmd = 35; CHECK(reply(1, 0) == 0 && view == IMPORTING, "another job's reply"); asked_cmd = k; CHECK(reply(0, 0) == 0 && view == IMPORTING, "not a reply");
    clk += 29000 * 24; t_draw(); CHECK(view == IMPORTING, "29 s: it waits"); clk += 3000 * 24; t_draw(); CHECK(view == CHOSEN && is("ERR") && loop_on && !dots, "no reply: Err, the loop on again"); addon_main(H_CLOSE, 1, 0); t_tick(); CHECK(tmp[1].there, "  the file Roland may still read stays"); tmp[1].there = 0;
    empty(16); measure(14, 1, 2, 9000, 400, -1); press(5); press(32); until(IMPORTING); CHECK(addon_main(H_CLOSE, 0, 0) < 0 && loop_on && !dots, "the page goes while it imports: loop on"); t_tick(); CHECK(tmp[1].there, "  the file Roland may still read stays"); tmp[1].there = 0;
    /* a file a power cut left is deleted when it opens; nothing else is */
    fresh(); tmp[0].there = tmp[1].there = 1; sample(14, 1, 2, 9000, 400, -1); t_run(); CHECK(!tmp[0].there && !tmp[1].there && deletes == 2, "leftovers go when it opens"); addon_main(H_CLOSE, 1, 0);
    fresh(); CHECK(!wtouch, "nothing else was created or written");
}

int main(void) {
    char t[8], w[80]; int wav, ch, i, k;
    static const int peaks[] = {50, 1000, 2000, 8191, 16384, 23170, 29000, 32767}, bytes = 16384;
    cardin = 1; ms_read = 4;
    CHECK(addon_main(H_INIT, 0, 0) == 0 && t_tick() == 0, "before it is opened: nothing");
    for (wav = 0; wav < 2; wav++) for (ch = 1; ch < 3; ch++) for (i = 0; i < 8; i++) {
        fresh(); wave = two; A = peaks[i]; B = 40; sample(3, wav, ch, 30011, 0, -1); t_run(); t_gain(A, t);
        sprintf(w, "%s, %d channels, peak %d", wav ? "WAV" : "AIFF", ch, A); done(t, w);
        CHECK(!strcmp(path, "PAD3"), "the last pad's file");
    }
    fresh(); A = 40; B = 8000; sample(0, 1, 2, 5000, 0, -1); t_run(); t_gain(8000, t); done(t, "the right side is the louder one");
    fresh(); A = -32768; B = 0; wave = one; at = 77; L1 = 0; sample(0, 1, 1, 999, 0, -1); t_run(); done("G 0", "-32768");

    /* the points: a loud value just outside them doesn't count, just inside it does; also around the pieces' borders */
    for (ch = 1; ch < 3; ch++) for (wav = 0; wav < 2; wav++) {
        int fb = 2 * ch, s = 1001 * fb, e = s + 3 * bytes + 6 * fb, in[] = {s / fb, e / fb - 1, (s + bytes) / fb - 1, (s + bytes) / fb, (s + 3 * bytes) / fb};
        A = 16384; wave = one;
        for (L1 = 0; L1 < ch; L1++) {
            for (k = 0; k < 5; k++) { fresh(); at = in[k]; sample(5, wav, ch, 60000, s, e); t_run(); sprintf(w, "ch %d wav %d: loud at frame %d, inside", ch, wav, at); done("G 6", w); }
            for (k = 0; k < 2; k++) { fresh(); at = k ? e / fb : s / fb - 1; sample(5, wav, ch, 60000, s, e); t_run(); t_gain(50, t); sprintf(w, "ch %d wav %d: loud at frame %d, outside", ch, wav, at); done(t, w); }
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
        t_tick(); t_draw(); if (led[17] != 2) break;
        CHECK(clk - c <= 44 * 24, "a tick reads for 40 ms and the piece under way at most (%u ms)", (clk - c) / 24);
        CHECK(reads - r0 <= 10, "%d pieces in a tick", reads - r0);
        v = atoi(shown); CHECK(v >= k && v <= 99 && shown[2] >= '0', "progress %.3s after %d", shown, k); k = v;
        CHECK(t_pad(6) > 0 && t_pad(3) > 0 && t_pad(2) > 0, "pads are silent while it measures");
        CHECK(led[64] == 0 && ev(32, 1) == 1, "REC does nothing");
    }
    CHECK(i > 5 && i < 20 && k > 80, "%d ticks, last progress %d", i, k);
    CHECK(t_pad(6) == 0 && t_pad(3) == 0 && t_pad(2) == 0, "pads play again at the result");
    CHECK(ev(BTN_CANCEL, 0) == 1 && ev(5, 1) == 1, "a release of CANCEL and other buttons: open still"); done("G 6", "a long sample");

    fresh(); sample(4, 1, 2, 400000, 1200000, -1); addon_main(H_OPEN, (long)&pg, 0); t_tick(); t_tick(); t_draw();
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
    CHECK(!writes && !stops && psets == 0, "measuring writes nothing");
    copy_tests();
    CHECK(addon_main(99, 0, 0) == 0, "hooks it doesn't know: 0");
    free(file); free(tmp[0].d); free(tmp[1].d); printf("%d checks, %d failures\n", checks, bad);
    return bad != 0;
}
