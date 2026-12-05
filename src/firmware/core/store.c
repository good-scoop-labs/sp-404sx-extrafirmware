/* SP-404SX/A EXTRAfirmware: settings on the card (one translation unit: included by extra.c) */
/* ------------------------------------------------------------------ persistence */
/* rd_stub: the forward feeders' card read (Roland's 0x0C0D2A80(handle, buffer, bytes), f = the feeder). A POL
   source's note: its piece from the bank's cache if it holds it (chop.c, test build E2), else its own seek first. */
int pol_serve(int b, void *f, void *dst, u32 off, int n);
/* fill_stub, after each block Roland's block-fill drain 0x0C094DF4 makes (its loop runs until its queue is empty, and
   the sample task's main loop handles notes and releases only after it): when that was a POL note's block and the
   drain was called from the main loop (its return address, pr = 0x0C095238; not the drains inside a card read), 1 =
   leave the drain now, the rest of the queue for the next pass, event 2048 (blocks to make) raised for the sample task
   again as Roland's own queueing does (0x0C094B3C). The notes then get their turn after every POL block. */
NOINLINE int chr_fillbrk(unsigned pr) {
    int f = chr_pblk;
    chr_pblk = 0;
    if (!f || pr != DRAIN_MAIN) return 0;
    R_EVSET(1, 2048);
    return 1;
}
NOINLINE int chr_rread(int fd, void *dst, int n, void *f) {
    int b = chr_srcbank(OBJ_I(f, O_PAD));
    if (b >= 0 && POL(b) && pol_serve(b, f, dst, OBJ_I(f, O_CARD) + 24576 * OBJ_I(f, O_CREAD), n)) return n;
    chr_rseek(f);
    return R_READ(fd, dst, n);
}
/* Test build E3: the reverse classes' seek 0x0C0D2DD4(handle, offset, 0, 0) and reverse read 0x0C0D2AD8(handle,
   buffer, n), both through rvio_stub on their literals (f = the feeder; a seek comes as n = 0, its offset in dst).
   Roland's reverse read reads [pos + 512 - n, pos + 512) and moves the file's one position back by n, which a POL
   source's notes share. So a POL source's reverse note keeps its own position (chr_vpos, by voice): its seek only sets
   it; its read takes those bytes from the cache, or seeks the handle to its position first and reads. Any other pad:
   Roland's calls. */
u32 chr_vpos[MAXV] SECT(".vbss");
NOINLINE int chr_rvio(int fd, void *dst, int n, void *f) {
    int b = chr_srcbank(OBJ_I(f, O_PAD)), v = OBJ_I(f, O_VOICE);
    u32 q;
    if (b < 0 || !POL(b) || (unsigned)v >= MAXV) return n ? R_RREAD(fd, dst, n) : R_SEEK(fd, (int)dst, 0, 0);
    q = chr_vpos[v];
    if (!n) { chr_vpos[v] = (u32)dst; return 0; }
    chr_vpos[v] = q - n;
    if (pol_serve(b, f, dst, q + 512 - n, n)) return n;
    R_SEEK(fd, (int)q, 0, 0);
    return R_RREAD(fd, dst, n);
}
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
    if (fd >= 0) { R_WRITE(fd, &vari_tab, sizeof vari_tab); R_CLOSE(fd); }
    R_UNLOCK(14);
}

/* Every 100 ms from Roland's background loop, after its PAD_INFO auto-save. Our file is written once
   nothing has changed for a second (same timing as Roland's own auto-save). */
int vari_tick(int ret, int ms) {
    struct vtab *t = &vari_tab;
    if (vari_need_load) {                       /* PAD_INFO was (re)loaded: read our file, never write here */
        int n = 0, fd;
        vari_need_load = 0;
        R_LOCK(14);
        fd = R_OPEN(vari_path, 1);
        if (fd >= 0) { n = R_READ(fd, t, sizeof *t); R_CLOSE(fd); }
        R_UNLOCK(14);
        if (n != (int)sizeof *t || t->magic != 0x56535031) {              /* missing/invalid: start fresh */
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
   centre); copy and exchange take the value along. Both tables start like struct stab (mute_st, pan_tab). */
struct stab { u32 magic; s8 v[120]; };
#define TAB_HEAD   124             /* magic + values */
#define MUTE_MAGIC 0x4D555431u     /* "MUT1" */
#define MUTE_HEAD  TAB_HEAD
#define PAN_MAGIC  0x50414E31u     /* "PAN1" */
#define MUTE_T     ((struct stab *)&mute_st)
#define PAN_T      ((struct stab *)&pan_tab)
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
    return k;
}
/* A missing or invalid file, a value outside lo..hi, or a pad whose sample isn't the one the value was set with: 0. */
NOINLINE static void tab_load(struct stab *t, const char *path, u32 magic, int lo, int hi) {
    unsigned char fp[120];
    int n = file_io(path, 0, t, TAB_HEAD, fp, 120), p, v;
    for (p = 0; p < 120; p++) {
        v = t->v[p];
        if (n != TAB_HEAD + 120 || t->magic != magic || v < lo || v > hi || !fp[p] || fp[p] != pad_fp(p)) t->v[p] = 0;
    }
    t->magic = magic;
}
NOINLINE static void tab_save(const struct stab *t, const char *path) {
    unsigned char fp[120];
    int p;
    for (p = 0; p < 120; p++) fp[p] = pad_fp(p);
    file_io(path, 1, (void *)t, TAB_HEAD, fp, 120);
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
/* Everything in Roland's heap RAM (link.ld ram_lo .. ram_hi: chop mode's slots, speeds, resampler state, pan, pan
   glide), garbage at power-on: cleared by the first tick past the UI guard (chop_tick). */
#ifndef RAM_CLEAR
extern u32 ram_lo[], ram_hi[];
#define RAM_CLEAR() do { u32 *w_ = ram_lo; while (w_ < ram_hi) *w_++ = 0; } while (0)
#endif
/* Every 100 ms (tick_stub, through chop_tick), around chromatic mode's and varispeed's: both tables. Nothing at all
   until the first page is shown (the card updater has had its chance, DEV_NOTES "Power-on order"); the first tick past
   that clears the RAM (until then chr_play starts no voice), then every file is loaded (vari_need_load starts at 1). */
NOINLINE int mute_tick(int ret, int ms) {
    int load = vari_need_load, p;
    if (!load)                                      /* a pad whose sample changed since varispeed last looked (its */
        for (p = 0; p < 120; p++)                   /* fingerprint, which varispeed's resync then updates): 0 */
            if ((mute_st.g[p] || pan_tab.v[p]) && pad_fp(p) != vari_tab.e[p].fp) {
                if (mute_st.g[p]) { mute_st.g[p] = 0; mute_st.dirty = 1; }
                if (pan_tab.v[p]) { pan_tab.v[p] = 0; pan_tab.dirty = 1; }
            }
    ret = chr_tick(ret, ms);
    if (load) {
        tab_load(MUTE_T, mute_path, MUTE_MAGIC, 0, 10);
        tab_load(PAN_T, pan_path, PAN_MAGIC, -50, 50);
        mute_st.dirty = 0;
        pan_tab.dirty = 0;
        return ret;
    }
    if (due(&mute_st.dirty, ms)) tab_save(MUTE_T, mute_path);
    if (due(&pan_tab.dirty, ms)) tab_save(PAN_T, pan_path);
    return ret;
}
