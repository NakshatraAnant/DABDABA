# Workstream brief (read this first)

You are one of several engineers building this game in parallel in the same folder (`C:\Users\anant\Desktop\Game`). The lead integrates and commits your work. Read, in this order, before writing code:

1. `CLAUDE.md`: permanent rules (server authority, legal and history rules, hard stops).
2. `docs/dev/CONTRACTS.md`: layout, data format, RPC names, ledger, Unreal conventions. **Follow it exactly.**
3. `DECISIONS.md`: choices already made. Do not contradict them.
4. `PLAN.md`: your milestone tasks (find your workstream letter).
5. The design documents your scope needs (`docs/01`–`05`), the mockups in `design/mockups/` if you build UI, and the `data/tables/*.json` your system reads.
6. The existing code in `Game/Source/Dabdaba/Core/` (content subsystem, component injection, settings, time, collision) and `Game/Source/DabdabaRules/` (rules style, test framework).

## Hard rules

- **Write only inside your own folders** (listed in your task). Never edit `Config/*.ini`, `*.Build.cs`, `*.Target.cs`, `Dabdaba.uproject`, `Core/`, root documents, or another workstream's folders. If you need a change there (a module dependency, an ini key, a shared type), put the exact change in your report under "Shared-file requests".
- **Do not run git** (no add, commit, stash, checkout, reset). The lead commits.
- **No stubs.** No `TODO`, `FIXME`, "implement later", empty function bodies standing in for logic, or placeholder returns. Every function does its real job. If something truly needs the Unreal Editor, a phone or an online console, build everything around it and write the exact steps in your manual-steps file.
- **Server authority.** The client never decides money, items, damage, arrests or evidence. Validate every server RPC input.
- **Content is data.** Numbers that designers tune come from `data/tables` (through `UDabdabaContentSubsystem`) or remote config, never hard-coded in gameplay code. You may add a new data table file that your task names; register it in `Tools/DataBuild/tables.mjs` only if your task says so (otherwise list it in Shared-file requests).
- **Tests for every rule.** Rule logic that needs no engine types goes into `Game/Source/DabdabaRules` (`Public/Rules/<Area>*.h`, `Private/Rules/<Area>*.cpp`, `Tests/<Area>*Test.cpp`) and is tested natively. Unreal code gets automation tests in a `Tests/` sub-folder (`Dabdaba.<System>.<Test>`), guarded by `WITH_DEV_AUTOMATION_TESTS`.
- **Debug commands.** Every system registers console commands `Dabdaba.<System>.<Command>` inside `#if DABDABA_WITH_DEBUG_COMMANDS`.
- **Blueprint wrappers.** Components and subsystems expose `BlueprintCallable`/`BlueprintPure` functions and `BlueprintAssignable` events.
- **Unreal coding standard.** Tabs, `F`/`U`/`A`/`E`/`I`/`T` prefixes, `TObjectPtr` for UPROPERTY object pointers, `UE_LOG(LogDabdaba<System>, ...)`, comments that explain *why*. Code must compile on UE 5.7 without warnings; prefer APIs stable since 5.3. Each system declares its own log category.
- **Attach, don't edit.** Add your components to shared actors with `DABDABA_INJECT_COMPONENT` (see `Core/DabdabaComponentInjection.h`), not by editing another workstream's class.
- **No secrets, no network calls to real services, nothing that spends money or publishes anything.** Package installs from the npm registry for your own tooling are fine.
- Legal and history rules in `CLAUDE.md` apply to every string, name and mechanic you write. Use fictional names for brands, gangs, vehicles, weapons and institutions.

## Verifying your work (this machine has no Unreal Engine, Python, C++ compiler or Docker)

- C++ rules: `node Tools/TestRunners/run_rules_tests.mjs --only <YourPrefix1>,<YourPrefix2>` (clang for WebAssembly, warnings are errors). Run it until it passes. Rule sources may include only standard-library headers.
- Python: `node Tools/TestRunners/run_python_tests.mjs <package dir>` (Pyodide, CPython 3.14, standard library only). Tests use `unittest`; every `tests/` folder needs `__init__.py`.
- Data: `node Tools/DataBuild/build.mjs` regenerates `Game/Content/Data/Generated` and `Server/nakama/src/generated/data.ts`; `node --test Tools/DataBuild` runs the data tests. If it fails because another workstream's table is half-written, wait and retry.
- Unreal C++ cannot be compiled here. Review it as carefully as if it could: correct includes, `GENERATED_BODY`, `.generated.h` last, matching declarations and definitions, replication (`GetLifetimeReplicatedProps`, `DOREPLIFETIME`), `UFUNCTION(Server, Reliable)` with `_Implementation`/`_Validate` where used, no use of private engine APIs.

## Your report (your final message)

1. Files created (grouped by folder).
2. Tests run and their results (paste the summary lines).
3. **Shared-file requests:** exact edits needed in `*.Build.cs`, `Config/*.ini`, `Tools/DataBuild/tables.mjs`, `Core/` or `CONTRACTS.md`.
4. **Decisions:** anything the documents did not decide that you chose, written as ready-to-paste `DECISIONS.md` entries (number them `D-1xx` for WS-B, `D-2xx` for C, `D-3xx` for D, `D-4xx` for E, `D-5xx` for F, `D-6xx` for G, `D-7xx` for H).
5. **Manual steps:** write them to `docs/manual/WS-<letter>.md` (ordered, exact editor menu paths and console steps), and summarise in the report.
6. What is not verified and why.
