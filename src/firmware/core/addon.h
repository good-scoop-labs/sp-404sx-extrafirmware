/* SP-404SX/A EXTRAfirmware: the calls into the add-on host (core/addon.c), as the other files make them (one translation
   unit: included by extra.c). Without -DADDON they are nothing, and the build is the same to the byte. */
#define AD_NONE (-2)                    /* ad_focus: no add-on is open (its "done" is always -1) */
#ifdef ADDON
#include "../../../sdk/addon.h"
static int ad_focus(int hook, long a, long b);
static int ad_event(void *page, struct event *e);
static int ad_req(void *q, int kind, int pad, int vel);
static void ad_tick(int ms);
#define AD_EVENT(page, e)          ad_event((page), (e))                /* 1: not ours or Roland's */
#define AD_REFRESH(page)           ad_focus(H_REFRESH, (long)(page), 0) /* AD_NONE: draw as always */
#define AD_REQ(q, kind, pad, vel)  ad_req((q), (kind), (pad), (vel))    /* a play request, unless an add-on takes it */
#define AD_READY()                 (ad_st.done |= 1)                    /* our settings are read: the next tick may scan */
#define AD_TICK(ms)                ad_tick(ms)
#else
#define AD_EVENT(page, e)          0
#define AD_REFRESH(page)           AD_NONE
#define AD_REQ(q, kind, pad, vel)  R_PLAYREQ((q), (kind), (pad), (vel))
#define AD_READY()                 ((void)0)
#define AD_TICK(ms)                ((void)0)
#endif
