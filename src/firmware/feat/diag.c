/* SP-404SX/A EXTRAfirmware: the diagnostics recorder (DIAG=1 builds only; one translation unit: included by extra.c).
   diag_block: after every block the sample task's drain makes (fill_stub -> chr_fillbrk): the queue's depth, drain
   passes, the channels playing and their speed. diag_tick: every 100 ms tick past the UI guard: an interval opens
   when something sounds and closes after 2 s of silence (every voice slot free); the file is written a second after that, while
   still silent, with the settings saves' file call and lock; a failed write is counted and tried again only after the
   next interval. Nothing here calls Roland from the drain: plain reads and writes. */
#if DIAG
struct diag_ram diag SECT(".vbss");
static const char diag_path[] SECT(".rodata.diag") = "/ROLAND/SP-404SX/DIAG.BIN";
static const char diag_id[16] SECT(".rodata.diag") = DIAG_ID;

static void diag_words(u32 *d, const u32 *s, int n) { while (n--) *d++ = s ? *s++ : 0; }   /* (no memcpy / memset) */

/* Roland's 12 voice slots: busy = any not free (playing, stopping, waiting for the hardware); the channels playing
   and the sum of their voices' speeds (a stereo voice: two slots, two channels). */
NOINLINE static unsigned diag_scan(const struct diag_ram *d, u32 *sum, unsigned *busy) {
    const unsigned char *s = SLOTS, *e = s + 32 * 12;
    unsigned n = 0, b = 0; u32 x = 0;
    for (; s < e; s += 32) {
        b |= s[15];
        if (s[15] == 3) { n++; x += d->vr[s[23] & 15]; }
    }
    *sum = x; *busy = b;
    return n;
}
static void diag_voices(struct diag_iv *v, unsigned n, u32 sum) {
    if (n > v->vmax) v->vmax = (unsigned char)n;
    if (sum > v->smax) v->smax = sum;
}
static void diag_pass(struct diag_iv *v, unsigned depth, int start, unsigned n, u32 sum) {
    v->blocks++;
    if (start) {
        v->passes++;
        if (depth > 1) v->p1++;
        if (depth > 4) v->p4++;
        if (depth > 16) v->p16++;
    }
    if (depth > v->qmax) v->qmax = (u16)depth;
    diag_voices(v, n, sum);
}
static void diag_open(struct diag_ram *d) {
    diag_words((u32 *)&d->cur, 0, sizeof d->cur / 4);
    d->open = 1;
}

/* After each block: the depth is the block just made and those still waiting ((write - read) mod 256); a pass starts
   with the first block after the queue was empty or after a break (brk: chr_fillbrk let the notes have their turn). */
NOINLINE void diag_block(int brk) {
    struct diag_ram *d = &diag;
    unsigned busy, n, depth = (unsigned)((BLKQ[0] - BLKQ[1]) & 255) + 1;
    int start = !d->inpass;
    u32 sum;
    n = diag_scan(d, &sum, &busy);
    if (n && !d->open) diag_open(d);
    diag_pass(&d->f.total, depth, start, n, sum);
    if (d->open) diag_pass(&d->cur, depth, start, n, sum);
    d->inpass = depth > 1 && !brk;
    if (brk) diag_n(DC_BRK);
}

NOINLINE void diag_n(int i) { diag.f.cnt[i]++; }
NOINLINE int diag_ret(int k, int n, int i) {
    if (k < n) diag_n(i);
    return k;
}
NOINLINE void diag_save(int ok) { if (!diag.writing) diag_n(ok ? DC_SAVE_OK : DC_SAVE_FAIL); }
NOINLINE int diag_wr(int k, int n) {
    diag_save(k == n);
    return k;
}
NOINLINE u32 diag_vret(u32 r, int v) { diag.vr[v & 15] = r; return r; }

NOINLINE static void diag_write(struct diag_ram *d) {
    struct diag_file *f = &d->f;
    int i, k;
    f->magic[0] = 'D'; f->magic[1] = 'I'; f->magic[2] = 'A'; f->magic[3] = 'G';
    f->bom = 0x0102; f->version = DIAG_VERSION; f->size = sizeof *f; f->ncnt = DC_N;
    for (i = 0; i < 16; i++) f->id[i] = diag_id[i];
    f->writes++;
    d->writing = 1;
    k = file_io(diag_path, 1, f, sizeof *f, 0, 0);
    d->writing = 0;
    if (k != (int)sizeof *f) { f->writes--; diag_n(DC_DIAG_FAIL); }
}

/* Every tick past the UI guard (chop_tick). */
NOINLINE void diag_tick(int ms) {
    struct diag_ram *d = &diag;
    unsigned busy, n;
    u32 sum;
    n = diag_scan(d, &sum, &busy);
    d->f.ticks++;
    if (busy) {                                     /* something sounds: no write now; the interval runs */
        d->due = 0;
        if (!d->open) diag_open(d);
        d->cur.ticks++; d->f.total.ticks++;
        diag_voices(&d->cur, n, sum); diag_voices(&d->f.total, n, sum);
        return;
    }
    if (d->open) {                                  /* silence: 2 s of it close the interval, the file is due a second later */
        d->due += ms;
        if (d->due < DIAG_QUIET) return;
        diag_words((u32 *)&d->f.ring[d->f.closed & (DIAG_RING - 1)], (const u32 *)&d->cur, sizeof d->cur / 4);
        d->f.closed++;
        d->open = 0;
        d->due = 1;
        return;
    }
    if (d->due) {
        d->due += ms;
        if (d->due > 1000 && R_CARDOK()) { d->due = 0; diag_write(d); }
    }
}
#endif
