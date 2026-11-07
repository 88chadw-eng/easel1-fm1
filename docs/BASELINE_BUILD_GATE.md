# FM-1 Baseline Build Gate

**Status: blocked by missing vendor build dependencies in the current workspace.** This is a preparation record, not a successful build report.

## Why this gate comes before EASEL-1 DSP work

The SLOOP source tree is the firmware baseline. Before adding the EASEL-1 voice, establish a reproducible, unmodified baseline and retain its build outputs, linker map and test results. Otherwise, later CPU/RAM changes cannot be attributed reliably to the new engine.

## Workspace check (7 November 2026)

The supplied SLOOP source archive is available and extracted for inspection (SHA-256: `5140d19f86b0f5461824447b5174c5217e9bd94577404d63d13d5cf3b39ddbde`). Python 3, a host Clang compiler and Node.js are present. Pillow is also available.

The following FM-1 build dependencies were **not found** in this workspace:

- JieLi pi32v2 / AC79 clang 4.0.1 toolchain (normally installed under `~/.jieli/toolchain`)
- JieLi AC79 SDK checkout
- Required SDK payload files: `cpu/wl82/tools/uboot.boot`, `cfg_tool.bin` and `cfg/eq_cfg_hw.bin`
- Docker and Emscripten are also absent, so neither the documented macOS container route nor the WebAssembly preview route is available here.

The baseline build entry point was invoked as `sh build.sh`; it stopped at its explicit prerequisite check with `no toolchain in /home/oai/.jieli/toolchain`. This confirms the blocker before compilation begins. Consequently, no firmware compilation, package generation, linker map or SDK-dependent host test suite has been run. The host Clang found on PATH is not a substitute for JieLi's target compiler.

## Reproducible baseline procedure

Run this against a clean copy of the SLOOP source, without EASEL-1 modifications:

1. Install the JieLi pi32v2 toolchain (clang 4.0.1) and the AC79 SDK version specified in SLOOP's `BUILDING.md`.
2. Verify that the three SDK payload files listed above exist in the expected SDK paths.
3. Record the exact SLOOP source commit/archive checksum, toolchain version, SDK branch/commit, build flags and host OS.
4. Run `./build.sh` and retain the complete log plus all generated package files.
5. Preserve the linker map and section/memory report. If the current build does not emit a map, identify the supported linker option in the target build scripts and enable it without changing firmware behaviour.
6. Run `tests/run_tests.sh` with the same SDK configuration. Record pass/fail output and the generated regression/CPU baseline files.
7. On an FM-1, install only after confirming the recovery route and accepting the documented installation risk. Capture firmware identity, boot status and target measurements.

## Target profiling matrix

Record both CPU load and memory use for the exact baseline, with the dual-core renderer both enabled and disabled where the build supports it:

- Idle / silence
- One active synth voice
- Typical sequenced performance
- Three active parts
- Full drum activity
- Reverb and delay active
- Worst-case combined performance

The audio path runs at 44.1 kHz stereo with 256-frame half-buffers and 32-sample render blocks. The available audio deadline is therefore tight; measure worst-case behaviour rather than relying on average or host-only timings.

Use a sustained worst-case target of no more than roughly 70–75% of available audio-processing capacity, leaving headroom for transient peaks, MIDI, UI and USB activity. Treat this as an engineering target, not a measured property of the current build.

## EASEL-1 integration rule

Do not import or replace SLOOP engine files until the baseline report exists. Then add one voice-path feature at a time, rerun host regressions, compare target CPU/RAM and profile on hardware. Reuse SLOOP's existing embedded-friendly feedback-delay-network reverb as the first firmware reverb candidate; do not port the browser prototype's generated ConvolverNode implementation.

## Licensing and source hygiene

SLOOP firmware code is GPL-3.0-only, with separately licensed third-party components and assets. Preserve all upstream copyright/SPDX notices and third-party licence files. Do not copy restricted Felucca assets into EASEL-1. Keep the source provenance and licence inventory alongside any imported or adapted code.

## Current decision

**No firmware source has been modified and no FM-1 firmware has been built, flashed or hardware-tested.** The next dependency is access to a correctly installed JieLi toolchain and AC79 SDK, or a build machine that already has them.