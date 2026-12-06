# Development

## How it works

The SP-404SX runs a Renesas SH-2A (big-endian). Roland's update file `sp404sx_up.bin` is an LZSS-compressed
program image (757,748 bytes, loaded at `0x0C080000`) with a 16-bit checksum and a version tag; the
SP-404SX's own updater copies it to flash. EXTRAfirmware adds code to that image and hooks a few places:

| Area | What |
|---|---|
| `0x0C080400`–`0x0C0807FF` | Free 1 KB above vector 255: entry stubs, TIME/BPM page UI |
| `0x0C089EF4`–`0x0C08A35F` | Roland's hidden PAD_INFO debug dump (reclaimed): resampler and fill wrapper |
| `0x0C0EB5A0`, `0x0C0A9558` | Two unreferenced Roland routines: persistence code; ratio table and file path |
| Factory test pages | Test mode disabled at boot; methods of CPageTestDevice / Midi / LED reused for varispeed, methods of most other test pages (and the helper block after the CPageTestSw constructor) for chromatic mode, mute groups and pan (runs of a page's methods, and helper functions called only by them); each slot pointed at its page's `return 0` method |
| CPageSmplEdit (TIME/BPM page) | Event and display hooks; light and refresh mode ranges include the CTRL 3 view |
| 10 CSmplCharge vtables | `fill()` wrapped: asks Roland's fill for `ratio ×` the frames and resamples them (linear interpolation) |
| Version text (`0x0C0F1142`, `0x0C0F115A`, `0x0C0F116C`) | Version screen shows `2.30` |
| PAD_INFO load / 100 ms auto-save | Load and save `VARISPD.BIN` and `CHROMA.BIN` (and, through the tick below, `MUTEGRP.BIN` and `PAN.BIN`) alongside Roland's pad settings |
| Pad copy / exchange worker literals | Varispeed moves with the sample when Roland's copy / exchange succeeds |
| Play request literal, pad start / release pointers | Chromatic mode: keys (and empty pads) play the source pad at the key's pitch |
| CPagePlay event / enter / refresh slots | Chromatic mode: SHIFT + TIME/BPM gesture, `C.ON` on the play page |
| Note handler literal, MIDI gate literals | Chromatic MIDI channels; MIDI notes play and start resampling at `RDY` / `REC` |
| HOLD's GATE lookup literal | HOLD latches every key of a chromatic bank |
| TIME/BPM LED (`0x0C0CBF12`) | TIME/BPM blinks in the chromatic menu |
| CPagePlay event / refresh stubs (retargeted) | Mute groups: SHIFT + MARK menu on the play page, MARK blinking |
| Pad start pointer (chromatic hook) | Mute groups: a pad starting stops the other pads of its group |
| CPageSmplEdit event stub (retargeted) | Pan: SHIFT + START/END/LEVEL menu (TIME/BPM page mode 10) |
| CPageSmplEdit enter / refresh slots (`0x0C12F404`, `0x0C12F42C`) | Pan: START/END/LEVEL blinks, TIME/BPM off in the pan menu |
| `fill()` wrapper stubs (retargeted) | Pan: the far channel turned down after varispeed (`pan_fill`) |
| Voice start literals (`0x0C0942A4`, `0x0C0945C0`, `0x0C09468C`) | Pan: a panned mono pad starts as a two-channel voice; chromatic poly: a fresh start of a `POL` source takes its note's pitch and key |
| 100 ms tick, copy / exchange stubs (retargeted) | `MUTEGRP.BIN` and `PAN.BIN` saved and following the sample |
| Factory test pages' vtable block (`0x0C12F6B0`–`0x0C1303BB`), CPageTestVer methods 2–3, CPageTestMidi methods 0–1 (`0x0C0CDD88`), dead helpers `0x0C0C01CC`, `0x0C0BDAA8`, `0x0C0BDC4C` | Chop mode: code, the slices' PAD_INFO entries |
| Forward feeders' card read literal (`0x0C091498`) | Chromatic poly: a `POL` source's voice seeks to its own next chunk before each read (its notes share the pad's file handle), or gets it from its bank's RAM cache |
| Block-fill drain's block maker literal (`0x0C09511C`) | Chromatic poly: after a `POL` note's block, the sample task's main loop leaves the drain (its epilogue `0x0C094E5E`, event 2048 raised again) so notes and releases get their turn |
| `play_pad` at `0x0C084974` / `0x0C0849E2` (called and jumped into, not patched) | Chromatic poly: a `POL` key starts its voice without stopping the source's other voices |
| CPageTestMidi methods 3–4, CPageTestExtract methods 1 and 3–4, dead helpers `0x0C0BDA98`, `0x0C0BD794`, `0x0C0BF7EC` | Chromatic poly: code space |
| Dead block `0x0C0BD85C`–`0x0C0BDA97` around 12 pool words live code still loads (kept byte for byte; `POOL_HOLES` in build.py) | Chromatic poly: code space |
| Factory test mode's flash tests `0x0C0EFA3C`–`0x0C0EFF3F` around 3 pool words the function before them loads (kept byte for byte; `POOL_HOLES`) | Chromatic poly: code space (the POL cache) |
| Factory test pages' helpers after chopw `0x0C0C02A8`–`0x0C0C042B` (with their pool; `POOL_HOLES`) | Chromatic poly: code space (reverse reads) |
| Reverse feeders' reverse read and seek literals (`0x0C092184`, `0x0C092440`, `0x0C09279C`; `0x0C092188`, `0x0C092794`) | Chromatic poly: a `POL` source's reverse note keeps its own file position and reads cached pieces from RAM |
| Roland's block-fill queue `0x0C094B3C` (called, not patched) | Chromatic poly: a `POL` key's voice start makes 2 blocks, the rest is queued |
| Roland's heap start word (`0x0C138F50`, raised by 4 KB) | RAM for the three chop slots, the speed and pan tables, the per-voice resampler and pan state (cleared on the first tick after the first page is shown; no pad starts before it) |
| Head buffer close's reset literal, delete's erase literals, MARK command literal, the PAD_INFO save's call to its table check | Chop mode: Roland kept off the hidden pads; our work run in Roland's sample task |
| FAT open's open-file lookup literal (`0x0C0D6D68`) | Chop mode: a slice may open its source's file while it is already open |
| Copy worker's file name literal (`0x0C087D68`) | Chop mode: COPY of a slice copies its source's file |

`src/tools/build.py` documents every patch site; `docs/DEV_NOTES.md` has the reverse-engineering log.

## Layout

```
Dockerfile                    Linux build environment (SH cross compiler, Python, Node)
patch.py                      user patcher (Python, no packages)
docs/index.html               web patcher (GitHub Pages)
docs/patcher-core.js          patch logic shared by the page and the Node check
docs/extrafirmware-patch.js   release patch data (generated)
src/firmware/                 extra.c (the one C file compiled: includes the rest in order), roland.h (Roland's
                              addresses and ids), stubs.S (entry stubs), gen_ratio.py (knob table)
src/firmware/core/            tick.c, store.c (settings files), voice.c, audio.c (fills, resampler, pan gain),
                              pages.c (hooked page entries), ui.c
src/firmware/feat/            vari, chroma, poly, mute, pan, chop (.c; their state in .h)
build/                        build products: link.ld (from build.py's AREAS / PLACEMENT), objects, extra.elf, ratio.c, ...
src/tools/build.py            builds sp404sx_up.bin from the official file and src/firmware, with safety checks
src/tools/sp404fw.py          update container: unpack, pack, minimal-change repack (splice)
src/tools/make_patch_data.py  writes docs/extrafirmware-patch.js from a build
src/tools/check_web_patch.js  runs the web patcher's code in Node and compares results
src/tools/check_web_page.js   optional browser test of the page (Playwright)
src/tools/sh.py, deadcode.py  research tools (disassembly, unreferenced-code finder; need capstone)
src/tools/deadclosure.py      research: Roland code left with no reference by our areas, transitively (on a built file)
src/tools/deaddata.py         research: read-only data that only reclaimed code pointed to (on the official file)
src/tools/placement_poc.py    research: rebuilds the code with placement from a table and compares every section
src/tools/same.sh             restructure check: rebuilds and compares with the recorded hashes ("same" or a list)
src/tests/                    host tests for the C code (run_tests.sh)
official/                     put Roland's sp404sx_up.bin here (gitignored)
```

## Setup (PyCharm or any editor)

- Python 3.8+ interpreter, no packages needed except `capstone` for the research tools (`pip install capstone`).
- Mark `src/tools` as a Sources Root (the scripts import `sp404fw` from there).
- Put Roland's official `sp404sx_up.bin` in `official/` (gitignored).
- The host tests need a C compiler (gcc/clang); the build needs an SH cross compiler. The packaged one is
  Linux-only: use Linux, WSL on Windows, or the `Dockerfile` on macOS/Windows. On macOS you can also build
  GCC and binutils for `sh4-linux-gnu` from source and put their `bin` directory on `PATH` (recent releases
  were built that way).

## Building

Needs Python 3.8+ and an SH cross toolchain. On Ubuntu 24.04 (or inside the `Dockerfile` image):

```
sudo apt install gcc-sh4-linux-gnu binutils-sh4-linux-gnu
python3 src/tools/build.py official/sp404sx_up.bin -o out/sp404sx_up.bin
```

The code is compiled for SH-4 without FPU (`-m4-nofpu -mb -Os`, plus the size flags `SIZE_FLAGS` in build.py for
everything but the audio path), and every generated instruction is checked
against an SH-2A allow-list. Release v2.00 was built with GCC 13.3.0 (Ubuntu 13.3.0-6ubuntu2~24.04), v2.10, v2.11, v2.12, v2.20 and v2.30 with GCC 13.3.0 /
binutils 2.42 built from source on macOS (it rebuilds v2.00 byte-identical); another
compiler version can produce a different (but equally valid) file, so the release is defined by the patch
data and its SHA-256, not by rebuilding.

`build.py` refuses anything but the official 1.07 file (MD5 `96a4e2622738acd48cbbbfc667ebcfe5`) and checks,
before writing:
- each patch site holds the expected stock bytes;
- nothing in Roland's code branches into, points into or loads constants from the reused areas;
- every changed byte lies inside a planned patch area;
- the file re-decodes to the new image and its checksum and tag are valid.

The packer keeps Roland's compressed stream and rewrites only the tokens that touch changed bytes, so the
file differs from Roland's as little as possible.

## Tests

```
sh src/tests/run_tests.sh                                            # host tests (gcc; ASan/UBSan)
node src/tools/check_web_patch.js official/sp404sx_up.bin out/sp404sx_up.bin  # web patcher vs build
python3 patch.py official/sp404sx_up.bin -o /tmp/p/sp404sx_up.bin && cmp /tmp/p/sp404sx_up.bin out/sp404sx_up.bin
```

The host tests compile `extra.c` for the PC with Roland's functions replaced by mocks:
`test_resampler` (bit-exact against a reference), `test_stress` (randomized, sanitizers), `test_chroma` (chromatic mode), `test_persist`
(`VARISPD.BIN` cases), `test_ui` (TIME/BPM page logic), `test_stream` (card streaming at high speeds),
`test_mute` (mute group menu, choke, `MUTEGRP.BIN`), `test_pan` (pan menu, LEDs, `PAN.BIN`,
stereo and mono pan sound, glide) and `test_chop` (chop menu, REC confirmation, slices, `CHOP.BIN`, the FAT and
copy hooks).

## Releasing

1. Build: `python3 src/tools/build.py official/sp404sx_up.bin -o out/sp404sx_up.bin`.
2. Test the file on hardware.
3. Set `RELEASE` in `src/tools/make_patch_data.py`, then
   `python3 src/tools/make_patch_data.py official/sp404sx_up.bin out/sp404sx_up.bin`.
4. Run the three checks above (and `node src/tools/check_web_page.js official/sp404sx_up.bin` if Playwright
   is installed).
5. Update `CHANGELOG.md`, the version and SHA-256 in `README.md` and `docs/INSTALL.md`, `docs/STATUS.md`, and
   the version shown in `docs/USER_GUIDE.md`, `docs/TROUBLESHOOTING.md`, `docs/index.html`, the version-text
   row above and `.github/ISSUE_TEMPLATE/bug_report.md` (`git grep` the previous version).
6. Commit and tag (`git tag -a vX.YZ`).

Never commit `sp404sx_up.bin` files (stock or built): they are Roland's code. `.gitignore` excludes them.

## GitHub Pages

Live at <https://good-scoop-labs.github.io/sp-404sx-extrafirmware/>.

Settings → Pages → Source: *Deploy from a branch*, branch `main`, folder `/docs`. The page links back to
the repository automatically when served from `<user>.github.io/<repo>/`.
