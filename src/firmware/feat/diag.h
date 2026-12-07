/* SP-404SX/A EXTRAfirmware: the diagnostics recorder's state and hooks (one translation unit: included by extra.c).
   Built only with DIAG=1 (build.py: DIAG=1 python3 src/tools/build.py ...): test builds that write what they saw to
   /ROLAND/SP-404SX/DIAG.BIN (src/tools/diag.py decodes it; docs/DEV_NOTES.md "Diagnostics"). Without DIAG every hook
   below is empty and not one byte of the recorder is built. Collecting is plain reads and writes only: our own RAM,
   and reads of Roland's block queue indices and voice slots; the file is written by the tick, while nothing sounds. */
#if DIAG
#ifndef DIAG_ID
#define DIAG_ID "?"                     /* build.py: the commit */
#endif
#define DIAG_VERSION 1
#define DIAG_RING    16
/* the counters (src/tools/diag.py names them in this order) */
enum { DC_BRK, DC_POL_RESTART, DC_RD_SHORT, DC_RV_SHORT, DC_CACHE_SHORT, DC_SAVE_OK, DC_SAVE_FAIL, DC_LOAD,
       DC_BAD_VARI, DC_BAD_CHROMA, DC_BAD_MUTE, DC_BAD_PAN, DC_BAD_CHOP, DC_CHOP_LOAD_FAIL, DC_CHOP_REPOST,
       DC_DIAG_FAIL, DC_N };
/* One interval (or the totals): ticks with something sounding, blocks made, drain passes and those that found more
   than 1 / 4 / 16 blocks waiting, the most speed x channels (16.16: 12 mono voices at normal speed = 12.0), the
   deepest queue, the most channels playing. 32 B. */
struct diag_iv { u32 ticks, blocks, passes, p1, p4, p16, smax; u16 qmax; unsigned char vmax, spare; };
/* The file, written verbatim (header first; byte order: bom as written). 648 B. */
struct diag_file {
    char magic[4];                      /* "DIAG" */
    u16 bom, version, size, ncnt;       /* 0x0102, DIAG_VERSION, sizeof, DC_N */
    char id[16];                        /* the build: its commit (build.py) */
    u32 ticks, writes, closed;          /* ticks since power-on (from the first past the UI guard), writes, intervals */
    struct diag_iv total;
    u32 cnt[DC_N];
    struct diag_iv ring[DIAG_RING];     /* interval k (1, 2, ...) at ring[(k - 1) % 16] */
};
/* In Roland's heap RAM (.vbss), cleared with the rest by the first tick past the UI guard. vr: each voice's last
   speed (16.16, vari_fill). open: an interval is running (cur); inpass: the drain is in a pass; due: ms since the last
   interval closed (0: no write pending); writing: our own write (not a settings save). */
struct diag_ram { struct diag_file f; struct diag_iv cur; u32 vr[16]; int due; unsigned char open, inpass, writing, spare; };
extern struct diag_ram diag;
void diag_block(int brk);
void diag_tick(int ms);
int diag_ret(int k, int n, int i);
int diag_wr(int k, int n);
#define DIAG_N(i)         (diag.f.cnt[i]++)
#define DIAG_IF(c, i)     do { if (c) diag.f.cnt[i]++; } while (0)
#define DIAG_VR(v, r)     (diag.vr[(v) & 15] = (r))
#define DIAG_BLOCK(brk)   diag_block(brk)
#define DIAG_TICK(ms)     diag_tick(ms)
#define DIAG_SAVE(w, ok)  do { if ((w) && !diag.writing) diag.f.cnt[(ok) ? DC_SAVE_OK : DC_SAVE_FAIL]++; } while (0)
#define DIAG_RET(x, n, i) diag_ret((x), (n), (i))     /* x, counted as i when below n (n = 0: a failure only) */
#define DIAG_WR(x, n)     diag_wr((x), (n))           /* a settings write's result x of n bytes: done / failed */
#else
#define DIAG_N(i)         ((void)0)
#define DIAG_IF(c, i)     ((void)0)
#define DIAG_VR(v, r)     ((void)0)
#define DIAG_BLOCK(brk)   ((void)0)
#define DIAG_TICK(ms)     ((void)0)
#define DIAG_SAVE(w, ok)  ((void)0)
#define DIAG_RET(x, n, i) (x)
#define DIAG_WR(x, n)     (x)
#endif
