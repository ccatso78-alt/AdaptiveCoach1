# Adaptive Coach v0.2.0

Windows / Geode 5.11.2 / GD 2.2081. Same mod ID `adaptivecoach.training` as v0.1.0.

## Update using your existing GitHub repository

1. Extract the v0.2.0 update ZIP. Its root is the repository root (contains `src`, `mod.json`, `CMakeLists.txt`).
2. Open the existing repository's Code tab. Choose Add file > Upload files, drag the **contents** of the extracted ZIP into the upload area, and commit to main. Keep your existing `.github/workflows/build.yml`. No new repository is needed.
3. Open Actions > latest Build Windows Geode mod run. On success, open Summary > Artifacts > Adaptive-Coach-Windows. Extract the artifact.
4. Close GD. Replace the old `adaptivecoach.training.geode` in `Geometry Dash/geode/mods` with the new file. Do not delete the mod's saved data. Launch GD and confirm the version is v0.2.0.

The source is not an installable binary. Windows build and live gameplay testing must be performed by the user. Do not disable security protections solely for this mod; unsigned binaries can be blocked. Review the source and use your own trusted build.

## First launch and settings

The AC1 saved-data format and mod ID are unchanged: old statistics, links and exemptions should carry over. Enter your original online level once, then verify `COACH STATS`. If necessary, use `SET MAIN` on the original and `LINK COPY` on your local StartPos copy. Visit each StartPos and play briefly so its percentage is registered. The practice copy must be in your local created levels. If you edit or rename the copy, relink it because the identity fingerprint includes level content and name.

Geode > Installed > Adaptive Coach > Settings:
- Enable coach: on.
- Force training from main and linked copies: on.
- Deaths between drill checks: 10 default (3–50). Checks occur separately after main or copy deaths; no forced drill if there is insufficient evidence or no eligible registered start.
- Show coach HUD: on (master HUD switch).
- Show HUD in original level: off by default. The original has no coach text, even while a drill is pending. Pause-menu controls remain available.

## How the loop works

- Play the real original normally from 0. The model tracks conditional death risk with a recent-history weighting and retains full-run versus practice-copy exposures separately.
- Once the death interval is reached, a suitable registered StartPos is selected before a statistically weak section. If the relevant StartPos is exempt, that hotspot is skipped rather than choosing an earlier start to bypass the exemption.
- The coach queues a transition to the linked local practice copy after the triggering death. Its lock is shared across level scenes and is re-applied if you re-enter either linked level during the same GD session.
- Normal drills require at least 4 of the last 6 attempts to succeed and the final 2 successes to be consecutive. High-risk drills require 5 of the last 7 with a final streak of 3. Each repetition must originate at the assigned StartPos. A manually restarted unfinished rep counts as a failed rep. Success automatically queues a fresh rep (or a fresh copy for 100% goals). A successful drill automatically queues the original at 0%, using the real level object rather than fabricating a copy. The death counter restarts so you get another block of normal attempts.
- Goals extend at least 8 percentage points beyond the hotspot and 12 points beyond the selected start, capped at 100%. Hotspots at 85% or later target actual completion. No fake death or completion is recorded on the original. The original uses the game's normal completion logic.
- No automatic release after a fixed number of failed drill attempts. Use `SKIP / AUTO` to cancel or take a break. It also suspends automatic drills for the current linked profile until toggled again or GD restarts. Built-in practice mode is not forced, and quitting GD clears the current session lock (not the historical statistics). The coach cannot guarantee a level completion.

## Controls

`COACH STATS` shows hot spots, known starts, current drill and main deaths since drill. `SET MAIN` sets the original; `LINK COPY` links the copy; `UNLINK COPY` removes the link. `EXEMPT SP` toggles the current registered start. `TRAIN NOW` queues a drill on either linked level; resume to begin. `SKIP / AUTO` cancels and controls automatic training.

## Live smoke test (not yet performed)

1. Use a disposable local test pair or the existing linked Cataclysm levels. Confirm the original HUD is invisible and the copy HUD is visible.
2. Set Deaths between drill checks to 3 temporarily, or use TRAIN NOW after collecting enough death samples. Confirm automatic routing from main to copy following a death or resume.
3. Check the physical StartPos and the displayed indicator. Attempt to switch starts; the coach should restore the assigned one on reset. Indicator synchronization with third-party StartPos Switcher is not verified.
4. Verify four of six with the last two consecutive (or five of seven with three consecutive). Watch for automatic return to the exact original at 0 and verify normal progress still counts.
5. Confirm exemptions, skip, original completion, quit/re-entry, and HUD options. If a transition crashes or loops, disable Force training or restore the previous .geode, and preserve the crash log for debugging.

## Build locally (optional)

Configure Geode SDK 5.11.2, Visual Studio C++ build tools and CMake. Run `geode build` from the root or use the included Windows build script. The existing GitHub workflow is included for fresh installs.

Standalone C++ tests: `g++ -std=c++23 -Wall -Wextra -pedantic tests/coach_tests.cpp -o coach_tests && ./coach_tests`.
