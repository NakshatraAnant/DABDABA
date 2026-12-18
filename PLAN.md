# Build plan

Source of truth: `CLAUDE.md`, `docs/01–05`, `data/`, `design/`. Interfaces: `docs/dev/CONTRACTS.md`. Choices: `DECISIONS.md`. Status: `PROGRESS.md`.

Work is split into workstreams that write to disjoint folders so they can run in parallel. The lead (WS-A) owns every shared file: `Config/*.ini`, `*.Build.cs`, `*.Target.cs`, `Bharat.uproject`, `Core/BharatTypes.h`, `data/tables` for shared economy tables, and the top-level docs. A workstream that needs a change to a shared file records it in its report and the lead applies it.

| WS | Scope | Folders |
| --- | --- | --- |
| A | Lead: skeleton, shared types, data build, rules harness, integration, M10, handover | `Game/Bharat.uproject`, `Game/Config`, `Game/Source/*.cs`, `Game/Source/Bharat/Core`, `Game/Source/BharatRules/Private/TestMain.cpp`, `Tools/DataBuild`, `Tools/Perf`, `Scripts`, `.github`, root docs |
| B | Map pipeline and history importer | `Tools/MapPipeline`, `Game/Content/Python`, `data/tables/zones.json`, `Game/Source/BharatEditor` |
| C | Nakama backend | `Server/nakama` |
| D | Online core and body: net, backend client, character, needs, injuries, creator | `Game/Source/Bharat/{Net,Backend,Character}`, `Server/edgegap`, rules `Needs*`, `Injury*`, `Progression*`, `data/tables/{needs,injuries}.json` |
| E | Vehicles, traffic, traffic law | `Game/Source/Bharat/{Vehicles,World}`, `Law/Traffic*`, rules `Vehicle*`, `Traffic*`, `Fare*` |
| F | Jobs, crime, police, combat | `Game/Source/Bharat/{Jobs,Combat,Economy}`, `Law/` (except Traffic*), rules `Combat*`, `Wanted*`, `Evidence*`, `Jobs*` |
| G | UI, phone, social, safety, store, platform | `Game/Source/Bharat/{UI,Phone,Social,Platform,LiveOps}`, `Game/Plugins/BharatPlatform`, rules `Chat*`, `Store*`, `DeviceTier*`, `data/tables/{emotes,events,device_tiers}.json` |
| H | History missions | `Game/Source/Bharat/History`, rules `History*`, `data/tables/history_missions.json`, `docs/history/` |

## M0 Project skeleton (WS-A)

- [x] M0.1 Repository hygiene: `.gitignore`, `.gitattributes` (Git LFS for uasset/umap/fbx/png/wav...), `.editorconfig`, `README.md` section for developers.
- [x] M0.2 Unreal project: `Game/Bharat.uproject` (plugins: ChaosVehicles, GameplayAbilities, StateTree, GameplayStateTree, Iris, PCG, EnhancedInput, CommonUI, OnlineSubsystemGooglePlay, EOSVoiceChat, WebSockets, PythonScriptPlugin, EditorScriptingUtilities, BharatPlatform).
- [x] M0.3 Targets: `Bharat.Target.cs`, `BharatClient.Target.cs`, `BharatServer.Target.cs`, `BharatEditor.Target.cs`.
- [x] M0.4 Modules: `Bharat` (runtime), `BharatRules` (engine-free rules), `BharatEditor` (editor). Module classes, log categories, `Core/BharatTypes.h` shared enums.
- [x] M0.5 Config: `DefaultEngine.ini` (Vulkan mobile renderer, mobile deferred on High+/forward on Standard, World Partition, LWC, Iris, net tick 30 Hz, relevancy), `DefaultGame.ini`, `DefaultInput.ini`, `DefaultScalability.ini`, `DefaultDeviceProfiles.ini` (Android_Standard/High/Ultra + matching rules), `Android/AndroidEngine.ini`, `DefaultGameplayTags.ini`, `DefaultEditor.ini`.
- [x] M0.6 Content subsystem: `Core/BharatContentSubsystem.{h,cpp}` (registers tables, loads generated JSON into `UDataTable`, remote-config overrides), `Core/BharatGameInstance`, `Core/BharatGameMode`, `Core/BharatGameState`, `Core/BharatPlayerController`, `Core/BharatSettings` (developer settings), `Core/BharatTimeSubsystem` (IST game clock, D-020).
- [x] M0.7 Data build: `Tools/DataBuild` (Node, no dependencies) validating `data/tables` + history dataset, writing `Game/Content/Data/Generated/*.json` and `Server/nakama/src/generated/data.ts`; schemas in `data/schemas/`; tests.
- [x] M0.8 Rules harness: `Game/Source/BharatRules` module skeleton, `Tests/TestMain.cpp` + `BharatTest.h` mini framework, `Scripts/test_rules.sh` (g++ native or Docker gcc).
- [x] M0.9 Build scripts: `Scripts/build_editor_win64.bat`, `Scripts/build_server_linux.sh|.bat`, `Scripts/build_android.bat`, `Scripts/run_automation_tests.bat`, `Scripts/test_all.sh`, `Scripts/build_data.sh`.
- [x] M0.10 CI: `.github/workflows/ci.yml` (data build, rules tests, Python tests, Nakama tests with service containers, lint) and `.github/workflows/unreal.yml` (self-hosted runner with UE: compile + automation tests).
- [x] M0.11 World Partition map: `Content/Python/bharat_create_maps.py` creates `/Game/Maps/Mumbai/Mumbai_WP` (World Partition, data layers per zone), `/Game/Maps/Test/LagTest`, `/Game/Maps/Frontend`.

## M1 Online core (WS-D, backend parts WS-C)

- [x] M1.1 Net: `Net/BharatNetSettings`, Iris replication setup, `Net/BharatRelevancy` (250 m players and vehicles, 80 m small objects), `Net/BharatServerTravel` (city ↔ session server hand-over with return location), net debug commands.
- [x] M1.2 Backend client: `Backend/BharatNakamaClient` (HTTP auth device/Google, session refresh, RPC, realtime socket), `Backend/BharatBackendSubsystem` (client), `Backend/BharatServerBackendSubsystem` (server `srv_*` with http key), typed request/response structs, retry with idempotency keys.
- [x] M1.3 Login flow: device-ID guest and Google Play Games sign-in through `OnlineSubsystemGooglePlay` → Nakama `authenticate/google`; age gate and DPDP consent screens (UI by WS-G), `account_bootstrap`.
- [x] M1.4 Join and validation: `ABharatGameMode::PreLogin` → `srv_session_validate`, `ABharatPlayerState` profile.
- [x] M1.5 Movement: `Character/BharatCharacter`, `Character/BharatCharacterMovementComponent` (realistic acceleration, walk/jog/sprint, stamina, limp from injuries, server checks for impossible moves).
- [x] M1.6 Docker: `Server/nakama/docker-compose.yml`, `.env.example`, Nakama config (WS-C).
- [x] M1.7 Edgegap: `Server/edgegap/Dockerfile`, `deploy.sh`, `edgegap_app.json`, server start script.
- [x] M1.8 Lag test: packet simulation profile, `LagTest` map script, automation test that runs movement under 150 ms.

## M2 Map pipeline and Mumbai slice (WS-B)

- [x] M2.1 `Tools/MapPipeline` package: `config/` (regions, Mumbai slice bbox, scales, layer rules), `extract.py` (Geofabrik India extract or Overpass bbox, DEM tiles from Copernicus GLO-30/SRTM), `clean.py` (keep roads, rail, water, coast, parks, land use, buildings; merge tiny roads; snap junctions; drop private and sensitive sites), `scale.py` (1:2 cities, ~1:20 highways, smooth transition), `tile.py` (256 m tiles), `roads.py` (lanes, markings, footpaths, junctions, signals, one-ways), `terrain.py` (heightmaps per tile), `water.py`, `buildings.py` (footprint extrusion, region kit choice), `props.py`, `navigation.py` (lanes, pedestrian paths, parking), `export.py` (tile manifests for Unreal), `attribution.py`, `boundary_guard.py` (fails the build if any national/state boundary geometry is exported).
- [x] M2.2 History importer: `history_import.py` reads `data/india_history_places.json`, validates rules (playability, sensitivity), converts lat/lon to world coordinates with the same projection and scale, emits plaques, memorials and mission triggers per tile; refuses gameplay triggers for High-sensitivity rows beyond the data row.
- [x] M2.3 Editor import: `Game/Content/Python/bharat_map_import.py` (World Partition actors per tile: landscape/heightmap, road splines, water bodies, building instances, PCG volumes, data layers), `bharat_history_place.py`, PCG rule assets description `Tools/MapPipeline/pcg_rules/*.json`; `BharatEditor` commandlet `BharatImportMap`.
- [x] M2.4 Mumbai slice config: 0.75 km² game area, zones, turf blocks, safe zones, landmarks (3 hand-polished), `data/tables/zones.json`.
- [x] M2.5 OSM attribution string in map UI and credits (`Credits.md`, string table) and ODbL data-request process doc.
- [x] M2.6 Tests: pytest for every stage with fixture OSM/DEM data (no network), boundary guard tests, history importer tests.

## M3 Body and life (WS-D)

- [x] M3.1 Character creator data: 24 face presets, 12 skin tones, 4 body types, height/weight, hair, facial hair, tattoos, age lines, clothing slots; `Character/BharatAppearance` (MetaHuman-ready parameter set), `character_create` flow with name filter (backend).
- [x] M3.2 Needs: rules `Needs` (drain per real time per design table, heat multiplier for thirst), `Character/BharatNeedsComponent` (server-authoritative, replicated, effects: stamina, blur, NPC reactions, job refusal).
- [x] M3.3 Injuries with GAS: `Character/BharatAbilitySystemComponent`, `Character/BharatHealthAttributeSet` (Health, Armour, Blood), `Character/BharatInjuryComponent` (per body part: bleeding, fracture, head injury), gameplay effects in C++, crash injuries from speed/helmet/seatbelt (rules `Injury`).
- [x] M3.4 First aid, ambulance call, downed state (5 min), hospital respawn with bill (`srv_charge`) and memory-loss rule, permanent death only by player choice.
- [x] M3.5 Progression: level 1–100 XP curve, six skills with capped perks, Civic/Street reputation (rules `Progression`).
- [x] M3.6 Tests: rules tests + automation tests for needs, injuries, downed/respawn, progression.

## M4 Vehicles and traffic law (WS-E)

- [x] M4.1 Vehicle framework: `Vehicles/BharatVehiclePawn` (Chaos wheeled vehicle), `Vehicles/BharatTwoWheelerMovement` (lean/counter-steer/pillion balance on Chaos), setups for all 10 vehicle rows from data, assists (traction, steering, brake: Full→Off).
- [x] M4.2 Fuel in litres (consumption by engine load and mass), damage (panels, detachables, engine, radiator), breakdowns (puncture, overheating, battery, wear), servicing, tip-over for overloaded autos.
- [x] M4.3 Documents: registration, insurance, PUC, licence classes and learner rules; `Vehicles/BharatVehicleDocuments`.
- [x] M4.4 NPC traffic: `World/BharatTrafficSubsystem` (client-local, seeded per tile + server clock), lanes, signals with phases, rush hours, horn reactions; `World/BharatCrowdSubsystem` pedestrians with daily routines (State Trees); promotion to networked actor on interaction.
- [x] M4.5 Traffic law: `Law/BharatTrafficLawSubsystem` (server): red signal, over-speed, helmet, seatbelt, phone, wrong way, no-parking detection; junction cameras; NPC traffic police; e-challan via `srv_challan_issue`; licence suspension after 3 serious offences.
- [x] M4.6 RTO licence tests: learner quiz, driving test courses per class, `Vehicles/BharatRtoTest`.
- [x] M4.7 Time and weather: `World/BharatTimeOfDay` (Mumbai latitude sun), `World/BharatWeatherSubsystem` (season from IST date; monsoon flooding of low streets).
- [x] M4.8 Tests.

## M5 Economy and jobs (WS-C backend, WS-F game side)

- [x] M5.1 SQL migrations: ledger, wallet cache, characters, inventory + item ledger, owned vehicles + documents, properties/tenancies, challans, licences, jobs/shifts, factions, criminal records, purchases, pass, VIP, ads, reports, moderation, bans, strikes, history progress, playtime, consents.
- [x] M5.2 Ledger functions and audit; wallet, bank, transfers (5% fee, level 10+, daily cap), shops, rent, flats (12, one per server), property tax, real-pegged prices from generated data.
- [x] M5.3 Job payouts: `srv_job_task` validation for all six jobs (rate caps, plausible speed, cooldowns, min distance), police salary and bonuses, vendor sales, mechanic repairs, courier packages.
- [x] M5.4 Game side: `Jobs/BharatJobSubsystem`, `Jobs/BharatJobComponent`, one class per job (`AutoDriver`, `Delivery`, `Vendor`, `Mechanic`, `Police`, `Courier`) that measures task facts and reports them; Blueprint folder structure `Content/Blueprints/Jobs/<Job>/`.
- [x] M5.5 Economy client: `Economy/BharatEconomySubsystem` (wallet cache, shop purchase flow), `Economy/BharatShopActor`.
- [x] M5.6 Tests: TypeScript unit tests for every rule; integration tests against Nakama + Postgres.

## M6 Crime, police and combat (WS-F)

- [x] M6.1 Factions: police (20 seats), Bichhoo Company and Laal Topi (15 each), ranks 1–10, duty, radio channel ids; `Law/BharatFactionComponent`.
- [x] M6.2 FIR levels 1–4 (5 behind config), crime registry, clearing out of sight, `Law/BharatWantedComponent`, `Law/BharatLawSubsystem`.
- [x] M6.3 Evidence: CCTV clips (camera actors), witnesses (NPC + player reports), casings, fingerprints; warrants; `Law/BharatEvidenceSubsystem`.
- [x] M6.4 Arrest, cuffing, lock-up, bail, jail timer and jail yard; `Law/BharatArrestComponent`, `Law/BharatJailSubsystem`.
- [x] M6.5 Safe zones (station, hospitals, places of worship, job centre, 50 m around homes); `Law/BharatSafeZoneVolume`.
- [x] M6.6 Police AI with State Trees: patrol, respond, pursue, roadblock, arrest; NPC backfill scaled by player police online.
- [x] M6.7 Combat: melee (fists, lathi, bat), six firearms, server-side ballistics (travel time, drop, penetration), hit validation (range, line of sight, fire rate, recoil), armour, licences, unlicensed weapon crime, aim assist settings.
- [x] M6.8 Shop robberies and the jeweller heist (stages, police alert, cooldown); new-player protection; random-killing penalty and moderation flag.
- [x] M6.9 Tests.

## M7 Phone, social and safety (WS-G, backend WS-C)

- [x] M7.1 Phone framework and apps: Map, Jobs, Bank, Messages, Contacts, Chirp, Camera, Store, Faction, Kaagaz, Health, Settings, Taxi and food-delivery request apps.
- [x] M7.2 Text chat (Nakama channels: proximity-free global, local, crew, faction radio), quick phrases, Hindi/English/Hinglish filter (server hook + client pre-check).
- [x] M7.3 Proximity voice: `Social/IBharatVoiceProvider`, EOS implementation, null implementation, whisper/talk/shout 3/12/30 m, push-to-talk default, 18+ verified only, ducking. Written but switched off for everyone: see HANDOVER.md.
- [x] M7.4 Emotes: 40 emote rows, emote wheel.
- [x] M7.5 Report (60 s replay clip + chat log), mute, block, moderation panel (warn, mute, kick, temp ban, perm ban, queue), strikes and shadow-mute.
- [x] M7.6 Tests.

## M8 UI, store and live ops (WS-G, backend WS-C)

- [x] M8.1 Style: palette (Ink, Paper, Saffron, Teal, Siren red, Police blue, Gold), Teko/Mukta fonts, text scale 100/125/150%, colour-blind modes, minimum sizes.
- [x] M8.2 Screens from mockups: Title and server select, Character creator, HUD (on foot and riding), Phone home, Map (with OSM attribution), Store, Health, Kaagaz; plus age gate, consent, settings, accessibility, loading with roleplay code.
- [x] M8.3 Store: Gold packs, cosmetics, season pass (50 tiers), VIP, starter pack (after first hour), rewarded ads (5/day); Google Play Billing via `OnlineSubsystemGooglePlay` with `iap_validate` receipts; refunds revoke.
- [x] M8.4 Platform: Firebase Analytics, Crashlytics, Remote Config (UPL plugin), Play Integrity at login, automatic graphics tier (chipset, RAM, 15 s benchmark) with manual override.
- [x] M8.5 Live ops: event scheduler (9 pm IST daily, weekly rhythm), store rotation (Monday), season calendar, push opt-in.
- [x] M8.6 Tests.

## M9 History missions (WS-H)

- [x] M9.1 Flashback flow: heritage site trigger → session server allocation (Edgegap session) → travel → play → return to the same spot; rewards via `srv_history_complete` (badges, guide knowledge, period cosmetics only).
- [x] M9.2 Mission framework: `History/BharatHistoryMissionDefinition` (data asset), objectives, checkpoints, era rules, sensitivity rules enforced in code (no civilian targets, worship sites indestructible, sacred figures not playable, outcome matches history), "What really happened" screen, ending at the real site today.
- [x] M9.3 Quit India secret radio (Mumbai 1942): full mission script, objectives, stealth and broadcast mechanics, police detection vans, non-violent rule, ending at the maidan today.
- [x] M9.4 Data rows for all 12 flagship missions and a reusable template; tourist guide job hooks.
- [x] M9.5 Tests: playability rules for every dataset row, mission data validation.

## M10 Ship readiness (WS-A)

- [x] M10.1 Performance budgets per tier as automated checks (`Tools/Perf/budgets.json`, automation test reading stat captures, CSV profiler gate script).
- [x] M10.2 Server cost estimate script (`Tools/Perf/server_cost.py` / `.mjs`).
- [x] M10.3 `COMPLIANCE.md`, `legal/PRIVACY_POLICY.md`, `legal/PLAY_DATA_SAFETY.md`, `legal/IARC_ANSWERS.md`, `legal/STORE_LISTING.md`, `legal/DATA_INVENTORY.md`, `CLOSED_TEST_CHECKLIST.md`.
- [x] M10.4 `HANDOVER.md`, `MANUAL_STEPS.md`.
