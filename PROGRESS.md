# Progress

How to resume: read `CLAUDE.md`, this file, `PLAN.md`, `docs/dev/CONTRACTS.md` and `DECISIONS.md`, then continue with the first unchecked task under "Next". Never redo a task marked done; `git log` shows what each commit contains.

## Machine facts (build machine, 2026-12-15)

- Node 24 and Git (with LFS) installed. No Python, no C++ compiler, no Unreal Engine.
- Docker Desktop is installed but cannot start: WSL is not installed (needs admin + reboot). See D-047.
- Verification therefore runs on Node: `Tools/TestRunners` (wasm clang for C++ rules, Pyodide for Python), PGlite for SQL.

## Done

- M0.1 repo hygiene (`.gitignore`, `.gitattributes` with LFS, `.editorconfig`).
- M0.2–M0.4 Unreal project, targets, three modules (`Bharat`, `BharatRules`, `BharatEditor`), shared types.
- M0.5 config: engine, game, input, gameplay tags, device profiles (Standard/High/Ultra), Android.
- M0.6 Core: content subsystem, component injection, settings, game instance, IST game clock, collision channels, Core automation tests.
- M0.7 `Tools/DataBuild` (validate + generate) with tests; shared economy tables in `data/tables`.
- M0.8 rules harness (`BharatRules`, native test framework, wasm clang runner). 6 rule tests pass.
- M0.9 build scripts (`Scripts/`).
- M0.10 CI workflows; M10 perf budget gate, server cost estimator, compliance and store documents.
- M0.11 and M2.1–M2.4, M2.6 (WS-B) map pipeline, history importer, editor import tools, zones table. Written but never compiled or run in Unreal, and no real map data downloaded yet: see `docs/manual/WS-B.md`. M2.5 waits for the map credit on the map screen (WS-G).
- WS-C Nakama backend (`Server/nakama`): ledger, accounts, jobs, law, property, store, moderation, history sessions. Offline tests only; it has never run on a real Nakama server. Do steps 1 and 2 of `docs/manual/WS-C.md` before relying on it. Open gap: voice stays off until the backend can verify adults itself (D-223).
- WS-H history missions: framework, rules (44 tests), Quit India mission in full, 12 flagship outlines. Not compiled in Unreal; `BharatHeritageSite.cpp` needs the Phone headers from WS-G. See `docs/manual/WS-H.md`.
- WS-D online core, character, needs, injuries, progression, appearance, Edgegap files. Not compiled in Unreal, no image built, nothing deployed. See `docs/manual/WS-D.md`. The sign-in screens for M1.3 come with WS-G.
- WS-F jobs, economy client, crime, police and combat. Not compiled in Unreal. See `docs/manual/WS-F.md`.
- WS-E vehicles, garages, traffic, traffic law, RTO tests, time and weather. Rules and backend tests pass. Not compiled in Unreal. See `docs/manual/WS-E.md`.
- WS-G phone, interface, social, store, platform, live ops. Not compiled in Unreal. Voice is written but off. See `docs/manual/WS-G.md`.
- Kicks, mutes, Play Integrity, VIP bonus and data retention connected from end to end.
- `Scripts/test_all.sh` runs every offline suite at once in about 30 s.

## In progress

Nothing. All planned code is written.

## Next

1. Install Unreal and compile (`MANUAL_STEPS.md`, parts 1 and 2), then fix what the compiler finds.
2. Run the live Nakama tests (part 3).
3. Work through the rest of `MANUAL_STEPS.md`. Known gaps are in `HANDOVER.md`.

## Test status

| Suite | Command | Last result |
| --- | --- | --- |
| Data validation + generation | `npm test` in `Tools/DataBuild` | 6/6 pass |
| Map pipeline (Python) | `node Tools/TestRunners/run_python_tests.mjs Tools/MapPipeline` | 88/88 pass |
| Nakama backend | `npm run verify` in `Server/nakama` | 109/109 pass; live tests not run |
| History rules and tools | `node Tools/TestRunners/run_rules_tests.mjs --only History` and `run_python_tests.mjs docs/history/tools` | 44/44 and 9/9 pass |
| All C++ rules | `node Tools/TestRunners/run_rules_tests.mjs` | 188/188 pass |
| Everything above | `bash Scripts/test_all.sh` | pass |
| Unreal compile + automation | `Scripts\build_editor_win64.bat`, `Scripts\run_automation_tests.bat` | not run: Unreal Engine not installed |
