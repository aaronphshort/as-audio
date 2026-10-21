# AS.AUDIO

Tools by Aaron Short for mixing and mastering work: audio plugins and small macOS utilities.

| Tool | What it does | Folder |
|---|---|---|
| **Same Diff** | Compares a reference mix against one or two masters: loudness, tone, stereo, technical checks, with an aligned A/B player. *"Did the mastering engineer really do anything?"* | [`same-diff/`](same-diff/) |
| **Fazercrush** | Multi-effect plugin (AU, VST3, JUCE 8): distortion, filter, compression, tempo-synced pulse, plate reverb and tape echo. | [`fazercrush/`](fazercrush/) |

Each tool lives in its own folder with its own README, build scripts and version history, and builds independently of the others.

## Releasing an installer
GitHub builds the `.pkg` installers on its own Macs and attaches them to a Release (the **Releases** section of this repo).

1. Bump the version in the tool (`fazercrush/CMakeLists.txt` → `project(... VERSION x.y.z)`, `same-diff/build.sh` → `VERSION="x.y.z"`) and commit.
2. Open the **Actions** tab, pick **Fazercrush release** or **Same Diff release**, click **Run workflow**, tick **Publish release**, and run it.
3. About 10–20 minutes later the Release appears, tagged `fazercrush-v0.7.9` / `same-diff-v0.9.1`, with the `.pkg` files and the install guide. (Pushing a tag with that name does the same thing.)

Both tools work on Apple Silicon and Intel Macs. Fazercrush is one universal installer. Same Diff can't be universal (numpy/scipy have no combined builds), so it's built natively on each chip and released as two installers, `Same-Diff-x.y.z-Apple-Silicon.pkg` and `Same-Diff-x.y.z-Intel.pkg`. To test a build without releasing, run it with the box unticked; the installers appear under that run's Artifacts.

The installers are unsigned until there's an Apple Developer account, so friends click **Open Anyway** once in System Settings › Privacy & Security (the install guide explains it).

## Conventions
- Versions follow `MAJOR.MINOR.PATCH`; each tool's README has its changelog.
- Build outputs (`.app`, `.pkg`, `.zip`, build folders, virtual environments) are never committed. Installers go out as GitHub Releases or direct shares.
- No API keys or tokens in the code. Credentials live in each app's settings file under `~/Library/Application Support/`.
