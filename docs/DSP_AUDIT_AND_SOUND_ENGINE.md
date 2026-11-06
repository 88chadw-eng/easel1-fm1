# EASEL-1 DSP audit and sound-engine direction

Audit basis: supplied SLOOP/Felucca source archive, inspected 6 November 2026. This is a source-level audit, not a successful FM1 build or hardware test.

## Findings in SLOOP worth reusing

### Existing analogue voice

`firmware/src/eng_analog.c` is the most relevant starting point. It already provides:

- two band-limited oscillators with saw, square, triangle, sine and PWM waveforms;
- oscillator detuning and mix;
- noise source and drive;
- filter cutoff modulation and keyboard tracking;
- low-pass, band-pass and high-pass outputs from a trapezoidal state-variable filter;
- per-voice oscillator phase, filter state and noise state.

It is a much closer fit to the EASEL-1 voice than importing a large desktop synthesizer engine. Its current presets are conventional subtractive / bass-oriented examples, not a Buchla complex oscillator or low-pass gate.

### DSP primitives

`firmware/src/dsp.c` contains fixed-point oscillator helpers (`osc_sine`, `osc_saw`, `osc_pulse`, `osc_tri`), a soft clipper, state-variable filter coefficient calculation and low-pass processing. The analogue engine's filter state is held in the voice state array. These are useful integration landmarks.

### Integration landmarks to inspect next

- `firmware/src/engines.c`: engine registration and dispatch.
- `firmware/src/voice.c`: voice allocation, note lifecycle and rendering.
- `firmware/src/params.c`: parameter definitions and modulation mapping.
- `firmware/src/seq.c`: sequencer timing and step events.
- `firmware/src/audio.c`: audio callback and processing budget.
- `firmware/src/ui_input.c`, `ui_draw.c`, `ui_menu.c`: panel interaction and display.

Do not replace the analogue engine wholesale. First prove the EASEL voice as an isolated engine or an isolated render path, then connect it through the existing registration and voice lifecycle.

## Hilda-informed West Coast direction

See `docs/WEST_COAST_ENGINE_SPEC.md` for the full signal-path and acceptance specification. The Hilda reference strengthens the design around pre-folder timbre shaping, fold symmetry, independently routable audio-rate modulation, a triggered/cycling slope generator, explicit LPG/VCA/filter modes and a controllable drone blend. These are design targets, not claims about existing firmware or the current browser prototype.

## Proposed EASEL-1 voice

1. **Complex oscillator:** two phase-coherent, band-limited oscillators; independent pitch/range; FM and cross-modulation; wavefolding; sub/auxiliary source; optional noise transient.
2. **LPG:** a coupled amplitude and brightness contour. A short strike excites the voice; a vactrol-inspired response controls both loudness and spectral closing. Provide pluck, damped, sustained and ringing behaviours.
3. **Filter alternatives:** Easel LPG remains the default voice-shaping behaviour. Add an MS-20-inspired resonant LP/HP option with input drive and a 12 dB character. Add ladder-style and Oberheim-inspired modes later as optional colours.
4. **Modulation:** LFO, envelope and sequencer CV destinations for pitch, FM depth, fold, cutoff and LPG time.
5. **Performance:** five-step sequencer, touch keyboard and MIDI, with per-step pitch/gate and later probability/accent.

The initial sound-design benchmark is a woody, hollow pluck: short excitation, restrained FM, modest fold, fast LPG opening and a smooth vactrol-like decay. The instrument should remain recognisably Easel-like rather than becoming a menu of unrelated vintage emulations.

## Browser prototype 0.2

The public browser test bench now exposes the complex oscillator controls, strike/noise transient, an LPG mode, MS-20 LP/HP approximations, and ladder/Oberheim tonal starting points. It remains a Web Audio experiment. Its filter labels describe intended character, not circuit-accurate emulations; it does not validate the FM1 implementation.

## External code and licensing decisions

- **SLOOP/Felucca:** code is GPL-3.0-only. Preserve copyright/SPDX headers and comply with corresponding-source obligations for distributed derivatives. Asset terms are separate; avoid copying restricted panel/icon/sample assets.
- **Faug (Minimoog/FAUST):** potentially useful as a study reference for oscillator mixing and ladder-filter behaviour, but do not import its code until its repository-level and file-level licensing and dependencies are verified, and until a Faust-to-FM1 cost/portability assessment is done.
- **OB-Xd:** do not import the current discoDSP source as an EASEL-1 dependency. Its current licensing/ownership history is not a clean assumption for a firmware derivative; an older GPL fork has separate asset terms. Implement a small original Oberheim-inspired detune/filter colour if needed, or obtain explicit legal clarity first.
- **MS-20:** no third-party circuit-model source has been selected. Implement an original driven resonant filter approximation using the existing fixed-point DSP approach, then compare its response by ear and measurement. Do not copy proprietary Arturia/Korg code or imply circuit accuracy.

## Build and test constraints

The supplied source documents that the JieLi toolchain and AC79 SDK files are external prerequisites. No FM1 build has been claimed. Host-side DSP tests should cover oscillator waveforms, frequency bounds, filter stability at high resonance, LPG envelope monotonicity, clipping bounds and deterministic note-on/reset behaviour. Hardware work must measure CPU, RAM and audio callback headroom before enabling extra oversampling or multiple filter stages.
