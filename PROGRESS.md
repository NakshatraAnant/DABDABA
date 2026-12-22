# Progress

How to resume: read `CLAUDE.md`, this file, `PLAN.md`, `docs/dev/CONTRACTS.md` and `DECISIONS.md`, then continue with the first unchecked task under "Next". Never redo a task marked done; `git log` shows what each commit contains.

## Machine facts (build machine, 2026-12-15)

- Node 24 and Git (with LFS) installed. No Python, no C++ compiler, no Unreal Engine.
- Docker Desktop is installed but cannot start: WSL is not installed (needs admin + reboot). See D-047.
- Verification therefore runs on Node: `Tools/TestRunners` (wasm clang for C++ rules, Pyodide for Python), PGlite for SQL.

## Milestones

| Milestone | Tasks written | Checked so far |
| --- | --- | --- |
| M0 Project skeleton | 11 of 11 | Data, rules and scripts tested. Unreal project never compiled |
| M1 Online core | 8 of 8 | Rules and backend tested. Unreal code never compiled |
| M2 Map pipeline and Mumbai slice | 6 of 6 | Map tools tested. Nothing imported into Unreal yet |
| M3 Body and life | 6 of 6 | Rules and backend tested. Unreal code never compiled |
| M4 Vehicles and traffic law | 8 of 8 | Rules and backend tested. Unreal code never compiled |
| M5 Economy and jobs | 6 of 6 | Rules and backend tested. Unreal code never compiled |
| M6 Crime, police and combat | 9 of 9 | Rules and backend tested. Unreal code never compiled |
| M7 Phone, social and safety | 6 of 6 | Rules and backend tested. Unreal code never compiled |
| M8 UI, store and live ops | 6 of 6 | Rules and backend tested. Unreal code never compiled |
| M9 History missions | 5 of 5 | Rules and backend tested. Unreal code never compiled |
| M10 Ship readiness | 4 of 4 | Test gates run. No build, store page or server exists yet |
| M11 Finish what is open | 6 of 6 | Rules and backend tested. Unreal code never compiled |
| M12 Story campaign | 7 of 7 | Data, rules, backend and portal tested. Unreal code never compiled |
| M13 Make it look real | 4 of 4 | Data, rules, map and editor scripts tested. Unreal code and shaders never compiled; no art yet |
| M14 Photo-match | 2 of 2 | Scoring, gate and Look page tested. Capture tool never compiled; no pictures yet |
| M15 Art plan and handover | 2 of 2 | Costs add up and every asset path in the game is covered, by test. Prices are estimates |
| M16 Character animation | 3 of 4 | Rules and catalogue tested. Unreal code never compiled; no clips or Animation Blueprint yet |

## Done

- M0.1 repo hygiene (`.gitignore`, `.gitattributes` with LFS, `.editorconfig`).
- M0.2–M0.4 Unreal project, targets, three modules (`Dabdaba`, `DabdabaRules`, `DabdabaEditor`), shared types.
- M0.5 config: engine, game, input, gameplay tags, device profiles (Standard/High/Ultra), Android.
- M0.6 Core: content subsystem, component injection, settings, game instance, IST game clock, collision channels, Core automation tests.
- M0.7 `Tools/DataBuild` (validate + generate) with tests; shared economy tables in `data/tables`.
- M0.8 rules harness (`DabdabaRules`, native test framework, wasm clang runner). 6 rule tests pass.
- M0.9 build scripts (`Scripts/`).
- M0.10 CI workflows; M10 perf budget gate, server cost estimator, compliance and store documents.
- M0.11 and M2.1–M2.4, M2.6 (WS-B) map pipeline, history importer, editor import tools, zones table. Written but never compiled or run in Unreal, and no real map data downloaded yet: see `docs/manual/WS-B.md`. M2.5 waits for the map credit on the map screen (WS-G).
- WS-C Nakama backend (`Server/nakama`): ledger, accounts, jobs, law, property, store, moderation, history sessions. Offline tests only; it has never run on a real Nakama server. Do steps 1 and 2 of `docs/manual/WS-C.md` before relying on it.
- WS-H history missions: framework, rules (44 tests), Quit India mission in full, 12 flagship outlines. Not compiled in Unreal; `DabdabaHeritageSite.cpp` needs the Phone headers from WS-G. See `docs/manual/WS-H.md`.
- WS-D online core, character, needs, injuries, progression, appearance, Edgegap files. Not compiled in Unreal, no image built, nothing deployed. See `docs/manual/WS-D.md`. The sign-in screens for M1.3 come with WS-G.
- WS-F jobs, economy client, crime, police and combat. Not compiled in Unreal. See `docs/manual/WS-F.md`.
- WS-E vehicles, garages, traffic, traffic law, RTO tests, time and weather. Rules and backend tests pass. Not compiled in Unreal. See `docs/manual/WS-E.md`.
- WS-G phone, interface, social, store, platform, live ops. Not compiled in Unreal. See `docs/manual/WS-G.md`.
- Kicks, mutes, Play Integrity, and data retention connected from end to end.
- `Scripts/test_all.sh` runs every offline suite at once in about a minute.
- Dev Portal (`Tools/DevPortal`, started by `Scripts/dev_up`). The game and the code are named DABDABA (D-801).
- M11: rename, 18+ accounts, no XP bonus, ads off, voice for verified adults, faction management with a log, tourist guide job, bank statement, saved police cases, chat room checks, Hindi names.
- M12: story campaign. 42 missions in data, 12 playable: Prologue, Act 1, Kalinga and Quit India as Kamla. Story director, gendered dialogue, ancestor faces, Bahi app, server progress, scripts, Dev Portal Story page. Neither chapter may ship until historians sign. Not compiled in Unreal. See `docs/manual/M12_story.md`.
- M13: the look. Light presets, real sun, manual exposure, weather effects, wet people, vehicle wear, era looks, zone clutter, near and far crowds, master material script, material check in CI. The lighting method still needs a phone test. See `docs/manual/M13_look.md`.
- M14: photo-match. Capture commandlet for 12 shots on each tier and preset, Dev Portal Look page with a blind test, `RELEASE_CHECKLIST.md` checked by the data build. See `docs/manual/M14_photo_match.md`.
- M15: `ART_PRODUCTION.md` (written from `data/art_plan.json`), `SCAN_PLAN.md`, final `HANDOVER.md` and `MANUAL_STEPS.md`.
- M16: character animation. Engine-free rules (gait, events, stride warping, lean, two-bone IK, foot placement, look-at, breathing, shivering, flinches, rider lean, steering hands, cabin sway, level of detail per tier), a catalogue of 172 animations tied to the art plan, `UDabdabaAnimInstance`, the Dabdaba Procedural Layer node, a server-checked action clip player hooked into jobs and arrests, console commands and automation tests. See `docs/manual/M16_animation.md`.

## In progress

**First playable, branch `feat/first-playable`. Current gate: 0, stopped.**

| Gate | State | Last proof | Next step |
| --- | --- | --- | --- |
| 0 Machine ready | **Stopped** on 22 Dec 2026: 7.7 GB memory, Intel UHD graphics, no Unreal, Visual Studio, Android tools or WSL | [artifacts/gates/0/RESULT.md](artifacts/gates/0/RESULT.md): offline tests 12 of 12 suites pass; engine moved to 5.8 for API 36 (D-852) | Founder fits 2 × 16 GB in this laptop (D-854, step 0.1), then `MANUAL_STEPS.md` steps 0.2 to 0.6 |
| 1 to 7 | Not started | | |

How to resume: on this laptop with 32 GB, run `bash Scripts/test_all.sh`, then ask Claude Code to "repeat Gate 0, then go on to Gate 1". Gate 1 starts with `Scripts\build_editor_win64.bat`.

## Next

1. Gate 0 again on this laptop with 32 GB fitted and the tools from `MANUAL_STEPS.md` steps 0.2 to 0.6.
2. Gate 1: compile DabdabaRules, Dabdaba, DabdabaEditor with `Scripts\build_editor_win64.bat`, then `Scripts\run_automation_tests.bat`.
3. Gate 2: the backend in Docker and the live tests.

## Test status

| Suite | Command | Last result |
| --- | --- | --- |
| Data validation + generation | `npm test` in `Tools/DataBuild` | pass |
| Map pipeline (Python) | `node Tools/TestRunners/run_python_tests.mjs Tools/MapPipeline` | 95/95 pass |
| Nakama backend | `npm run verify` in `Server/nakama` | 142/142 pass; live tests not run |
| History rules and tools | `node Tools/TestRunners/run_rules_tests.mjs --only History` and `run_python_tests.mjs docs/history/tools` | 44/44 and 9/9 pass |
| All C++ rules | `node Tools/TestRunners/run_rules_tests.mjs` | 223/223 pass |
| Dev Portal | `npm test` in `Tools/DevPortal` | 11/11 pass |
| Everything above | `bash Scripts/test_all.sh` | 12 of 12 suites pass (22 Dec 2026) |
| Unreal compile + automation | `Scripts\build_editor_win64.bat`, `Scripts\run_automation_tests.bat` | not run: Unreal Engine not installed |
