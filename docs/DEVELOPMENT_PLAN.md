# EASEL-1 development plan

EASEL-1 is an experimental Buchla Music Easel-inspired instrument project for the M-VAVE FM1, using SLOOP as its firmware foundation.

## Source baseline

The supplied SLOOP archive contains the FM1 hardware abstraction layer, audio/DSP engines, sequencer, MIDI, storage, editor, host tests and browser preview tooling. The upstream build requires the JieLi toolchain and AC79 SDK files; these are not included in the source archive. The existing browser preview can be built separately with a host C compiler, Node.js and Emscripten.

## Design goals

- A performance instrument, not a general-purpose groovebox.
- A complex oscillator voice: primary oscillator plus modulation oscillator, pre-folder timbre shaping, fold amount/symmetry, FM and cross-ring modulation.
- A triggered/cycling slope generator, with modulation destinations across timbre, fold, FM, filter and LPG.
- Explicit LPG/VCA/filter contour modes and a controllable drone blend; LPG remains the default.
- LPG-inspired amplitude/filter response with a pluck-to-sustain character.
- Modulation sources designed for evolving, restrained and generative patterns.
- Five-step sequencer with per-step pitch, gate and probability.
- Touch keyboard and external MIDI performance.
- Cream panel, black typography, orange oscillator, blue modulation and yellow sequencer visual language.

## Development phases

1. **Foundation (current):** preserve the upstream SLOOP tree and licensing; add an independent browser test bench for rapid interaction and sound-design experiments.
2. **DSP prototype:** implement the Hilda-informed West Coast voice specification in `docs/WEST_COAST_ENGINE_SPEC.md`: timbre and wavefolder, symmetry, LPG modes, slope generator, drone blend and cross-ring modulation. Keep each module isolated with host tests before wiring it into the FM1 audio callback.
3. **FM1 integration:** map controls and voice lifecycle into SLOOP's existing audio, parameter, MIDI and UI architecture. Keep changes small and testable.
4. **Sequencer and presets:** implement the five-step performance model and portable preset representation.
5. **Hardware validation:** compile with the correct JieLi toolchain/SDK, test on hardware, measure CPU/RAM and document recovery.

## Important constraints

- The browser test bench is a sound-design prototype, not FM1 firmware and not proof of hardware compatibility.
- Do not replace upstream SLOOP files until the target APIs, audio callback budget and memory constraints have been verified.
- Retain upstream copyright notices and GPL-3.0-only obligations for derived code. Preserve third-party notices and asset-specific terms. See `LICENSE` and `LICENSING.md` in the upstream source.
- Do not distribute firmware images until a successful build and hardware test have been completed.

## Initial acceptance criteria

- Browser prototype runs without a build step in a modern browser.
- Oscillator, modulation, LPG and sequencer controls audibly affect sound.
- Five-step sequencer can be started/stopped and edited while running.
- Presets can be saved and recalled locally.
- DSP modules later added to firmware have deterministic host-side tests.
