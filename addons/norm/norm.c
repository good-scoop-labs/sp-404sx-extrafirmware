/* NORM.BIN: normalize the last pad played: the pad itself, or a louder copy on a free pad.
   Play a pad, SHIFT + RESAMPLE: 0 .. 99 while it reads the sample between its start and end points (RESAMPLE blinks, the
   pads are silent), then the gain it could get in whole dB, G 6 (RESAMPLE steady, the pads play); REC and the bank's free pads
   blink. REC: rEP, this pad; or a free pad: A 5. REC: 0 .. 99 while the louder version is written to /ROLAND/IMPORT/XNORM.WAV or
   .AIF, then Roland's own import puts it on the pad and deletes that file; the pad gets the source's settings. CANCEL steps back.
   Until Roland's import the sample is only ever read.

   python3 sdk/addon_pack.py addons/norm/norm.c -o NORM.BIN          tests: test_norm.c; user's page: docs/NORM.md */
#include "addon.h"
#include "roland107.h"
#include "norm_core.c"

XAD_ADDON("NORM", 3, XAD_BTN_RESAMPLE, XAD_FOCUS | XAD_HOOK(H_TICK) | XAD_HOOK(H_MSG));

#define HEAD   512                                   /* a pad file's header; then 16-bit audio */
#define PIECE  16384                                 /* read on the unit (SPEED.BIN): 3.5 .. 4.4 ms, 11 at worst */
#define MS     24                                    /* R_CLOCK: 24 a ms */
#define NUDGE  4096                                  /* bytes: whole frames, and more than the card position is rounded to */
#define BUDGET (40 * MS)                             /* a tick works until this much time is gone */

enum { MEASURE = 1, WRITE, REST };                   /* what the page asks the tick for (REST: clean up, nothing else) */
enum { BUSY, DONE, FAILED };                         /* how far the tick is with it */
enum { RESULT, CHOSEN, WRITING, IMPORTING, LOST, SETTLING };        /* what the page shows (LOST: no reply from the import) */

/* The page's side (UI task) writes these. A job is a number: what the tick has found counts only while it is the job the
   page wants, so closing and opening again can't mix two samples up. */
static volatile int theirs;                          /* our file is with Roland's import: the tick leaves it alone */
static volatile int want, kind, pad, view;           /* want: 0 closed, else the job */
static int jobs, dest;                               /* jobs so far; the pad it goes to: the source itself, or a free one */
static const char *note; static u32 note_at;         /* a text shown for a while, since when */
static u32 import_at;                                /* when the import was asked for; then, when it was done */
static int moved;                                    /* the start point stands elsewhere */
static char destname[4];
static unsigned char lit[12];                        /* the pads' lights as we have set them */

/* The tick writes these; the page reads the volatile ones, the others only when its job is done. */
static volatile int run, state;                      /* the tick's job and how far it is */
static const char *volatile text;                    /* progress, or why it failed; written whole, then changed over */
static volatile int gain_db = -1;                    /* the result: whole dB; -1: none */
static int src[8];                                   /* the source's settings as they were measured */
static u32 spent;                                    /* how long the writing took */
static int fd = -1, out = -1, made, pos, from, to, big, peak, gain;
static unsigned char *buf;
static char texts[2][4];

static const char dir[] = "/ROLAND/IMPORT";
static const char *const temp[2] = { "/ROLAND/IMPORT/XNORM.AIF", "/ROLAND/IMPORT/XNORM.WAV" };
#define NAME_AT 15                                   /* (where the name starts in them) */

#define SRC_B(o) (((const unsigned char *)src)[o])
#define IS_WAV (SRC_B(21) != 0)

/* ---- the tick: the only side that uses the card */

static void put(char *x, char c, int v) {            /* c, and v in two places (0 .. 99) */
    int t = R_DIV(v, 10);
    x[0] = c; x[1] = t ? '0' + t : ' '; x[2] = '0' + v - 10 * t;
}
static void progress(void) {
    char *x = texts[text == texts[0]];
    put(x, ' ', R_DIV(pos - from, R_DIV(to - from, 100) + 1));
    __asm__ volatile ("" ::: "memory");              /* (the text before the pointer) */
    text = x;
}

static void remove_temp(int i) { if (R_CARDOK() && R_EXISTS(temp[i])) R_DELETE(temp[i]); }       /* lock 14 held */

static void stop(int keep) {                         /* files and memory given back; keep: our file stays (the import takes it) */
    if (fd >= 0 || out >= 0 || (made && !keep)) {
        R_LOCK(14);
        if (fd >= 0) R_CLOSE(fd);
        if (out >= 0) R_CLOSE(out);
        fd = out = -1;
        if (made && !keep) { remove_temp(IS_WAV); made = 0; }
        R_UNLOCK(14);
    }
    if (buf) { R_FREE(buf); buf = 0; }
}

static void failed(const char *t) { stop(0); text = t; state = FAILED; }

/* The source's file, open at `at`, and the buffer. 0: failed. */
static int open_source(int at) {
    char path[64];
    R_PADFILE(path, pad);
    buf = R_MALLOC(PIECE);
    if (!buf) return 0;
    R_LOCK(14);
    if (R_CARDOK()) fd = R_OPEN(path, 1);
    if (fd >= 0 && R_SEEK(fd, at, 0, 0) < 0) { R_CLOSE(fd); fd = -1; }
    R_UNLOCK(14);
    pos = at;
    return fd >= 0;
}

static void start_measuring(void) {
    int frame, i;
    const int *e;                                    /* the pad's settings: +4 data end, +8 start, +12 end point (bytes) */
    from = pos = 0; to = 1;
    gain_db = -1;
    progress();
    R_LOCK(14);                                      /* (a power cut can have left one) */
    remove_temp(0); remove_temp(1);
    R_UNLOCK(14);
    if ((unsigned)pad >= 120) goto none;
    e = (const int *)PADPTR[pad];
    if ((const unsigned char *)e != PADINFO + pad * 32) goto none;     /* a chop slice: another pad's file */
    for (i = 0; i < 8; i++) src[i] = e[i];
    frame = 2 * SRC_B(22);
    if (frame != 2 && frame != 4) goto none;
    from = src[2] < HEAD ? HEAD : src[2];
    to = src[3] < src[1] ? src[3] : src[1];
    if (to <= from) goto none;
    from = HEAD + ((from - HEAD) & -frame);          /* whole frames */
    to = HEAD + ((to - HEAD + frame - 1) & -frame);
    if (to > src[1]) to -= frame;
    if (to <= from) goto none;
    big = !IS_WAV;
    peak = 0;
    if (!open_source(from)) failed("ERR");
    return;
none:
    failed("---");
}

static unsigned char *hp;                            /* writing the temporary file's header: big-endian, little-endian */
static void be(u32 v, int n) { while (n--) *hp++ = (unsigned char)(v >> 8 * n); }
static void le(u32 v, int n) { for (; n--; v >>= 8) *hp++ = (unsigned char)v; }
#define ID(a, b, c, d) be((u32)(a) << 24 | (b) << 16 | (c) << 8 | (d), 4)

static int header(int bytes) {                       /* a plain one, into buf; its length */
    int ch = SRC_B(22);
    hp = buf;
    if (IS_WAV) {
        ID('R','I','F','F'); le(36 + bytes, 4); ID('W','A','V','E');
        ID('f','m','t',' '); le(16, 4); le(1, 2); le(ch, 2); le(44100, 4); le(88200 * ch, 4); le(2 * ch, 2); le(16, 2);
        ID('d','a','t','a'); le(bytes, 4);
    } else {
        ID('F','O','R','M'); be(46 + bytes, 4); ID('A','I','F','F');
        ID('C','O','M','M'); be(18, 4); be(ch, 2); be(bytes >> ch, 4); be(16, 2);
        be(0x400E, 2); be(0xAC440000u, 4); be(0, 4);                   /* 44100 as an 80-bit float */
        ID('S','S','N','D'); be(8 + bytes, 4); be(0, 4); be(0, 4);
    }
    return hp - buf;
}

static int changed(void) {                           /* the source's entry isn't what was measured */
    const int *e = (const int *)PADPTR[pad];
    int i;
    for (i = 0; i < 8; i++) if (e[i] != src[i]) return 1;
    return (const unsigned char *)e != PADINFO + pad * 32;
}

static void start_writing(void) {
    int n, ok = 0;
    from = HEAD; to = HEAD + ((src[1] - HEAD) & -(2 * SRC_B(22)));     /* all of it, not only between the points */
    pos = from; spent = 0;
    progress();
    if (changed()) { failed("ERR"); return; }      /* not the sample that was measured */
    gain = norm_gain(peak);
    if (!open_source(HEAD)) { failed(R_CARDOK() ? "ERR" : "EJC"); return; }
    n = header(to - from);
    R_LOCK(14);
    if (R_CARDOK()) {
        if (!R_EXISTS(dir)) R_MKDIR(dir);
        made = 1;
        out = R_CREATE(temp[IS_WAV]);
        ok = out >= 0 && R_WRITE(out, buf, n) == n;
    }
    R_UNLOCK(14);
    if (!ok) failed(R_CARDOK() ? "FUL" : "EJC");
}

/* One piece: read, and written if it is the copy. 0: the job has ended. */
static int piece(int writing) {
    int n = to - pos < PIECE ? to - pos : PIECE, k = -1;
    R_LOCK(14);
    if (R_CARDOK()) k = R_READ(fd, buf, n);
    R_UNLOCK(14);
    if (k != n) { failed(writing && !R_CARDOK() ? "EJC" : "ERR"); return 0; }
    if (writing) {
        norm_apply(buf, n, big, peak, gain);
        R_LOCK(14);
        k = R_CARDOK() ? R_WRITE(out, buf, n) : -1;
        R_UNLOCK(14);
        if (k != n) { failed(R_CARDOK() ? "FUL" : "EJC"); return 0; }
    } else peak = norm_peak(buf, n, big, peak);
    pos += n;
    if (pos < to) return 1;
    if (writing) stop(1);
    else {
        if (!peak) { failed("---"); return 0; }
        stop(0);
        gain_db = norm_db(peak);
    }
    state = DONE;
    return 0;
}

static void tick(void) {
    int w = want;
    if (w != run) {
        int k = kind;
        stop(theirs);
        state = BUSY;
        if (w) {
            if (k == MEASURE) start_measuring();
            else if (k == WRITE) start_writing();
            else state = DONE;
        }
        run = w;                                     /* (last: until now the page waits) */
    } else if (w && state == BUSY) {
        u32 t = R_CLOCK;
        int more, writing = out >= 0;
        do more = piece(writing); while (more && R_CLOCK - t < BUDGET);
        if (writing) spent += R_CLOCK - t;
        if (more) progress();
    }
}

/* ---- the page */

/* The measuring has ended, well or not (what came after it doesn't change its result). */
static int measured(void) { return kind != MEASURE || (run == want && state != BUSY); }
static void job(int k) { kind = k; want = ++jobs; }
static void say(const char *t) { note = t; note_at = R_CLOCK; }

static void lights(int on) {                         /* free pads blink; the chosen one is lit. on = 0: all of ours off */
    int i, v, b = R_GET(P_BANK, 0), open = on && view == RESULT && measured() && gain_db > 0 && !R_GET(P_PROTECT + b, -1);
    for (i = 0; i < 12; i++) {
        v = on && view != RESULT ? dest == b * 12 + i : open && !R_HAS(b * 12 + i) ? 2 : 0;
        if (v != lit[i]) R_LED(LED_PAD1 + i, v);     /* (only what changes: a pad that plays has its light from Roland) */
        lit[i] = (unsigned char)v;
    }
}

static int close(void) {
    want = 0; view = RESULT; note = 0;
    lights(0);
    R_LED(LED_REC, 0); R_LED(LED_RSM, 0);
    return -1;
}

static int sliced(void) {                            /* pads of the source's bank play another pad's file (chop mode's slices do) */
    int p = 12 * R_DIV(pad, 12), i;
    for (i = 0; i < 12; i++, p++) if (PADPTR[p] && (const unsigned char *)PADPTR[p] != PADINFO + p * 32) return 1;
    return 0;
}
static const char *refuses(int p) {                  /* why nothing may go to pad p, or 0 */
    return R_GET(P_PROTECT + R_DIV(p, 12), -1) ? "PRT" : p == pad && sliced() ? "---" : (p == pad ? changed() : R_HAS(p)) ? "ERR" : 0;
}

/* The file is written: Roland's import, as its own page asks for it. */
static void import(void) {
    const char *no = refuses(dest);
    if (no) { say(no); view = CHOSEN; job(REST); return; }
    view = IMPORTING; import_at = R_CLOCK; theirs = 1;
    R_SHOWS(destname, 1);                            /* (before the post: Roland's task takes over there and then) */
    R_LOOP_OFF();                                    /* no tick, no auto-save, until import_ends */
    R_DOTS_ON();
    R_POSTING(1);
    R_STOPALL();
    R_PSET(P_NAME, (int)(long)(temp[IS_WAV] + NAME_AT), -1);
    R_PSET(P_DEST, dest, -1);
    R_POST(IS_WAV ? CMD_IMPWAV : CMD_IMPAIF, T_FILE, 0, 0, 0);
    R_POSTING(0);
}
static void import_ends(void) { R_DOTS_OFF(); R_LOOP_ON(); }

static void tempo(void) {
    R_PSET(P_ORIG, src[6], dest);
    R_PSET(P_MOD, src[7], dest);
    R_PSET(P_SYNC, SRC_B(23), dest);
}
static void settings(void) {                         /* the source's, for the copy (the import has set its own) */
    const int *e = (const int *)PADPTR[dest];
    if (e[1] == src[1]) { R_PSET(P_START, src[2] - HEAD, dest); R_PSET(P_END, src[3] - HEAD, dest); }     /* (it adds the header) */
    R_PSET(P_LEVEL, SRC_B(16), dest);
    R_PSET(P_LOFI, SRC_B(17), dest);
    R_PSET(P_LOOP, SRC_B(18), dest);
    R_PSET(P_GATE, SRC_B(19), dest);
    R_PSET(P_REV, SRC_B(20), dest);
    tempo();
}

static int message(const unsigned char *m) {
    int r = m[4];
    if ((view != IMPORTING && view != LOST) || m[0] != 0xA4 || m[3] != (IS_WAV ? CMD_IMPWAV : CMD_IMPAIF) || (m[2] != 1 && m[2] != 2 && m[2] != 4)) return 0;
    import_ends();
    theirs = 0;
    if (m[2] == 1) {
        settings();
        /* The pad itself: it had a sample of the same length. Where the firmware keeps audio of a pad in memory (a POL bank's source) it
           starts over only when it sees another file handle, start or length: so the start stands a little later for a moment. */
        moved = dest == pad;
        if (moved) R_PSET(P_START, src[2] - HEAD + NUDGE, dest);
        view = SETTLING; import_at = R_CLOCK;
        return 1;                                    /* (Roland's page does nothing with this message) */
    }
    if (dest == pad && changed()) settings();        /* only its saving failed: the new sample is there */
    say(r == 4 ? "UNS" : r == 19 ? "EJC" : r == 20 ? "PRT" : "FUL");
    if (dest == pad) { view = RESULT; job(MEASURE); }        /* what the pad holds now: never the gain twice */
    else { view = CHOSEN; job(REST); }
    return 1;                                        /* (either job deletes our file) */
}

static void choose(int p) {
    int b = R_DIV(p, 12);
    dest = p; view = CHOSEN;
    put(destname, 'A' + b, p - 12 * b + 1);
}

/* A start or end point that is set makes Roland load the pad again, and that estimates the tempo anew: so the tempo comes last,
   when that is over. now: no time left (the page goes). */
static int settle(int now) {
    if (!now && R_CLOCK - import_at <= 600 * MS) return 1;             /* (our firmware looks every 100 ms) */
    if (moved) {                                     /* the start point as it was */
        R_PSET(P_START, src[2] - HEAD, dest);
        moved = 0; import_at = R_CLOCK;
        if (!now) return 1;
    }
    tempo();
    R_PSET(P_CURPAD, dest, -1);
    return close();
}

static int button(int id) {                          /* a press. < 0: done */
    int p;
    if (view == IMPORTING || view == SETTLING) return 1;      /* Roland's job can't be stopped */
    if (id == BTN_CANCEL) {
        note = 0;
        if (view == RESULT || view == LOST) return close();
        if (view == WRITING) { view = CHOSEN; job(REST); }
        else view = RESULT;
        return 1;
    }
    if (view >= WRITING || !measured() || R_HELD(BTN_SHIFT)) return 1;
    if (id >= BTN_BANK && id < BTN_BANK + 5) {
        lights(0);                                   /* (the lights are the next bank's from here) */
        view = RESULT; note = 0;
        R_BANKSEL(id - BTN_BANK);
        if (gain_db > 0 && R_GET(P_PROTECT + R_GET(P_BANK, 0), -1)) say("PRT");
    } else if (id >= 1 && id <= 12 && gain_db > 0) {
        p = R_GET(P_BANK, 0) * 12 + id - 1;
        if (R_HAS(p)) return 1;                      /* it has a sample: it plays, it can't be chosen */
        note = 0;
        if (refuses(p)) { say("PRT"); return 1; }
        choose(p);
    } else if (id == BTN_REC && view == RESULT && gain_db > 0) {       /* this pad: asked first */
        const char *no = refuses(pad);
        if (no) { say(no); return 1; }
        note = 0;
        choose(pad);
    } else if (id == BTN_REC && view == CHOSEN) {
        const char *no = R_PTNRUNS(0, 0) ? "PTN" : refuses(dest);
        if (no) { say(no); return 1; }
        note = 0;
        view = WRITING;                              /* (from here nothing plays) */
        R_STOPALL();
        job(WRITE);
    }
    return 1;
}

static int draw(void) {
    static char g[4];
    int mine = run == want, s = mine ? state : BUSY;
    if (view == SETTLING && settle(0) < 0) return -1;
    if (view == WRITING && s == DONE) import();
    else if (view == WRITING && s == FAILED) { say(text); view = CHOSEN; }
    else if (view == IMPORTING && R_CLOCK - import_at > 30000 * MS + 8 * spent) {       /* no reply: longer than it can take */
        import_ends(); view = LOST;                  /* it can only be closed; a late reply is still taken */
    }
    if (note && R_CLOCK - note_at > 1500 * MS) note = 0;
    if (gain_db >= 0) put(g, 'G', gain_db);
    R_SHOWS(view == LOST ? "ERR" : note ? note : view == CHOSEN && dest == pad ? "REP" : view == CHOSEN || view == IMPORTING || view == SETTLING ? destname : view == RESULT && measured() && gain_db >= 0 ? g :
            mine && text ? text : "  0", 1);
    R_LED(LED_RSM, view < WRITING && measured() ? 1 : 2);
    R_LED(LED_REC, view == CHOSEN || (view == RESULT && measured() && gain_db > 0 && !sliced()) ? 2 : view >= WRITING && view != LOST);
    lights(1);
    return 1;
}

int addon_main(int hook, long a, long b) {
    switch (hook) {
    case H_TICK: tick(); return 0;
    case H_OPEN: {
        int i;
        for (i = 0; i < 12; i++) lit[i] = 0;
        pad = R_GET(P_CURPAD, -1);
        view = RESULT; note = 0; theirs = 0;         /* (a file left from before goes now) */
        job(MEASURE);
        return 1;
    }
    case H_EVENT: {
        const struct event *e = (const struct event *)b;
        return e->type == 0 && e->val ? button(e->id) : 1;
    }
    case H_REFRESH: return draw();
    case H_PAD: return view >= WRITING || !measured();      /* silent while it works */
    case H_MSG: return message((const unsigned char *)b);
    case H_CLOSE:
        if (view == IMPORTING) {
            if (a) return 1;                         /* busy */
            import_ends();
        }
        return view == SETTLING ? settle(1) : close();
    }
    return 0;
}
