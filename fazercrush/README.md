# Fazercrush

Fazercrush by AS.AUDIO: distortion, filter, compression, tempo-synced pulse, plate reverb and
tape echo in one Fazerdaze inspired multi-effect. JUCE 8, builds AU and VST3 plug-ins for
macOS (universal: Apple Silicon + Intel).

## 0.6.0 compressor

Two characters behind one Amount knob, which drives the signal into a fixed threshold with
built-in makeup:

- **smooth** (LA-2A style, optical): RMS detector, wide soft knee, ~10 ms attack, two-stage
  release (about 0.2 s after a short peak, 2 s or more after sustained compression), gentle
  ratio (about 1.8:1 at 50%, 3:1 at 80%). Clean.
- **punchy** (1176 style, FET): peak detector, hard knee, 0.8 ms attack (the slow end of an
  1176, so the front of the hit gets through), fast release, steep ratio (about 4:1 at 50%,
  12:1 at 80%) and a little FET grit as it works harder.
- **80-100%**: a brickwall stage ramps in on top of either mode; at 100% the output is flat
  regardless of input level. Smooth's detector gains a fast peak sense and its attack drops to
  0.5 ms in this zone (like an opto in limit mode); punchy's attack drops to 0.15 ms ("all
  buttons in"). The limiter follows where the compressor is heading, so it never leaves a hole
  after a transient; brief onset overshoots go to the soft safety clip.
- The two modes are level-matched within about 1 dB on vocal and drum material, and switching
  between them crossfades over 10 ms (click-free when automated).

## 0.7.9

- Updated UI text for distortion models.

## 0.7.8

- AU and VST3 only: the standalone app is no longer built or installed.
- Stronger, crisper border lines on the panels, dividers, buttons and rate steppers.
- Inactive modules fade their borders (halfway) and schematic artwork along with their controls.
- Slightly darker background artwork.
- Installer script fix for current macOS.

## 0.7.7

- Builds are now truly universal (Intel + Apple Silicon) and run on macOS 11 or later.

## 0.7.6 — sharing

- After building, run `./installer/make-installer.sh` to make `dist/Fazercrush <version>.pkg`
  (universal, macOS 11+). Send it with `dist/How to install Fazercrush.txt`.
- The installer is ad-hoc signed, not Apple-notarized, so friends open it once via
  System Settings > Privacy & Security > Open Anyway (macOS 15+) or right-click > Open (macOS 14 and
  earlier). With an Apple Developer ID, set DEV_ID_APP, DEV_ID_INSTALLER and NOTARY_PROFILE
  (see the top of the script) for an installer that opens with no warning.
- Installing the .pkg on the build Mac puts a second copy in /Library alongside the build's
  ~/Library copy; remove one so the host doesn't list Fazercrush twice.

## 0.7.5

- Final background artwork; crush / daze panels are outline-only (no navy tint).

## 0.7.4

- Bottom-right arrow: any click opens Small / Medium (default, 900 px) / Large.
- Slap low-pass 3.8 kHz.

## 0.7.1

- The plugin never uses the space bar (host play/stop), and clicking a control never takes
  keyboard focus from the host.
- Window size is saved with the session; new instances open at the last size used.
- Space mod is slightly richer.

## 0.7.0 space

- Decay reads as reverb time: 0.1 s at 0% up to 15 s at 100%.
- New **clean | mod** switch under Space (automatable; clean in 0.7.0, the Init patch now starts on mod).

## Skin, INIT and routing (0.5.x)

The default editor opens at **900 × 502** logical pixels (Medium), with a 1040 × 580 design
canvas. Click the diagonal arrow in the bottom-right corner for Small (720 × 402), Medium or
Large (1125 × 627). JUCE handles
high-DPI rendering; the smaller initial window does not remove the option to enlarge it.

- Preserved the approved Fazercrush lettering, moved it upward 10 design pixels, and
  extracted the lettering onto a single continuous hazy/grainy background. The AS.AUDIO
  text now draws directly on that background without a rectangular patch.
- Added the five reference module symbols and a matching Space symbol. Symbols are
  native JUCE paths, retaining the approved font, text colour and border weights.
- Removed the master border/title and shortened the footer. Trim knobs show IN TRIM /
  OUT TRIM normally, then their dB values during interaction. WIDTH similarly swaps to %.
- Selected option B pin faders with a softer cyan/violet halo. Tube, Mag, Cutoff, Res,
  all three Amount controls, Decay, Slap and Delay swap their names to values while
  adjusted, then restore the name after a short pause.
- Matched Shape to the Decay knob size and reduced/centred the trim link button.
- Added dry-brush texture to the power icon and a thin-to-thick painted Mix track.
- Tightened the label-to-button gap by 28 design pixels across all modules, preserving
  slider length. Pulse artwork now ends level with its slider track.
- Redrew the Compress schematic to match the supplied reference: a curved rise followed
  by a near-vertical upper fifth, with brighter horizontal lines and a subtle glow. This
  illustrates the existing stronger compression at high Amount; it is not a live meter.
- Compress hatch lines maintain at least one logical pixel at smaller window sizes.
- Slider/rotary and power halos draw on the shared background layer, avoiding rectangular
  clipping at slider endpoints, trim centre markers and the power button bounds.
- Soften tooltip: "compensates for added gain from tube / mag".
- PRE DIST is now an automatable routing toggle, **off by default**. Off = Tube/Mag →
  Filter; on = Filter → Tube/Mag. The module remains in the same visual position.
  Routing switches fade briefly to dry, reset the filter state at the swap, and fade back.
- Cutoff snaps to the midpoint within ±2.5% during user input, with a centre tick. Automation remains continuous. Midpoint is bypass; both LP and HP sweep
  logarithmically from 20 Hz to 20 kHz. Coefficients are capped below Nyquist at low
  sample rates. The Tube/Mag shapers are unchanged, but the filter range and routing
  intentionally change the sound relative to earlier versions.

There are now **30 parameters**: the original 28 IDs remain (compress mode is `compMode` since
0.6.0), `filterPre` was appended in 0.5.0 and `spaceMod` in 0.7.0. Any parameter missing from a
saved session loads at its default.
Sessions lacking that parameter use the new requested post-distortion default. Existing
cutoff positions now follow the expanded logarithmic frequency law. Routing state is
saved/restored and the new routing parameter is exposed to host automation.

`Previews/` contains actual JUCE renders, including the requested INIT, visible INIT values,
and a native 1x minimum-size endpoint preview. The approved Filter A split curves and
Distort B wavelet stack are now the release graphics.

### INIT defaults

Every module is on, with its amounts at 0% so the patch starts clean and each module is ready
to dial in. Distort: Tube 25%, Mag 0%, Soften on. Filter: Cutoff at its neutral centre,
Resonance 15%, PRE DIST off. Compress: Amount 0%, Smooth. Pulse: Amount 0%, Rate 1/4.
Space: Amount 0%, Decay 2.2 s, Shape neutral, Mod. Echo: Slap 0%, Delay 0%, Rate 1/4. Power on, trims 0 dB and linked, Width 100%, Mix 100%, Crush → Daze.
Saved sessions retain their stored settings; the new defaults apply to new instances and
parameter double-click resets.

### Optimization notes

Static makeup is calibrated around a -12 dBFS reference and ramps in over the first 5% of
Amount, so zero is exactly unity. Bypass crossfade residues below 1e-12 are treated as fully
off, so bypassed compressor state resets. Filter mapping and Amount-dependent coefficients are
cached; painted power paths are cached in the UI. Effect tails continue processing.

`tests/DSP_AUDIT.md` records measurements and limits. `tests/skin-validation.txt` records
UI/default, state, routing and automation checks. Latency remains zero reported samples, with
no added lookahead or block buffering. Mac AU/VST3 builds, signing and DAW behavior still
need verification on macOS using the instructions below.

## Build on macOS (no Xcode.app needed)

You don't need to install the full Xcode app - just the free Command Line Tools, plus CMake
and Ninja:

```
xcode-select --install      # if you don't already have the CLT (small, no App Store needed)
brew install cmake ninja
```

Then:

```
cd Fazercrush
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

JUCE 8.0.4 is downloaded automatically on the first configure (or drop a JUCE checkout into
`./JUCE`). After building, the plugins are copied to:

- `~/Library/Audio/Plug-Ins/Components/Fazercrush.component` (AU)
- `~/Library/Audio/Plug-Ins/VST3/Fazercrush.vst3`

The CLT's compiler doesn't ad-hoc sign for you the way Xcode's own build does, so sign the
builds yourself (needs nothing beyond the CLT - `codesign` ships with it):

```
codesign --force --deep -s - ~/Library/Audio/Plug-Ins/Components/Fazercrush.component
codesign --force --deep -s - ~/Library/Audio/Plug-Ins/VST3/Fazercrush.vst3
```

Check the AU: `auval -v aufx Fzcr Asau`. If Logic doesn't list it, run
`killall -9 AudioComponentRegistrar` and rescan.

(If you do have the full Xcode app installed, `cmake -B build -G Xcode` plus a build from
Xcode or `cmake --build build --config Release` also works, and Xcode ad-hoc signs for you
automatically - you can skip the `codesign` step above in that case.)

## Signal path

power -> in trim -> [DAZE, if "daze -> crush"]
-> CRUSH: [filter if PRE DIST on] -> mag -> tube -> [filter if PRE DIST off]
-> compress -> pulse -> soften
-> [DAZE, if "crush -> daze" (default)] -> clip -> mix -> stereo width -> out trim

DAZE = space (plate reverb) + echo (slap + tempo-synced tape echo), added on top of the signal.

### Crush

**Distort** - two waveshapers in series: Mag (hard, driven) then Tube (rounded). **Soften** (the pill in the
module) measures how much loudness Tube/Mag are actually adding and makes it up after the rest
of Crush, leaving ~2.5 dB of punch on purpose. On in the Init patch.

**Filter** - DJM-style single knob. Centre is off (a small dead zone, so it's a true bypass and
crossing the middle never clicks); left is the low-pass sweeping down to 20 Hz, right is a
high-pass sweeping up to 20 kHz. PRE DIST selects the filter position around Tube/Mag. Res works on both sides.

**Compress** - one Amount knob (pre-gain up to +24 dB into a fixed threshold) with built-in
makeup, a soft safety clip, and two characters: **smooth** (LA-2A style) and **punchy** (1176
style), with a brickwall stage over the last 20% of the knob. See "0.6.0 compressor" above.

**Pulse** - tempo-synced 4/4 ducker: Amount sets the depth (0 flat, 50 = the default curve,
100 = full duck), Rate steps 1 bar to 1/32. ~1 ms ramp at the kick point so it never clicks.

### Daze

**Space** - a plate reverb (Dattorro topology) with slow modulation in the tank for a lush,
slightly chorused tail. A fixed 200 Hz high-pass and 14 kHz low-pass (24 dB/oct) sit on the wet
signal, so it never gets boomy or fizzy, whatever Tone is set to.
Amount = level. Decay is shown as reverb time (RT60), 0.1 s to 15 s, evenly spread in log time;
the readout matches measured decay within a few percent. Below about 0.6 s a small (1/5-size)
copy of the plate takes over, crossfading to the full-size plate by 1.2 s, so very short decays
are possible; level stays consistent across the range. **clean | mod**: clean is the plate with
no modulation; mod adds deeper tank modulation plus a slow two-voice stereo chorus on the tail,
with the decay and level matched to clean. Tone = dark/light: centre is neutral,
left darkens (more damping in the tank, highs shelved down, a little low warmth), right
brightens (lows thinned, highs lifted).

**Echo** - Space Echo-flavoured tape delay. Slap is a fixed 110 ms slapback; Delay is tempo
synced (Rate, same steps as Pulse), and its feedback rises with the knob so pushing it past
halfway cascades into more repeats. Both run through a narrow tape band (roughly 260-300 Hz to 3.8-4 kHz
with a mid bump), saturation on every pass, and wow/flutter, so repeats get grittier and more
mid-forward as they build. Wow/flutter is shared by both channels, and the stereo spread is a
fixed few milliseconds on the right, so nothing pans around.

### Master

**In Trim / Out Trim** - +/-24 dB. In trim drives the effect chain (the dry path isn't touched).
**Link** (on in the Init patch) compensates the in trim on the processed signal after the
effects, so driving harder doesn't get louder; a small ring on the out trim knob shows where the
output effectively sits. **Width** - 0% = mono, 100% = as is (centre of the knob), 400% = side x4 at the far
right (plain mid/side gain, no delays). Peaks above full scale are rounded off softly. **Mix** - dry/wet. **crush -> daze / daze -> crush** - puts Space and
Echo after the whole Crush section (default) or before it. **Power** - full bypass.

The version number is shown in the upper-right header.

## Files

- `Source/FazercrushDSP.h` — the whole DSP engine, framework-independent
- `Source/PluginProcessor.*`, `Source/PluginEditor.*` — JUCE plugin and UI
- `Resources/` — fonts (SIL Open Font License, see the OFL files). Background.jpg is the background artwork (2080 × 1160). Fazercrush.png supplies the Fazercrush / crush / daze lettering,
  extracted by the cached native renderer.
  Poppins is used for live labels and values; Sedgwick Ave remains bundled for compatibility.
- `tests/dsp_cli.cpp` — offline renderer (raw float32 in/out, parameters as key=value)
- `tests/dsp_audit.cpp` — compressor level, bypass recovery, allocation and timing checks
- `tests/Snapshot.cpp` — renders the UI to a PNG and runs a processor self-test
  (`cmake -B build -DFAZERCRUSH_SNAPSHOT=ON`, then `FazercrushSnapshot --selftest`)

Latency: 0 samples (no lookahead or oversampling). All parameters are automatable, and every
switch crossfades, so automating them never clicks.

Not included: AAX (Pro Tools). That needs Avid's AAX SDK plus PACE signing; it can be added later.

UI verification: build with `-DFAZERCRUSH_SNAPSHOT=ON`, then run
`FazercrushSnapshot --ui-test` and `FazercrushSnapshot --selftest`.

Standalone filter routing/range test:
```
g++ -std=c++17 -O2 tests/filter_routing.cpp -o filter_routing
./filter_routing
```
