# Oddball-led firmware integration

## Goal

EASEL-1 is an Oddball-led, Buchla Music Easel-inspired hauntology instrument for the M-VAVE FM-1. The Oddball is the expressive performance controller; the FM-1 supplies synthesis, sequencing, presets, audio output and display.

## Development layers

1. **FM1Studio prototype** — fast iteration of the existing C firmware and MIDI gesture response.
2. **Browser test bench** — sound-design and interface experiments only; it is not the source of truth for FM1 audio/DSP behaviour.
3. **SLOOP integration** — later port the validated gesture/control architecture and selected DSP into SLOOP's native voice, MIDI, effects and UI systems.

## Gesture roles

- Tap: pitched atmospheric note.
- Shake: soft, evolving noise texture; no unintended LFO or sequencer side effects.
- Twist: softer noise texture with a gradual, distant-rain character.
- Tilt: continuous filter and tonal movement.
- Roll: continuous wavefold/harmonic movement.
- Throw: long-tail shimmer/reverb expression.

Continuous controls should shape active sounds smoothly. Gesture voices should remain independently enveloped and mixed below the main sequence unless intentionally accented. Gesture events must not advance or rewrite the sequence.

## Mode contract

Preserve the two existing performance modes:
- **INTERACT:** Oddball movement can influence the sequence and gesture layer.
- **BALL SOLO:** Oddball controls the independent ball layer; sequence and keyboard remain unaffected.

The GLO button toggles modes. Mode changes must not leave stuck notes, stale gates or runaway modulation.

## Porting rules

- Keep the FM1Studio project separate from `web/`.
- Do not treat Web Audio behaviours (especially ConvolverNode reverb) as portable DSP.
- Reuse SLOOP's embedded-friendly reverb and voice lifecycle where appropriate.
- Port one feature at a time, with host tests and target CPU/RAM profiling.
- Preserve upstream SLOOP licensing and copyright notices.
- Do not flash physical hardware until the exact target build, recovery path and baseline have been verified.

## Immediate next engineering task

Import the FM1Studio 1.9 source pair into this directory, then create a small, explicit Oddball input layer with testable mappings. Confirm the note and CC assignments against Oddball MIDI monitor output before adapting them to SLOOP's MIDI event path.
