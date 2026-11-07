# EASEL-1 West Coast voice specification

Status: design specification for the next DSP prototype. This is not implemented FM1 firmware and has not been hardware-validated.

## Design intent

EASEL-1 remains a Music Easel-inspired performance instrument. The West Coast complex oscillator and low-pass gate are the primary identity. East Coast-style filters are optional colour stages, not the organising principle of the instrument.

Hilda by Bram Bos is a useful public design reference because its published documentation describes a complex oscillator, wavefolder, audio-rate modulation, LPG/VCA choice, slope modulation, drone facility and a multi-mode filter. This document translates those ideas into an original EASEL-1 design; it does not copy Hilda's implementation or imply access to its proprietary DSP.

## Proposed signal path

Primary oscillator + modulation oscillator
  -> waveform/timbre shaping
  -> wavefolder (fold amount + symmetry/bias)
  -> optional sub/auxiliary and strike/noise mix
  -> optional character filter
  -> LPG / VCA
  -> output

The exact order of the sub/auxiliary mixer and character filter should remain configurable during listening tests. The default path should preserve the oscillator's harmonic movement into the LPG.

## Complex oscillator

- Primary oscillator: band-limited sine, triangle, saw and pulse; continuous morphing is a later enhancement if CPU permits.
- Modulation oscillator: independent pitch/ratio, with linear FM depth and a separately controlled cross-modulation route.
- Timbre: pre-folder waveform skew/shape control. It should change the shape entering the folder rather than merely act as a post-filter tone control.
- Wavefolder: independent fold amount and symmetry/bias. Symmetry offsets the folding curve and should introduce a useful change in even-harmonic content.
- Sub/auxiliary: independently mixed, with a selectable octave or simple waveform option if resources permit.
- Cross-ring: optional audio-rate interaction between oscillator signals. Keep its depth independent from FM so both can be heard and automated separately.
- Strike/noise: short transient source with pitchable strike component and noise component, independently mixed.

## LPG and contour

Easel LPG is the default voice shaper. It must couple amplitude and brightness rather than behave like a conventional filter followed by an unrelated envelope.

Provide three operating modes:
- LPG: coupled gain and cutoff contours with a vactrol-inspired attack/release response.
- VCA: amplitude contour only; filter brightness remains at its set value.
- Filter: spectral contour only; amplitude remains open.

Provide a triggered contour with independently adjustable rise and fall (slope generator). It can be one-shot or cycling. In one-shot mode it is retriggered by note/strike; in cycling mode it becomes a modulation source. It should be routable to fold amount, FM depth, timbre, filter cutoff and LPG time, with per-destination depth.

Add a drone/bypass control that blends a sustained component around the LPG/VCA. It must not disable the normal LPG voice; it adds a controllable undercurrent for drones and layered percussion.

## Modulation model

- LFO: sine, triangle, ramp and square; rate and depth.
- Slope: triggered rise/fall contour with one-shot and cycle modes.
- Sequencer: per-step pitch, gate, probability and accent; later add per-step modulation values.
- Destinations: pitch, FM depth, cross-ring depth, timbre, fold, symmetry, filter cutoff and LPG decay.
- Modulation amounts should be bipolar where useful and have predictable zero points.

## Character filters

Keep these after the core oscillator/wavefolder as optional colours:
- Easel LPG (default).
- Original MS-20-inspired driven resonant low-pass and high-pass approximations.
- Later ladder-style and Oberheim-inspired options.

Do not claim circuit accuracy. Each mode needs its own response tests and listening comparisons. Do not let filter options displace the LPG from the default signal path.

## Reverb / spatial character

Reverb is a core performance effect, not an afterthought. There is no single canonical reverb circuit that defines every Buchla instrument, so EASEL-1 should target a Buchla-inspired spatial character rather than claim to clone a particular unit.

- Diffuse, dense tail with a slightly unusual/metallic early-reflection character; avoid an obvious spring or small-room sound.
- Long, controllable decay with darkening/damping, pre-delay and continuously variable wet/dry mix.
- Preserve transient definition: the dry strike/pluck remains clear while the reverberant tail blooms behind it.
- Provide a restrained default setting for woody plucks and more extreme long-tail settings for drones, glassy tones and experimental textures.
- Keep the effect stereo where the FM1 output path permits; use a mono-compatible implementation if hardware resources or output routing require it.
- Browser prototype may use a generated convolution impulse as a listening approximation. FM1 firmware must use an embedded-friendly algorithmic diffusion/delay network or a measured/approved impulse implementation, subject to CPU, RAM and licensing review.
- Reverb must be independently bypassable and must not alter the core LPG envelope or dry signal level unexpectedly.

## Drum-screen rule

Every percussion voice remains a complete independent EASEL-1 voice. Each drum stores its own oscillator, timbre, fold, symmetry, FM, cross-ring, sub, strike, modulation, slope, filter, LPG/VCA and drone settings, plus its drum-specific pitch sweep, body/noise, decay, probability and level. No global drum tone control.

A drum preset is a starting patch copied into one selected voice. Editing that voice must not alter any other drum or the synth page's current patch.

## Browser prototype implementation order

1. Add timbre and wavefolder symmetry controls and make both affect the actual audio path.
2. Add LPG/VCA/Filter mode and drone blend; ensure each mode has a distinct, testable response.
3. Add triggered slope rise/fall and cycle mode, initially routed to fold and FM depth.
4. Add cross-ring modulation with conservative default depth.
5. Add these controls to each independent drum patch and its saved state.
6. Add host-side tests for parameter bounds, envelope retrigger, modulation depth at zero, deterministic reset and stable output.

## Acceptance tests

- At zero fold, the folder path is effectively transparent.
- Changing symmetry changes harmonic balance without unexpectedly changing output level.
- Timbre changes the waveform before folding.
- LPG mode couples loudness and brightness; VCA mode changes loudness only; Filter mode changes brightness only.
- Slope one-shot retriggers consistently; cycling mode continues without note retrigger.
- Modulation depth zero is neutral and does not leave residual modulation.
- Drone blend sustains independently but does not prevent normal voice articulation.
- Every drum's patch is independent and persists after reload.
- Browser results are labelled as approximations; FM1 implementation requires fixed-point porting, CPU/RAM measurement and hardware validation.
