/* SP-404SX/A EXTRAfirmware: chromatic poly (POL banks): the card reads and fill breaks of POL notes, a POL bank's cache
   (one translation unit: included by extra.c) */
static void chop_unload(int pad);                  /* (feat/chop.c) */
/* Built like the audio path (core/audio.c): plain -Os, as hardware-tested. */
#pragma GCC push_options
#pragma GCC optimize ("optimize-sibling-calls", "move-loop-invariants", "tree-ch", "code-hoisting", "if-conversion")
/* Forward feeders' card read (rd_stub, through their literal 0x0C091498; r8 = the feeder): two voices of one pad share
   its file handle, and Roland reads on from the handle's position, so a POL source's feeder first seeks to its own next
   chunk (+68 card part start, +12 chunks read, 24 KB each). Every other pad: Roland's read as it was. */
NOINLINE void chr_rseek(void *fd) {
    int b = chr_srcbank(OBJ_I(fd, O_PAD));
    if (b >= 0 && POL(b)) R_SEEK(OBJ_I(fd, O_HANDLE), OBJ_I(fd, O_CARD) + 24576 * OBJ_I(fd, O_CREAD), 0, 0);
}
#pragma GCC pop_options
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
