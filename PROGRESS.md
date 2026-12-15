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

## In progress

- Parallel workstreams B–H (see PLAN.md table).

## Next

- M0.10 CI workflows, M0.11 map creation script (WS-B), then milestones M1–M9 via workstreams, then M10 and handover.

## Test status

| Suite | Command | Last result |
| --- | --- | --- |
| Data validation + generation | `node --test Tools/DataBuild` | 4/4 pass |
| C++ rules (native) | `bash Scripts/test_rules.sh` | 6/6 pass |
| Unreal compile + automation | `Scripts\build_editor_win64.bat`, `Scripts\run_automation_tests.bat` | not run: Unreal Engine not installed |
