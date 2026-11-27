<!-- SPDX-License-Identifier: BSD-2-Clause-Patent -->
[中文](README.md)

`erhai-bench cpu 5 8` runs one thread, then eight threads, and reports millions of dependent integer iterations per second (higher is better). This is a microbenchmark, not a general CPU score. Workers start together and print a checksum to retain the workload.

Run `python3 userland/bench/build.py OUTPUT` in the pinned project container with `MACOS_SDK`, `LD` (the project darwin-ld) and `SIGNER` (rcodesign). The Linux target needs aarch64 glibc headers and libraries; Clang discovers the cross GCC toolchain under `/usr`. Outputs are macOS arm64e, Linux aarch64 and `cdhash.txt`. Pass that 20-byte SHA-256 CodeDirectory digest to the existing `trust_bundle` to merge with the original trust cache. Both targets use Clang 21 and `-O2`. Native Ubuntu can also build with `gcc -O2 -pthread erhai-bench.c -o erhai-bench`; do not treat GCC versus Clang as an identical-compiler comparison.

`erhai-bench freq` reads PianoThermal SCMI readback levels or Linux cpufreq sysfs. These are firmware-reported levels, not instantaneous clock measurements.

PianoThermal `kern.erhai_cpu.mode`: 0 restores the boot level, 1 selects a fixed level, 2 enables the load governor (default). `fixed0_khz` and `fixed1_khz` select fixed frequencies; `cap0_khz` and `cap1_khz` set ceilings. Zero means the firmware maximum. Nonzero values round down to available levels, clamping at the lowest level. Thermal protection applies in every mode. Changes apply at the next sample, normally 100 ms, or longer if firmware requires it.

The default governor uses each cluster's busiest core, targets 80% utilization, requests the firmware maximum at 90% utilization, and selects the lowest level when idle. It has no battery profile cap, sustained-level ceiling or delayed downshift. The interval and thresholds are software policy choices, not hardware ratings. Maximum levels come from this device's SCMI table; firmware may still enforce hardware protection.

`erhai-bench frames 10` reads NativeGopDisplay's cumulative `frames-shown` property on macOS, failing explicitly if the display driver does not export it. It counts distinct content after a DPU target has latched at vsync, or after every copy worker has completed its writes to the panel buffer. A return to that buffer also requires a successful target latch. Refresh duplicates, target reshows without a latch, unfinished jobs and failed copies are excluded; a successful retry counts once. This is presentation completion, not completion of a full panel scan. On Linux it prints DRM tracing commands. Count vblank and delivered page-flip events for the same CRTC; vblank is only refresh cadence, and delivery counts require the compositor to request events.

Keep resolution, refresh rate, power, initial temperature, thread count, tool version and interaction script identical. Run each configuration at least three times, retain individual results and report the median. Compare mode=0, mode=2 and Ubuntu with the same compiled workload; record temperatures and frequency readback. Measure frames separately over identical interaction windows, without concurrent CPU stress.
