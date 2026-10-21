# Fazercrush 0.5.4 — DSP review

The selected Filter A and Distort B graphics are applied. All 29 plugin defaults were
checked against the requested INIT. Parameter IDs/order and stored session values are
preserved. (0.5.4 report; the compressor described below was replaced in 0.6.0 - see the
README's "0.6.0 compressor" section.)

| Section | INIT state | Settings |
|---|---|---|
| Distort | On | Tube 25%, Mag 0%, Soften on |
| Filter | Off | Cutoff neutral, Resonance 15%, PRE DIST off |
| Compress | Off | Amount 20%, Smooth |
| Pulse | Off | Amount 50%, Rate 1/4 |
| Space | Off | Amount 25%, Decay 50%, Shape neutral |
| Echo | Off | Slap 0%, Delay 25%, Rate 1/4 |
| Master | Power on | Trims 0 dB and linked, Width 100%, Mix 100%, Crush → Daze |

The compressor already has makeup gain. It calibrates a static gain around a -12 dBFS
reference peak, with an additional boost rising towards the top of Amount. It does not
match every input's perceived loudness automatically. Punch also lowers the sustained
body by up to 4 dB to keep transient headroom.

Synthetic steady tones, multiple tones and decaying transient trains were tested at
several levels and Amount settings in both modes. At 100% Amount, a loud 997 Hz sine
with peak 0.8 lost about 6.0 dB in Smooth and 10.0 dB in Punch. A quieter sine with peak
0.063 gained about 16.0 and 12.0 dB respectively. These are RMS changes, not LUFS or
measurements of the user's unsupplied program material. More blanket makeup would
over-boost quiet input; the existing compensation above 5% Amount is retained.

Two defects were corrected:

- The extra makeup boost previously jumped 1 dB immediately above zero Amount. It now
  enters continuously over 0–5%. The measured zero-to-epsilon step fell from 1.000004 dB
  to 0.000024 dB; settings at or above 5% retain the previous makeup law.
- Exponential bypass fades never reached exact zero promptly, keeping processing and
  compressor state alive at tiny weights. Residues below 1e-12 (-240 dB) now count as
  bypassed. The detector/envelope resets there and on settled power-off. A quiet
  re-enable test now returns unity detector gain instead of carrying reduction.

Repeated filter setting calculations and block compressor timing coefficients are cached.
Expensive painted power-button strands are cached in the editor. Reverb and delay tails
continue processing; no tail truncation, added lookahead, oversampling or buffering was
introduced. Filter coefficients still update at the same rate as before.

The before/after null comparison used mono/stereo signals at 44.1, 48, 96 and 192 kHz,
including parameter movement and routing changes. Away from the intentional compressor
fixes, outputs were bit-identical in these tested cases (largest sample difference zero).
Benchmarks also produced identical accumulated output checksums.

The timing table below uses offline wall time to process 20 seconds of stereo audio at
48 kHz, median of three passes. It is not a DAW CPU meter or a real-time deadline guarantee.
Shared-host timing varies: one-sample tests improved here, while 64-sample results are
mixed. There is no claim of a universal CPU percentage improvement.

| Test | Block size | 0.5.3 | 0.5.4 | Time change |
|---|---:|---:|---:|---:|
| Distort + Soften | 1 | 0.386 s | 0.362 s | -6.3% |
| Distort + Soften | 64 | 0.327 s | 0.345 s | +5.6% |
| Filter + Compress | 1 | 0.449 s | 0.419 s | -6.6% |
| Filter + Compress | 64 | 0.386 s | 0.390 s | +1.0% |
| All effects | 1 | 0.554 s | 0.533 s | -3.8% |
| All effects | 64 | 0.499 s | 0.489 s | -2.0% |

Engine allocation counters recorded zero heap allocations inside audio processing.
Buffer clearing on settled power-off remains a one-time operation; target-machine
real-time testing is still needed at the intended DAW buffer size.

Validation passed: JUCE Release build; UI attachments and resizing; all INIT defaults;
state recall; automation stress at 44.1/48/96/192 kHz and multiple block sizes; filter
endpoints/routing; compressor regression tests; hot allocation checks; optimization null
comparison; AddressSanitizer and UndefinedBehaviorSanitizer. No sanitizer memory-access
or undefined-behavior errors were reported. LeakSanitizer could not run in this environment
because it is traced; ASan/UBSan were rerun with leak detection disabled. This is not a
whole-plugin memory leak certification.

Reported plugin latency is **0 samples**. A dry impulse remains at its exact input sample
in mono/stereo tests. Compressor attack/release and effect timing shape the sound without
adding plugin buffering latency. DAW/interface latency is separate. Mac AU/VST3 installation,
DAW behavior and real-time performance remain unverified here.

Reproduce the standalone checks from the project root:

```sh
g++ -std=c++17 -O3 tests/dsp_audit.cpp -o /tmp/fazer-audit
/tmp/fazer-audit strict
g++ -std=c++17 -O2 tests/filter_routing.cpp -o /tmp/fazer-filter
/tmp/fazer-filter
```

The audit accepts `bench 1` or `bench 64` to isolate timing. Raw validation and benchmark
logs are included beside this report.
