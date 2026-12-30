/* SP-404SX/A EXTRAfirmware: the add-on interface, API 0.1 (provisional). The specification is docs/ADDONS.md.
   One file for both sides: add-ons include it, and so does the host (src/firmware/core/addon.c). */
#ifndef XAD_ADDON_H
#define XAD_ADDON_H

#define XAD_MAGIC 0x58414401u          /* "XAD" and the file format's number */
#define XAD_MAJOR 0                    /* the API: the host takes files of its own major and of its minor or below */
#define XAD_MINOR 1
#define XAD_MEM_MAX 0x10000u           /* the most memory (code, data and bss) one add-on gets */

/* The file: big-endian, a multiple of 4 bytes: this header (44 bytes), the image (code, then data), then the
   relocation list (u16 word indexes into the image; the load address is added to each of those words).
   sdk/addon_pack.py writes it. */
struct xad_hdr {
    unsigned magic, size;              /* XAD_MAGIC; the file's size in bytes */
    unsigned sum;                      /* makes the 32-bit sum of all the file's words 0 */
    unsigned char major, minor;        /* the API it needs */
    unsigned short nrel;               /* entries of the relocation list */
    unsigned image, mem;               /* bytes of code + data; memory it needs: image + bss, and at least size - 44 */
    unsigned entry, hooks;             /* the entry function's offset in the image; bit n: call me for hook n */
    char name[8];                      /* for people and tools (0-padded): the host doesn't read it */
    unsigned short version;            /*   ... this too */
    unsigned char button, reserved;    /* the launch button (XAD_BTN_..., with SHIFT); 0 */
};

/* The entry function, the only one the host calls: int addon_main(int hook, long a, long b).
   Return 0 for a hook you don't know. While you have the focus any answer < 0 means "I am done" and gives it back. */
enum {
    H_INIT,      /* once after loading (tick task, card locked: don't use it). a: const struct xad_api *. < 0: don't use me */
    H_TICK,      /* every 100 ms, focus or not (tick task; the only hook that may use the card). a: ms. 2: reserved */
    H_OPEN,      /* your button was pressed with SHIFT (UI task). a: page. > 0: you have the focus */
    H_EVENT,     /* focused: an event of the play page (UI task). a: page, b: struct event *. < 0: done, else return 1 */
    H_REFRESH,   /* focused: draw, nothing else does (UI task). a: page. Return 1 */
    H_PAD,       /* focused: a pad is about to play (sample task: be short). a: kind << 8 | pad, b: velocity. > 0: it doesn't */
    H_MSG,       /* a message to the play page, focus or not (UI task). a: page, b: 16 bytes. > 0: mine, nobody else sees it */
    H_CLOSE,     /* a = 1: close, please (UI task): < 0 closed, >= 0 busy. a = 0: the page is gone, you are closed (tick task) */
};
struct xad_api { unsigned char major, minor; unsigned short host; };   /* the host's API and release (v2.50: 250) */

/* The buttons a header may name. Anything else: no button (never opened; H_TICK and H_MSG still come). */
#define XAD_BTN_SUBPAD   0             /* LED 62 */
#define XAD_BTN_REC      32            /* LED 64 */
#define XAD_BTN_RESAMPLE 33            /* LED 17 */
#define XAD_BTN_NONE     255

/* Once in the add-on: what the pack tool puts in the header. name: at most 8 characters. */
struct xad_info { char name[8]; unsigned short version; unsigned char button, reserved; unsigned hooks; };
#define XAD_ADDON(name, version, button, hooks) \
    const struct xad_info xad_info __attribute__((section(".xadinfo"), used)) = { name, version, button, 0, hooks }
#define XAD_HOOK(h) (1u << (h))
#define XAD_FOCUS (XAD_HOOK(H_OPEN) | XAD_HOOK(H_EVENT) | XAD_HOOK(H_REFRESH) | XAD_HOOK(H_PAD) | XAD_HOOK(H_CLOSE))

#endif
