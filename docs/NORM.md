# NORM: normalize a pad (add-on)

**Download: [`NORM.BIN`](https://good-scoop-labs.github.io/sp-404sx-extrafirmware/addons/NORM.BIN)** (SHA-256
`87fcde46fefc148bccbeba8e64376064a7efef9c12f4f37f518476ed3c1c3240`). It needs EXTRAfirmware v2.50 or later.

It shows how much louder a sample could get, and makes it that loud: the pad itself, or a copy on a free pad.

**Replacing a pad can't be undone. Keep a backup of your card, and don't switch the unit off or take the card out while the dots
blink** (what to do if it happens: below).

## Measure
1. Make a folder `EXTRA` in the root of the card, copy `NORM.BIN` into it, and switch the unit on with that card.
2. Play a pad, then press **SHIFT + RESAMPLE**. RESAMPLE blinks and the display counts from 0 to 99 while it reads the sample.
   The pads are silent meanwhile; what already sounds goes on.
3. RESAMPLE stays lit and the display shows the result, `G 6` for 6 dB. The pads play again. REC and the free pads of the bank blink.

## This pad
4. Press **REC**. The display asks `rEP` (replace).
5. Press **REC** again. All sound stops, the display counts from 0 to 99, then shows the pad with blinking dots while Roland's own
   import puts the louder sample there.
6. NORM closes. The pad keeps all its settings: start and end points, level, lo-fi, loop, gate, reverse and tempos, and also its
   speed (CTRL 3), mute group, pan and chromatic mode.

## Or a copy on a free pad
4. Press a blinking pad. The display shows it, `A 5`, and REC blinks. For another bank, press its BANK button first
   (again: F to J). Pads with a sample just play.
5. Press **REC**. The copy is made the same way, and is the current pad afterwards. Your sample is not changed.
6. The copy has the source's Roland settings. Its speed, mute group and pan are those of a fresh pad.

**CANCEL** goes back one step. While it counts it stops, and your sample is as it was. While the dots blink it has to wait.
SHIFT + RESAMPLE closes NORM, except while the dots blink.

| Display | Meaning |
|---|---|
| `G 6` | the sample can get 6 dB louder (whole dB, rounded down) |
| `G 0` | it is at full level already: nothing to do |
| `rEP` | replace this pad's sample? REC: yes. CANCEL: no |
| `---` | nothing to measure: an empty pad, a chop slice, or silence. After REC: slices play this sample, see below |
| `Ptn` | a pattern is playing: stop it first |
| `Prt` | the bank is protected |
| `FUL` | the card is full (or it was taken out during the import). It needs twice the sample's size free for a moment |
| `EJC` | the card was taken out |
| `Err` | the card or the memory failed, or the pads changed meanwhile |

- It measures between the pad's start and end points. A loud click you trimmed away doesn't count; it is held at full level.
- It measures the pad you played last before opening it. For another pad: close it, play the pad, open it again.
- **Chromatic banks:** it takes the bank's source, whichever key you played. All notes get louder.
- **Chop mode:** normalize a sample before you chop it. While it is chopped it can't be replaced.
- While it writes, the card holds a file `ROLAND/IMPORT/XNORM.WAV` (or `.AIF`). After a power cut one can be left there; NORM
  deletes it the next time it opens. It deletes no other file.

## If the power went off, or the card came out, while the dots blinked
The pad can be empty then. The old sample is still on the card, as a file ending in `.TMP`. **Don't record or import onto that
pad first: that deletes the file.** With the card in a computer that has Python 3 (nothing else to install):
1. Download [rescue.py](https://github.com/good-scoop-labs/sp-404sx-extrafirmware/blob/main/addons/norm/rescue.py)
   ("Download raw file"). `python3 rescue.py /Volumes/CARD` (your card's path; on Windows e.g. `python rescue.py E:\`)
   writes the old sample as an ordinary WAV, `rescued_A7.wav` for pad A7, into the folder you are in. It only reads the card.
2. Copy that file into `ROLAND/IMPORT` on the card, and import it onto the pad on the unit. Every sample is as it was; set the pad's
   settings again.

## Check it on a computer
For this you need the repository (or `addons/norm/check.py` from it) and Python 3. These only read the card:
- `python3 addons/norm/check.py /Volumes/CARD` prints what NORM should show for every pad.
- `python3 addons/norm/check.py /Volumes/CARD A1 BACKUP` compares pad A1, replaced, with A1 in your backup: `BACKUP` is the folder that
  has the backup's `ROLAND` folder in it. Every sample and the settings.
- `python3 addons/norm/check.py /Volumes/CARD A1 A5` compares the copy on A5 with its source A1.
