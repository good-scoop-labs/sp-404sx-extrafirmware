/* Host test: the diagnostics recorder (DIAG=1 builds only; docs/DEV_NOTES.md "Diagnostics"). extra.c is compiled for the
   PC with DIAG=1 against a model of what the recorder reads: Roland's block queue indices (write, read) and its 12
   voice slots (+15 list: 0 free, 3 playing, 7 stopping; +23 the slot's voice), and of the card (create / write).
   Checked: drain passes and their depth thresholds, the queue maximum, voices and speed x channels (mono, stereo,
   POL), intervals (their length: the ticks that saw sound) opening and closing and the ring wrapping, no write while anything sounds, the write a second after
   silence, a failed write counted and retried only at the next silence, the counters wired into the hooks, and the
   file image (written to argv[1] for src/tools/diag.py). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static int prm[64];
static int g(int id, int pad) { return id == 52 ? 0 : prm[id]; }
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
#define SECT(x)
#define section(x) unused
static unsigned char padinfo[120 * 32];
#define PADINFO ((const unsigned char *)padinfo)
/* the card: creates fail while card_full; writes are captured */
static int card_full, creates, writes_ok;
static unsigned char written[4096]; static int written_n;
static void lk(int n) {}
static int cr(const char *p) { creates++; return card_full ? -1 : 3; }
static int op(const char *p, int m) { return -1; }
static int rd_ret; static int rd(int f, void *b, int n) { return rd_ret; }
static int wr(int f, const void *b, int n) { if (n <= (int)sizeof written) { memcpy(written, b, n); written_n = n; } writes_ok++; return n; }
static void cl(int f) {}
static int cardok(void) { return 1; }
#define R_LOCK lk
#define R_UNLOCK lk
#define R_CREATE cr
#define R_OPEN op
#define R_READ rd
#define R_WRITE wr
#define R_CLOSE cl
#define R_CARDOK cardok
static short mock_q[2];                                  /* Roland's block queue: write index, read index */
#define BLKQ mock_q
static int evsets; static void evset(int t, int b) { evsets++; }
#define R_EVSET evset
#define DIAG_ID "host-test"
#include "mock_chr.h"
#include "extra.c"
#include "ratio.c"

static unsigned mock_ratio_now(int pad) { return 0x10000u; }   /* (mock_chr.h: no voice starts here) */
static int fails;
#define CHECK(c, m) do { if (!(c)) { fails++; printf("FAIL: %s\n", m); } } while (0)
#define U 0x10000u
#define Q 20                                             /* ticks of silence that close an interval (2 s) */

static void slot(int i, int list, int voice) { mock_slots[32 * i + 15] = (unsigned char)list; mock_slots[32 * i + 23] = (unsigned char)voice; }
static void slot2(int i, int list, int voice, int ch, int pad) {      /* + the channel within the voice, the pad */
    slot(i, list, voice); mock_slots[32 * i + 22] = (unsigned char)ch; *(short *)(mock_slots + 32 * i + 12) = (short)pad; }
static void silence(void) { int i; for (i = 0; i < 12; i++) slot(i, 0, i); }
static void queue(int waiting) { mock_q[1] = 100; mock_q[0] = (short)((100 + waiting) & 255); }   /* write - read */
static void block(int waiting) { queue(waiting); diag_block(0); }
static void ticks(int n) { while (n--) diag_tick(100); }

int main(int argc, char **argv) {
    memset(&diag, 0, sizeof diag);
    silence();

    /* ---- drain passes: a pass starts with the first block after the queue was empty or after a break */
    block(5); block(4); block(3); block(2); block(1); block(0);          /* one pass: 6 waiting at its start */
    CHECK(diag.f.total.passes == 1 && diag.f.total.blocks == 6, "one pass of six blocks");
    CHECK(diag.f.total.p1 == 1 && diag.f.total.p4 == 1 && diag.f.total.p16 == 0 && diag.f.total.qmax == 6,
          "  6 waiting: more than 1 and 4, not 16; maximum 6");
    block(0);                                                            /* a pass of one block */
    CHECK(diag.f.total.passes == 2 && diag.f.total.p1 == 1, "  a pass of one: not more than 1");
    block(20); block(19);
    queue(18); diag_block(1);                                            /* a POL note gives up its turn */
    CHECK(diag.f.total.passes == 3 && diag.f.total.p16 == 1 && diag.f.total.qmax == 21, "  21 waiting: more than 16");
    block(17);                                                           /* the rest: the next pass */
    CHECK(diag.f.total.passes == 4 && diag.f.cnt[DC_BRK] == 1, "  after a break the next block starts a pass, counted");
    block(0);

    /* ---- the queue wraps (256 entries): write index below the read index */
    mock_q[1] = 250; mock_q[0] = 3; diag_block(0);
    CHECK(diag.f.total.qmax == 21 && diag.f.total.p4 == 4, "  wrapped indices: 9 waiting");
    block(0);

    /* ---- voices and speed x channels: mono at 1.0, a stereo voice at 2.0 (two slots), three POL voices at 1.5 */
    CHECK(!diag.open, "no interval while nothing plays");
    diag.vr[0] = U; diag.vr[1] = 2 * U; diag.vr[2] = diag.vr[3] = diag.vr[4] = U + U / 2;
    slot(0, 3, 0); slot(1, 3, 1); slot(2, 3, 1); slot(3, 3, 2); slot(4, 3, 3); slot(5, 3, 4); slot(6, 7, 5);
    block(2);
    CHECK(diag.open && diag.cur.vmax == 6 && diag.cur.smax == 5 * U + 9 * U / 2, "  6 channels, 1 + 2 x 2 + 3 x 1.5 = 9.5");
    CHECK(diag.cur.passes == 1 && diag.cur.qmax == 3, "  the interval has its own passes and maximum");
    slot(3, 0, 2); slot(4, 0, 3); slot(5, 0, 4); block(0);
    CHECK(diag.cur.vmax == 6 && diag.f.total.vmax == 6, "  maxima kept when voices end");

    /* ---- no write while anything sounds; the interval closes at silence; written a second later */
    ticks(30);
    CHECK(creates == 0 && diag.cur.ticks == 30, "sounding: 30 ticks, nothing written");
    silence(); slot(9, 7, 9);                                            /* a release tail: still sounding */
    ticks(5);
    CHECK(diag.open && creates == 0, "  a stopping voice keeps the interval open");
    silence(); ticks(10); slot(0, 3, 0); ticks(2);                      /* 1 s between two notes: the same interval */
    CHECK(diag.open && diag.f.closed == 0 && diag.cur.ticks == 37, "  a gap of 1 s doesn't close it");
    silence(); ticks(Q - 1);
    CHECK(diag.open && creates == 0, "  1.9 s of silence: still open");
    ticks(1);
    CHECK(!diag.open && diag.f.closed == 1 && diag.f.ring[0].ticks == 37 && diag.f.ring[0].vmax == 6, "  closed after 2 s of silence");
    ticks(9);
    CHECK(creates == 0, "  not before a second");
    ticks(2);
    CHECK(creates == 1 && diag.f.writes == 1 && written_n == (int)sizeof diag.f, "  written once, a second later");
    ticks(50);
    CHECK(creates == 1, "  and only once");

    /* ---- a voice that starts and ends between two drain passes: the tick opens the interval */
    slot(0, 3, 0); ticks(3); silence(); ticks(Q);
    CHECK(diag.f.closed == 2 && diag.f.ring[1].ticks == 3 && diag.f.ring[1].vmax == 1, "the tick opens an interval too");
    /* sound again before the write: no write; it closes again and writes a second after that */
    ticks(5); slot(0, 3, 0); ticks(2);
    CHECK(creates == 1, "  sound before the second: no write");
    silence(); ticks(Q + 10);
    CHECK(creates == 2 && diag.f.writes == 2 && diag.f.closed == 3, "  written after the next silence");

    /* ---- a failed write: counted, retried only at the next silence, never in a loop */
    card_full = 1;
    slot(0, 3, 0); ticks(2); silence(); ticks(Q + 10);
    CHECK(creates == 3 && diag.f.writes == 2 && diag.f.cnt[DC_DIAG_FAIL] == 1, "card full: counted, not a write");
    ticks(100);
    CHECK(creates == 3, "  no retry in a loop");
    card_full = 0;
    slot(0, 3, 0); ticks(2); silence(); ticks(Q + 10);
    CHECK(creates == 4 && diag.f.writes == 3, "  retried at the next silence");

    /* ---- the ring of 16 wraps */
    { int i; for (i = 0; i < 16; i++) { slot(0, 3, 0); ticks(i + 1); silence(); ticks(Q); } }
    CHECK(diag.f.closed == 21 && diag.f.ring[(21 - 1) & 15].ticks == 16 && diag.f.ring[(21 - 16) & 15].ticks == 1,
          "the ring keeps the last 16 intervals");

    /* ---- format 2: slots hanging on the stopping / waiting lists, a lone channel, the snapshot */
    CHECK(diag.f.snap.why == 1, "the voices test left slot 6 on list 7 for 3 s: a snapshot was taken then (why 1)");
    memset(&diag.f.snap, 0, sizeof diag.f.snap);             /* (cleared, to watch it again below) */
    { int i; for (i = 0; i < 12; i++) slot2(i, 0, i, 0, 0); }
    chr_pv[2].pad = 51; chr_pv[2].pitch = 88; chr_pv[2].key = 49;
    ticks(Q);
    slot2(0, 3, 0, 0, 50); slot2(1, 7, 1, 0, 50); ticks(1); slot2(1, 0, 1, 0, 0); ticks(3);   /* a stop: one tick on 7 */
    CHECK(diag.cur.hang_n == 1 && diag.cur.hang_ms == 100 && !diag.f.snap.why, "a stop passing through list 7: seen, no snapshot");
    slot2(2, 8, 2, 0, 50); slot2(3, 8, 2, 1, 50); ticks(11);                                  /* two slots waiting 1.1 s */
    CHECK(diag.cur.hang_n == 2 && diag.cur.hang_ms == 1100 && diag.f.total.hang_ms >= 3000,
          "  two slots waiting 1.1 s: the most at once, the longest (the total keeps the 3 s)");
    CHECK(diag.f.snap.why == 1 && diag.f.snap.tick == diag.f.ticks - 1, "  a snapshot when it reached a second");
#define SNAP(i, o) (((unsigned char *)diag.f.snap.slots)[32 * (i) + (o)])
    CHECK(SNAP(0, 15) == 3 && *(short *)&SNAP(0, 12) == 50 && SNAP(3, 15) == 8 && SNAP(3, 22) == 1 &&
          SNAP(3, 23) == 2 && diag.f.snap.pv[2][0] == 51 && diag.f.snap.pv[2][1] == 88 && diag.f.snap.pv[2][2] == 49,
          "  the slots (list, pad, channel, voice) and our POL tags in it");
    { int i; for (i = 0; i < 12; i++) slot2(i, 0, i, 0, 0); } ticks(Q);
    slot2(4, 3, 4, 1, 50); ticks(5);                         /* a voice's second channel playing, its first not */
    CHECK(diag.cur.lone == 5 && diag.f.snap.why == 1, "a lone channel counted (the snapshot stays the first one)");
    slot2(5, 3, 4, 0, 50); ticks(2);
    CHECK(diag.cur.lone == 5, "  with its first channel playing: not lone");
    { int i; for (i = 0; i < 12; i++) slot2(i, 0, i, 0, 0); } ticks(Q);

    /* ---- counters wired into the hooks */
    chr_pblk = 1; queue(4);
    CHECK(chr_fillbrk(DRAIN_MAIN) == 1 && diag.f.cnt[DC_BRK] == 2 && evsets == 1, "chr_fillbrk: a break counted");
    queue(3); CHECK(chr_fillbrk(0) == 0 && diag.f.cnt[DC_BRK] == 2, "  no break: not counted");
    { unsigned b0 = diag.f.total.blocks; queue(0); chr_fillbrk(0); CHECK(diag.f.total.blocks == b0 + 1, "  every block recorded"); }
#if DIAG_SETTINGS
    { u32 n0 = diag.f.cnt[DC_SAVE_OK]; card_full = 0; st_file(&st_rows[ST_CHR], 1);
      CHECK(diag.f.cnt[DC_SAVE_OK] == n0 + 1, "settings save counted"); card_full = 1; st_file(&st_rows[ST_CHR], 1);
      CHECK(diag.f.cnt[DC_SAVE_FAIL] == 1, "  a failed save counted"); card_full = 0; }
    { u32 n0 = diag.f.cnt[DC_BAD_CHROMA]; st_file(&st_rows[ST_CHR], 0); CHECK(diag.f.cnt[DC_BAD_CHROMA] == n0 + 1, "a missing CHROMA.BIN counted"); }
#endif

    /* ---- the card-read hook: a failure counted on any pad (a short read is a sample's end there) */
    { int fd[32] = {0}; unsigned char buf[16];
      fd[7] = 5;                                                         /* +28: pad 5, not a chromatic source */
      rd_ret = 8; chr_rread(1, buf, 16, fd); CHECK(diag.f.cnt[DC_RD_SHORT] == 0, "card read: short on a plain pad, not counted");
      rd_ret = -1; chr_rread(1, buf, 16, fd); CHECK(diag.f.cnt[DC_RD_SHORT] == 1, "  a failure counted");
      rd_ret = 0; }
    /* ---- VARISPD.BIN's own save, and a settings load with every file missing */
#if DIAG_SETTINGS
    card_full = 1; st_file(&st_rows[ST_VARI], 1); card_full = 0;
    CHECK(diag.f.cnt[DC_SAVE_FAIL] == 2, "VARISPD.BIN save failing counted");
    { u32 ok0 = diag.f.cnt[DC_SAVE_OK]; st_file(&st_rows[ST_VARI], 1); CHECK(diag.f.cnt[DC_SAVE_OK] == ok0 + 1, "  and done"); }
    vari_need_load = 1; mute_tick(0, 100);
    CHECK(diag.f.cnt[DC_LOAD] == 1 && diag.f.cnt[DC_BAD_VARI] == 1, "a load with VARISPD.BIN missing: counted");
#else
    card_full = 1; st_file(&st_rows[ST_VARI], 1); card_full = 0; st_file(&st_rows[ST_VARI], 1); st_file(&st_rows[ST_CHR], 1); st_file(&st_rows[ST_CHR], 0); vari_need_load = 1; mute_tick(0, 100);
    CHECK(!diag.f.cnt[DC_SAVE_OK] && !diag.f.cnt[DC_SAVE_FAIL] && !diag.f.cnt[DC_LOAD] && !diag.f.cnt[DC_BAD_VARI] &&
          !diag.f.cnt[DC_BAD_CHROMA], "without DIAG_SETTINGS: saves and loads not counted (their places at 0)");
#endif

    /* ---- the file image: header first, the last write's bytes */
    slot(0, 3, 0); ticks(4); silence(); ticks(Q + 10);                       /* the write is the last tick */
    CHECK(!memcmp(written, "DIAG", 4) && *(unsigned short *)(written + 4) == 0x0102 &&
          *(unsigned short *)(written + 6) == DIAG_VERSION && *(unsigned short *)(written + 8) == sizeof diag.f &&
          *(unsigned short *)(written + 10) == DC_N && !strcmp((char *)written + 12, "host-test"), "file header");
    CHECK(!memcmp(written + 28, &diag.f.ticks, sizeof diag.f - 28), "  the rest as in RAM");
    if (argc > 1) { FILE *f = fopen(argv[1], "wb"); fwrite(written, 1, written_n, f); fclose(f); }
    printf("%d failures\n", fails);
    return fails != 0;
}
