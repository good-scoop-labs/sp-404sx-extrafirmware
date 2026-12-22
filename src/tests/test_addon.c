/* Host test: the add-on host (core/addon.c, docs/ADDONS.md). The card's /EXTRA folder, Roland's heap and the caches are
   mocks. An add-on's image can't run on the PC: its first word says which mock add-on its entry is (ad_fn).
   With a file name as argument it only loads that file, as sdk/addon_pack.py wrote it (test_addon_py.py). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static int g(int id, int pad) { return 0; }
static int dv(int a, int b) { return a / b; }
static int pt(void) { return 12000; }
static void sn(int n) {}
static void ss(const char *s, int f) {}
#define R_GET g
#define R_DIV dv
#define R_SHOWN sn
#define R_SHOWS ss
static short knobs[3];
#define KNOBPOS knobs
#define R_TEMPO pt
#define DEV
#define SECT(x)
#define CAVE
#define PERSIST
#define section(x) unused
static unsigned char padinfo[120 * 32];
#define PADINFO ((const unsigned char *)padinfo)

/* ---- the card: /EXTRA's entries, in order. An open file is 10 + its number, the folder 99. */
#define FILES 40
static struct { const char *name; unsigned attr; unsigned char *data; int len; } card[FILES];
static int cards, no_folder, pos, dirpos, opens, open_now, locked, badcard, writes;
static char lastpath[64];
static void lk(int n) { if (n != 14 || locked) badcard++; locked = 1; }
static void ulk(int n) { if (n != 14 || !locked) badcard++; locked = 0; }
static int op(const char *p, int mode) {
    int i;
    if (!locked || mode != 1) badcard++;
    opens++;
    snprintf(lastpath, sizeof lastpath, "%s", p);
    if (!strcmp(p, "/EXTRA")) { if (no_folder) return -1; dirpos = 0; open_now++; return 99; }
    if (open_now) badcard++;                                 /* never a file while the folder (or another) is open */
    if (strncmp(p, "/EXTRA/", 7)) return -1;
    for (i = 0; i < cards; i++) if (!strcmp(card[i].name, p + 7) && !(card[i].attr & 0x10)) { pos = 0; open_now++; return 10 + i; }
    return -1;
}
static int rd(int f, void *b, int n) {
    int k;
    if (!locked) badcard++;
    if (f == 99) {
        if (n != 520) abort();
        if (dirpos >= cards) return -1;
        memset(b, 0xEE, 520);
        *(unsigned *)b = card[dirpos].attr;
        strcpy((char *)b + 8, card[dirpos++].name);
        return 0;
    }
    k = card[f - 10].len - pos; if (k > n) k = n; if (k < 0) k = 0;
    memcpy(b, card[f - 10].data + pos, k); pos += k;
    return k;
}
static int wr(int f, const void *b, int n) { writes++; return n; }
static int cr(const char *p) { writes++; return -1; }
static void cl(int f) { if (f < 10) badcard++; open_now--; }
static int cardok(void) { return 1; }
#define R_LOCK lk
#define R_UNLOCK ulk
#define R_CREATE cr
#define R_OPEN op
#define R_READ rd
#define R_WRITE wr
#define R_CLOSE cl
#define R_CARDOK cardok

/* ---- Roland's heap: garbage in every block; the caches: the last range purged from each */
static int mallocs, frees, fail_above = 1 << 30, key_sub, fill = 0xA5;
static unsigned opurge[2], ipurge[2]; static int purge_order;
static void *mal(unsigned n) {
    void *p;
    if ((int)n > fail_above) return 0;
    p = malloc(n); memset(p, fill, n); mallocs++; return p;
}
static void fre(void *p) { if (p) frees++; free(p); }
static void opu(unsigned a, unsigned n) { opurge[0] = a; opurge[1] = n; purge_order = 1; }
static void ipu(unsigned a, unsigned n) { ipurge[0] = a; ipurge[1] = n; purge_order = purge_order == 1 ? 2 : -1; }
static int keynow(int id) { return id == 0 && key_sub; }
#define R_MALLOC mal
#define R_FREE   fre
#define R_OPURGE opu
#define R_IPURGE ipu
#define R_KEYNOW keynow
#define R_MEMCPY memcpy
#include "mock_chr.h"
static int mock_ui = 1;
#undef CURPAGE
#define CURPAGE (mock_ui ? (const void *)mock_page : (const void *)0)

/* ---- the mock add-ons: what each was called with, what it answers */
#define MODS 8
static struct mod { int calls[8], ret[8]; long a[8], b[8]; int lockbad; unsigned *img; } mod[MODS];
static int order[64], orders;                                 /* hook << 8 | add-on, every call */
static int last_mod, api_bad;
static void (*during)(int m, int hook);                       /* what another task does meanwhile */
static int mod_call(int m, int hook, long a, long b) {
    struct mod *o = &mod[m];
    if (locked != (hook == 0)) o->lockbad++;                 /* only H_INIT is called with the card locked */
    if (hook == 0 && (((unsigned char *)a)[0] != 0 || ((unsigned char *)a)[1] != 1 || ((unsigned short *)a)[1] < 241)) api_bad++;
    o->calls[hook]++; o->a[hook] = a; o->b[hook] = b;
    if (orders < 64) order[orders++] = hook << 8 | m;
    if (during) during(m, hook);
    return o->ret[hook];
}
#define M(n) static int m##n(int h, long a, long b) { return mod_call(n, h, a, b); }
M(0) M(1) M(2) M(3) M(4) M(5) M(6) M(7)
static int (*const mods[MODS])(int, long, long) = { m0, m1, m2, m3, m4, m5, m6, m7 };
static unsigned entry_off;
static int (*ad_fn(void *p, unsigned off))(int, long, long) {
    entry_off = off; last_mod = *(unsigned *)p & 7; mod[last_mod].img = p; return mods[last_mod];
}
#define AD_ENTRY(p, off) ad_fn(p, off)
#define ADDON 1
#include "extra.c"
#include "ratio.c"
static unsigned mock_ratio_now(int pad) { return chr_ratio(pad, pad_ratio(pad)); }

static int fails = 0;
#define CHECK(c, what) do { int ok_ = (c); printf("%s: %s\n", ok_ ? "ok  " : "FAIL", what); if (!ok_) fails++; } while (0)

/* ---- files. An add-on of `image` bytes: word 0 its number, word k 0x1000 + k; words 2 and 5 relocated */
#define IMG 64
static unsigned hooks_all = 0xFF;
static struct xad_hdr hdr(int m, int button) {
    struct xad_hdr h = { XAD_MAGIC, sizeof h + IMG + 4, 0, 0, 1, 2, IMG, IMG + 40, 16, hooks_all, "TEST", 1, button, 0 };
    return h;
}
static unsigned char *file(struct xad_hdr h, int m, const unsigned short *rel, int len) {   /* its sum made right */
    unsigned char *f = calloc(1, 0x11000); unsigned *w = (unsigned *)f, s = 0; int i;
    memcpy(f, &h, sizeof h);
    w[11] = m;
    for (i = 1; i < IMG / 4; i++) w[11 + i] = 0x1000 + i;
    memcpy(f + sizeof h + IMG, rel, 4);
    for (i = 0; i < len / 4; i++) s += w[i];
    ((struct xad_hdr *)f)->sum = -s;
    return f;
}
static const unsigned short REL[2] = { 2, 5 };
static void add(const char *name, unsigned attr, void *data, int len) {
    card[cards].name = name; card[cards].attr = attr; card[cards].data = data; card[cards++].len = len;
}
static void addm(const char *name, int m, int button) { struct xad_hdr h = hdr(m, button); add(name, 0, file(h, m, REL, h.size), h.size); }
static void reset(void) {                                     /* a power-on: image data 0, heap RAM garbage */
    int m;
    while (cards) free(card[--cards].data);
    for (m = 0; m < MODS; m++) if (mod[m].img) { free(mod[m].img); }
    memset(mod, 0, sizeof mod);
    for (m = 0; m < MODS; m++) { mod[m].ret[H_OPEN] = 1; mod[m].ret[H_EVENT] = 1; mod[m].ret[H_REFRESH] = 7; mod[m].ret[H_CLOSE] = -1; }
    memset(&ad_st, 0, sizeof ad_st); memset(ad_m, 0xA5, sizeof ad_m);
    no_folder = opens = open_now = locked = badcard = writes = mallocs = frees = key_sub = orders = 0;
    fail_above = 1 << 30; fill = 0xA5; during = 0; hooks_all = 0xFF; mock_page[0] = VT_PLAY; mock_shift = 0;
    mock_reqs = 0; chr_st.sub = 0; memset(&mute_st, 0, sizeof mute_st); mock_ui = 1; purge_order = 0;
}
static void boot(void) { ad_st.done = 1; ad_tick(100); }      /* (done = 1: chop_tick has read CHOP.BIN) */
static int clean(void) { return !badcard && !open_now && !locked && !writes; }
static int live(void) { return mallocs - frees; }

/* one file on the card: loaded? (0: refused, and every block given back; -1: something is wrong) */
static int one(unsigned char *f, int len) {
    int n, left;
    add("A.BIN", 0, f, len); boot(); n = ad_st.n; left = live();
    return clean() && left == n ? n : -1;
}
static int try_hdr(struct xad_hdr h, const unsigned short *rel) {
    int len = h.size < 0x11000 ? h.size : 0x11000; unsigned char *f;
    reset(); f = file(h, 1, rel, len); return one(f, len);
}
#define REFUSED(change, what) do { struct xad_hdr h = hdr(1, 33); change; CHECK(try_hdr(h, REL) == 0 && !mod[1].calls[0], what); } while (0)
#define LOADED(change, what) do { struct xad_hdr h = hdr(1, 33); change; CHECK(try_hdr(h, REL) == 1 && mod[1].calls[0] == 1, what); } while (0)

/* ---- events */
static int page_ = 0;
static int ev(int type, int id, int val) { struct event e = { type, (unsigned char)id, (signed char)val }; return ad_event(&page_, &e); }
static int shift(int id) { int r; mock_shift = 1; r = ev(0, id, 1); mock_shift = 0; return r; }
static int shift_up(int id) { return shift(id) << 1 | ev(0, id, 0); }
static int msgs_stock; static int msg_orig(void *p, unsigned char *m) { msgs_stock++; return 3; }
static unsigned char msg16[16];
static int stock_ev, stock_ref;
static int ev_orig(void *p, struct event *e) { stock_ev++; return 0; }
static int note_orig(unsigned char *n) { return 0; }
static int ref_orig(void *p) { stock_ref++; return 0; }
static int focus(void) { return ad_st.focus ? (int)(ad_st.focus - ad_m) : -1; }
static void race_clear(int m, int hook) { if (hook == H_EVENT || hook == H_PAD || hook == H_REFRESH) ad_st.focus = 0; }
static void race_next(int m, int hook) { if (m == 0 && hook == H_TICK) ad_st.focus = &ad_m[1]; }

static void race_event(int m, int hook) { if (m == 0 && hook == H_EVENT) ad_st.focus = &ad_m[1]; }

/* a file the pack tool wrote (big-endian), turned into the PC's byte order: does the host take it? */
static int packed(const char *path) {
    static unsigned char d[0x11000]; struct xad_hdr h; unsigned *w, sum = 0, i; unsigned short *r; int n; FILE *f = fopen(path, "rb");
    if (!f) return 2;
    n = (int)fread(d, 1, sizeof d, f); fclose(f);
#define B4(p) ((unsigned)(p)[0] << 24 | (p)[1] << 16 | (p)[2] << 8 | (p)[3])
    for (i = 0; i < n / 4; i++) sum += B4(d + 4 * i);
    if (sum || n % 4) { puts("the sum is wrong"); return 1; }
    memset(&h, 0, sizeof h);
    h.magic = B4(d); h.size = B4(d + 4); h.major = d[12]; h.minor = d[13]; h.nrel = d[14] << 8 | d[15];
    h.image = B4(d + 16); h.mem = B4(d + 20); h.entry = B4(d + 24); h.hooks = B4(d + 28); memcpy(h.name, d + 32, 8);
    h.version = d[40] << 8 | d[41]; h.button = d[42]; h.reserved = d[43];
    if (h.size != n) { puts("the size is wrong"); return 1; }
    reset();
    unsigned char *o = calloc(1, n);
    w = (unsigned *)o; r = (unsigned short *)(o + sizeof h + h.image);
    for (i = sizeof h / 4; i < (sizeof h + h.image) / 4; i++) w[i] = B4(d + 4 * i);
    for (i = 0; i < h.nrel; i++) r[i] = d[sizeof h + h.image + 2 * i] << 8 | d[sizeof h + h.image + 2 * i + 1];
    memcpy(o, &h, sizeof h);
    for (sum = i = 0; i < n / 4; i++) sum += w[i];
    ((struct xad_hdr *)o)->sum = -sum;
    if (one(o, n) != 1) { puts("the host refused it"); return 1; }
    printf("loaded: %.8s version %d, button %d, hooks %#x, image %d, memory %d, %d relocations\n", h.name, h.version, h.button,
           h.hooks, h.image, h.mem, h.nrel);
    reset();
    return 0;
}

int main(int argc, char **argv) {
    int i;
    chop_st.init = 1; chr_st.ram = 1;
    if (argc > 1) return packed(argv[1]);
    CHECK(sizeof(struct xad_hdr) == 44, "the header is 44 bytes");

    /* ---- nothing before the first tick past the guard (and the settings) */
    reset(); addm("A.BIN", 0, 33); addm("B.BIN", 1, 0);
    CHECK(!shift(33) && !shift(0) && !ev(0, 34, 1) && ad_focus(H_REFRESH, 0, 0) == AD_NONE, "before the scan: events and refresh are Roland's (the add-on table is garbage)");
    msgs_stock = 0; ad_msg(&page_, msg16, msg_orig); chr_st.sub = 1; mock_shift = 1; ad_req(REQOBJ, 6, 3, 100); mock_shift = 0; chr_st.sub = 0;
    CHECK(msgs_stock == 1 && mock_reqs == 1, "before the scan: messages and pads go to Roland");
    ad_tick(100);
    CHECK(!opens && !mallocs && !ad_st.n && !orders, "before the settings are read the tick touches neither card nor heap");
    ad_st.done = 1; ad_tick(100);
    CHECK(ad_st.n == 2 && clean() && mod[0].calls[H_INIT] == 1 && mod[1].calls[H_INIT] == 1, "the tick after: both add-ons loaded");
    i = opens; ad_tick(100); ad_tick(100);
    CHECK(opens == i && mod[0].calls[H_INIT] == 1, "the folder is read once");
    CHECK(!api_bad && !mod[0].lockbad && !mod[1].lockbad, "H_INIT: card locked, the API record; H_TICK: card free");
    CHECK(mallocs == 3 && live() == 2, "each add-on's block is kept, the scan's given back");

    /* ---- the folder */
    reset(); no_folder = 1; boot();
    CHECK(ad_st.n == 0 && clean() && opens == 1 && !live(), "no folder: nothing");
    reset(); boot();
    CHECK(ad_st.n == 0 && clean() && opens == 1 && !live(), "an empty folder: nothing");
    CHECK(!shift(33) && !shift(0) && !shift(32) && !ev(0, 33, 0), "no add-ons: SHIFT + the launch buttons are Roland's");
    reset(); key_sub = 1; addm("A.BIN", 0, 33); boot(); key_sub = 0; ad_tick(100);
    CHECK(ad_st.n == 0 && !opens && !mallocs, "SUB PAD held at power-on: nothing is read, then or later");
    reset(); addm("SUB", 0, 33); card[0].attr = 0x10; addm("._A.BIN", 1, 33); addm(".HID", 2, 33); addm("A.BIN", 3, 33); card[3].attr = 0x20;
    boot();
    CHECK(ad_st.n == 1 && mod[3].calls[H_INIT] == 1 && !mod[1].calls[0] && !mod[2].calls[0] && clean() && opens == 2, "folders and hidden files aren't opened");
    CHECK(!strcmp(lastpath, "/EXTRA/A.BIN"), "the file's path");
    reset(); addm("ALONGFILENAME.BIN", 1, 33); addm("ABCDEFGH.BIN", 2, 33); boot();
    CHECK(ad_st.n == 1 && mod[2].calls[H_INIT] == 1 && opens == 2 && clean(), "a name longer than 8.3 is passed over, one of 12 characters isn't");
    reset(); for (i = 0; i < 6; i++) { static const char *t[] = { "R1.TXT", "R2.TXT", "R3.TXT", "R4.TXT", "R5.TXT", "R6.TXT" }; add(t[i], 0, calloc(1, 300), 300); }
    add("NIL", 0, calloc(1, 4), 0); addm("Z.BIN", 1, 33); boot();
    CHECK(ad_st.n == 1 && mod[1].calls[H_INIT] == 1 && clean(), "files that aren't add-ons don't take an add-on's place");
    reset(); { static char nm[40][8]; for (i = 0; i < 39; i++) { sprintf(nm[i], "N%d", i); add(nm[i], 0, calloc(1, 60), 60); } } boot();
    CHECK(ad_st.n == 0 && clean() && opens == 1 + 32 && !live(), "at most 32 names are kept");
    reset(); addm("A", 0, 33); addm("B", 1, 33); addm("C", 2, 33); addm("D", 3, 33); addm("E", 4, 33); boot();
    CHECK(ad_st.n == 4 && !mod[4].calls[H_INIT] && live() == 4 && clean(), "a fifth add-on isn't loaded");
    reset(); addm("A", 0, 33); fail_above = 0; boot();
    CHECK(ad_st.n == 0 && !locked && clean(), "no memory for the scan: nothing");
    reset(); addm("A", 0, 33); fail_above = 100; boot();
    CHECK(ad_st.n == 0 && clean() && !live(), "(no memory at all)");
    reset(); { struct xad_hdr h = hdr(0, 33); h.mem = 0x8000; add("A", 0, file(h, 0, REL, h.size), h.size); } addm("B", 1, 33); fail_above = 0x4000; boot();
    CHECK(ad_st.n == 1 && !mod[0].calls[0] && mod[1].calls[0] == 1 && clean() && live() == 1, "no memory for one add-on: the next one still loads");

    /* ---- the header */
    LOADED(, "a right file loads");
    REFUSED(h.magic++, "another format's magic");
    REFUSED(h.major = 1, "another API major");
    REFUSED(h.minor = 2, "a later API minor");
    LOADED(h.minor = 0, "an earlier API minor loads");
    REFUSED(h.mem = 0x10004, "more than 64 KB of memory");
    LOADED(h.mem = 0x10000, "exactly 64 KB loads");
    REFUSED(h.mem = 0xFFFFFFFC, "memory: a huge size");
    REFUSED(h.mem = IMG + 42, "memory not a multiple of 4");
    REFUSED(h.size += 2, "size not a multiple of 4");
    REFUSED(h.image = IMG - 2, "image not a multiple of 4");
    REFUSED(h.size = 44, "nothing after the header");
    REFUSED(h.size = 40, "size below the header's");
    REFUSED(h.size = 0, "size 0");
    REFUSED(h.size = 0xFFFFFFFC, "size: a huge value");
    REFUSED(h.mem = IMG, "a file bigger than its memory");
    LOADED(h.mem = IMG + 4, "a file exactly as big as its memory loads");
    REFUSED(h.image = IMG + 8, "image larger than the file");
    REFUSED(h.image = 0xFFFFFFFC, "image: a huge size");
    REFUSED(h.nrel = 3, "a relocation list longer than the file");
    REFUSED(h.nrel = 0xFFFF, "a relocation list of 65535");
    REFUSED(h.entry = IMG, "entry at the image's end");
    REFUSED(h.entry = 0xFFFFFFFE, "entry: a huge offset");
    REFUSED(h.entry = 17, "an odd entry");
    LOADED(h.entry = IMG - 2, "entry in the image's last instruction loads");
    { const unsigned short r[2] = { 2, IMG / 4 }, r2[2] = { 2, 0xFFFF }, r3[2] = { IMG / 4 - 1, 0 };
      CHECK(try_hdr(hdr(1, 33), r) == 0 && !mod[1].calls[0], "a relocation just outside the image");
      CHECK(try_hdr(hdr(1, 33), r2) == 0 && !mod[1].calls[0], "a relocation far outside the image");
      CHECK(try_hdr(hdr(1, 33), r3) == 1, "relocations of the image's first and last word load"); }
    { struct xad_hdr h = hdr(1, 33); const unsigned short r[2] = { 2, 0 }; unsigned char *f;     /* (heap blocks of 0 here) */
      h.nrel = 3; reset(); f = file(h, 1, REL, h.size); fill = 0; CHECK(one(f, h.size) == 0, "a relocation list longer than the file, 0 behind it");
      h.nrel = 2; reset(); f = file(h, 1, r, h.size); fill = 0; CHECK(one(f, h.size - 2) == 0, "a file cut short by 0 bytes");
      reset(); f = file(h, 1, r, h.size); fill = 0; CHECK(one(f, h.size) == 1, "  uncut it loads"); }
    { struct xad_hdr h = hdr(1, 33); unsigned char *f; int bad = 0;
      for (i = 0; i < h.size; i++) { reset(); f = file(h, 1, REL, h.size); f[i] ^= 0x10; bad += one(f, h.size) != 0; }
      CHECK(!bad, "one changed bit in any byte of the file: refused");
      for (bad = i = 0; i < h.size; i++) { reset(); f = file(h, 1, REL, h.size); bad += one(f, i) != 0 || mod[1].calls[0]; }
      CHECK(!bad, "a file cut short anywhere: refused"); }

    /* ---- the loaded image */
    reset(); addm("A", 1, 33); boot();
    { unsigned *p = mod[1].img, base = (unsigned)(unsigned long)p; int bad = 0;
      CHECK(p[2] == 0x1002 + base && p[5] == 0x1005 + base, "the listed words have the block's address added");
      for (i = 1; i < IMG / 4; i++) if (i != 2 && i != 5) bad += p[i] != 0x1000 + i;
      CHECK(!bad, "every other word as in the file");
      for (i = IMG / 4; i < (IMG + 40) / 4; i++) bad += p[i] != 0;
      CHECK(!bad, "the memory after the image is 0 (the relocation list too)");
      CHECK(entry_off == 16, "the entry's offset");
      CHECK(purge_order == 2 && opurge[0] == base && ipurge[0] == base && opurge[1] == IMG + 40 && ipurge[1] == IMG + 40,
            "both caches, over the whole block, operand first"); }
    reset(); addm("A", 0, 33); addm("B", 1, 33); mod[0].ret[H_INIT] = -1; mod[0].img = 0; boot(); mod[0].img = 0;
    CHECK(ad_st.n == 1 && live() == 1 && clean(), "H_INIT < 0: its block is given back, the next one loads");
    ad_tick(100);
    CHECK(!mod[0].calls[H_TICK] && mod[1].calls[H_TICK] == 2, "  and it is never called again");

    /* ---- opening and closing */
    reset(); addm("A", 0, 33); addm("B", 1, 0); addm("C", 2, 32); addm("D", 3, 33); boot();
    CHECK(!ev(0, 33, 1) && !ev(0, 33, 0) && !mod[0].calls[H_OPEN], "the button without SHIFT is Roland's");
    CHECK(!shift(34) && !shift(20) && !shift(36) && !shift(40), "SHIFT + other buttons are Roland's");
    mock_shift = 1; CHECK(!ev(1, 33, 1) && !ev(0, 33, 0), "a knob with that number, a release: Roland's"); mock_shift = 0;
    CHECK(focus() == -1, "  and nothing opened");
    CHECK(shift(33) && focus() == 0 && mod[0].a[H_OPEN] == (long)&page_, "SHIFT + RESAMPLE opens the first add-on that named it");
    CHECK(ev(0, 33, 0) && !mod[0].calls[H_EVENT], "the press's release is taken, and the add-on doesn't get it");
    CHECK(ev(0, 33, 1) && ev(0, 33, 0) && mod[0].calls[H_EVENT] == 2, "open: the button without SHIFT is the add-on's");
    CHECK(ev(1, 0, 64) && mod[0].calls[H_EVENT] == 3 && mod[0].a[H_EVENT] == (long)&page_, "every event of the page goes to it");
    CHECK(ad_focus(H_REFRESH, (long)&page_, 0) == 7, "the refresh is its own, its answer passed on");
    mod[0].ret[H_EVENT] = -1;
    CHECK(ev(0, 34, 1) && focus() == -1, "H_EVENT < 0: done, that event was still its own");
    CHECK(!ev(0, 34, 0) && ad_focus(H_REFRESH, 0, 0) == AD_NONE, "afterwards events and refresh are Roland's");
    mod[0].ret[H_EVENT] = 1;
    shift_up(33); mod[0].ret[H_EVENT] = AD_NONE; CHECK(ev(0, 34, 1) && focus() == -1, "any answer < 0 is a done, the host's own mark for no add-on too"); mod[0].ret[H_EVENT] = 1;
    CHECK(shift_up(0) == 3 && focus() == 1, "SHIFT + SUB PAD opens the one that named it");
    CHECK(shift_up(32) == 3 && focus() == 2 && mod[1].calls[H_CLOSE] == 1 && mod[1].a[H_CLOSE] == 1, "SHIFT + REC: the open one is closed first (a = 1), then its own opens");
    CHECK(shift_up(33) == 3 && focus() == 0, "each by its own button");
    CHECK(shift_up(33) == 3 && focus() == 3 && mod[0].calls[H_CLOSE] == 1, "the same button again: closed, and the next one with that button opens");
    CHECK(shift_up(33) == 3 && focus() == -1 && mod[3].calls[H_CLOSE] == 1, "and again: closed, nothing opens");
    CHECK(!ev(0, 33, 0), "a release without a press the host took is Roland's");
    shift(33); i = mod[0].calls[H_EVENT]; CHECK(ev(0, 33, 1) && mod[0].calls[H_EVENT] == i + 1, "a new press after a lost release isn't swallowed"); ev(0, 33, 0);
    mod[0].ret[H_CLOSE] = 0; i = mod[2].calls[H_OPEN];
    CHECK(shift_up(32) == 3 && focus() == 0 && mod[2].calls[H_OPEN] == i, "a busy add-on stays, the other doesn't open");
    CHECK(shift_up(33) == 3 && focus() == 0, "busy: its own button doesn't close it either");
    mod[0].ret[H_CLOSE] = -1; mod[3].ret[H_OPEN] = 0;
    CHECK(shift_up(33) == 3 && focus() == -1 && mod[3].calls[H_OPEN] == 2, "the next one doesn't want to open: nobody has the focus");
    mod[0].ret[H_OPEN] = 0; mod[3].ret[H_OPEN] = 1;
    CHECK(shift_up(33) == 3 && focus() == 3, "the first doesn't want to open: the next one does");
    reset(); addm("A", 0, 33); boot(); mute_st.open = 1; shift(33);
    CHECK(focus() == 0 && !mute_st.open, "an open mute menu is closed first");
    reset(); addm("A", 0, 34); addm("B", 1, 255); addm("C", 2, 20); boot(); 
    CHECK(ad_st.n == 3 && !shift(34) && !shift(255) && !shift(20) && !shift(33) && !shift(0) && !shift(32), "a button not on the list is ignored; one on it that nobody named is Roland's");
    ad_tick(100); CHECK(mod[0].calls[H_TICK] == 2 && mod[1].calls[H_TICK] == 2, "  their ticks come all the same");

    /* ---- the tick */
    reset(); addm("A", 0, 33); hooks_all = 0xFF & ~(1 << H_TICK | 1 << H_MSG); addm("B", 1, 32); boot(); ad_tick(100);
    CHECK(mod[0].calls[H_TICK] == 2 && mod[0].a[H_TICK] == 100 && !mod[1].calls[H_TICK], "H_TICK without the focus, only for those that asked");
    msgs_stock = 0; ad_msg(&page_, msg16, msg_orig); CHECK(mod[0].calls[H_MSG] == 1 && !mod[1].calls[H_MSG] && msgs_stock == 1, "H_MSG only for those that asked");
    shift_up(33); mod[0].ret[H_TICK] = -1; ad_tick(100); CHECK(focus() == -1 && !mod[0].calls[H_CLOSE], "H_TICK < 0 while focused: done");
    shift_up(32); ad_tick(100); CHECK(focus() == 1, "H_TICK < 0 of another add-on changes nothing"); mod[0].ret[H_TICK] = 0;
    mod[0].ret[H_TICK] = 2; ad_tick(100); CHECK(focus() == 1, "H_TICK = 2 (reserved) does nothing");
    hooks_all = 0xFF; reset(); addm("A", 0, 33); addm("B", 1, 32); mod[0].ret[H_TICK] = 1; boot(); CHECK(mod[1].calls[H_TICK] == 1, "H_TICK > 0: the next add-on gets its tick too"); shift_up(32); mod[0].ret[H_TICK] = 0;
    mod[1].ret[H_CLOSE] = 5; mock_page[0] = VT_EDIT; i = mod[0].calls[H_TICK]; ad_tick(100);
    CHECK(focus() == -1 && mod[1].calls[H_CLOSE] == 1 && mod[1].a[H_CLOSE] == 0, "the page is gone: closed, whatever it answers (a = 0)");
    CHECK(mod[0].calls[H_TICK] == i + 1, "  the ticks go on");
    ad_tick(100); CHECK(mod[1].calls[H_CLOSE] == 1, "  and it is told once");

    /* ---- pads */
    reset(); addm("A", 0, 33); addm("B", 1, 32); boot(); mock_loaded[5] = 1;
    ad_req(REQOBJ, 6, 5, 90); CHECK(!mod[0].calls[H_PAD] && mock_reqs == 1, "no focus: a pad plays, no H_PAD");
    shift_up(33); ad_req(REQOBJ, 3, 5, 90);
    CHECK(mod[0].a[H_PAD] == (3 << 8 | 5) && mod[0].b[H_PAD] == 90 && !mod[1].calls[H_PAD] && mock_reqs == 2, "focused: H_PAD with kind, pad and velocity; 0: it plays");
    mod[0].ret[H_PAD] = 1;
    CHECK(ad_req(REQOBJ, 6, 5, 90) == 0 && ad_req(REQOBJ, 2, 119, 1) == 0 && mock_reqs == 2 && mod[0].a[H_PAD] == (2 << 8 | 119), "H_PAD > 0: nothing plays, whatever the kind");
    mod[0].ret[H_PAD] = -1; ad_req(REQOBJ, 6, 5, 90); CHECK(mock_reqs == 3 && focus() == -1, "H_PAD < 0: done, and the pad plays");
    chr_st.sub = 1; mock_shift = 1; ad_req(REQOBJ, 6, 5, 90); CHECK(mock_reqs == 4, "SHIFT + SUB PAD, no add-on has that button: it plays");
    reset(); addm("A", 0, 33); addm("B", 1, 0); boot(); mock_loaded[5] = 1;
    chr_st.sub = 1; ad_req(REQOBJ, 6, 5, 90); CHECK(mock_reqs == 1, "SUB PAD without SHIFT plays");
    mock_shift = 1; ad_req(REQOBJ, 6, 5, 90); CHECK(mock_reqs == 1, "SHIFT + SUB PAD, an add-on has that button: no note");
    shift_up(0); mod[1].ret[H_PAD] = 0; i = mod[1].calls[H_PAD]; mock_shift = 1; ad_req(REQOBJ, 6, 5, 90);
    CHECK(mock_reqs == 1 && mod[1].calls[H_PAD] == i, "  nor an H_PAD for it");
    mock_page[0] = VT_EDIT; ad_req(REQOBJ, 6, 5, 90); CHECK(mock_reqs == 2, "  on another page it plays");
    mock_page[0] = VT_PLAY; chr_st.sub = 0; ad_req(REQOBJ, 6, 5, 90); CHECK(mock_reqs == 3, "SHIFT + a pad plays"); mock_shift = 0;

    /* ---- messages */
    reset(); addm("A", 0, 33); addm("B", 1, 32); addm("C", 2, 0); boot(); msgs_stock = 0;
    ad_msg(&page_, msg16, msg_orig);
    CHECK(msgs_stock == 1 && mod[0].calls[H_MSG] == 1 && mod[2].calls[H_MSG] == 1 && mod[0].b[H_MSG] == (long)msg16 && mod[0].a[H_MSG] == (long)&page_, "a message nobody takes: offered to all, then Roland's");
    mod[1].ret[H_MSG] = 1; ad_msg(&page_, msg16, msg_orig);
    CHECK(msgs_stock == 1 && mod[1].calls[H_MSG] == 2 && mod[2].calls[H_MSG] == 1, "one takes it: neither the next one nor Roland sees it");

    /* ---- another task changes the focus in the middle of a call */
    reset(); addm("A", 0, 33); addm("B", 1, 32); boot(); during = race_clear;
    shift_up(33); CHECK(ev(0, 5, 1) && focus() == -1, "the tick clears the focus during H_EVENT");
    shift_up(33); CHECK(ad_focus(H_REFRESH, 0, 0) == 7 && focus() == -1, "  during H_REFRESH");
    shift_up(33); mod[0].ret[H_PAD] = 1; CHECK(ad_req(REQOBJ, 6, 5, 9) == 0 && focus() == -1, "  during H_PAD: its answer still counts");
    during = race_next; shift_up(33); mod[0].ret[H_TICK] = -1; ad_tick(100);
    CHECK(focus() == 1, "done, but another add-on was opened meanwhile: that one keeps the focus");

    during = race_event; shift_up(33); mod[0].ret[H_EVENT] = -1; ev(0, 5, 1);
    CHECK(focus() == 1, "  the same during H_EVENT");

    /* ---- through our own page methods and note handlers, as the stubs call them */
    reset(); addm("A", 0, 33); addm("B", 1, 0); boot(); during = 0; mock_loaded[5] = 1;
    { struct event e = { 0, 33, 1 }; stock_ev = stock_ref = 0;
      mute_page_event(&page_, &e, ev_orig); mute_page_refresh(&page_, ref_orig);
      CHECK(stock_ev == 1 && stock_ref == 1, "the page's event and refresh reach Roland while nothing is open");
      mock_shift = 1; mute_page_event(&page_, &e, ev_orig); mock_shift = 0;
      CHECK(focus() == 0 && stock_ev == 1, "SHIFT + RESAMPLE through the page's event opens it");
      CHECK(mute_page_refresh(&page_, ref_orig) == 7 && stock_ref == 1 && mod[0].calls[H_REFRESH] == 1, "the refresh is the add-on's");
      i = mock_reqs; mod[0].ret[H_PAD] = 1; chr_request(REQOBJ, K_PANEL, 5, 100);
      CHECK(mock_reqs == i && mod[0].a[H_PAD] == (K_PANEL << 8 | 5), "a pad through chr_request: taken");
      chr_tab.b[0].src = 6; chr_tab.b[0].ch = 4; chr_tab.b[0].mode = 2;
      { unsigned char n[4] = { 62, K_MIDI, 4, 100 }; int k = mod[0].calls[H_PAD]; chr_note(n, note_orig);
        CHECK(mock_reqs == i && mod[0].calls[H_PAD] == k + 1 && mod[0].a[H_PAD] == (K_MIDI << 8 | 5) && !chr_st.pend, "a MIDI note on a chromatic bank: taken too (its source pad)");
        mod[0].ret[H_PAD] = 0; chr_note(n, note_orig); CHECK(mock_reqs == i + 1, "  not taken: it plays"); }
      memset(&chr_tab.b[0], 0, sizeof chr_tab.b[0]);
      i = mod[0].calls[H_TICK]; chop_st.need = 0; vari_need_load = 0; chop_tick(0, 100);
      CHECK(mod[0].calls[H_TICK] == i + 1, "chop_tick passes the tick on"); }

    for (i = 0; i < MODS; i++) if (mod[i].lockbad) { printf("add-on %d called with the lock wrong\n", i); fails++; }
    reset();
    CHECK(!api_bad, "every H_INIT got the API record");
    printf("%d failures\n", fails);
    return fails != 0;
}
