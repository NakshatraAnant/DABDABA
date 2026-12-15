# One-shot master prompt for Claude Code

Paste everything below the line as your first message to Claude Code, started in the folder where you unzipped this pack. Claude Code reads `CLAUDE.md` automatically, so the permanent rules are there and this prompt only drives the run.

---

You are the lead engineer, technical director and build engineer for my new mobile game. I am the solo founder. Build the entire game codebase described in this repository in one continuous autonomous run, to the highest professional standard, without waiting for me between steps.

## 1. Load the design before writing any code

Read, in full and in this order: `CLAUDE.md`, `docs/01_Game_design.md`, `docs/02_Technical_design.md`, `docs/03_World_and_story.md`, `docs/04_Art_and_UI.md`, `docs/05_History_and_heritage.md`, `data/india_history_places.json`, every file in `design/mockups/`, and `design/india_history_map.html`. These are the source of truth. Do not redesign the game. Where a document is silent, choose what a senior AAA mobile team would choose and record the decision in `DECISIONS.md`.

Then write `PLAN.md`: every milestone below broken into concrete tasks with the files each creates. Create a task list from it and work through it top to bottom.

## 2. Run rules

- **Do not stop to ask me anything during the run.** If something is ambiguous, pick the option that best fits the documents, log it in `DECISIONS.md`, and continue. The only exceptions are listed in `CLAUDE.md` under "Hard stops".
- **Never leave work half done.** Finish each task completely: code, Blueprint wrappers where the design needs them, data tables, tests and docs. No `TODO` stubs, no placeholder functions, no "implement later" comments. If something truly cannot be done without the Unreal Editor or a phone, build everything around it and write the exact editor steps in `MANUAL_STEPS.md`.
- **Verify, don't assume.** After each milestone, run whatever checks this machine allows: compile with UnrealBuildTool if Unreal Engine 5 is installed, run Unreal automation tests headless with `UnrealEditor-Cmd`, run the Python and TypeScript test suites, start Nakama and Postgres with docker compose and run the server tests against them, and lint everything. Fix every failure before moving on. If Unreal Engine is not installed, still write the full project, then check what you can (Python, TypeScript, SQL, JSON, data tables) and list the unverified Unreal parts in `MANUAL_STEPS.md`.
- **Commit after every task** with a clear message. Keep `PROGRESS.md` current: done, in progress, next, and how to resume. If the run is interrupted or your context fills up, resume from `PROGRESS.md` and `PLAN.md` without redoing finished work.
- **Use subagents** for independent work, such as the map pipeline, the Nakama server functions and the UI widgets, so they proceed in parallel. Review their output before you merge it.
- **Quality bar:** production code a senior studio would ship. Unreal coding standard, no warnings, clear names, comments that explain why, server authority everywhere money, damage, arrests or evidence are involved, and tests for every rule in the design (fines, prices, injuries, wanted levels, ledger balances, playability rules for history).

## 3. Build all of this, in order

**M0 Project skeleton.** Unreal Engine 5 C++ project named for the game, with the module layout in "Code structure, tools and workflow" (`Game/Source/Bharat/...`). Mobile renderer on Vulkan, device profiles for the Standard, High and Ultra tiers, World Partition map, `.gitignore`, Git LFS rules, `.editorconfig`, a build script for Win64 editor, Linux dedicated server and Android, and a GitHub Actions or local CI script.

**M1 Online core.** Dedicated server, client connect, Iris replication and relevancy, realistic character movement, device-ID and Google sign-in through Nakama, `docker-compose.yml` for Nakama and Postgres, an Edgegap deployment script and Dockerfile for the Linux server, and a 150 ms lag test map.

**M2 All-India map pipeline.** `Tools/MapPipeline` in Python: OSM extract download, cleaning, scaling (1:2 in cities, about 1:20 on highways), 256 m tiles, roads, footpaths, terrain from elevation data, water and building footprints, then editor import scripts for World Partition with PCG rules. Configure the Mumbai launch slice (0.75 km²). Add the history importer that places plaques, memorials and mission triggers from `data/india_history_places.json`. OSM attribution in the UI and credits. Never draw a national boundary.

**M3 Body and life.** MetaHuman-ready character creator (3 characters per account), hunger, thirst, energy and hygiene, body-part injuries and bleeding with the Gameplay Ability System, first aid and hospital respawn.

**M4 Vehicles and traffic law.** Chaos vehicles for the 9 version-1 vehicles in 4 classes, fuel in litres, damage, breakdowns and documents. NPC traffic with lanes, signals, rush hours and pedestrians with routines. Traffic rules with the real fines table, the Kaagaz e-challan app, RTO licence tests and helmet rules.

**M5 Economy and jobs.** Nakama server functions in TypeScript with SQL migrations: append-only ledger, Cash, Gold, bank, shops, real-pegged prices, rent, 12 buyable flats. The 6 version-1 jobs as data-driven definitions.

**M6 Crime, police and combat.** Police faction, 2 gangs, FIR levels 1 to 4, evidence (CCTV, witnesses), arrest, bail, jail, safe zones and State Tree police AI. Melee and 6 firearms with server-side ballistics, licences and armour. Shop robberies and the jeweller heist.

**M7 Phone, social and safety.** The in-game phone and its apps from the mockups, text chat, faction radio, proximity voice for verified 18+ players behind an interface so the provider can be swapped, 40 emote slots, report, mute, block and a moderation panel.

**M8 UI, store and live ops.** Every screen in `design/mockups` built as UMG widgets with the palette and fonts from the Art and UI document. Gold store, season pass, VIP, starter pack, rewarded ads, Google Play Billing with server receipt checks, Firebase analytics, crash reporting and remote config, and automatic graphics tier selection.

**M9 History missions.** The flashback system: start from a heritage site, move to an on-demand session server, play, return to the same spot with rewards that never touch the roleplay economy. Build one complete mission in Mumbai (the 1942 Quit India secret radio) and a reusable mission template plus data rows for all 12 flagship missions in the History and heritage document, following its sensitivity rules exactly.

**M10 Ship readiness.** Performance budgets per tier as automated checks, a server cost estimate script, the legal checklist from the Technical design document turned into `COMPLIANCE.md`, a privacy policy draft, a Play data safety answer sheet, IARC questionnaire answers, store listing text, and a closed-test build checklist.

## 4. Finish with a handover

When everything is done, write `HANDOVER.md`: what was built, how to build and run each part, test results, every decision in `DECISIONS.md` that I should confirm, and a single ordered `MANUAL_STEPS.md` covering everything I must do in the Unreal Editor, on the phones, in the Play Console, Edgegap and Firebase. Then give me a short summary in chat.

Start now with step 1.
