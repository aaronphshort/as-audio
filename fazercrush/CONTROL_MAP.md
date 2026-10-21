# Fazercrush 0.7.9 control map

There are 30 parameter IDs (compress mode is `compMode`; `filterPre` and `spaceMod` were appended later). Sessions saved with earlier versions load with their settings intact. Attachments use the processor's
AudioProcessorValueTreeState. The new skin does not create a second parameter store.

| Section | Control | Parameter ID | Behavior |
|---|---|---|---|
| Distort | Enable light/header | `distOn` | Module bypass |
| Distort | Tube | `tube` | Vertical fader; 0–100% display |
| Distort | Mag | `mag` | Vertical fader; 0–100% display |
| Distort | Soften | `autoGain` | Existing automatic gain compensation |
| Filter | Enable light/header | `filterOn` | Module bypass |
| Filter | Cutoff | `cutoff` | LP 20 Hz → off → HP 20 kHz; centre snap and centre line |
| Filter | Res | `resonance` | Vertical resonance fader |
| Filter | PRE DIST | `filterPre` | Off (default) = after Tube/Mag; on = before Tube/Mag |
| Compress | Enable light/header | `compOn` | Module bypass |
| Compress | Amount | `amount` | Vertical compression fader |
| Compress | Smooth / Punchy | `compMode` | Left = false (smooth, LA-2A style), right = true (punchy, 1176 style) |
| Pulse | Enable light/header | `pulseOn` | Module bypass |
| Pulse | Amount | `pulseAmount` | Vertical depth fader |
| Pulse | Timing arrows | `pulseRate` | 1, 1/2, 1/4, 1/8, 1/16, 1/32 |
| Space | Enable light/header | `reverbOn` | Module bypass |
| Space | Amount | `reverbAmount` | Vertical wet-level fader |
| Space | Decay | `reverbDecay` | Rotary; reverb time 0.1 s – 15 s (shown as 0.0s) |
| Space | Shape (dark/light) | `reverbTone` | Existing reverb tone control, centre = neutral |
| Space | Clean / Mod | `spaceMod` | Left = false (clean), right = true (modulated + chorus) |
| Echo | Enable light/header | `delayOn` | Module bypass |
| Echo | Slap | `delaySlap` | Vertical fixed slapback-level fader |
| Echo | Delay | `delayAmount` | Vertical tempo delay-level fader |
| Echo | Timing arrows | `delayRate` | Same six choices as Pulse |
| Master | Input trim | `inTrim` | Rotary; −24 to +24 dB |
| Master | Link latch | `trimLink` | Existing post-effects input-trim compensation |
| Master | Output trim | `outTrim` | Rotary; −24 to +24 dB; effective trim ghost marker |
| Master | Mono / Wide | `width` | Non-linear 0–400% mapping, centre = 100% |
| Master | Mix | `mix` | Horizontal dry/wet fader |
| Master | Routing | `dazeFirst` | Crush → Daze = false; Daze → Crush = true |
| Master | Power | `power` | Full bypass |

Curves and pulse-bar artwork are decorative schematics. They are not live analysis meters.
Host automation, session restoration and UI changes all address the same parameters.
Trim/width, Tube, Mag, Cutoff, Res, all Amount controls, Decay, Slap and Delay labels swap to values during interaction. Double-click restores the parameter default; resize preserves the design aspect ratio, and the window size is saved with the session (new instances open at the last size used). Clicking the bottom-right arrow offers Small 720, Medium 900 (default) and Large 1125 px wide (no free drag-resizing). The space bar is never handled by the plugin, and clicking a control never takes keyboard focus from the host.

INIT: all modules on, amounts at 0%. Tube 25%, Mag 0%, Soften on; Cutoff neutral, Res 15%; Compress 0% Smooth; Pulse 0% at 1/4; Space 0%, Decay 2.2 s, Shape neutral, Mod; Slap 0%, Delay 0% at 1/4. PRE DIST off, 0 dB linked trims, Width/Mix 100%, Crush → Daze.
