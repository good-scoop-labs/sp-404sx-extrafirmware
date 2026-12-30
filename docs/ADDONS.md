# Add-ons

An add-on is a file on the SD card that adds a function to EXTRAfirmware without a new firmware file. This page is the
specification, for people who write add-ons. The interface itself is `sdk/addon.h`, which the firmware includes too.

**Status: API 0.1, provisional.** The host is in every release from v2.50 on. It can still change: an add-on
built for 0.x needs one rebuild for 1.0. The first add-on is [NORM](NORM.md); its source is in `addons/norm/`.

## What makes a good add-on

A tool you open, use and close. Not something that shapes sound or keeps time while you play: if the file is missing,
everything you saved must still sound the same.

## For users

- Put the file in a folder named `EXTRA` at the top of the card, and switch the unit on. The names are read once, at
  power-on.
- **SHIFT + the add-on's button** on the play page opens it: RESAMPLE, SUB PAD or REC, whichever it names. The same button
  again closes it and opens the next add-on with that button, if there is one.
- **SUB PAD held at power-on:** no add-on is loaded.
- Up to 4 add-ons. Only install add-ons from people you trust: they run with full control of the unit.
- No add-on runs before the unit has looked for a firmware update on the card. So a bad one can't block an update: hold
  SUB PAD, or take the file off the card.

## The file

Big-endian, a multiple of 4 bytes: a 44-byte header (`struct xad_hdr`), the image (code, then data), the relocation list.

| Offset | Field | |
|---|---|---|
| 0 | `magic` | `0x58414401` |
| 4 | `size` | the file's size in bytes |
| 8 | `sum` | makes the 32-bit sum of all the file's words 0 |
| 12 | `major`, `minor` | the API it needs, a byte each |
| 14 | `nrel` | entries of the relocation list (16 bits) |
| 16 | `image` | bytes of code and data |
| 20 | `mem` | memory it needs: image + bss, at least `size` - 44, at most 65,536 |
| 24 | `entry` | the entry function's offset in the image |
| 28 | `hooks` | bit n: call me for hook n |
| 32 | `name` | 8 characters, padded with 0 |
| 40 | `version` | 16 bits |
| 42 | `button`, 0 | the launch button: 0 SUB PAD, 32 REC, 33 RESAMPLE; anything else: none |

The relocation list is `nrel` 16-bit numbers of words in the image. The host adds the load address to each of those words.

**Loading.** The host keeps the first 32 names in `/EXTRA` of at most 12 characters, without folders and names that start
with a dot. It opens them in the folder's order until 4 add-ons are loaded. A file is passed over, and its memory given
back, if:
- the magic or the major is another one, or the minor is later than the host's;
- a size isn't a multiple of 4, or doesn't fit the others; the entry is odd or outside the image;
- there isn't enough memory, or the file is shorter than `size`;
- the sum isn't 0, or a relocation is outside the image;
- `H_INIT` answers < 0.

Then the memory after the image is 0, and the block stays where it is until the unit is switched off.

## The hooks

One function: `int addon_main(int hook, long a, long b)`.

| Hook | When | Task | Arguments | Answer |
|---|---|---|---|---|
| 0 `H_INIT` | once, after loading | tick, card locked: don't use it | `a`: `struct xad_api *` | < 0: don't use me |
| 1 `H_TICK` | every 100 ms, open or not | tick; **the only one that may use the card** | `a`: ms | 0 |
| 2 `H_OPEN` | your button was pressed with SHIFT | UI | `a`: the page | > 0: you are open |
| 3 `H_EVENT` | open: any event of the play page | UI | `a`: page, `b`: `struct event *` | 1 |
| 4 `H_REFRESH` | open: draw; nothing else does | UI | `a`: page | 1 |
| 5 `H_PAD` | open: a pad is about to play | sample task: be short | `a`: kind << 8 \| pad, `b`: velocity | > 0: it doesn't |
| 6 `H_MSG` | a message to the play page, open or not | UI | `a`: page, `b`: its 16 bytes | > 0: it was for me |
| 7 `H_CLOSE` | `a` = 1: another one is to open, or your button again | UI | `a` | < 0: closed, >= 0: busy |
| | `a` = 0: the play page is gone | tick | `a` | you are closed, whatever you answer |

- **While you are open, any answer < 0 means "I am done"**, from every hook. You are closed then, and `H_CLOSE` doesn't
  come. Turn your lights off first.
- The `hooks` bits decide about `H_TICK` and `H_MSG`. An add-on with a launch button needs all of `XAD_FOCUS`; without a
  button it is never opened.
- Answer 0 for a hook you don't know: later minors add some. `H_TICK` = 2 and `H_EVENT` = 0 are reserved.
- `H_PAD` gets every kind of note: panel (6), MIDI (3), pattern (2). You decide which ones you stop. In a chromatic bank
  the pad is the bank's source, whichever key was played. SHIFT + SUB PAD
  plays nothing, so it never gets there.
- The launch press and its release are the host's: you don't see them. An open mute menu is closed before you open.
- `H_MSG` is offered to the add-ons in the order they were loaded, until one takes it. Byte 3 is the message's number.
- **The launch button blinks while you are open.** You draw that yourself, in `H_REFRESH`, and turn it off when you close.
- **Three tasks call you,** and one can interrupt another in the middle of a call. What they share is `volatile`, and only
  one side writes each word. `H_TICK` goes on after a close, so card work can be finished or undone there. The page can go
  away (`H_CLOSE`, 0) while another hook of yours is still running.

## What the host promises

For one API major:
1. The file format and the loading steps.
2. Each hook's number, arguments, task and answers. New hooks only with a new minor. A button is never taken off the list.
3. Roland's 1.07 routines and data outside the published areas behave as on the stock unit when you call them.
4. Every release comes with its `addon-map.json`, and the changelog says when it claims something a registered add-on uses.

Not promised: any address, memory layout or state of ours, or the format of our settings files.

## What an add-on must keep to

1. Only Roland 1.07 addresses (`sdk/roland107.h` has the usual ones), and what the hooks hand you. No address of ours, no
   assumption about where you are loaded.
2. Never write a patch site, an area or the memory in `addon-map.json`. Other words of Roland's you change: only while you
   are open, put back before you are closed, and named with `--writes`.
3. The card only in `H_TICK`, between `R_LOCK(14)` and `R_UNLOCK(14)`.
4. More memory from `R_MALLOC`; give it back when you close. Keep stack frames small: the tick task has 4 KB in all.
5. SH-2A instructions only, no floating point. No `/` or `%` on numbers the compiler doesn't know: use `R_DIV`.
6. Your own files only.
7. `H_INIT` leaves nothing behind if it answers < 0: your memory is gone then.

## Building one

You need this repository and GCC and binutils for `sh4-linux-gnu` (docs/DEVELOPMENT.md). Start from `sdk/example/example.c`:

```
python3 sdk/addon_pack.py sdk/example/example.c -o EXAMPLE.BIN --map addon-map.json
```

`--map` is the file that comes with the firmware release: `docs/addons/addon-map.json`, in the repository at the
release's tag. Without it the tool takes your last own firmware build's.

One line in the source fills in the header:

```c
XAD_ADDON("EXAMPLE", 1, XAD_BTN_RESAMPLE, XAD_FOCUS | XAD_HOOK(H_TICK));
```

The tool compiles with the firmware's own flags and writes `EXAMPLE.BIN` for the card and `EXAMPLE.json`: the name, the
version and every address of the unit it found. It stops with a reason at an undefined symbol, a pointer that isn't on a
4-byte border, an instruction off the firmware's list, or an address that is ours.

## Compatibility

Your `NAME.json` can go into `addons/registry/`, by pull request. From then on every firmware build checks its own areas and
patch sites against it and stops if one of them hits an address you use. So a clash is found before a release, not by your
users.

## Known limits

- The host can't contain an add-on: a bad one can crash the unit or damage files on the card.
- The tool and the registry see addresses that are in the file as constants. One your code computes, or the compiler makes
  from a neighbouring one, isn't seen.
- The card is read once, at power-on. A card put in later: switch the unit off and on.
- Names longer than 12 characters are passed over, and so are files after the first 32.
- Only the play page. The TIME/BPM, pattern and resampling pages have no hooks yet.
- An add-on can't read or change our own settings (speed, pan, mute group, chromatic, chop).
- Card speed from the tick isn't measured yet: how much one `H_TICK` may read without disturbing the audio is open.
