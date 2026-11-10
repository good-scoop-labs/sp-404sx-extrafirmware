/* SP-404SX/A EXTRAfirmware: chop mode (equal slices), included at the end of vari.c.
   SHIFT + MARK on the play page opens the mute group menu for the last pad played; in it CTRL 2 chooses OFF / EqL
   (equal slices) and CTRL 3 the number of slices, C 2 .. C12. REC blinks, and confirms: the pad's sample, between
   its start and end points, is cut into that many equal slices on pads 1..n of its bank (MARK closes the menu
   without confirming). SHIFT + MARK + CANCEL turns it off.

   Nothing of the bank is changed on the card or in Roland's PAD_INFO table. Roland reaches every pad's settings
   through a pointer (PADPTR[pad] -> the pad's PAD_INFO entry); for the slices those pointers go to entries of our
   own (chop_tab.sh: the source's entry with the slice's start / end points, GATE on, LOOP off), and each slice's
   head buffer is loaded from the source's file with those points. So Roland plays, edits and streams a slice as a
   pad of its own (polyphony, START/END/LEVEL, varispeed, patterns, MIDI), while PAD_INFO.BIN, written from Roland's
   table, keeps the bank's real pads. The pads above the last slice stay what they are. One bank at a time.
   Chromatic mode works on top of it as on any bank: the bank's keys then play its chromatic source, which may be a
   slice.

   Speed, mute group and pan live in our tables by pad number: while a bank is chopped its slices' pads hold the
   slices' values (the source's when the bank is chopped) and the pads' own values wait in chop_tab.real.

   Tasks. The menu runs in the UI task and only leaves a request. Roland's sample task owns the pads (it plays them
   and loads their head buffers), so everything that touches them runs there: the 100 ms tick posts Roland's MARK
   command with a magic argument, and the command's handler (cmd_stub -> chop_cmd) does one step per command: apply
   the request, then one head buffer per step, so playing voices keep being served in between.

   Roland code that would destroy the hidden pads is kept off them: a pad's entry reset by its number (Roland's
   answer to a bad file or a too-short region, from the head buffer code), delete (it erases the file named after
   the pad), copy and exchange. Sampling can't target a slice: Roland only offers empty pads, and a slice never
   looks empty. */

#ifndef CHOP
#define CHOP(n) __attribute__((noinline, section(".text.chop" #n)))   /* the factory test pages' vtable area (link.ld) */
#endif
#ifndef CHOP_FULL
#define CHOP_FULL 1               /* 0: test build A, the menu only (no pad is touched, nothing is saved) */
#endif
#ifndef PADPTR
#define PADPTR     ((unsigned char **)0x0C17B14C)                        /* Roland: pad -> its PAD_INFO entry      */
#define HEADBUF(p) ((unsigned char *)0x0C18B32C + (p) * 90684)          /* Roland: the pad's head buffer          */
#define R_LOADPAD  ((int  (*)(unsigned char *buf, int pad))0x0C08AAEC)  /* open the pad's file, fill the buffer   */
#define R_FILLHEAD ((void (*)(unsigned char *buf))0x0C08A8CC)           /* fill it again from the pad's points    */
#define R_POSTMARK ((void (*)(int unused, int arg))0x0C0960C4)          /* post the MARK command (arg: 1 / 0)     */
#endif
#define HB_FILE  90152            /* head buffer: two file handles (< 0: nothing loaded) */
#define HB_PAD   90168            /* head buffer: the pad whose PAD_INFO entry it is filled from */
#define CHOP_MAGIC 0x43485031u    /* "CHP1" */
#define CHOP_ARG   0x4348         /* our MARK command argument; Roland's are 1 (pressed) and 0 (released) */
#define CHOP_MIN   2048           /* shortest slice, in 4-byte units (46 ms stereo, 93 ms mono) */

/* Saved verbatim as CHOP.BIN, with a checksum behind it: the chopped bank (on = 0: none), the source pad and its
   sample's fingerprint, the number of slices; the slices' pads' own speed / mute group / pan, the slices' ones, and
   the slices' entries. */
struct chop {
    u32 magic;
    unsigned char on, bank, src, n;
    unsigned char fp, r[3];
    s8 real[3][12], cur[3][12];
    unsigned char sh[12][32];
};
struct chop chop_tab SECT(".chopdata");
/* Not saved. The menu: the knob last turned (0 the mute group, 1 CTRL 2, 2 CTRL 3), what CTRL 2 / CTRL 3 are set
   to, and whether either was turned since it opened. The request (go: 1 = r_mode / r_n / r_src from the menu, 2 =
   the table read from the card). ready: the slices' entries are in place. posted: ticks since the command was
   posted (0: none on its way). guard: a slice's head buffer is being loaded. todo / tb: pads of bank tb whose head
   buffers are still to load (bit n: pad n). */
struct chops {
    unsigned char mk, m_mode, m_n, go, r_mode, r_n, r_src, ready, posted, guard, tb, turned;
    unsigned char need, pad[3];     /* Roland (re)loaded PAD_INFO: CHOP.BIN is to be read */
    u32 todo, sum;
    volatile int dirty;
};
struct chops chop_st SECT(".chopdata");
static const char chop_path[] SECT(".rodata.chop") = "/ROLAND/SP-404SX/SMPL/CHOP.BIN";
static const char chop_eq_s[] SECT(".rodata.chop") = "EqL";

/* ---- the menu (UI task) */
/* The slices are in place. Not once Roland has reloaded PAD_INFO (load_stub), which puts every pad back on its
   own entry and file: the next tick then starts over from CHOP.BIN. */
CHOP(live) static int chop_live(void) {
    return chop_st.ready && !vari_need_load && !chop_st.need;
}
/* The slice of the chopped bank on this pad, or -1. */
CHOP(slot) static int chop_slot(int pad) {
    unsigned i = (unsigned)(pad - chop_tab.bank * 12);
    return chop_live() && i < chop_tab.n ? (int)i : -1;
}
/* CTRL 3 position -> slices: 11 zones, 2 fully left .. 12 fully right. */
CHOP(count) static int chop_count(int v) {
    return 2 + (((v < 0 ? 0 : v) * 11) >> 7);
}
/* The bank of the menu's pad is the chopped one. */
CHOP(mine) static int chop_mine(void) {
    return chop_tab.on && chop_tab.bank == chr_bankof(mute_st.pad);
}
/* The menu opens: on a slice CTRL 2 / CTRL 3 start at EqL and the number of slices; on any other pad at OFF and
   where CTRL 3 is. */
CHOP(open) static void chop_open(void) {
    chop_st.mk = 0;
    chop_st.turned = 0;
    chop_st.m_mode = chop_slot(mute_st.pad) >= 0;
    chop_st.m_n = chop_st.m_mode ? chop_tab.n : (unsigned char)chop_count(KNOBPOS[2]);
}
/* CTRL 2: OFF in the left third, then equal slices (the right third is kept for a later mode). CTRL 3: slices. */
CHOP(knob) static void chop_knob(int id, int v) {
    if (id == 1) chop_st.m_mode = v >= 43;
    else chop_st.m_n = (unsigned char)chop_count(v);
    chop_st.turned = 1;
}
/* There is something for REC to confirm (REC blinks): CTRL 2 or CTRL 3 was turned in the menu, and what they show
   would change something. On a slice: OFF turns the bank's chop mode off, another number of slices chops its source
   again (the same number: nothing, so slices that were edited stay). On a pad of another bank: EqL chops that pad
   (in place of the chopped bank, if there is one); on the chopped bank's other pads nothing (one chopped sample per
   bank: off first). OFF on a pad that isn't a slice does nothing. */
CHOP(pend) static int chop_pend(void) {
    int sl = chop_slot(mute_st.pad) >= 0;
    if (!chop_st.turned) return 0;
    if (!chop_st.m_mode) return sl;
    return sl ? chop_tab.n != chop_st.m_n : !chop_mine();
}
/* REC confirms what chop_pend found. off: SHIFT + MARK + CANCEL, on any pad of the chopped bank: its chop mode off. */
CHOP(confirm) static void chop_confirm(int off) {
    if (off ? !chop_mine() : !chop_pend()) return;
    if (off || !chop_st.m_mode) chop_st.r_mode = 0;
    else {
        chop_st.r_src = chop_slot(mute_st.pad) >= 0 ? chop_tab.src : mute_st.pad;
        chop_st.r_n = chop_st.m_n;
        chop_st.r_mode = 1;
    }
#if CHOP_FULL
    chop_st.go = 1;
#endif
}
/* The menu's display (MARK blinking, REC too while there is something to confirm): the knob last turned. */
CHOP(show) static void mute_show(void) {
    int g = mute_st.g[mute_st.pad];
    const char *s = g ? show_num('M', g) : STR_OFF;
    if (chop_st.mk == 1) s = chop_st.m_mode ? chop_eq_s : STR_OFF;
    if (chop_st.mk == 2) s = show_num('C', chop_st.m_n);
    R_SHOWS(s, 1);
    R_LED(LED_MARK, 2);
    R_LED(LED_REC, chop_pend() ? 2 : 0);
}
/* Play page event hook (pev_stub), before chromatic mode's and Roland's. SHIFT + MARK opens the menu for the
   current pad; the MARK press that opens or closes it and its release are taken (Roland would start or end setting
   the pad's start / end points with them). In the menu: knobs are its own (CTRL 1: mute group OFF, then 1..10;
   CTRL 2 / CTRL 3: chop mode); MARK closes it (the chop setting not confirmed); REC, while it blinks, confirms the
   chop setting and closes it, press and release taken (Roland would open the sampling page); CANCEL while SHIFT and
   MARK are still held from opening it turns chop mode off and closes it (as SHIFT + TIME/BPM + CANCEL does for
   chromatic mode); the edited pad plays as usual; any other pad or button (REC too when it doesn't blink) closes it
   first; releases and SHIFT: Roland's. mute_st.eat: the releases still owed to the menu (EAT_MARK, EAT_REC). */
#define EAT_MARK 1
#define EAT_REC  2
CHOP(ev) int mute_page_event(void *page, struct event *e, evfn orig) {
    int id = e->id, pad, bit = id == BTN_MARK ? EAT_MARK : id == BTN_REC ? EAT_REC : 0;
    if (e->type == 0 && (mute_st.eat & bit)) {
        mute_st.eat &= (unsigned char)~bit;
        if (!e->val) return 0;                      /* a new press instead: the release went to another page */
    }
    if (mute_st.open) {
        if (e->type != 0) {
            if (e->type == 1 && id <= 2) {
                int v = e->val < 0 ? 0 : e->val;
                if (id == 0) {
                    unsigned char *gp = &mute_st.g[mute_st.pad], g = (unsigned char)((v * 11) >> 7);
                    if (*gp != g) { *gp = g; mute_st.dirty = 1; }
                } else chop_knob(id, v);
                chop_st.mk = (unsigned char)id;
                mute_show();
            }
            return 0;
        }
        if (e->val && id != BTN_SHIFT) {
            int off = id == BTN_CANCEL && R_HELD(BTN_SHIFT) && R_HELD(BTN_MARK);
            if (id == BTN_MARK || off || (id == BTN_REC && chop_pend())) {
                if (id != BTN_MARK) chop_confirm(off);
                mute_close();
                mute_st.eat |= (unsigned char)bit;  /* off: MARK is still down, and its release is owed already */
                return 0;
            }
            if (!(id >= 1 && id <= 12 && R_GET(P_BANK, -1) * 12 + id - 1 == mute_st.pad)) mute_close();
        }
    } else if (e->type == 0 && e->id == BTN_MARK && e->val) {
        if (R_HELD(BTN_SHIFT) && (pad = cur_pad()) >= 0) {
            mute_st.pad = (unsigned char)pad;
            mute_st.open = 1;
            mute_st.eat |= EAT_MARK;
            chop_open();
            mute_show();
            return 0;
        }
    }
    return chr_page_event(page, e, orig);
}

#if CHOP_FULL
/* Note handler's play request (chr_request, sample task), a pad press or a MIDI note on the SP's own channel: a pad
   of the chopped bank above its slices doesn't play, as in a chromatic bank only its keys play (pattern playback
   isn't asked). 1: drop it, as Roland's request drops a pad with no sample. */
CHOP(shut) int chop_shut(int pad) {
    if (!chop_live()) return 0;
    pad -= chop_tab.bank * 12 + chop_tab.n;
    return (unsigned)pad < (unsigned)(12 - chop_tab.n);
}

/* ---- the slices (sample task) */
/* Speed (0), mute group (1) and pan (2) of n pads from `first`: read into v, or written from it. */
CHOP(tabs) static void chop_tabs(int put, s8 (*v)[12], int first, int n) {
    int i;
    for (i = 0; i < n; i++) {
        int p = first + i;
        if (put) {
            vari_tab.e[p].pos = v[0][i]; mute_st.g[p] = (unsigned char)v[1][i]; pan_tab.v[p] = v[2][i];
        } else {
            v[0][i] = vari_tab.e[p].pos; v[1][i] = (s8)mute_st.g[p]; v[2][i] = pan_tab.v[p];
        }
    }
    if (put) { vari_dirty_ms = 1; mute_st.dirty = 1; pan_tab.dirty = 1; }
}
/* Cut the source's sample, between its start and end points, into n equal slices: sh[i] = its entry with the
   slice's points (multiples of 4 bytes from the start point, the last one ending on the end point), GATE on, LOOP
   off. The source's entry is read from Roland's table itself, which always holds the pad's own sample. Returns 0
   if the pad is empty or a slice would be shorter than CHOP_MIN; sh = 0 only asks. */
CHOP(plan) static int chop_plan(int src, int n, unsigned char (*sh)[32]) {
    const u32 *e = (const u32 *)(PADINFO + src * 32);
    u32 s = e[2], t = e[3], u, base, rem, a, b;
    int i, k;
    if (e[1] <= 512 || t <= s) return 0;
    u = (t - s) >> 2;
    base = (u32)R_DIV((int)u, n);
    rem = u - base * (u32)n;
    if (base < CHOP_MIN) return 0;
    if (!sh) return 1;
    for (i = 0, a = s; i < n; i++, a = b) {
        u32 *d = (u32 *)sh[i];
        b = i + 1 < n ? s + ((base * (u32)(i + 1) + (u32)R_DIV((int)(rem * (u32)(i + 1)), n)) << 2) : t;
        for (k = 0; k < 8; k++) d[k] = e[k];
        d[2] = a; d[3] = b;
        sh[i][18] = 0; sh[i][19] = 1;
    }
    return 1;
}
/* A pad's head buffer: stop the pad if it plays (as the mute groups do), close its file as Roland's own close
   does, but leave the pad's PAD_INFO entry alone (Roland's close resets it). An unloaded pad doesn't play. */
CHOP(unload) static void chop_unload(int pad) {
    int *h = (int *)(HEADBUF(pad) + HB_FILE);
    if (R_PLAYING(pad)) chr_stop(pad);
    if (h[0] >= 0) { R_CLOSE(h[0]); R_CLOSE(h[1]); }
    h[0] = h[1] = -1;
}
/* The bank goes back to its own pads: Roland's pointers to its own table, the pads' own speed / group / pan; their
   head buffers are loaded in the next steps. */
CHOP(remove) static void chop_remove(void) {
    struct chop *t = &chop_tab;
    int i, first = t->bank * 12;
    for (i = 0; i < t->n; i++) {
        chop_unload(first + i);
        PADPTR[first + i] = (unsigned char *)PADINFO + (first + i) * 32;
    }
    chop_st.ready = 0;
    t->on = 0;
    chop_tabs(1, t->real, first, t->n);
    chop_st.tb = t->bank;
    chop_st.todo |= (1u << t->n) - 1;
}
/* Roland's pointers for the slices' pads, to our entries. Also after Roland's PAD_INFO save, which points every
   pad back at its own table (reval_stub). */
CHOP(point) void chop_repoint(void) {
    struct chop *t = &chop_tab;
    int i;
    if (!chop_live()) return;
    for (i = 0; i < t->n; i++) PADPTR[t->bank * 12 + i] = t->sh[i];
}
/* The table (bank, source, slices, entries, cur) is complete: the slices take their pads. */
CHOP(place) static void chop_place(void) {
    struct chop *t = &chop_tab;
    int i, first = t->bank * 12;
    for (i = 0; i < t->n; i++) chop_unload(first + i);
    chop_st.ready = 1;
    t->on = 1;
    chop_repoint();
    chop_tabs(1, t->cur, first, t->n);
    chop_st.tb = t->bank;
    chop_st.todo |= (1u << t->n) - 1;
}
/* A request (chop_st.go). 1 = done something this step; 0 = pads of another bank still have to load first. */
CHOP(apply) static int chop_apply(void) {
    struct chop *t = &chop_tab;
    int go = chop_st.go, src = chop_st.r_src, n = chop_st.r_n, b = go == 1 ? chr_bankof(src) : t->bank, i;
    if (go == 1 && chop_st.r_mode && !chop_plan(src, n, 0)) { chop_st.go = 0; return 1; }   /* can't: as it was */
    if (chop_st.ready) chop_remove();
    if (go == 1 && !chop_st.r_mode) { chop_st.go = 0; return 1; }
    if (chop_st.todo && chop_st.tb != b) return 0;
    chop_st.go = 0;
    if (go == 1) {
        t->bank = (unsigned char)b; t->src = (unsigned char)src; t->n = (unsigned char)n;
        t->fp = pad_fp(src);
        chop_plan(src, n, t->sh);
        chop_tabs(0, t->real, b * 12, n);
        for (i = 0; i < n; i++) {               /* the slices start with the source's speed, group and pan */
            t->cur[0][i] = vari_tab.e[src].pos; t->cur[1][i] = (s8)mute_st.g[src]; t->cur[2][i] = pan_tab.v[src];
        }
    }
    chop_place();
    return 1;
}
/* One pad's head buffer. A slice: Roland's load of the source pad opens the source's file in this buffer and
   checks it; then the buffer is given the slice's pad and filled again, from the slice's points. Any other pad:
   Roland's load, if the pad has a sample. While a slice loads, a failure must not make Roland reset a PAD_INFO
   entry (chop_reset). */
CHOP(load) static void chop_load_pad(int pad) {
    unsigned char *buf = HEADBUF(pad);
    if (chop_slot(pad) >= 0) {
        chop_st.guard = 1;
        if (R_LOADPAD(buf, chop_tab.src) && *(int *)(buf + HB_FILE) >= 0) {
            buf[HB_PAD] = (unsigned char)pad;
            R_FILLHEAD(buf);
        }
        buf[HB_PAD] = (unsigned char)pad;
        chop_st.guard = 0;
    } else {
        const unsigned char *e = PADPTR[pad];       /* Roland's own "has a sample" test (0x0C0903D4) */
        if (e && *(const u32 *)(e + 4) > 512) R_LOADPAD(buf, pad);
    }
}
/* Roland's MARK command handler (cmd_stub): our argument = one step of our work, anything else is Roland's. */
typedef int (*cmdfn)(unsigned char *ev);
CHOP(cmd) int chop_cmd(unsigned char *ev, cmdfn orig) {
    int i;
    if (ev[6] != (CHOP_ARG >> 8) || ev[7] != (CHOP_ARG & 0xFF)) return orig(ev);
    chop_st.posted = 0;
    if (vari_need_load || chop_st.need) return 0;   /* PAD_INFO was reloaded: the tick starts over first */
    if (chop_st.go && chop_apply()) return 0;
    if (!chop_st.todo) return 0;
    for (i = 0; !(chop_st.todo >> i & 1); i++) ;
    chop_st.todo &= ~(1u << i);
    chop_load_pad(chop_st.tb * 12 + i);
    return 0;
}

/* ---- keeping Roland off the hidden pads (sample task) */
/* Roland resets a pad's PAD_INFO entry, in its own table, by the pad's number (reset_stub: the two calls in the
   head buffer's close, taken after a bad file header, a region shorter than a block or a read error). For a
   slice's pad that entry is the hidden pad's: not reset. The slice just stays unloaded. */
typedef void (*padfn)(int pad);
CHOP(reset) void chop_reset(int pad, padfn orig) {
    if (chop_st.guard || chop_slot(pad) >= 0) return;
    orig(pad);
}
/* Roland's delete (erase_stub: both delete commands) erases the file named after the pad: not for a slice's pad
   (the hidden pad's file) nor the source's (the slices play it). */
CHOP(erase) void chop_erase(int pad, padfn orig) {
    if (chop_live() && (chop_slot(pad) >= 0 || pad == chop_tab.src)) return;
    orig(pad);
}
/* Roland's copy and exchange workers (xcopy_stub / xexch_stub, pads in params 60 / 61) move the files named after
   the pads: refused (1 = failed) with a slice's pad, and exchange with the source's. */
CHOP(xop) int chop_xop(int (*fn)(void), int exch) {
    int i, p;
    if (chop_live())
        for (i = 0; i < 2; i++) {
            p = R_GET(60 + i, -1);
            if (chop_slot(p) >= 0 || (exch && p == chop_tab.src)) return 1;
        }
    return vari_xop(fn, exch);
}

/* ---- saving (100 ms tick) */
CHOP(sum) static u32 chop_sum(void) {
    const u32 *w = (const u32 *)&chop_tab;
    u32 s = 0;
    int i;
    for (i = 0; i < (int)(sizeof chop_tab / 4); i++) s = ((s << 1) | (s >> 31)) ^ w[i];
    return s;
}
/* The table read from the card, n bytes with its checksum behind it. 0: not a table we wrote (missing, short,
   damaged), or no chopped bank in it. 1: a chopped bank whose source no longer holds the sample it was made with.
   2: it fits the card's pads (the slices' entries were made from that sample, so their points are inside it). */
CHOP(valid) static int chop_valid(int n, u32 sum) {
    const struct chop *t = &chop_tab;
    if (n != (int)sizeof *t + 4 || t->magic != CHOP_MAGIC || sum != chop_sum() || t->on != 1 || t->bank > 9 ||
        t->n > 12) return 0;
    return t->fp && pad_fp(t->src) == t->fp ? 2 : 1;
}
/* Every 100 ms (tick_stub), around the other tables' tick. After Roland (re)loaded PAD_INFO it has every pad on
   its own entry again: read CHOP.BIN and ask the sample task for its bank. Then: pass on what is to do, notice a
   source whose sample changed, and write the file about 1 s after the table last changed (slices edited with
   Roland's START/END/LEVEL, their speed / group / pan).
   Two guards. Until the first page is shown this is the other tables' tick and nothing else: the tick task runs
   from power-on, but the task that starts the UI first runs the card updater (0x0C0F127C), so every bit of chop
   mode, here and in the sample and UI tasks, only ever runs after the unit had its chance to take an update file.
   And CHOP.BIN waits for Roland's own PAD_INFO load (load_stub stores 2), not the first tick's start-up load: read
   against an empty table it would look like a bank whose source is gone. */
CHOP(tick) int chop_tick(int ret, int ms) {
    struct chop *t = &chop_tab;
    int load;
    u32 s;
    if (vari_need_load == 2) chop_st.need = 1;
    if (!CURPAGE) return mute_tick(ret, ms);
    load = chop_st.need;
    if (load) { chop_st.go = 0; chop_st.todo = 0; chop_st.ready = 0; }
    ret = mute_tick(ret, ms);
    if (load) {
        int n = file_io(chop_path, 0, t, sizeof *t, &s, 4), v = chop_valid(n, s);
        chop_st.need = 0;
        if (v == 2) chop_st.go = 2;
        else {
            /* a chopped bank that can't be any more: its pads' own speed / group / pan back (the other files hold
               the slices' values for them) */
            if (v == 1) chop_tabs(1, (s8 (*)[12])t->real, t->bank * 12, t->n);
            t->magic = CHOP_MAGIC;
            t->on = 0;
        }
        chop_st.sum = chop_sum();
        chop_st.dirty = v == 1;                     /* written off: the card must say so too */
        return ret;
    }
    if (chop_st.ready && !chop_st.go) {
        chop_tabs(0, t->cur, t->bank * 12, t->n);
        if (pad_fp(t->src) != t->fp) { chop_st.r_mode = 0; chop_st.go = 1; }
    }
    if (chop_st.posted && ++chop_st.posted > 30) chop_st.posted = 0;      /* 3 s: lost, post again */
    if ((chop_st.go || chop_st.todo) && !chop_st.posted) { chop_st.posted = 1; R_POSTMARK(0, CHOP_ARG); }
    /* A bank just chopped: CHOP.BIN goes to the card before the other files, which then hold the slices' speed /
       group / pan in place of the pads' own (kept in CHOP.BIN). Turned off: after them. */
    s = chop_sum();
    if (s != chop_st.sum) { chop_st.sum = s; chop_st.dirty = t->on ? 250 : 1; }
    if (due(&chop_st.dirty, ms)) file_io(chop_path, 1, t, sizeof *t, &chop_st.sum, 4);
    return ret;
}
#endif
