# AS.AUDIO Same Diff — v0.9.6

*Did the mastering engineer really do anything?*

Drop a reference mix and one or two masters and get a full mastering comparison.

## Build & share (double-click)
- **Build and Install.command** does it all in one go for a quick local test: builds the app and installer, installs to /Applications (asks for your password) and opens it. No GitHub minutes used.
1. **Build App.command** builds `dist/Same Diff.app` for this Mac's chip, in its own virtual environment (`.build-venv-<arch>`).
2. **Make Installer.command** wraps it into `installer/Same Diff <version>.pkg` (installs to /Applications) and writes `How to install Same Diff.txt` for friends.

**Intel vs Apple Silicon.** numpy and scipy don't publish combined (universal) builds, so the app is built for the chip of the Mac you build on:
- Built on an **Intel** Mac: runs natively on Intel, and on Apple Silicon through Rosetta. The installer offers Rosetta if it's missing.
- Built on an **Apple Silicon** Mac: native Apple Silicon only.

**Python.** Use the python.org installer (https://www.python.org/downloads/macos/) rather than Homebrew. Homebrew Python builds only open on the macOS version they were built on, or newer. The build prints the minimum macOS your friends need. To pick a specific Python: `PYTHON=python3.12 bash build.sh`.

**Signing.** Without an Apple Developer account, the app is ad-hoc signed and the .pkg is unsigned. Friends open the .pkg once via **System Settings › Privacy & Security › Open Anyway**, and the included text file walks them through it. If a *Developer ID Application* / *Developer ID Installer* certificate is ever in your keychain, the scripts use it automatically (hardened runtime, `entitlements.plist`). Set `NOTARY_PROFILE=<notarytool keychain profile>` to also notarize and staple.

## Run from source
```
pip3 install -r requirements.txt
python3 server.py          # opens the app window (port 5763, or a free port if busy)
```

## Flow
- Opens as a compact window with three square drop slots: ref mix, Master A, Master B (optional). Drop files on a slot, or drop them all anywhere.
- **Stop** halts the analysis at the next checkpoint. **Resume** picks up from the finished steps, and **Reset** clears everything.
- When the analysis finishes, the window grows and the results open as horizontal pages:
  Sources · Overview · Loudness · Tone · Stereo · Technical · Findings.
  Click the header, use the ‹ › buttons or the ← → keys, or swipe sideways.
- After an analysis, a **player bar** sits along the bottom: play/pause (space), back to start, a waveform scrubber, and a Ref / A / B switch (keys 1 / 2 / 3).
  - **Align** (on by default): when you switch files, the player jumps to the matching moment using the offset and clock drift the analysis measured. The files are never time-stretched; each one plays untouched, with a 20 ms crossfade on switch. If a master's alignment confidence is low, it plays unaligned and the bar says so.
  - **Match loudness**: turns the louder files down to the quietest one's integrated loudness, for a fair level-matched comparison.
  - Click anywhere on the loudness-over-time or gain-vs-ref charts to jump there. A peach playhead follows playback on those charts.

## What it measures
- **Loudness (BS.1770-4 / EBU R128):** integrated, short-term and momentary max, LRA
- **Peaks:** true peak (4× oversampled) per channel, sample peak, oversampled samples over your ceiling, flat-topped/clipped runs
- **Dynamics:** PLR, crest factor, transient crest (100 ms windows, loud sections), and a short-term loudness contour with gain-vs-ref over time
- **Tone:** 1/3-octave long-term spectrum, loudness-matched, shown as change vs ref (or B vs A) and an absolute spectrum side by side, plus regional summaries
- **Stereo:** side/mid, correlation and L/R balance, overall and in six bands
- **Technical:** format, lead/trail silence, DC offset, alignment offset, **clock drift** (analog-print converter mismatch), loudness-matched null residuals
- **Encode check:** decodes AAC 256k (Apple `afconvert`) and MP3 320k (if `ffmpeg` is installed) and measures the true peak after decoding
- **Findings:** rule-based flags (thresholds are in Settings)

Settings are stored at `~/Library/Application Support/AS.AUDIO Same Diff/settings.json` (copied from the old Master Compare folder on first launch).
Exports (HTML report + JSON) never overwrite an existing file.

## Files
- `server.py`: Flask + pywebview shell, settings, file dialogs
- `analysis.py`: the measurement engine (numpy/scipy/soundfile)
- `same-diff.html`: UI
- `Build App.command` / `build.sh`: build the app · `Make Installer.command` / `make_pkg.sh`: build the .pkg · `entitlements.plist`: only used for Developer ID signing
- `icon/`: `SameDiff.icns` (the app icon), `logo-symbol.png` (transparent logo, embedded in the header), `preview.png`

## Changelog
- **0.9.6**
  - New **Phase correlation** chart on the Stereo page: L/R correlation over the song (1 s steps), with a Full / Below 150 Hz switch. Below zero is shaded as out of phase; click to jump the player there
  - Phase findings, one per file the first time it happens: a Check (or a Flag if the ref doesn't do it) when the full mix reaches -0.3 or lower, a Note for brief dips just below zero, and a Check/Flag whenever the low end (below 150 Hz) goes below zero
  - L/R balance chart redrawn as horizontal bars from a centre line (left-heavy goes left, right-heavy goes right), Sub at the bottom, at least 3 dB each side
  - Stereo page reordered: Width against ref and Phase correlation on top, Width by band and L/R balance below
- **0.9.5**
  - Added an **Add notes** button to the top right of the First Listen gate screen, alongside the header's notes button
  - Fixed: the Sources page left a block of empty space at the bottom of the window since the tagline (that it used to be reserved for) was removed; the compact window is now 480px tall instead of 520
- **0.9.4**
  - Notes button now a pencil-and-paper icon instead of a document glyph
  - Renamed the "Tag" checkbox in the Notes panel to "Timestamp"
- **0.9.3**
  - Added a **Notes** panel (header button, slides out from the right): free-form or tagged to the player's current position, with a click on a tagged note's time badge seeking the player there. Notes aren't saved to disk — they're session-only, and are included at the top of the exported report
  - Header now reads "AS.AUDIO · Same Diff · v0.9.3" instead of just the version number
- **0.9.2**
  - Retitled the pre-report gate screen from "Have you used your ears first?" to "First Listen"
- **0.9.1**
  - Analysis now opens on a gate screen with the player (expanded) instead of jumping straight to the report — findings stay hidden behind a **Show results** button until you've listened
  - Removed the "Did the mastering engineer really do anything?" footer line from the app
  - Fixed: the Ref waveform in the player footer could look small and blocky compared to A/B — it was caching the low-res placeholder drawn before playback audio finished loading, instead of swapping in the real one
- **0.9.0**
  - Source-slot waveforms now show the loudness envelope (RMS over an 18 dB window, with the peak as a faint outline), so song sections are visible instead of a solid block
  - Minimum chart zoom: Gain against ref spans at least ±1 LU; tonal-curve and width-against-ref charts span at least ±3 dB, so tiny differences no longer look dramatic
  - Double-click build kit: `Build App.command` and `Make Installer.command` (.pkg to /Applications). Ad-hoc signing by default, Developer ID and notarization used automatically if available, plus a friend-facing install guide.
- **0.8.1**
  - Overview: "Gain against ref" (difference in loudness applied by mastering), "Tonal curve against ref" (EQ change applied by mastering) and a new "Width against ref" chart. Width against ref shows each master's per-band stereo width change from the ref as +/− bars.
  - The Stereo page keeps the absolute "Width by band" chart and adds the same Width against ref chart
  - The Gain chart's scale extends to ±12 LU, so a master quieter than the ref shows below zero
- **0.8.0**
  - New "midpoint" AS.AUDIO icon pack and updated transparent logo in the header
  - Coral replaced with peach (#FFB07C) everywhere: buttons, Play, playheads, progress bar, checkboxes, the wordmark dot
  - Master colours swapped: Master A is now peach and Master B is logo blue (#6898c8)
  - The active page tab and the menu hover colour are peach
- **0.7.4**
  - App icon replaced with the rounded (macOS squircle, transparent corners) AS.AUDIO icon pack
- **0.7.3**
  - Lime removed entirely: the Play button, playheads (scrubber and charts), progress bar and checkboxes are now logo coral
- **0.7.2**
  - Primary buttons (Analyse, Resume, Save) are logo coral instead of lime
- **0.7.1**
  - Gradients removed. Two solid colours from the logo replace the old accents: blue (#6898c8) for Master A and coral (#f28a6c) for Master B, on labels, tiles, chart lines and the player. Coral is also used for the active-tab underline and the dot in the header wordmark.
  - Headings, page titles and big numbers are back to plain text; the tagline is plain dim italic
- **0.7.0**
  - New AS.AUDIO icon pack (`icon/SameDiff.icns`) and the transparent logo symbol in the header
  - The logo's blue → cream → coral palette runs through the type: page and section headings, the active tab, file labels, the big loudness numbers, and the header wordmark (cream with a coral dot). The background is unchanged.
  - Tagline moved to the bottom of the Sources page: centred, italic, in quotes
- **0.6.0**
  - Renamed from Master Compare to **Same Diff**: header, window title, app name, bundle ID (`audio.as.samediff`), icon wordmark, exports, settings and log
  - Settings are copied from the old Master Compare folder on first launch; the old folder is left as it is
  - Log is now `~/Library/Logs/AS.AUDIO Same Diff.log`
- **0.5.2**
  - Tagline changed to "Did the mastering engineer really do anything?"
- **0.5.1**
  - Tagline on the Sources page
- **0.5.0**
  - Player bar with waveform scrubber, Ref / A / B switching, alignment (offset + drift, no time-stretching) and loudness matching
  - Time charts are clickable to seek, and show a playhead
- **0.4.0**
  - Tone page shows the change-vs-ref chart and the absolute spectrum together, stacked, instead of switching between them (B vs A stays as a toggle on the change chart)
  - All chart axes are titled with units (Hz, dB, LU, LUFS, m:ss); the stereo band charts show each band's Hz range
- **0.3.1**
  - Fix: the window could show "Not Found" on launch. The app now binds its own server before opening the window and moves to a free port if 5763 is taken. It reads the UI file from every location a built .app can put it.
  - Adds a launch log at `~/Library/Logs/AS.AUDIO Master Compare.log`
- **0.3.0**
  - The Gain vs ref chart on the Overview is smoothed (Gaussian, ~6 s) to show broad changes over the song
  - The Loudness page has a Smooth / Detailed switch for the Gain vs ref chart
  - Removed the Claude write-up and the API key/model settings, so the app makes no network calls apart from loading the font
  - Removed the "Timing" header on the Overview
- **0.2.0**
  - Opens as a compact window with three square drop slots, each showing the file's waveform and its own progress
  - Results are horizontal pages (Sources · Overview · Loudness · Tone · Stereo · Technical · Findings | Write-up)
  - The Overview page adds gain vs ref, tonal change, width by band, a timing table (head/tail silence and drift) and a Needs attention list
  - Stop, Resume and Reset; the window resizes to fit the results
  - Version shown in the header, window title, exports and app bundle
- **0.1.0**: first build (single vertical results page)
