## 0.7.9

- Updated UI text for distortion models.

## 0.7.8 — installer fix, AU / VST3 only, crisper borders

- Fix: the installer script stopped at "Packaging" on current macOS (pkgbuild no longer writes
  the BundleIsRelocatable key, so it couldn't be changed). It's now added instead.
- The standalone app is removed: the build, installer and docs cover AU and VST3 only.
- All border lines (crush / daze panels, module dividers, header rules, bottom-bar dividers,
  rate steppers, link button, switch and pill outlines) are stronger: a full 1 px translucent
  stroke, so they stay crisp on the textured background at every window size.
- Inactive modules now fade their borders and artwork too: each module's stretch of the
  crush / daze outline and its title rule fade halfway (borders stay more visible than the
  controls), dividers fade only when both neighbouring modules are off, and the Distort, Filter,
  Compress and Pulse schematic artwork fades with the module's controls.
- Border strength settled at 63% opacity, 1 px, no dark edge (the colour picks up the background).
- Background artwork swapped for the designer's slightly darker version.
- Init patch: every module is on with its amount at 0% (Tube stays 25%, Cutoff at its neutral
  centre, Resonance 15%), so a fresh instance sounds the same but each module is ready to dial in.
  Space starts at 2.2 s decay in Mod mode.
- Installer and docs describe Fazercrush as a Fazerdaze inspired multi-effect.
- Audio processing is unchanged from 0.7.7; only the Init defaults moved.

## 0.7.7 — true universal build

- Fix: the Mac build was only producing Apple Silicon (arm64) binaries, aimed at the build
  Mac's own macOS version. CMake was ignoring the universal and macOS 11 settings because they
  came after `project()`. They now come first, so the AU, VST3 and app run on Intel and Apple
  Silicon, macOS 11 or later.
- The installer script now also checks every binary's minimum macOS, and says where `dist` is.
- Audio and UI are identical to 0.7.6.

## 0.7.6 — installer

- `installer/make-installer.sh` builds dist/Fazercrush-<version>-macOS.pkg from the Release
  build: checks every binary is universal (Apple Silicon + Intel), signs ad-hoc (or with a
  Developer ID and notarizes, if the env vars are set), and offers AU / VST3 / Standalone app
  choices. Installs to /Library/Audio/Plug-Ins and /Applications, macOS 11 or later.
- The post-install step clears download quarantine from the installed plug-ins, re-signs ad-hoc
  only if a signature is missing and refreshes the AU cache, so hosts see Fazercrush at once.
- The standalone app now asks for microphone access (needed to process live input).
- Audio and UI are identical to 0.7.5.

## 0.7.5 — final background

- The designer's final background artwork is baked in (Resources/Background.jpg, drawn at full
  canvas resolution and scaled with the window).
- The navy tint inside the crush and daze panels is removed; the panels keep their outline only.
- Audio is bit-identical to 0.7.4.

## 0.7.4 — reliable size menu, slap 3.8 kHz

- The bottom-right arrow is now a plain button: any click opens Small (720 × 402) / Medium
  (900 × 502, default) / Large (1125 × 627). Free drag-resizing is removed (it was catching most
  clicks); the click target is larger and stays usable at Small. Saved sizes from earlier
  versions snap to the nearest preset.
- Slap low-pass 3.8 kHz (delay stays at 4 kHz).
- Everything else is bit-identical to 0.7.3.

## 0.7.3 — window size presets

- The bottom-right corner is now a small diagonal double arrow. Click it for Small (720 × 402),
  Medium (900 × 502, the new default) or Large (1125 × 627); click and drag still resizes
  freely, now from 720 × 402 up to 1560 × 870.
- Popup menus use the skin's colours.
- Sound is bit-identical to 0.7.2.

## 0.7.2 — brighter echo

- Slap and delay low-pass raised to 4 kHz (from 3.4 kHz and 3 kHz): about +1 to +4 dB in the
  3-6 kHz range on the repeats, mids unchanged. Repeat counts are unchanged (within 0.3 dB).
- Everything else is bit-identical to 0.7.1.

## 0.7.1 — keyboard, window size, richer mod

- The space bar is never used by the plugin (it's the host's play/stop). The switches no longer
  toggle on space (return still works when tabbed to), and clicking any control no longer takes
  keyboard focus from the host, so DAW shortcuts keep working after touching the plugin.
- The window size is remembered: saved with each session, and new instances open at the last
  size used (~/Library/Application Support/AS.AUDIO/Fazercrush.settings, written when the
  window closes).
- Space mod: chorus about 12% deeper with a slightly fuller chorus mix (about 5% more spread on
  a test tone than 0.7.0). Decay and level still matched to clean.
- Everything else is bit-identical to 0.7.0.

## 0.7.0 — space decay in seconds, clean | mod

- Space Decay now reads as reverb time (0.0s format), 0.1 s at 0% to 15 s at 100%, spread evenly
  in log time. The readout matches the measured decay within a few percent in both modes.
- Short decays: below ~0.6 s a 1/5-size copy of the plate takes over (the full-size plate can't
  ring shorter than ~0.5 s), crossfading to the full-size plate by 1.2 s. Level stays within
  ~1 dB across the whole range; moving the knob through the handover is click-free.
- New Space **clean | mod** switch (`spaceMod`, appended, default clean): clean = no
  modulation; mod = deeper tank modulation plus a slow two-voice stereo chorus on the tail,
  noticeably richer than the previous fixed modulation. Decay and level are matched to clean;
  switching crossfades.
- Note: Decay positions map to new times (50% is now 1.3 s; it was about 2.7 s).
- Sessions missing any parameter now load it at its default.
- Everything outside Space is bit-identical to 0.6.0. Zero latency.

## 0.6.0 — two compressor characters, cleanup

- Compress: smooth and punchy are now distinct designs.
  - smooth (LA-2A style): RMS detector, wide soft knee, ~10 ms attack, two-stage release
    (~0.2 s after short peaks, 2 s+ after sustained compression), gentle ratio. Clean.
  - punchy (1176 style): peak detector, hard knee, 0.8 ms attack, fast release, steep ratio,
    a little FET grit as it works harder.
  - 80-100% Amount: a brickwall stage ramps in on both; at 100% output is flat regardless of
    input level. No release holes after transients (the limiter follows where the compressor
    is heading); brief onset overshoots go to the soft safety clip.
  - Level-matched within ~1 dB on vocal and drums; mode switching crossfades (click-free).
  - The parameter ID is now `compMode` (was the old switch's ID). Test sessions saved with
    0.5.x or earlier load with compress set to smooth.
- Renamed Resources/ApprovedHeader.png to Resources/Fazercrush.png.
- Removed development-history references and the retired comparison tooling (verify.py, its
  results, the archived 0.5.3 DSP header and its comparison test). The CLI gains `filterPre=`.
- Everything outside the compressor is bit-identical to 0.5.4. Zero latency.

## 0.5.4 — approved graphics, new INIT and DSP review

- Applied Filter A split curves and Distort B stacked wavelets.
- Updated INIT exactly as requested; existing IDs and saved session values remain intact.
- Removed the 1 dB makeup discontinuity just above zero Amount (ramp across first 5%).
- Treated bypass fade residues below 1e-12 as off, allowing compressor state to reset.
- Cached filter setting calculations, block compressor timing and painted power strands.
- Retained existing compressor makeup above 5% Amount and all effect tails.
- Added compressor level tests, bypass recovery tests, hot allocation checks, optimization
  comparisons, sanitizer checks and all 29 INIT default assertions.
- Zero reported latency; no lookahead or extra buffering.

## 0.5.3 — small-window lines and unclipped halos

- Made Compress hatch lines pixel-aligned with a minimum one-pixel thickness.
- Moved slider and rotary halos to the editor background so they remain round at endpoints.
- Moved power halo to the shared background, removing its rectangular clipped edge.
- Preserved control geometry, interaction bounds and DSP.

## 0.5.2 — tighter module spacing and compression schematic

- Removed 28 design pixels from the gap above module buttons, preserving slider length.
- Shortened panels and moved the footer up; default window is now 832 x 464.
- Aligned Pulse artwork to its slider track.
- Added a reference-inspired compression curve with a vertical upper fifth and brighter lines.
- DSP and parameter defaults are unchanged, including PRE DIST off.

## 0.5.1 — selected pin faders and painted controls

- Selected option B pin faders; added a soft halo.
- Extended temporary name/value swapping to module faders and Decay.
- Matched Shape and Decay knob sizes; reduced and centred the trim link.
- Removed the filter midpoint numeral, retaining the centre tick.
- Added a tapered thin-to-thick Mix brush track and dry-brush power strokes.
- Preserved DSP, parameter IDs and PRE DIST default off.

## 0.5.0 — compact layout and switchable filter position

- Added automatable PRE DIST, default off; filter follows distortion unless enabled.
- Appended filterPre after the existing host parameter IDs; missing state defaults off.
- Expanded LP/HP range to 20 Hz–20 kHz; added user-input centre snap and zero tick.
- Reduced default window to 832 × 486 and removed the master border/title.
- Added trim/width labels that change to values during interaction, compacted the footer.
- Moved the approved wordmark upward; unified the background and removed metadata patch.
- Added reference module symbols and a matching Space symbol.
- Added brushstroke-style power glyph and minimal dash/pin/dot fader variants.
- Updated Soften tooltip exactly as requested.
- Added filter-order/harmonic, range, migration, detent and UI tests.

## 0.4.0 — approved single-row skin

- Replaced the 2×2 Crush layout and stacked Daze modules with the approved single row.
- Added cyan/violet vertical faders and a horizontal Mix fader with live readouts.
- Preserved approved raster header artwork and added JUCE-drawn controls/plates.
- Added proportional resizing and compact trim-link latch.
- Preserved all parameter IDs, defaults, state serialization and DSP source.
- Shape maps to Space Tone; PRE DIST indicates the existing fixed filter route.
- Added bidirectional UI attachment, stepper and scaled-render verification.
- Kept AU/VST3/Standalone on macOS; portable builds omit AU.

# Changelog

Versioning: MAJOR.MINOR.PATCH. Every build handed out for testing gets a new version and a
zip named Fazercrush-<version>.zip. PATCH = fixes and tuning, MINOR = new features/sections,
MAJOR = 1.0 once it's release-ready. The version is set once, in CMakeLists.txt
(`project(Fazercrush VERSION x.y.z)`), and is what hosts show for the plugin.

## 0.3.2
- Space: fixed 14 kHz low-pass on the reverb (24 dB/oct), always on regardless of Tone, alongside
  the 200 Hz high-pass. The tail is untouched up to ~12 kHz and clean above 14 kHz.
- Compress: the single mode button is now a smooth | punch switch (same parameter, so old
  sessions and automation carry over).
  - smooth: exactly the 0.3.1 compressor (fast attack, long release, dense and even).
  - punch: slower attack (12 ms -> 5 ms across the knob) lets the hit through, up to +5 dB above
    the compressed level; release 90 -> 240 ms; the body sits up to 4 dB lower at the top of the
    knob so the hit has headroom. Levels match smooth within about 1 dB.
  - The old near-instant gain behaviour (which acted more like distortion) is gone.
- Automation: every switch is now click-free when automated. Fixed clicks on pulse on/off, pulse
  Rate changes, the crush/daze order switch and the new compress mode; changing the echo Rate now
  crossfades to the new time instead of sweeping the tape (which chirped).
- Fixes: a host calling with zero channels could leave soften stuck producing NaNs; plate reverb
  modulation was being cut short at 192 kHz.
- Efficiency: about 20% less CPU with everything on (trim/compressor/tone maths only recomputed
  when a control moves, shared tape modulation). The UI caches its static artwork and only
  repaints what changes.
- Latency is 0 samples (no lookahead or oversampling), and all 28 parameters are automatable.

## 0.3.1
- Compress: the top end is no longer the only part that works. The detector follows the
  signal level instead of each waveform cycle (the cycle-by-cycle gain was adding distortion),
  attack is faster across the knob, the slope is steeper through the middle (about 4:1 at 50%,
  16:1 at 90%) and the threshold is lower, so 50% now clearly compresses a vocal. Makeup can
  now boost as well as cut, so the top settings don't come out quieter than they should.
- Echo: slap and echo no longer pan. Wow/flutter is shared by both channels; the stereo spread
  is a fixed time offset on the right channel (1.2 ms slap, 3 ms echo).
- Space: fixed 200 Hz high-pass on the reverb, always on, regardless of Tone. Reverb is less
  boomy, and the wet signal is softly rounded rather than hard-clipped.
- Width: range is 0-400%. The knob's centre is still 100%, left half is mono to 100%,
  right half is 100% to 400%. Peaks above full scale are rounded off softly.
- Fix: switching space or echo off and on again no longer replays stale audio from a few
  seconds earlier (their buffers now keep running while the module is off). Power-off clears
  them so they start clean.

## 0.3.0
- UI: new wider layout - Crush (distort, filter, compress, pulse) and Daze (space, echo)
  groups, modules renamed, master strip with power, version number shown in the corner.
- Filter: DJM-style bipolar knob - left LP, centre off, right HP.
- Compress: built-in gain compensation, soft safety clip instead of hard clipping when
  cranked, harder slope plus faster attack / longer release at the top (pumps harder).
- Echo: Space Echo-style tape character (narrow mid-forward band, more saturation,
  wow/flutter) on both slap and delay; repeat counts kept the same as 0.2.1.
- Space: replaced with a modulated plate reverb; new Tone knob (dark / neutral / light).
- Soften (was Auto Gain) moved into Distort.
- New: in/out trim Link, stereo Width (0-200%), crush -> daze / daze -> crush switch
  (replaces the fx pre/post filter toggle).
- Init patch: soften on, trims linked.
- Note: sessions saved with 0.2.x will load, but the filter knob's meaning has changed and
  the old fx pre/post setting is not carried over.

## 0.2.1
- Reverb: fixed the level jump as Amount/Decay increased (comb gain-staging, level now
  stays consistent across Decay).
- Delay: feedback now grows with the Amount knob, gently below 50% and steeply above it.
- Delay: tape-style character - band-limited feedback, gentle saturation, slow wow/flutter
  on the synced tap. Fixed a saturation bug that made repeats self-sustain.
- README: build instructions now use Command Line Tools + Ninja (no Xcode.app needed).

## 0.2.0
- New: Reverb (Amount, Decay) and Delay (Slap, Delay + Rate) sections, locked to a
  Fazerdaze inspired character.
- New: Auto Gain (compensates distortion loudness, leaves ~2.5 dB of punch).
- New: In Trim / Out Trim (+/-24 dB), replacing the Volume knob.
- New: fx pre/post-filter toggle.
- UI: six-section layout, expanded master strip.

## 0.1.0
- First working build: two-stage distortion, filter, compressor and mix, Pulse
  (tempo-synced 4/4 ducker), Fazerdaze-styled UI. AU / VST3 / Standalone.
