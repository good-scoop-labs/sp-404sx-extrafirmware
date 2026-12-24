# NORM: normalize a pad (add-on)

It shows how much louder a sample could get, and puts a louder copy of it on a free pad (step N2). Your sample is only read,
never changed.

## Measure
1. Copy `NORM.BIN` into the folder `EXTRA` at the top of the card, and switch the unit on.
2. Play a pad, then press **SHIFT + RESAMPLE**. RESAMPLE blinks and the display counts from 0 to 99 while it reads the sample.
   The pads are silent meanwhile; what already sounds goes on.
3. RESAMPLE stays lit and the display shows the result, `G 6` for 6 dB. The pads play again, and the free pads of the bank blink.

## Make the copy
4. Press a blinking pad. The display shows it, `A 5`, and REC blinks. For another bank, press its BANK button first
   (again: F to J). Pads with a sample just play.
5. Press **REC**. All sound stops, the display counts from 0 to 99, then shows the pad with blinking dots while Roland's own import
   puts it there.
6. NORM closes. The copy is the current pad. It has the source's start and end points, level, lo-fi, loop, gate, reverse and tempos.
   Its speed (CTRL 3), mute group and pan are those of a fresh pad.

**CANCEL** goes back one step. While it counts it stops, and nothing is left on the card. While the dots blink it has to wait.
SHIFT + RESAMPLE closes NORM, except while the dots blink.

| Display | Meaning |
|---|---|
| `G 6` | the sample can get 6 dB louder (whole dB, rounded down) |
| `G 0` | it is at full level already: no copy |
| `---` | nothing to measure: an empty pad, a chop slice, or silence |
| `Ptn` | a pattern is playing: stop it first |
| `Prt` | the bank is protected |
| `FUL` | the card is full (or it was taken out during the import). A copy needs twice its size free for a moment |
| `EJC` | the card was taken out |
| `Err` | the card or the memory failed, or the pads changed meanwhile |

- It measures between the pad's start and end points. A loud click you trimmed away doesn't count; in the copy it is held at full level.
- It measures the pad you played last before opening it. For another pad: close it, play the pad, open it again.
- While it writes, the card holds a file `ROLAND/IMPORT/XNORM.WAV` (or `.AIF`). After a power cut one can be left there; NORM
  deletes it the next time it opens. It deletes no other file.

## Check it on a computer
Both only read the card:
- `python3 addons/norm/check.py /Volumes/CARD` prints what NORM should show for every pad.
- `python3 addons/norm/check.py /Volumes/CARD A1 A5` compares the copy on A5 with its source A1: every sample and the settings.
