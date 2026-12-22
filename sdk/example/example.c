/* The example add-on: a start for your own, and what the host is tested with. SHIFT + its button opens it; it counts the
   entries of the card's /LIBRARY folder and shows EVN, ODD, or ERR if there is no such folder; pad 1 blinks and its
   button blinks; the pads are silent; CANCEL or SHIFT + the button closes it. It changes nothing on the card.

   python3 sdk/addon_pack.py sdk/example/example.c -o EXAMPLE.BIN                    (SHIFT + RESAMPLE)
   python3 sdk/addon_pack.py sdk/example/example.c -o EXAMPLE2.BIN -D EX_BUTTON=0    (SHIFT + SUB PAD) */
#include "addon.h"
#include "roland107.h"

#ifndef EX_BUTTON
#define EX_BUTTON XAD_BTN_RESAMPLE
#endif
#define EX_LED (EX_BUTTON == XAD_BTN_SUBPAD ? LED_SUB : EX_BUTTON == XAD_BTN_REC ? LED_REC : LED_RSM)
#define LED_PAD1 49

XAD_ADDON("EXAMPLE", 1, EX_BUTTON, XAD_FOCUS | XAD_HOOK(H_TICK));

/* Three tasks call an add-on, and one can interrupt another: what they share is volatile, and only one side writes each
   word. The page's side asks (asked), the tick answers (answered = the question it has done, show = what it found). */
static volatile int asked, answered;
static const char t_wait[] = "...", t_even[] = "EVN", t_odd[] = "ODD", t_err[] = "ERR";
static const char *volatile show = t_wait;

static unsigned char entry[520];                     /* one folder entry, as Roland's own reads */

static void count(void) {                            /* the tick: the only place that may use the card */
    int fd, n = 0;
    R_LOCK(14);
    fd = R_OPEN("/LIBRARY", 1);
    if (fd >= 0) {
        while (R_READ(fd, entry, sizeof entry) >= 0) n++;
        R_CLOSE(fd);
    }
    R_UNLOCK(14);
    show = fd < 0 ? t_err : n & 1 ? t_odd : t_even;
}

static void lights(int v) { R_LED(EX_LED, v); R_LED(LED_PAD1, v); }

int addon_main(int hook, long a, long b) {
    switch (hook) {
    case H_TICK: {
        int q = asked;
        if (q != answered) { count(); answered = q; }
        return 0;
    }
    case H_OPEN:
        asked++;
        return 1;                                    /* the focus is ours */
    case H_EVENT: {
        const struct event *e = (const struct event *)b;
        if (e->type == 0 && e->id == BTN_CANCEL && e->val) { lights(0); return -1; }     /* done */
        return 1;
    }
    case H_REFRESH:
        R_SHOWS(asked == answered ? show : t_wait, 0);
        lights(2);
        return 1;
    case H_PAD:
        return 1;                                    /* nothing plays while it is open */
    case H_CLOSE:                                    /* (a = 1: please, a = 0: the page is gone) never busy */
        (void)a;
        lights(0);
        return -1;
    }
    return 0;                                        /* H_INIT, and every hook we don't know */
}
