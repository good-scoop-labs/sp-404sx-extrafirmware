/* SP-404SX/A EXTRAfirmware: the add-on host (one translation unit: included by extra.c, with -DADDON only; the calls
   into it come with test build A). docs/ADDONS.md is the specification, sdk/addon.h the interface both sides include. */
/* It reads the add-on files of the card's /EXTRA folder once after power-on, puts each into a block of Roland's heap and
   from then on calls its one entry function: every 100 ms, for messages, and, for the one add-on that is open (it has
   the focus), for the play page's events, refresh and pads. Nothing here runs an add-on, or touches the card or the
   heap, before ad_tick has scanned the folder, and that is after the first page was shown (so after Roland's card
   update check) and after our settings were read (chop_tick sets ad_st.done to 1 then). */
#include "../../../sdk/addon.h"

typedef int (*adfn)(int hook, long a, long b);   /* (long: the size of a pointer here and on the PC of the tests) */
#ifndef AD_ENTRY
#define AD_ENTRY(p, off) ((adfn)((char *)(p) + (off)))
#endif
#ifndef AD_HOST
#define AD_HOST 250                              /* the release an add-on is told (v2.50) */
#endif
#define AD_MAX    4                              /* add-ons loaded at once */
#define AD_NAMES  32                             /* files looked at */
#define AD_NAME   14                             /* a kept name: "/", 8.3 and its 0 */
#define DIRENT    520                            /* Roland's folder entry: +0 attributes, +8 the name */
#define AD_NONE   (-2)                           /* ad_focus: no add-on has the focus (its "done" is always -1) */

struct ad { adfn entry; u32 hooks; int button; };
static struct ad ad_m[AD_MAX] SECT(".adram");    /* heap RAM, garbage at power-on: only the first ad_st.n count */
/* In the image, so 0 at power-on, whichever task asks first. focus: the open add-on (0: none), set by the UI task,
   cleared by any task that gets a "done"; done: 1 our settings are read, 2 the folder too; eat: the button + 1 whose
   release belongs to a press the host took. */
static struct { struct ad *volatile focus; volatile unsigned char n; unsigned char done, eat; } ad_st SECT(".cavedata");
static const struct xad_api ad_api SECT(".rodata.mute") = { XAD_MAJOR, XAD_MINOR, AD_HOST };
static const char ad_dir[] SECT(".rodata.mute") = "/EXTRA";

/* Load one file as the next add-on, if it is one (tick task, card locked). */
NOINLINE static void ad_load(const char *path) {
    struct xad_hdr h;
    u32 *p = 0, sum = 0, i, n;
    int fd = R_OPEN(path, 1);
    if (fd < 0) return;
    /* (each size is checked against one already checked, so nothing here can wrap; a size below the header's makes n huge,
       and an image of 0 has no entry) */
    if (R_READ(fd, &h, sizeof h) == (int)sizeof h && h.magic == XAD_MAGIC && h.major == XAD_MAJOR && h.minor <= XAD_MINOR &&
        h.mem <= XAD_MEM_MAX && !((h.size | h.image | h.mem) & 3) && (n = h.size - sizeof h) <= h.mem &&
        h.image <= n && 2u * h.nrel <= n - h.image && h.entry < h.image && !(h.entry & 1) &&
        (p = R_MALLOC(h.mem)) != 0 && R_READ(fd, p, n) == (int)n) {
        for (i = 0; i < sizeof h / 4; i++) sum += ((u32 *)&h)[i];
        for (i = 0; i < n / 4; i++) sum += p[i];
        if (!sum) {
            const u16 *r = (u16 *)((char *)p + h.image);
            for (i = 0; i < h.nrel && r[i] < h.image / 4; i++) p[r[i]] += (u32)p;
            if (i == h.nrel) {
                struct ad *m = &ad_m[ad_st.n];
                for (i = h.image / 4; i < h.mem / 4; i++) p[i] = 0;     /* the bss; the list lay there */
                R_OPURGE((u32)p, h.mem);
                R_IPURGE((u32)p, h.mem);                                /* (the block may have held code before) */
                m->entry = AD_ENTRY(p, h.entry);
                m->hooks = h.hooks;
                m->button = h.button;
                if (m->entry(H_INIT, (long)&ad_api, 0) >= 0) { ad_st.n++; p = 0; }   /* the block is its own for good */
            }
        }
    }
    R_FREE(p);                                                          /* (free(0) does nothing) */
    R_CLOSE(fd);
}

/* The folder: names first, then the files (no file is opened while the folder is). SUB PAD held: no add-ons. */
NOINLINE static void ad_scan(void) {
    unsigned char *e;
    char *names, *d;                                                    /* the kept names; behind the last one */
    int fd, i;
    if (R_KEYNOW(BTN_SUB) || !(e = R_MALLOC(DIRENT + AD_NAMES * AD_NAME))) return;
    names = d = (char *)e + DIRENT;
    R_LOCK(14);
    fd = R_OPEN(ad_dir, 1);
    if (fd >= 0) {
        while (d < names + AD_NAMES * AD_NAME && R_READ(fd, e, DIRENT) >= 0) {
            const char *s = (char *)e + 8;
            if ((*(u32 *)e & 0x10) || *s == '.') continue;              /* a folder, a hidden file */
            *d = '/';
            for (i = 1; i < AD_NAME && (d[i] = *s++) != 0; i++) ;
            if (i < AD_NAME) d += AD_NAME;                              /* (longer than 8.3: not ours) */
        }
        R_CLOSE(fd);
    }
    for (; names < d && ad_st.n < AD_MAX; names += AD_NAME) {
        R_MEMCPY(e, ad_dir, sizeof ad_dir - 1);
        R_MEMCPY(e + sizeof ad_dir - 1, names, AD_NAME);
        ad_load((char *)e);
    }
    R_UNLOCK(14);
    R_FREE(e);
}

/* One hook of the add-on that is open, or AD_NONE. The focus is read once: another task may change it at any moment, and
   it is only cleared if it is still this add-on's. Cleared: it answered < 0, or a forced close (H_CLOSE, 0). */
NOINLINE static int ad_focus(int hook, long a, long b) {
    struct ad *f = ad_st.focus;
    int r = AD_NONE;
    if (f) {
        r = f->entry(hook, a, b);
        if (r < 0 || (hook == H_CLOSE && !a)) { r = -1; if (ad_st.focus == f) ad_st.focus = 0; }
    }
    return r;
}

/* A hook for every add-on that asked for it, open or not (H_TICK, H_MSG). 1: one took the message. */
NOINLINE static int ad_all(int hook, long a, long b) {
    struct ad *m;
    for (m = ad_m; m < ad_m + ad_st.n; m++)
        if (m->hooks >> hook & 1) {
            int r = m->entry(hook, a, b);
            if (r > 0 && hook == H_MSG) return 1;
            if (r < 0 && ad_st.focus == m) ad_st.focus = 0;
        }
    return 0;
}

/* The first add-on from `m` on that named button `id`, or 0. */
NOINLINE static struct ad *ad_find(struct ad *m, int id) {
    for (; m < ad_m + ad_st.n; m++) if (m->button == id) return m;
    return 0;
}

/* SHIFT + launch button `id`: close the open add-on (it may say it is busy), open the first one with that button, or,
   if the open one has it itself, the next. 0: no add-on named it. */
NOINLINE static int ad_launch(int id, void *page) {
    struct ad *f = ad_st.focus, *m = ad_find(ad_m, id);
    if (!m) return 0;
    if (f && f->button == id) m = ad_find(f + 1, id);
    if (ad_focus(H_CLOSE, 1, 0) >= 0) return 1;          /* busy */
    if (mute_st.open) mute_close();
    for (; m; m = ad_find(m + 1, id))
        if (m->entry(H_OPEN, (long)page, 0) > 0) { ad_st.focus = m; break; }
    return 1;
}

/* Every event of the play page, before all else (UI task). 1: the host's or an add-on's. */
NOINLINE static int ad_event(void *page, struct event *e) {
    if (e->type == 0) {
        if (ad_st.eat == e->id + 1) {
            ad_st.eat = 0;
            if (!e->val) return 1;                                      /* (a new press: the release got lost) */
        }
        if (e->val && (e->id == BTN_SUB || (unsigned)(e->id - BTN_REC) <= BTN_RSM - BTN_REC) && R_HELD(BTN_SHIFT) &&
            ad_launch(e->id, page)) { ad_st.eat = (unsigned char)(e->id + 1); return 1; }
    }
    return ad_focus(H_EVENT, (long)page, (long)e) != AD_NONE;
}

/* Every message to the play page (UI task). */
typedef int (*msgfn)(void *page, unsigned char *msg);
NOINLINE int ad_msg(void *page, unsigned char *msg, msgfn orig) {
    return ad_all(H_MSG, (long)page, (long)msg) ? 0 : orig(page, msg);
}

/* Every 100 ms past chop_tick's guards. */
NOINLINE static void ad_tick(int ms) {
    if (ad_st.done == 1) { ad_st.done = 2; ad_scan(); }
    if (*(u32 *)CURPAGE != VT_PLAY) ad_focus(H_CLOSE, 0, 0);
    ad_all(H_TICK, ms, 0);
}

/* Every play request (sample task): the open add-on first. SHIFT + SUB PAD on the play page is a launch button's press
   if an add-on named it: no note. */
NOINLINE static int ad_req(void *q, int kind, int pad, int vel) {
    int r;
    if (chr_st.sub && ad_find(ad_m, BTN_SUB) && R_HELD(BTN_SHIFT) && *(u32 *)CURPAGE == VT_PLAY) return 0;
    r = ad_focus(H_PAD, kind << 8 | pad, vel);
    return r > 0 ? 0 : R_PLAYREQ(q, kind, pad, vel);
}
