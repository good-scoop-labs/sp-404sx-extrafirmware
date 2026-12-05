OUTPUT_FORMAT("elf32-shbig-linux")
ENTRY(_start)
MEMORY {
  cave (rwx) : ORIGIN = 0x0C080400, LENGTH = 1024   /* free: above vector 255                     */
  dump (rx)  : ORIGIN = 0x0C089EF4, LENGTH = 0x46C  /* reclaimed hidden PAD_INFO debug dump        */
  os   (rx)  : ORIGIN = 0x0C0EB5A0, LENGTH = 0x1B8  /* reclaimed unreferenced OS service routine   */
  wsp  (r)   : ORIGIN = 0x0C0A9558, LENGTH = 0xAC   /* reclaimed unreferenced effects method       */
  helper (rx): ORIGIN = 0x0C089EA4, LENGTH = 0x50   /* rest of the dead filename helper            */
  midi (rx)  : ORIGIN = 0x0C0CDDDC, LENGTH = 0x108  /* reclaimed factory test page (CPageTestMidi) methods 2..4 */
  led  (rx)  : ORIGIN = 0x0C0CD768, LENGTH = 0x194  /* reclaimed factory test page (CPageTestLED) methods 0..5 */
  dev  (rx)  : ORIGIN = 0x0C0CF620, LENGTH = 0x194  /* reclaimed factory test page (CPageTestDevice) method */
  /* chromatic mode: more reclaimed factory test page methods (see EXTRA in src/tools/build.py) */
  chra (rx)  : ORIGIN = 0x0C0CEE04, LENGTH = 0x140  /* CPageTestVer methods 4..5   */
  chrb (rx)  : ORIGIN = 0x0C0CD4D0, LENGTH = 0x9C   /* CPageTestExtract methods 2..4 */
  chrd (rx)  : ORIGIN = 0x0C0CE0A0, LENGTH = 0x300  /* CPageTestMute methods 0..5  */
  chrf (rx)  : ORIGIN = 0x0C0CD17C, LENGTH = 0x14C  /* CPageTestBattery methods 0..6 */
  chrg (rw)  : ORIGIN = 0x0C0CE3F8, LENGTH = 0xE8   /* CPageTestPhones methods 0..6: data only */
  chri (rx)  : ORIGIN = 0x0C0CDADC, LENGTH = 0xE0   /* CPageTestMicExt methods 0..6 */
  chrk (rw)  : ORIGIN = 0x0C0CD398, LENGTH = 0x64   /* CPageTestCompleted method 2: data only */
  chrl (rx)  : ORIGIN = 0x0C0CEC38, LENGTH = 0xB4   /* CPageTestVer methods 0..1   */
  chrm (rx)  : ORIGIN = 0x0C0CF49C, LENGTH = 0xCC   /* CPageTestDevice methods 0..4 */
  chrp (rx)  : ORIGIN = 0x0C0CE720, LENGTH = 0x48   /* CPageTestSw method 0        */
  chrq (rx)  : ORIGIN = 0x0C0CD358, LENGTH = 0x3C   /* CPageTestCompleted method 0 */
  chrs (rx)  : ORIGIN = 0x0C0CD474, LENGTH = 0x5C   /* CPageTestExtract methods 0..1 */
  chru (rx)  : ORIGIN = 0x0C0CDC20, LENGTH = 0x104  /* CPageTestMicInt methods 0..6 */
  chrv (rx)  : ORIGIN = 0x0C0CD974, LENGTH = 0xF8   /* CPageTestLine methods 0..6  */
  chrx (rx)  : ORIGIN = 0x0C0CD56C, LENGTH = 0x1D0  /* CPageTestExtract method 5   */
  chry (rx)  : ORIGIN = 0x0C0CDEE4, LENGTH = 0x18C  /* CPageTestMidi method 5      */
  chrw (rx)  : ORIGIN = 0x0C0CE860, LENGTH = 0x3D4  /* helpers after the CPageTestSw constructor */
  /* mute groups: whole runs of test page methods (see EXTRA in src/tools/build.py) */
  mutea (rx) : ORIGIN = 0x0C0CF1BC, LENGTH = 0x148  /* CPageTestVolume methods 0..6 */
  muteb (rx) : ORIGIN = 0x0C0CE768, LENGTH = 0xCC   /* CPageTestSw methods 1..6     */
  muted (rx) : ORIGIN = 0x0C0CEFAC, LENGTH = 0x210  /* helpers of the CPageTestVolume methods */
  mutee (rx) : ORIGIN = 0x0C0CE548, LENGTH = 0x1D8  /* helpers of the CPageTestSw methods */
  pand (rx)  : ORIGIN = 0x0C0CF34C, LENGTH = 0x150  /* helpers of CPageTestDevice method 5 (dev) */
  chopv (rx) : ORIGIN = 0x0C0CECEC, LENGTH = 0x118  /* CPageTestVer methods 2..3 */
  chopw (rx) : ORIGIN = 0x0C0C01CC, LENGTH = 0xDC   /* helpers of CPageTestDevice methods 0..5 (chrm, dev) */
  chopm (rx) : ORIGIN = 0x0C0CDD88, LENGTH = 0x54   /* CPageTestMidi methods 0..1 */
  chopy (rx) : ORIGIN = 0x0C0BDA98, LENGTH = 0x130  /* helpers called only from chrx / chry / midi / chopz code */
  polh (rx)  : ORIGIN = 0x0C0BD794, LENGTH = 0x30   /* a helper called only from chopy */
  polk (rx)  : ORIGIN = 0x0C0BF7EC, LENGTH = 0x14   /* a helper called only from mutee / muteb */
  /* the gaps between the kept pool words of the dead block 0x0C0BD85C..0x0C0BDA97 (POOL_HOLE in build.py) */
  polx1 (rx) : ORIGIN = 0x0C0BD85C, LENGTH = 0x12C
  polx2 (rx) : ORIGIN = 0x0C0BD9B8, LENGTH = 0xE0
  /* the factory test mode's flash tests, around the 3 pool words the function before them loads (POOL_HOLES) */
  polf1 (rx) : ORIGIN = 0x0C0EFA3C, LENGTH = 0x5C
  polf2 (rx) : ORIGIN = 0x0C0EFAA4, LENGTH = 0x49C
  polt (rx)  : ORIGIN = 0x0C0C02A8, LENGTH = 0x184  /* eight test page helpers and their pool, right after chopw (POOL_HOLES) */
  chopz (rx) : ORIGIN = 0x0C0BDC4C, LENGTH = 0x54   /* helpers called only from chrx / chry code */
  /* chop mode: the vtables, type information and texts of the 14 factory test pages (see VT in src/tools/build.py) */
  vt (rwx)   : ORIGIN = 0x0C12F6B0, LENGTH = 0xD0C
  /* chop mode's slots, the speed and pan tables, resampler and pan glide state: RAM taken from the bottom of Roland's
     heap (CHOPRAM in build.py), not cleared at power-on */
  chopram (rw) : ORIGIN = 0x0CE33C54, LENGTH = 0x1000
}
SECTIONS {
  .entry : { *(.entry) *(.text.cavestubs) *(.text.cave) *(.text.chrok) *(.text.chrvfind) *(.text.chrvstop) *(.text.chrvstart) *(.rodata.cave) . = ALIGN(4); *(.cavedata) *(.text.chrplay) *(.text.polfind) . = ALIGN(4); } > cave
  .text : { *(.text) *(.text.unlikely*) *(.text.startup*) *(.text.hot*) *(.rodata) *(.rodata.str*) *(.text.chopfits) . = ALIGN(4); } > dump
  .persist : { *(.text.persist) . = ALIGN(4); } > os
  .wsp : { *(.rodata.wsp) . = ALIGN(4); } > wsp
  .helper : { *(.text.helper) *(.text.choplive) . = ALIGN(4); } > helper
  .midi : { *(.text.chrshow) *(.text.chopopen) . = ALIGN(4); } > midi
  .led : { *(.text.chrknob) . = ALIGN(4); } > led
  .dev : { *(.text.dev) . = ALIGN(4); } > dev
  .chra : { *(.text.chopxop) . = ALIGN(4); } > chra
  .chrb : { *(.text.muteload) . = ALIGN(4); } > chrb
  .chrd : { *(.text.chopev) *(.text.choppend) . = ALIGN(4); } > chrd
  .chrf : { *(.text.panstubs) *(.text.polstop) *(.text.chrstop) . = ALIGN(4); } > chrf
  .chri : { *(.text.chopplace) . = ALIGN(4); } > chri
  .chrl : { *(.text.mutefile) . = ALIGN(4); } > chrl
  .chrm : { *(.text.led) . = ALIGN(4); } > chrm
  .chrp : { *(.text.chrgate) . = ALIGN(4); } > chrp
  .chrq : { *(.text.mutenum) . = ALIGN(4); } > chrq
  .chrs : { *(.text.chrused) . = ALIGN(4); } > chrs
  .chru : { *(.text.chrstubs) *(.text.chopplan) . = ALIGN(4); } > chru
  .chrv : { *(.text.chrrelease) *(.text.choperase) *(.text.panvch) . = ALIGN(4); } > chrv
  .chrx : { *(.text.chrcheck) *(.text.chopconfirm) *(.text.chopcount) *(.text.panled) . = ALIGN(4); } > chrx
  .chry : { *(.text.chrrequest) *(.text.chrpagerefres) *(.text.choppolkept) . = ALIGN(4); } > chry
  .chrw : { *(.text.choptick) *(.text.mutetick) *(.text.chrrseek) *(.text.chopreset) . = ALIGN(4); } > chrw
  .chrg : { *(.rodata.chr) . = ALIGN(4); *(.mutedata) . = ALIGN(4); } > chrg
  .mutea : { *(.text.panev) . = ALIGN(4); } > mutea
  .muteb : { *(.text.chopload) . = ALIGN(4); } > muteb
  .muted : { *(.text.vshow) *(.text.chopcmd) *(.text.chrplaymask) *(.text.chopunload) . = ALIGN(4); } > muted
  .mutee : { *(.rodata.mute) *(.text.chopapply) *(.text.muterefresh) . = ALIGN(4); } > mutee
  .pand : { *(.text.chrmenuev) *(.text.chrpadkey) *(.text.chrsave) . = ALIGN(4); } > pand
  .chopv : { *(.text.chrxop) . = ALIGN(4); } > chopv
  .chopm : { *(.text.panshow) . = ALIGN(4); } > chopm
  .chopy : { *(.text.chrstubs2) *(.text.chrrread) . = ALIGN(4); } > chopy
  .chopz : { *(.text.choppadfp) . = ALIGN(4); } > chopz
  .chopw : { *(.text.midi) . = ALIGN(4); } > chopw     /* (chop build A: chop_live in vt) */
  .polh : { *(.text.chopisopen) . = ALIGN(4); } > polh
  .polk : { *(.text.chrbankof) . = ALIGN(4); } > polk
  .polq : { . = ALIGN(4); } > polq
  .polx1 : { *(.text.chropen) *(.text.chrmenu) . = ALIGN(4); } > polx1
  .polx2 : { *(.text.chrratio) *(.text.chopsum) . = ALIGN(4); } > polx2
  .polt : { *(.text.chrrvio) *(.text.choppolserve) *(.text.chroff) . = ALIGN(4); } > polt
  .polf1 : { *(.text.fp) . = ALIGN(4); } > polf1
  .polf2 : { *(.text.choppolstep) *(.text.choppolset) *(.text.choppolpiece) *(.text.panfill) . = ALIGN(4); } > polf2
  .vt : { *(.text.chop*) *(.text.chrnote) *(.text.chopvalid) *(.text.chrload) *(.text.polstart) *(.text.choptabs) *(.text.chrpageevent) *(.text.choppoint) *(.text.chrtick) *(.text.chopstubs) *(.text.mutechoke) *(.text.polstubs) *(.text.chopat) *(.text.chopshut) *(.text.chrcancel) *(.text.mutesave) *(.text.chrkeyof) *(.text.chrkeydown) *(.text.chopkept) *(.text.panpos) *(.text.chrfree) *(.text.chopslot) *(.text.chrpage) *(.text.chopmine) *(.text.mutedue) *(.text.chopknob) *(.text.chrsrcbank) *(.text.panopen) *(.text.chrxset) *(.text.chrpageenter) *(.text.muteclose) *(.text.choperase) *(.text.chopcpath) *(.text.chrholdclr) *(.text.chrfillbrk) *(.text.fillstub) . = ALIGN(4); } > vt
  .vtdata : { vtdata_start = .; *(.rodata.chop) . = ALIGN(4); *(.chopdata) . = ALIGN(4); vtdata_end = .; } > vt
  .chrk : { *(.chrdata) . = ALIGN(4); } > chrk
  /* all cleared by the first tick past the UI guard (ram_lo .. ram_hi): chop mode's slots, speeds, resampler state,
     pan, pan glide */
  .chopram (NOLOAD) : { ram_lo = .; *(.chopram) . = ALIGN(4); *(.vbss) . = ALIGN(4); *(.pandata) . = ALIGN(4);
                        *(.panram) . = ALIGN(4); ram_hi = .; } > chopram
  /DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) *(.data*) *(.bss*) }
}
