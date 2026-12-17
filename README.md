# Adaptive Coach v0.1.0 — Windows source preview

An original Geode training mod for Geometry Dash 2.2081 / Geode SDK 5.11.2, inspired by the idea of Blitzkrieg. Not affiliated with either Blitzkrieg or Startpos Switcher. It uses an offline adaptive statistical model, not a chatbot or external AI service. No API keys or network calls in the mod.

**Status:** Standalone C++ model tests pass. The Geode integration has not been compiled or loaded into GD in the development environment; the SDK, Windows compiler/linker, and game were unavailable, and outbound GitHub access was blocked. No `.geode` binary is included. Treat this as an alpha source preview. Test in a disposable practice copy before relying on it.

## Build on Windows

Official prerequisites: https://github.com/geode-sdk/docs/blob/main/getting-started/cpp-stuff.md and https://github.com/geode-sdk/docs/blob/main/getting-started/sdk.md.

1. Install the Geode CLI, Visual Studio 2022 Build Tools (Desktop development with C++), CMake and preferably LLVM/Clang, as described in the official docs.
2. Install and pin the SDK to **5.11.2**, not 6.x. In a terminal run `geode sdk install` if you have not installed an SDK; then `geode sdk update 5.11.2` and `geode sdk install-binaries --version 5.11.2`. Reopen your terminal if needed. If the CLI asks for an install path or profile, use its prompts.
3. Open PowerShell in this project folder (the folder with `mod.json`). Run `geode build` or `powershell -ExecutionPolicy Bypass -File .\build-windows.ps1`.
4. If build succeeds, find `adaptivecoach.training.geode` in the build directory. If it was not installed automatically, close GD and copy the `.geode` to your Geometry Dash `geode/mods` folder. Start GD.

Alternative: push the entire project (including `.github/workflows/build.yml`) into a GitHub repository, run the Windows workflow and download the `Adaptive-Coach-Windows` artifact. GitHub Actions compiles using the SDK version specified in mod.json. The supplied workflow has not been executed here.

## In-game first setup

1. Enter original Cataclysm, pause and select **SET MAIN**. Your normal attempts are tracked even before pairing.
2. Open your Cataclysm StartPos copy, pause, select **LINK COPY**. Pair only copies with identical gameplay and timing to the original.
3. Use StartPos Switcher to visit every StartPos once. Let gameplay run briefly at each before switching; the coach registers its actual game percentage and coordinate. Turn off forced training in settings while doing this if necessary. No new StartPos objects are inserted.
4. If you want a start excluded, select it with StartPos Switcher, let it run briefly, pause and press **EXEMPT SP**. Press again to re-enable it. This is persisted per copy and coordinate, not per index.
5. Collect attempts from normal or copied levels. **COACH STATS** shows up to three hotspots, evidence, and recommended drill. **TRAIN NOW** queues an immediate drill if enough data exists. Resume and die or restart to begin.
6. Automatic drills trigger after ten completed free attempts on the linked copy (configurable). The next reset selects a real known StartPos; subsequent resets attempt to retain it even if you use the external switcher. Reach the displayed goal three or four times in separate attempts to unlock. Keep playing beyond the goal if you want, or manually restart. An emergency **SKIP / AUTO** button cancels the lock and suspends automatic drills until toggled or the level is reopened. A forty-ended-attempt safety cap releases a stuck drill.
7. **UNLINK COPY** removes the association without deleting the original's history. Linking is manual, not a level downloader or redirect button. Edits or renames change the content fingerprint and may require linking/registering again. No stats are imported from Blitzkrieg.

## What the model learns

- Conditional failure rate per 1% bucket, not just death count. A start at 45% never contributes exposure to 0–44%.
- Separate normal and copied-run statistics. Normal evidence receives more weight. Recent evidence decays each completed run; lifetime evidence contributes a smaller stabilizing term.
- A prior avoids ranking a one-off death as a critical section. Minimum five exposures, two deaths, and recent evidence before recommending.
- Priority combines conditional risk, evidence confidence, and recent normal-run deaths. It chooses a known start at or before the hotspot, at most 18 percentage points earlier. If the closest known start is exempt, the hotspot is skipped instead of routing around that exemption. The goal is five percentage points beyond the death bucket, capped at 100%; repeated successful reaches release the drill. Every attempt can contribute at most one drill success.
- No manipulation of player inputs, physics, hitboxes, online completion or leaderboards. Forced selection is only on a linked copy and uses an existing StartPos with test mode enabled. Vanilla practice checkpoints and platformer mode are not tracked. Switching/resetting without death can record traversed copy portions, but never creates a fake death.
- Statistics are stored locally via Geode saved values. New attempts change the model; there is no LLM, neural network, cloud service, or cheat detection. Disable noclip, speedhack, bots, percentage mods that alter the game API, and other automation when gathering training data.

## Verification / limitations

Run `c++ -std=c++23 tests/coach_tests.cpp -o coach_tests && ./coach_tests` on a machine with a C++ compiler. Tests cover conditional exposure, ranking, exclusions, decay, one success per attempt, release and cap, and serialization. They do not cover game hooks.

The external StartPos Switcher integration is indirect (game objects and reset hooks), not an official switcher API. The switcher's internal index/label may be out of sync during a lock. Hook ordering, music sync, exact progress calculation and pause button positioning require in-game testing. It is possible for another mod to override selection after this hook. If that occurs, disable forced training and use recommendations manually until the integration is adjusted. Use the original and copied levels with matching percentage scales, and verify displayed start percentages before training. Locks are session-local, not persistent; statistics and exemptions persist. The model does not import previous attempts, so it needs fresh observations. The pause menu is deliberately minimal for this preview.

## References
- Geode 5.11.2 release: https://github.com/geode-sdk/geode/releases/tag/v5.11.2
- Geode build action: https://github.com/geode-sdk/build-geode-mod
- Startpos Switcher: https://github.com/capeling/Startpos-Switcher
- Blitzkrieg inspiration: https://github.com/ZhulinskiiDanil/blitzkrieg
