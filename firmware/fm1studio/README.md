# EASEL-1 FM1Studio firmware prototype

This directory holds the FM1Studio-targeted EASEL-1 firmware prototype, separate from the browser test bench in `web/`.

## Current prototype

- Version: 1.9
- Entry point: `main.c`
- Project configuration: `fm1project.json`
- Target: M-VAVE FM-1, compiled and tested through FM1Studio
- Controller concept: Oddball-led performance over MIDI channel 1

## Oddball gesture contract

| Gesture / note | Role |
|---|---|
| Tap / Note 0 | Pitched atmospheric voice |
| Shake / Note 1 | Soft, evolving noise texture |
| Twist / Note 2 | Soft, distant-rain noise texture |
| Tilt / CC3 | Filter character |
| Roll / CC4 | Wavefold / harmonic complexity |
| Throw / CC2 | Shimmer and reverb behaviour |
| Shake / CC0 | Gesture intensity / attack emphasis |
| Twist / CC1 | Noise character |

The MIDI note mapping is based on the current FM1Studio prototype and should be verified against the live Oddball MIDI monitor before hardware integration.

## Important status

This is an FM1Studio project, not a verified SLOOP firmware port. No physical FM-1 flash or hardware validation is claimed. The SLOOP baseline build gate in `docs/BASELINE_BUILD_GATE.md` remains in force before production firmware integration.

## Build

Import `main.c` and `fm1project.json` into FM1Studio and compile there. The FM1 target is float-only; keep DSP arithmetic in `float`, not `double`.
