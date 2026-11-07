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


## FM1 feasibility audit (source archive review, 7 November 2026)

This is a static review of the supplied SLOOP archive, not a measurement of EASEL-1 on an FM1. It gives a more concrete feasibility picture, but final decisions still require a build with the exact target toolchain and device profiling.

### Hardware/audio constraints found in the source

- Audio is 44.1 kHz stereo (`FS=44100`); the I2S half-buffer is 256 frames, about 5.8 ms. The renderer works in 32-sample (`CTL`) blocks inside the audio interrupt.
- The audio callback has a hard real-time deadline. Any EASEL-1 processing must fit alongside the mixer, existing effects, drums, limiter, USB audio path (when enabled), and any other active parts.
- The supplied source already contains a stereo feedback-delay-network reverb in `firmware/src/fx.c`: two input diffusers, four feedback delay lines, damping and slow modulation. Its reverb line storage is placed in the dedicated `.lowram` section; the design is not starting from zero for spatial effects.
- The source has an existing memory pool and a constrained RAM layout. The separate SLOOP RAM optimisation notes report a 96 KiB main RAM region and a 29 KiB lower SRAM region, with the reverb lines moved into the latter. Those figures describe that optimisation branch/build and must not be treated as a verified budget for this exact EASEL-1 target until the linker map is generated.
- The source includes a second-core render split in its dual-core documentation/code. This is potentially useful headroom, but it is not a licence to assume unlimited DSP: the split is conditional, has shared-state constraints and needs device-side worst-case measurements. The supplied dual-core notes distinguish host-proven rendering from fully profiled device behaviour.
- The source's CPU regression files provide useful host/target baselines, but host instruction counts are not a substitute for measuring the FM1's audio deadline. The target budget file itself notes that some engine functions lack a calibrated budget.

### Feature feasibility: provisional classification

| EASEL-1 feature | FM1 outlook | Implementation approach |
|---|---|---|
| Two oscillators, basic waveforms, sub/noise | High | Reuse fixed-point oscillator primitives; avoid unnecessary oversampling initially. |
| FM and cross-modulation | High to medium | Start with one controlled audio-rate route; benchmark before adding multiple simultaneous routes. |
| Wavefolder, timbre skew and symmetry | Medium | Original fixed-point waveshaping; test aliasing and CPU cost. Prefer modest/no oversampling in the first pass. |
| LPG with coupled amplitude/brightness | High to medium | Lightweight per-voice envelope plus a simple stable filter coefficient update; do not run expensive coefficient maths per sample. |
| Slope generator and LFO | High | Control-rate state updates, interpolated across the 32-sample block where appropriate. |
| MS-20-inspired LP/HP character filter | Medium | Reuse/adapt existing SVF primitives and add restrained drive; resonance stability and CPU must be measured. |
| Ladder and Oberheim-inspired alternatives | Medium to low as a full set | Treat as later optional modes; one active filter model at a time, not several cascaded models. |
| 16-step sequencer, MIDI and preset state | High | Mostly control/event processing; compact parameter storage. Keep UI drawing out of the audio interrupt. |
| Independent full EASEL voice per drum | Low to medium | Most expensive scope multiplier. First target a small fixed number of voices and measure worst-case polyphony; share immutable tables, not mutable voice state. |
| Reverb | High as an adaptation; low as a new convolution engine | Reuse and tune the existing SLOOP FDN reverb first. Do not port the browser's generated convolution impulse to the FM1. Make its send/return and memory use explicit. |
| Stereo output | High | Existing stereo mixer/effect path already exists; verify the chosen voice/effect routing. |

### Key correction to the reverb plan

The browser prototype's generated ConvolverNode is only a listening mock-up. The firmware should not add a second independent reverb by default. The SLOOP source already has a suitable embedded-friendly stereo FDN reverb. The next firmware investigation should expose or adapt its existing send, decay/damping and mix controls for the EASEL voice, then listen and measure whether its character meets the intended diffuse, slightly metallic, long-tail target. Only consider changing the algorithm if listening tests show a clear shortfall.

### Next engineering gate

Before importing or rewriting DSP, produce a target build and baseline report for the exact SLOOP commit being used:

1. Confirm the archive's commit/version and dual-core configuration; record compiler and SDK versions.
2. Build the untouched firmware with the JieLi toolchain and AC79 SDK, then retain the linker map, section sizes and firmware image size.
3. Run the upstream host regression and CPU tests; record all target-budget gaps.
4. On an FM1, capture idle, typical and worst-case audio timing/CPU figures with the second core both enabled and disabled, including three active parts, full drums, reverb and delay.
5. Establish a memory/CPU reserve before adding the EASEL voice. As an initial engineering policy, target no more than roughly 70–75% sustained worst-case audio load, leaving headroom for UI, MIDI, USB and transient peaks; revise this only from measured device data.
6. Port one mono/stereo EASEL voice as an isolated engine, then add features one at a time with host tests and device profiling.

No FM1 build, flash, or hardware audio validation is claimed by this audit.
