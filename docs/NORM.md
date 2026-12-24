# NORM: normalize a pad (add-on)

**Step N1: it only measures.** It shows how much louder a sample could get, and writes nothing to the card.

1. Copy `NORM.BIN` into the folder `EXTRA` at the top of the card, and switch the unit on.
2. Play a pad, then press **SHIFT + RESAMPLE**. RESAMPLE blinks and the display counts from 0 to 99 while it reads the sample.
   The pads are silent meanwhile; what already sounds goes on.
3. RESAMPLE stays lit and the display shows the result. The pads play again.
4. **CANCEL**, or SHIFT + RESAMPLE again, closes it, also while it measures.

| Display | Meaning |
|---|---|
| `G 6` | the sample can get 6 dB louder (whole dB, rounded down) |
| `G 0` | it is at full level already |
| `---` | nothing to measure: an empty pad, a chop slice, or silence |
| `Err` | the card or the memory failed |

- It measures between the pad's start and end points. A loud click you trimmed away doesn't count.
- It measures the pad you played last before opening it. For another pad: close it, play the pad, open it again.

To compare with a computer: `python3 addons/norm/check.py /Volumes/CARD` prints what it should show for every pad. It only reads.
