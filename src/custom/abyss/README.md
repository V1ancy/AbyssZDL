# Abyss

A delay that turns into a reverb, after the idea of Valhalla Supermassive,
reduced to six knobs. It runs on Cloud's engine: an 8-line feedback delay
network at half rate (22.05 kHz) with five input diffusers and an allpass in
each line. Mode spreads the eight lines; Warp stretches and smears them at
once. Each line's allpass is counted in its length, so a loop is exactly the
mode's time and the Taps grid stays on the beat.

MS-70CDR, Delay group, effect ID 760. File: `dist/Abyss.ZDL` once built.
Not yet tried on the pedal.

## Knobs

| Knob | Range | What it does |
|---|---|---|
| Mode | Echo / Bloom / Deep / Taps | Echo: the lines within 9 % of each other, a repeating echo that blurs a little more on every pass. Bloom: lines spread x0.46 to x1, echoes that grow into a reverb. Deep: lines spread x0.31 to x1, longer allpasses, more smear, slower and wider movement, darker. Taps: a long multitap that melts into a reverb, eight taps every 86 ms up to 690 ms, fed back through the mix |
| Warp | 0–100 | Size and smear together. At 0 short distinct echoes, at 100 a long wash. Turning it bends the pitch like tape. In Taps the length stays at 690 ms and Warp is how far the rhythm melts: at 0 the taps and all their repeats stay on the grid of eighths, around 50 the first passes are still rhythmic and the tail is a reverb by about 3 s, at 100 it blurs from the second pass |
| Fdbk | 0–100 | Gain per pass: a repeat or two at 0, very long at 95. **100 holds** the tail and takes no new sound |
| Tone | 0–100 | Low-pass inside the loop: dark to open. A fixed 100 Hz low cut also sits in the loop so the tail never gets muddy |
| Mod | 0–100 | Movement of the lines: chorus in the middle, detune at the top |
| Mix | 0–100 | Dry/wet |

The input is summed to mono; the wet signal comes out wide (left and right
uncorrelated) through a soft limiter.

## DSP

Same structure and per-sample work as Cloud (declared DSP cost 45): no
pre-delay, no swell, a simpler damping. Memory: about 582 KB of the 705 KB
arena (8 x 16384-sample lines, 8 x 1024 loop allpasses, 5 x 1024 diffusers),
cleared over about 70 callbacks when it loads. Run it alone in a patch or next
to light effects until it has been measured on the pedal.

## Building

    TI_ROOT=/path/to/ti-cgt-c6000_8.5.0.LTS python3 src/custom/abyss/build.py

Writes `dist/Abyss.ZDL` and its thumbnail. The Mode selector's labels are in
`build/selector_metadata.py`. `host.c` runs the same DSP on a computer:

    cc -O2 -DABYSS_HOST -DZV_HOST -Isrc/airwindows/common -Isrc/custom/common \
       -o /tmp/abyss_host src/custom/abyss/host.c src/custom/abyss/abyss.c
    /tmp/abyss_host in.wav out.wav [Mode Warp Fdbk Tone Mod Mix]
