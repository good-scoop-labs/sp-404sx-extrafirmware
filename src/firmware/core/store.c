/* SP-404SX/A EXTRAfirmware: settings on the card (one translation unit: included by extra.c) */
/* ------------------------------------------------------------------ persistence */
static const char vari_path[] __attribute__((section(".rodata.wsp"))) = "/ROLAND/SP-404SX/SMPL/VARISPD.BIN";

/* 1-byte fingerprint of the sample on a pad: data end (= length), channels, format. 0 = empty pad. Read from
   Roland's table itself: a chopped bank's pads keep their own samples there (chop.c). */
#pragma GCC push_options                            /* without the size flags: smaller here */
#pragma GCC optimize ("optimize-sibling-calls", "move-loop-invariants", "tree-ch", "code-hoisting", "if-conversion")
NOINLINE                                         /* the dead filename helper now holds reval_stub (stubs.S) */
static unsigned char pad_fp(int pad) {
    const unsigned char *r = PADINFO + pad * 32;
    u32 end = *(const u32 *)(r + 4);
    if (end <= 512) return 0;
    u32 h = end ^ (end >> 8) ^ (end >> 16) ^ (end >> 24) ^ ((u32)r[21] << 3) ^ ((u32)r[22] << 5);
    h &= 0xFF;
    return h ? (unsigned char)h : 1;
}
#pragma GCC pop_options

/* Bring the table in line with PAD_INFO: a pad whose sample fingerprint changed takes the speed of the
   pad that held that sample before (copy, exchange), otherwise resets to normal. Returns 1 if anything changed. */
__attribute__((noinline)) static int resync(void) {
    s8 np[120];
    struct vtab *t = &vari_tab;
    int p, q, changed = 0;
    for (p = 0; p < 120; p++) {
        unsigned char f = pad_fp(p);
        np[p] = -128;
        if (f == t->e[p].fp) continue;
        np[p] = 0;
        if (f) for (q = 0; q < 120; q++)
            if (q != p && t->e[q].fp == f) { np[p] = t->e[q].pos; break; }
    }
    for (p = 0; p < 120; p++)
        if (np[p] != -128) { t->e[p].pos = np[p]; t->e[p].fp = pad_fp(p); changed = 1; }
    return changed;
}

/* Write our file (same lock as Roland's PAD_INFO save). */
__attribute__((noinline)) static void vari_save(void) {
    R_LOCK(14);
    int fd = R_CREATE(vari_path);
    if (fd >= 0) { DIAG_WR(R_WRITE(fd, &vari_tab, sizeof vari_tab), (int)sizeof vari_tab); R_CLOSE(fd); }
    DIAG_SET_IF(fd < 0, DC_SAVE_FAIL);
    R_UNLOCK(14);
}

/* Every 100 ms from Roland's background loop, after its PAD_INFO auto-save. Our file is written once
   nothing has changed for a second (same timing as Roland's own auto-save). */
int vari_tick(int ret, int ms) {
    struct vtab *t = &vari_tab;
    if (vari_need_load) {                       /* PAD_INFO was (re)loaded: read our file, never write here */
        int n = 0, fd;
        vari_need_load = 0;
        DIAG_SET(DC_LOAD);
        R_LOCK(14);
        fd = R_OPEN(vari_path, 1);
        if (fd >= 0) { n = R_READ(fd, t, sizeof *t); R_CLOSE(fd); }
        R_UNLOCK(14);
        if (n != (int)sizeof *t || t->magic != 0x56535031) {              /* missing/invalid: start fresh */
            DIAG_SET(DC_BAD_VARI);
            u32 *w = (u32 *)t;
            for (unsigned i = 0; i < sizeof *t / 4; i++) w[i] = 0;
            t->magic = 0x56535031;                                       /* "VSP1" */
        }
        resync();
        vari_dirty_ms = 0;
        return ret;
    }
    if (resync()) vari_dirty_ms = 1;
    if (vari_dirty_ms > 0) {
        vari_dirty_ms += ms;
        if (vari_dirty_ms > 1000 && R_CARDOK()) {
            vari_save();
            vari_dirty_ms = 0;
        }
    }
    return ret;
}

/* Roland's pad copy (exch = 0) and exchange (1) workers (xcopy_stub / xexch_stub), run by its file task with the
   pads in params 60 (source) and 61 (destination); 0 = done. Speed, mute group and pan move with the sample
   explicitly: the fingerprints can't tell identical samples apart (a copy exchanged with its source, a copy over
   another copy). They are read before the job, as a tick may run on the half-done PAD_INFO meanwhile. */
NOINLINE static void vari_xset(int pad, int pos) {
    vari_tab.e[pad].pos = (s8)pos;
    vari_tab.e[pad].fp = pad_fp(pad);
    vari_dirty_ms = 1;
}
NOINLINE int vari_xop(int (*fn)(void), int exch) {
    int p[2], i, r;
    s8 s[2], grp[2], pan[2];
    for (i = 0; i < 2; i++) {
        p[i] = R_GET(60 + i, -1);
        if ((unsigned)p[i] >= 120) return fn();
        s[i] = vari_tab.e[p[i]].pos;
        grp[i] = (s8)mute_st.g[p[i]];
        pan[i] = pan_tab.v[p[i]];
    }
    r = fn();
    if (!(r & 0xFF)) {
        for (i = !exch; i < 2; i++) {
            vari_xset(p[i], s[i ^ 1]);
            mute_st.g[p[i]] = (unsigned char)grp[i ^ 1];
            pan_tab.v[p[i]] = pan[i ^ 1];
        }
        mute_st.dirty = 1;
        pan_tab.dirty = 1;
    }
    return r;
}
#define mute_xop vari_xop                           /* its name in the mute group builds */

/* ------------------------------------------------------------------ chromatic mode: saving */
static const char chr_path[] SECT(".rodata.chr") = "/ROLAND/SP-404SX/SMPL/CHROMA.BIN";

/* Turn off every bank whose entry doesn't fit (source not in its bank, bad channel / octave) or whose source
   sample changed (deleted, replaced, recorded over). Returns 1 if any was. */
NOINLINE static int chr_check(void) {
    int b, any = 0;
    for (b = 0; b < 10; b++) {
        struct cbank *c = &chr_tab.b[b];
        if (c->src && (c->src > 120 || chr_bankof(c->src - 1) != b || c->ch > 15 || (c->mode & 7) > 4 || c->mode > 15 ||
                       pad_fp(c->src - 1) != c->fp)) { c->src = 0; any = 1; }
    }
    return any;
}
/* Read (write = 0) or write one of our files under lock 14, like Roland's PAD_INFO: n bytes from / to a, then (if all
   of those moved) m bytes from / to b. Returns the bytes moved, -1 if the file can't be opened or created. */
static int file_io(const char *path, int write, void *a, int n, void *b, int m);
/* Read CHROMA.BIN after PAD_INFO was (re)loaded; a missing or invalid file starts with every bank off. */
NOINLINE static void chr_load(void) {
    struct ctab *t = &chr_tab;
    int n = file_io(chr_path, 0, t, sizeof *t, 0, 0), b;
    if (n != (int)sizeof *t || t->magic != CHR_MAGIC) {
        DIAG_SET(DC_BAD_CHROMA);
        u32 *w = (u32 *)t;
        for (b = 0; b < (int)(sizeof *t / 4); b++) w[b] = 0;
        t->magic = CHR_MAGIC;
    }
    chr_check();
    for (b = 0; b < 10; b++) chr_st.cur[b] = 0;
    chr_st.dirty = 0;
}
NOINLINE static void chr_save(void) {
    file_io(chr_path, 1, &chr_tab, sizeof chr_tab, 0, 0);
}
/* Every 100 ms (tick_stub): Roland's auto-save and VARISPD.BIN first, then CHROMA.BIN the same way: loaded with it,
   a bank whose source sample changed (deleted, replaced, recorded over) turns off, written 1 s after a change. */
static int due(volatile int *d, int ms);
NOINLINE int chr_tick(int ret, int ms) {
    int load = vari_need_load;
    ret = vari_tick(ret, ms);
    if (load) { chr_load(); return ret; }
    if (chr_check()) chr_st.dirty = 1;
    if (due(&chr_st.dirty, ms)) chr_save();
    return ret;
}

/* ------------------------------------------------------------------ mute groups and pan: saving */
/* MUTEGRP.BIN / PAN.BIN: a magic, per pad its value (mute group 0..10 / pan -50..+50), then per pad the fingerprint of
   the sample the value was set with (244 B). Read after PAD_INFO was (re)loaded, written 1 s after a change, like
   VARISPD.BIN and CHROMA.BIN. A pad whose sample changes (deleted, recorded over, imported) goes back to 0 (no group,
   centre); copy and exchange take the value along. Both tables start with the magic and the 120 values. */
#define TAB_HEAD   124             /* magic + values */
#define MUTE_MAGIC 0x4D555431u     /* "MUT1" */
#define PAN_MAGIC  0x50414E31u     /* "PAN1" */
static const char mute_path[] __attribute__((section(".rodata.mute"))) = "/ROLAND/SP-404SX/SMPL/MUTEGRP.BIN";
static const char pan_path[] __attribute__((section(".rodata.mute"))) = "/ROLAND/SP-404SX/SMPL/PAN.BIN";
NOINLINE static int file_io(const char *path, int write, void *a, int n, void *b, int m) {
    int fd, k = -1;
    R_LOCK(14);
    fd = write ? R_CREATE(path) : R_OPEN(path, 1);
    if (fd >= 0) {
        k = write ? R_WRITE(fd, a, n) : R_READ(fd, a, n);
        if (m && (write || k == n)) k += write ? R_WRITE(fd, b, m) : R_READ(fd, b, m);
        R_CLOSE(fd);
    }
    R_UNLOCK(14);
    DIAG_SAVE(write, k == n + m);
    return k;
}
/* The settings table: one row per file. tab: the table in RAM, starting with its magic; size: the bytes of it the file
   starts with; dirty: its unsaved-change timer. stride: its per-pad values lie at tab + 4 + pad * stride. lo..hi: the
   file ends with the pads' fingerprints (taken at the save); a value outside lo..hi, or whose pad holds another sample
   than the one it was set with, loads as 0, as does every value of a missing or invalid file. */
struct srow { const char *path; u32 *tab; volatile int *dirty; u32 magic; unsigned short size; unsigned char stride; s8 lo, hi; };
#define ST_ROWS 2
static const struct srow st_rows[ST_ROWS] SECT(".rodata.st") = {
    { mute_path, (u32 *)&mute_st, &mute_st.dirty, MUTE_MAGIC, TAB_HEAD, 1, 0, 10 },
    { pan_path, (u32 *)&pan_tab, &pan_tab.dirty, PAN_MAGIC, TAB_HEAD, 1, -50, 50 } };
#define ST_VAL(r, pad) ((s8 *)(r)->tab + 4 + (pad) * (r)->stride)
/* One row's file: read (write = 0) and checked as its row says, or written. Either way its table is then unchanged. */
NOINLINE static void st_file(const struct srow *r, int write) {
    unsigned char fp[120];
    int p, n, bad;
    if (write) for (p = 0; p < 120; p++) fp[p] = pad_fp(p);
    n = file_io(r->path, write, r->tab, r->size, fp, 120);
    if (!write) {
        bad = n != r->size + 120 || r->tab[0] != r->magic;
        for (p = 0; p < 120; p++) {
            s8 *v = ST_VAL(r, p);
            if (bad || *v < r->lo || *v > r->hi || !fp[p] || fp[p] != pad_fp(p)) *v = 0;
        }
        r->tab[0] = r->magic;
        *r->dirty = 0;
    }
}
/* An unsaved change (*d > 0): count the ms since it; 1 = write the file now (1 s after the last change, with the card
   ready). The timer restarts before the write, so a change made while it runs is written next time. */
NOINLINE static int due(volatile int *d, int ms) {
    if (*d <= 0) return 0;
    *d += ms;
    if (*d <= 1000 || !R_CARDOK()) return 0;
    *d = 0;
    return 1;
}
/* Every 100 ms (tick_stub, through chop_tick), around chromatic mode's and varispeed's: both tables. Nothing at all
   until the first page is shown (the card updater has had its chance, DEV_NOTES "Power-on order"); the first tick past
   that clears the RAM (until then chr_play starts no voice), then every file is loaded (vari_need_load starts at 1). */
NOINLINE int mute_tick(int ret, int ms) {
    const struct srow *r;
    int load = vari_need_load, p;
    if (!load)                                      /* a pad whose sample changed since varispeed last looked (its */
        for (p = 0; p < 120; p++)                   /* fingerprint, which varispeed's resync then updates): 0 */
            if ((mute_st.g[p] || pan_tab.v[p]) && pad_fp(p) != vari_tab.e[p].fp) {
                if (mute_st.g[p]) { mute_st.g[p] = 0; mute_st.dirty = 1; }
                if (pan_tab.v[p]) { pan_tab.v[p] = 0; pan_tab.dirty = 1; }
            }
    ret = chr_tick(ret, ms);
    for (r = st_rows; r < st_rows + ST_ROWS; r++)
        if (load) st_file(r, 0);
        else if (due(r->dirty, ms)) st_file(r, 1);
    return ret;
}
