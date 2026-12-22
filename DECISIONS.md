# Decisions

Choices made where the design documents are silent or ambiguous. Each entry gives the choice, the reason, and whether the founder should confirm it (**Confirm**). Newer entries are appended at the end; earlier ones are never rewritten, only superseded by a later entry.

## Project and tooling

**D-001 Project and module name: `Dabdaba` (first `Bharat`, renamed under D-801).** The Technical design names `Game/Source/Dabdaba/` with "name to change with the game". The project file is `Game/Dabdaba.uproject`; the player-facing title stays "DABDABA" in a localised string (`Title.GameName`) so renaming the game is a one-line change. Renaming the C++ module later uses Core Redirects. **Confirm** the working title when you have one.

**D-002 Engine version 5.7 (replaced by D-852: now 5.8).** `EngineAssociation` is `5.7`, the latest stable line we can target from December 2026 documentation. The project uses no 5.7-only API in a way that blocks 5.6; switching is a one-line change in `Dabdaba.uproject`. **Confirm** the version you install.

**D-003 Engine-free rules library (`DabdabaRules`).** Fines, prices, injuries, needs drain, wanted levels, ballistics falloff, TTK, fare meters and history playability rules are written as plain C++17 functions with no Unreal types, in a separate module that the game module calls. They are unit-tested natively with a g++ build (in Docker on machines without a compiler) and again through Unreal automation tests. Reason: this machine has no Unreal Engine, and a senior team keeps rules testable without booting the engine anyway.

**D-004 One content source for client and server.** `data/tables/*.json` feeds both the Unreal DataTables (via generated JSON, built into `UDataTable` at runtime or baked by an editor script) and the Nakama backend (generated TypeScript). A price exists in exactly one place.

**D-005 Own thin Nakama client.** The game talks to Nakama through a small client in `Source/Dabdaba/Backend` built on Unreal's `HTTP` and `WebSockets` modules instead of the Heroic Labs Unreal SDK plugin. Reason: no plugin to install or keep in step with engine versions, and the surface we need (auth, RPC, realtime chat) is small. Swapping to the official SDK later only touches `Backend/`.

**D-006 Server-to-backend calls use Nakama's runtime HTTP key.** Dedicated servers call `srv_*` RPCs with `http_key`; those RPCs reject any call that carries a user session, and client RPCs reject calls without one.

**D-007 Money is integer rupees.** Ledger amounts are whole rupees and whole Gold. Per-unit prices with paise (petrol ₹104.21/L) are multiplied out and rounded half-up once per purchase.

**D-008 Cash and bank per character, Gold per account.** One character per server means Cash belongs to the character's life on that server. Gold is bought with real money by the account holder, so all of an account's characters share it.

**D-009 Ledger in SQL functions.** Nakama's TypeScript runtime has no multi-statement transactions, so each money move is a single call to a PL/pgSQL function (`ledger_post_group`) that locks, checks and writes atomically. Migrations are plain `.sql` files applied in order at module start-up and tracked in `dabdaba_schema_migrations`. Nakama's built-in wallet is not used.

**D-010 Commits by the orchestrator.** Parallel workstreams (subagents) write into disjoint folders and do not commit. The lead reviews each one and commits it as a task, so `git` never sees concurrent writers.

**D-011 Tests run in Docker where tools are missing.** This machine has Node 24 but no Python or C++ compiler. Python tests run in `python:3.12-slim`, rule tests in `gcc:14`, and server tests against the real Nakama and Postgres containers from `Server/nakama/docker-compose.yml`. Scripts in `Scripts/` do this for you.

**D-012 Localisation uses Unreal String Tables.** The World and story document mentions "Unity Localization tables", left over from the Unity plan. All strings go into Unreal String Tables under `Game/Content/Localization/StringTables/` (English, Hindi, Hinglish) with keys from day one.

## Gameplay numbers

**D-020 Game time.** 1 game day = 14,400 real seconds (4 hours). The game calendar follows the real IST date; the time of day runs 6× faster than real time, anchored so that game midnight lines up with real 00:00, 04:00, 08:00, 12:00, 16:00 and 20:00 IST.

**D-021 Ten vehicle rows, nine player vehicles.** The design lists 4 + 1 + 3 + 2 = 10 vehicles and calls them "9 version-1 vehicles". The ambulance is NPC-driven in v1, so there are nine player-drivable vehicles and the ambulance is an NPC vehicle. **Confirm.**

**D-022 Licence classes.** Scooter: MCWOG; geared bikes: MCWG; auto-rickshaw: auto badge; cars and the police jeep: LMV. A learner's licence lets you ride only with an L-plate and without a pillion, as in real rules.

**D-023 Extra challans.** Beyond the design's eight rows, fines.json adds the ones the mockups and real rules need: pillion without helmet (₹1,000), no pollution certificate (₹10,000, MV Act s.190(2)), no parking (₹500), wrong way (₹1,000), triple riding (₹1,000), unregistered vehicle (₹2,000) and wrong licence class (₹5,000). Serious offences (counting towards suspension) are over-speeding, red signal, phone, drunk driving and wrong way. **Confirm** the ₹10,000 PUC fine; it is the national figure, but it may feel harsh next to a ₹100 certificate.

**D-024 FIR level 5 built but off.** Version 1 ships FIR levels 1–4; level 5 is implemented and switched off by the remote-config key `law.max_fir_level = 4`.

**D-025 Fare meter compression.** The auto meter uses the real Mumbai tariff (₹26 for the first 1.5 km, then ₹17.14/km). Because the city is at 1:2 scale and play time is compressed, metered distance = game distance × 4, so a 20-minute shift pays inside the design's ₹800–1,500 band.

**D-026 Shift and rate caps.** A nominal shift is 20 minutes. The backend caps every job's pay per minute (jobs.json `max_pay_per_minute`) and checks plausible speed and minimum distance on every task, as the Technical design asks.

**D-027 Health model.** Health is 100. Handgun torso damage 40–50, head ×3, arm ×0.6, leg ×0.7, so a handgun downs an unarmoured player in 2–3 torso hits or one head hit. Armour stops handgun rounds to the torso (15% blunt damage) and halves rifle damage.

**D-028 Launch slice contents.** The 0.75 km² slice holds Terminus Square, Bazaar Lanes and the Sea Face strip at full size, plus one-block edges of Chawl Blocks, Business Strip and Harbour Docks, because v1 features (rooms, police HQ, jeweller heist, flats, courier runs) live there and the map mockup shows all six zones. The 6 launch turf blocks are Bazaar Lanes ×3, Chawl Blocks ×1, Sea Face ×1 and Harbour Docks ×1. **Confirm.**

**D-029 Mumbai slice location.** The slice is centred on the real area around the main terminus in south Mumbai. The pipeline config holds the exact bounding box, which covers 3.0 km² of real ground so that it is 0.75 km² at 1:2 scale.

**D-030 Prices.** prices.json pegs street prices to December 2026 Mumbai (cutting chai ₹12, vada pav ₹20, petrol ₹104.21/L, CNG ₹77/kg). Rent for a chawl room is ₹2,000 per game week.

**D-031 Flat prices compressed.** Real south-Mumbai flats cost crores, which no one could earn in play. Flats cost ₹12 lakh–₹75 lakh so a committed level-20 player can buy one after weeks of play; supply is one of each flat per server. **Confirm.**

**D-032 Gold packs.** ₹10 → 12, ₹49 → 60, ₹99 → 125, ₹199 → 260, ₹499 → 675, ₹999 → 1,400, ₹1,999 → 2,900 Gold. "First purchase doubled" applies to the first purchase of each pack. **Confirm.**

**D-033 VIP gives XP only.** VIP Basic gives +5% XP and VIP Plus +10% XP, and neither gives a Cash bonus. That stays inside the design's +10% ceiling and keeps the economy's Cash line clean.

**D-034 Rewarded ads trusted with caps.** Ad rewards are small and capped (5 a day, ₹300 at most for double tips, 2 L of fuel, 1 jail minute per sentence). The backend records each ad impression id once. Server-side verification of ad callbacks needs ECDSA, which the TypeScript runtime lacks, so it is planned as a Go module later.

**D-035 Verified 18+ for voice.** A self-declared age does not unlock voice. Voice needs `verified_adult`, which is set only when Google Play's age signals say the user is a verified adult. Until then, voice stays off and the player keeps text chat and quick phrases.

**D-036 Player-facing names.** Vehicles, weapons, gangs and shops use fictional names (for example Sarathi 100, Kestrel 9, Sona Jewellers). The police are "City Police" with a fictional star badge and no State Emblem.

## Online and platform

**D-040 Proximity voice provider.** Voice sits behind `IDabdabaVoiceProvider`, with an Epic Online Services voice implementation (free) and a null provider. The Technical design leaves the provider choice to month 2, and the interface keeps that open.

**D-041 Firebase through a custom UPL plugin.** No official Unreal Firebase plugin exists. `Plugins/DabdabaPlatform` adds the Firebase Android SDK (Analytics, Crashlytics, Remote Config) through Gradle with Unreal Plugin Language and a small JNI bridge. Play Billing and Play Games sign-in use Unreal's built-in `OnlineSubsystemGooglePlay`.

**D-042 UI widgets built in C++.** Every mockup screen is a `UUserWidget` subclass that builds its widget tree in C++ (no Widget Blueprint needed to run), using a shared style set for the palette and fonts. Designers can subclass any screen in a Widget Blueprint to restyle it without code.

**D-043 Lag test.** The 150 ms lag test runs a dedicated server and a client with Unreal packet simulation on both sides (`-PktLag=75` each way, 10 ms variance, 1% loss, so about 150 ms round trip) on an automatically generated `LagTest` map; `Scripts/run_lag_test.bat` starts both. Packet simulation is never set in the shipped config.

**D-044 Report clips.** A dedicated server keeps a rolling 60-second in-memory replay; a report saves the clip to `DABDABA_CLIP_STORAGE_DIR` (an India-hosted disk or bucket in production) and deletes it after 30 days. Voice is not part of the clip, because voice never passes through the game server.

**D-045 Cloth and shading per tier.** The Technical design says Chaos Cloth runs on High and Ultra; the Art document says the saree and dupatta are simulated only on Ultra. Both hold: garment cloth simulation is on for High and Ultra, and the saree and dupatta use full simulation only on Ultra (`dabdaba.ClothSaree`), with baked animation below that. Standard uses forward shading through its device profile (`r.Mobile.ShadingPath=0`) and High/Ultra use deferred. If a build shows the forward path is not compiled when the project default is deferred, set the project to compile both mobile shading paths (MANUAL_STEPS.md).

**D-046 Modular components.** Systems attach their components to the shared actors (character, player state, controller, vehicle) through Unreal's Modular Gameplay framework (`DABDABA_INJECT_COMPONENT`), so no system edits another system's class to add itself.

**D-047 Test runners without Docker (supersedes the Docker part of D-011).** Docker Desktop cannot start on the build machine because WSL is not installed, which needs administrator rights and a reboot. Every suite therefore also runs on Node alone: C++ rule tests compile with clang built for WebAssembly (`@yowasp/clang`, the same warnings-as-errors flags), Python tests run in Pyodide (CPython 3.14 for WebAssembly), and the backend's SQL migrations and ledger functions run in PGlite (PostgreSQL compiled to WebAssembly) behind a fake Nakama runtime. Real Nakama + Postgres in Docker stays the CI path (`.github/workflows/ci.yml`) and the manual check in MANUAL_STEPS.md. Python test suites use `unittest` (pytest also runs them) and every `tests/` folder has an `__init__.py`.

**D-048 Map pipeline core uses the Python standard library.** Projection, scaling, tiling, road-graph cleaning, extrusion and history placement are pure Python so they run and test anywhere (including Pyodide). Heavy I/O has optional fast paths: `pyosmium` for `.osm.pbf` extracts and `rasterio` for GeoTIFF elevation, used when installed; without them the pipeline reads OSM XML and SRTM `.hgt` tiles with the standard library.

**D-049 Backend build.** TypeScript 5.x type-checks the Nakama module and esbuild bundles it into one flat ES2015 script (`build/index.js`), which keeps every registered RPC function at top level as Nakama's JavaScript runtime requires. TypeScript 7 is not used because it drops the older output targets this runtime needs. Nakama runtime types are declared in `Server/nakama/src/nakama.d.ts` for the APIs the module uses.

## Map pipeline (WS-B)

**D-101 Map projection and scale.** Cities are projected with EPSG:7755 and then placed in a local frame in true metres with north up. Scale is 1:2 within 36 km of the city centre, easing to 1:20 over the next 24 km. Each city is its own World Partition map.

**D-102 Tile grid.** Tiles are 256 m, anchored at the city centre. Mumbai's centre is set at the slice's south-west corner, so the slice is exactly 15 tiles. One tile is one 255-quad landscape component.

**D-103 Heights.** Terrain height is halved for Mumbai. Buildings and road widths keep real size; only footprints and distances shrink.

**D-104 Data that is dropped.** Military, sensitive and private features, every administrative boundary, and brand and contact tags are removed in the clean stage.

**D-105 Quit India board.** The H122 site lies outside the launch slice, so a heritage board at Terminus Square opens the mission. The plaque at the true site waits for the full city.

**D-106 Mission id fallback.** A playable place with no entry in `history_missions.json` uses `history_<id>`.

**D-107 Places of worship.** They are found from OSM tags, keywords in the history dataset and an explicit list. All become safe zones.

**D-108 Zones.** `zones.json` holds the six Mumbai zones, their speed limits, ambient profiles and turf blocks. Zone data layers are Editor layers, so no zone can be left switched off in a running game; World Partition streams by distance.

**D-109 Baked tile meshes.** Roads and building shells are baked as one static mesh per tile. Facade pieces and props are instanced on top when their art exists.

**D-110 Elevation source.** SRTM from AWS Terrain Tiles is the default because it needs no packages. Copernicus GLO-30 is used when `rasterio` is installed. Both are free.

**D-111 Hoardings.** They use eight invented brands only, subject to a trademark search before release.

**D-112 Boundary guard.** Every export is refused if it has a boundary-like tag, layer or name, or any feature longer than 30 km.

**D-113 Runtime road graph.** Lanes are cut at tile borders and turns through junctions are lanes of their own, so cars do not jump across junctions. Parking is banned on junctions and within 5 m of them. Junctions with more than four signal phases use the four-phase plan, with the extra phases sharing the last green.

**D-114 Sea as a lake body.** The sea uses `WaterBodyLake` with a closed outline, because `WaterBodyOcean` expects its spline around land.

**D-115 One set of speed limits.** `fines.json` is the source: 50 km/h in the city and 20 km/h in Bazaar Lanes. `zones.json` must match it, and the data build fails if it does not, so traffic never drives to one limit while players are fined at another.

## Nakama backend (WS-C)

**D-201 Double-entry ledger.** Every posting sums to zero. `mint` and `sink` are system owners for money created and spent. Cash and bank balance together as rupees; Gold balances alone and never becomes Cash.

**D-202 One atomic statement.** Nakama's TypeScript runtime has no SQL transactions, so money, items and guarded side effects run inside one SQL function, `ledger_post_group`.

**D-203 Idempotency.** Client keys are scoped to account and RPC. A repeat returns the first stored reply. VIP daily and pass claims use natural keys, so a repeat grants nothing.

**D-204 Shop and service split.** `shop_buy` sells counter goods. Fuel, hospital and towing go through `srv_charge`. Unavoidable hospital and towing bills take what the player has and waive the rest.

**D-205 Transfers.** Bank to bank, on the same server, between different accounts. The sender pays the 5% fee. The daily cap applies to both sides.

**D-206 New-player protection.** It counts account playtime, not character age.

**D-207 Age from birth year.** The minimum age uses the oldest possible age. Adult features use the youngest, so they unlock a year late rather than early.

**D-208 Account deletion.** There is a 7-day grace period. Ledger, purchase and moderation rows stay under a pseudonymous id.

**D-209 Licences.** Learner and full licences use up fee receipts bought at the counter. Driving jobs need a full licence. A suspended licence must be renewed, and unpaid challans block renewal.

**D-210 Weapon licence.** It needs level 5 and a clean police check.

**D-211 Robbery.** A shop till cools down for 1 game day per server. Heists pay only after the final stage.

**D-212 Shifts.** A shift starts with the first task and ends after 20 idle minutes. Minted pay is capped per minute across the shift. Salary is paid once a shift.

**D-213 Property.** One flat per character. Tax builds up and is worked out when read. Rent can be paid up to 2 periods ahead.

**D-214 Store rotation.** Only featured cosmetics can be bought.

**D-215 VIP.** A 30-day product that does not renew; buying again adds time.

**D-216 Refunds.** Refunded Gold is taken back. Gold already spent becomes a debt that later Gold settles first.

**D-217 Season pass.** Ten-week seasons start from `DABDABA_SEASON1_START`. Until the table lists rewards, free rewards come every 10th tier and paid ones every 5th.

**D-218 Strikes.** Warning, 24 h mute, 3-day ban, 7-day ban, then permanent ban.

**D-219 Moderation reaching game servers.** Game servers poll `srv_moderation_poll` to kick players. Nakama does not call them.

**D-220 History missions.** Only rows with status `full` can start. Any mission touching a High-sensitivity place is refused. Rewards are a badge, guide knowledge and listed period clothing.

**D-221 Edgegap start.** Nakama polls briefly, then returns `starting`, and the client polls `history_session_status`.

**D-222 Number plates.** Plates use the invented prefix "CT".

**D-223 Client age reports.** `account_age_signal` can only remove `verified_adult`. Granting it needs proof the backend checks itself. Reported ages are neither stored nor logged. Until that check exists, voice (D-035) is off for everyone.

**D-224 Refused shots.** Repeated `hit_validation` events open one automatic cheating report and do not change reputation.

**D-225 Deployment keys.** The container refuses to start if a required key is missing. `npm run dev-env` makes random development keys.

**D-226 Purchases recorded by Google's token.** The backend extracts Google's purchase token from what the client sends (bare token, receipt JSON, or Unreal's base64 envelope) and records purchases only under that. The receipt must name this app and product, and Google's order id is unique in the database too. Recording the client's raw text would let one purchase be claimed many times.

**D-227 History session limits.** A leader can start one session a minute and five an hour, because each one is a paid server. Players who blocked each other cannot be put in one party, and the caller only sees `user_not_found`.

## Online core and character (WS-D)

**D-301 Session check.** The city server checks every join in `PreLoginAsync`, without blocking. No answer within 15 s means refused. Guests can join only in non-Shipping builds with no Nakama key set, in the editor or with `-DabdabaAllowGuests`.

**D-302 Where a player appears.** New character: station. Collapsed at the last save: hospital. Back from a flashback: last position. Otherwise home, then last position, then station.

**D-303 Stamina and gait.** The gait travels in the movement flags, and client and server run the same stamina step. After a correction the client takes the server's stamina.

**D-304 Impossible movement.** Each violation adds to a score that fades by 0.5 a second; at 20 the player is disconnected. Claims within 50 cm of the server's own result are always accepted.

**D-305 Giving up while downed.** The window is 5 minutes. After 60 s the player may choose the hospital, with memory loss. The NPC ambulance takes 75 s and causes none.

**D-306 Hospital bill.** One `srv_charge` per treatment line, bank first, then cash. What the player cannot pay is waived; treatment is never refused.

**D-307 Guest identity.** A random install id made by the game, never a device or advertising id.

**D-308 Clothing.** The server allows only owned items and the free starter items marked in `appearance.json`. If an item is not on its list it asks Nakama again, at most once in 5 s, so new purchases work without rejoining.

**D-309 Protected characters.** A character whose `CanBeDamaged()` is false takes no damage or injury from any source.

**D-310 Reconnect.** A second connection for the same character replaces the first and continues from its state.

**D-311 Relevancy.** Players and vehicles 250 m; actors tagged `DabdabaSmallObject` 80 m.

**D-312 Edgegap versions.** A history version stops after at most 90 minutes. A city uses a separate version with no limit.

**D-313 Outfit slot.** Store outfits and period clothes sit in the outerwear slot, over the normal clothes. The floral umbrella uses the bag slot.

## Jobs, crime, police and combat (WS-F)

**D-501 Damage falloff.** Linear from `falloff_start_m` to the minimum percent at maximum range.

**D-502 Armour classes.** SMG rounds and shotgun pellets use the rifle value (50%).

**D-503 Limb hits.** Fracture chance is damage / 50. A hit bleeds unless the vest stopped it. Bodies stop bullets.

**D-504 Purchases.** The client sends the total it showed; a mismatch is refused.

**D-505 One damage gate.** All damage goes through `UDabdabaLawSubsystem::DealDamage`. History policy comes first, then `CanBeDamaged`, safe zones and new-player protection.

**D-506 Evidence.** Witness statements last as long as CCTV clips. Open cases live in server memory and are lost on a restart.

**D-507 NPC police numbers.** Two on-duty players replace one NPC unit; a level that sends NPCs always sends at least one. The server cap is 16, and patrols use at most half.

**D-508 FIR 5.** Reached by the second level-4 crime within one game day, when the cap allows it.

**D-509 Police duty is a job shift.** Salary is paid once, at the end of a shift of at least 15 minutes. The backend counts the shift from the moment of clocking in, not from the first bonus. Armoury ammo is free (3 magazines) and kept apart from bought ammo.

**D-510 NPC arrests.** An NPC stands by when a player officer is within 40 m. Otherwise it cuffs, waits 8 s for transport and books the suspect without a walk to the lock-up.

**D-511 NPC force.** NPC police shoot only at a visible suspect who holds a gun or has FIR 4 or higher, never at one who is cuffed, downed or has their hands up.

**D-512 Random killing.** The roleplay window is 120 s.

**D-513 Vest.** Durability is not saved. The item is consumed when it reaches zero.

**D-514 Jail after rejoining.** The sentence starts again in full, minus skipped minutes.

**D-515 Robbery.** The FIR comes when the robbery starts. The robber must stay armed near the counter for 20 s.

**D-516 Heist.** It fails when the crew drops below the minimum. Cuffed, jailed or downed members leave the crew. All members must reach the getaway within 15 minutes.

**D-517 Jobs.** Player passengers' fares are paid by the job, not the passenger. A repair on a player's vehicle needs the driver's consent, and only the driver sets the tip. Vendor demand falls to zero at 150% of the street price.

**D-518 Homes.** Player-home safe zones are always active.

**D-519 Cuffed or downed.** Neither can draw, shoot or hit. Booking needs the officer close to the suspect. A shot whose muzzle is behind a wall from the shooter's eyes is refused.

## History missions (WS-H)

**D-701 High-sensitivity rows get no mission.** Seven High rows name a mission type and stay data only until the founder decides: H026, H045, H059, H080, H095, H104, H114. No flagship place is High.

**D-702 Review flags.** Flagships at Medium places (H012, H040, H041, H052, H061, H072, H085, H090, H125) carry the legal and community review flags.

**D-703 Outline or full.** Missions are `outline` or `full`. The client, session server and backend all refuse outlines.

**D-704 Fixed outcomes.** Every mission keeps its recorded outcome. Score reflects only optional tasks, restarts and detections.

**D-705 Unnamed commanders.** A commander may be marked `attested: false` only where the record gives no name (Kalinga).

**D-706 Raiding officer.** The raiding officer in Quit India is a labelled composite until historians confirm the names.

**D-707 Detection vans.** They are a game device. The debrief says the record credits an informant.

**D-708 Kohima and Pratapgad.** Kohima's Japanese side is not playable. The killing at Pratapgad is a cutscene.

**D-709 Ending distance.** A mission must end within 15 km of its dataset place.

**D-710 Quiz.** Answers ship in client data but are graded on the server. A pass gives only a guide licence.

**D-711 Damage in missions.** Untagged actors can never be damaged in a mission. Non-violent and witness missions also disable fists.

**D-712 One server build.** The same server build runs the city and missions; an environment variable picks the mission. An empty session server exits after 2 minutes, or after 10 if nobody ever joins.

**D-713 Dropped players.** Mission items of a player who drops out pass to another player, or wait for a reconnect.

**D-714 1942 map.** It is its own map-pipeline region, not part of the launch slice.

**D-715 Player component.** The history game mode adds its player component itself, because it exists only in history sessions. This departs from D-046.

**D-716 Editor play.** Standalone editor play needs no ticket and records nothing. Networked servers always need one.

## Vehicles, traffic and traffic law (WS-E)

**D-401 Speed limits.** `fines.json` owns them; the validator checks `traffic.json` against it.

**D-402 Signals and weather.** Both are computed from the server clock and fixed data, so nothing extra is replicated.

**D-403 Seen offences.** An offence counts only if a camera or officer could see it. Cameras and NPC police fine at once; a player officer has 2 minutes.

**D-404 Heat.** Only offences seen by police add `traffic_offence`. Cameras only fine. Ignoring an officer's wave counts as an offence.

**D-405 Repeat fines.** The same offence is not fined again for 10 minutes per character.

**D-406 City vehicles.** They have no papers; only the driver's licence is checked.

**D-407 Learners.** Learner breaches are fined as `no_licence`, the wrong class as `licence_class`.

**D-408 RTO quiz.** The server picks and marks the paper. The answers ship in client data, as for D-710. Receipts are consumed by the backend.

**D-409 NPC promotion.** The server checks distance, tile, time and rate, with at most 60 promoted vehicles.

**D-410 Crashes.** Occupants use `ApplyCrashInjuries`, pedestrians `DealDamage`. The vehicle closing faster is at fault.

**D-411 Crimes with vehicles.** Hitting a person is `assault`; taking a vehicle without its owner aboard is `vehicle_theft`. Owners can lock.

**D-412 Seats.** Open vehicles take one person over their rated seats.

**D-413 Breakdowns.** A puncture limps at 35% power. A full service also restores the panels. Automatic scooters use six virtual gears.

**D-414 Fuel reward.** It equals the litres in `store.json` and is only collected from Nakama while the player drives, so a disconnect does not lose it.

**D-415 Garages.** An owned vehicle enters the world at a garage, one per player at a time. An empty one already out is towed there. It returns by itself 10 minutes after its owner leaves the city.

**D-416 Saved state.** Fuel and damage are saved when the driver gets out, when fuel or a repair is paid for, and when the vehicle is put away. A server crash mid-drive loses the changes since the last save. Overheating is not saved.

**D-417 Garage slots.** Two basic slots (`base_garage_slots`, a starting value for the founder to confirm), plus the flat's and VIP's. Buying beyond them is refused; losing VIP never removes a vehicle.

**D-418 Test passes.** Nakama keeps a passed RTO test until its licence is issued.

**D-419 Minors are not tracked.** Analytics and personalised ads are always off for players who may be under 18, whatever the client sends (DPDP Act section 9). The same section asks for verifiable parental consent under 18, which needs a lawyer's advice before launch because the game admits 16 and 17 year olds.

**D-420 Static Unreal check.** `Tools/TestRunners/check_unreal_includes.mjs` checks project includes, `.generated.h` order and RPC implementations without Unreal. It does not replace a compile.

**D-421 Retention is enforced.** The hourly `srv_process_deletions` call also deletes data past the age stated in `legal/DATA_INVENTORY.md`. Open reports wait for a moderator. Consent records go with the account, so counsel must say whether proof of consent has to be kept longer. The 8-year purchase limit needs no code before 2034.

**D-422 Play Integrity.** After sign-in the phone proves its app to Google and Nakama records "genuine" or "suspicious". Only moderators see it, beside reports. It never blocks anyone, because honest phones can fail.

**D-423 Moderation reaches the right server.** Each city server asks every 10 seconds about its own players. Kicks older than 2 minutes are ignored.

**D-424 VIP bonus.** It adds XP towards the level only, on job tasks. Skills, pay and the season pass do not get it. The store text says so.

## Phone, interface, social, store and platform (WS-G)

**D-601 Chat filter.** Text is normalised before filtering.

**D-602 Channel names.** They are fixed. Faction radio rooms are hashed with a server key.

**D-603 Report clips.** A clip is 60 seconds of recorded state without voice, deleted after 30 days. This narrows D-044.

**D-604 Text.** One CSV per language through our own loader, falling back to English.

**D-605 Graphics tier.** It comes from memory, chipset and a short benchmark, with a manual override.

**D-606 Season dates.** The dates in `events.json` are planning dates.

**D-607 Emote ownership.** It is cosmetic and checked on the phone.

**D-608 Remote config.** It is needed for the game to work, so it does not depend on consent.

**D-609 Sizes.** Screens are designed at 844×390.

**D-610 Colour-blind palettes.** Based on Okabe-Ito. Shapes always back colour.

**D-611 Taxi and food.** Taxi uses `ServerRequestRide`; food buys through `shop_buy`.

**D-612 Screens.** They refresh four times a second.

**D-613 Ads.** Rated Teen at most, and non-personalised unless a verified adult consents.

**D-614 Talking.** It counts as an interaction only when both phones report it within 10 seconds and 30 m.

**D-615 Consent.** Kept per account. Later changes are sent again through `account_bootstrap`.

## Name and Dev Portal

**D-801 The game is named DABDABA.** Player-facing text says DABDABA. Code, folders and files use `Dabdaba` because C++ and Unreal names read better that way. The old name was Bharat; redirects in `DefaultEngine.ini` keep anything saved under it loading. The Android package name is `com.dabdaba.game`: it can still change, but never after the first Play upload.

**D-802 Dev Portal.** `Tools/DevPortal` builds static pages with no dependencies and serves them to this PC only. The RPC page is read from the backend code, so it cannot go out of date. The portal supplies the `support.js` that the mockups ask for and that the design pack left out.

## Founder decisions for M11 to M15 (19 December 2026)

**D-803 Accounts are 18+.** The content rating stays 16+. Sign-up needs 18+, and code that only served players under 18 goes.

**D-804 No VIP XP bonus.** VIP is cosmetic and convenience only. This replaces D-424.

**D-805 No rewarded ads at launch.** The code stays behind a remote-config flag that is off, and the launch build has no advertising ID permission.

**D-806 Starting values confirmed.** 50 km/h in the city, 20 km/h in Bazaar Lanes, two vehicles per player.

**D-807 Voice opens for players whose age the server has verified.**

**D-808 How the server learns that a player is an adult.** The phone asks Google Play for its age signal and puts the answer inside the request that Play Integrity signs. Nakama believes the answer only when that signature, the app and the request all check out. An unsigned report can only take adult status away. An under-18 answer closes the account. Play may answer nothing in India, so support can also verify a player with `srv_set_verified_adult`. This replaces D-223 and completes D-035.

**D-809 Voice provider.** Epic Online Services, behind `IDabdabaVoiceProvider` (D-040). Epic gets a random account id, never a name, and Nakama does not send it the player's IP address. The phone makes the voice account, and only for a verified adult who has voice on. Nakama makes the room pass. The city server asks for it and removes the player on a mute, a ban or a lost age check.

**D-810 Sign-up uses the birth year only.** Someone who turns 18 this year waits until 1 January. This collects less than a full date of birth.

**D-811 Faction management.** Rank 8 and above can manage members below their own rank, and only up to one rank below themselves. The change and its log line are written together. The log is kept for a year. City servers pick changes up within their half-minute moderation check.

**D-812 Tourist guide.** A seventh job. The licence is per site and comes from that site's mission and quiz. Pay is ₹120, ₹45 a stop, ₹20 a city visitor and ₹80 a player, at most 8 visitors and ₹110 a minute. A player counts as a visitor if they stood within 10 m for 60% of the talk, and the same visitor pays a guide once a day at each site. A few city visitors always join, because the crowd on the pavement exists only on phones.

**D-813 XP has no bonus of any kind.** The bonus parameters are gone from the rules, so a later change cannot sell XP by accident.

**D-814 Police cases survive a restart.** Each city server saves its open cases and warrants to Nakama once a minute when they change, and reads them back before its first save. This replaces that part of D-506. Cases a server has not saved for a week are deleted.

**D-815 Chat room doors.** Nakama now checks every room join. City, zone and Chirp rooms need a character in that city, public radio also needs a radio, faction radio needs a faction member, and a blocked player cannot open a direct message. One gap stays: Nakama cannot tell which faction a hashed room belongs to, so a member of one faction who learned another's hash could listen in. The hash is made with a secret key, so it cannot be guessed.

**D-816 Names in Hindi.** Item, shop, vehicle and heist names are string-table keys `Name.<row id>`. Hinglish keeps the English names. A test fails if a new row has no name in one of the three languages.

**D-817 Gaps left open on purpose.** Chirp pictures need paid image storage and people to check every picture, so they wait for a decision. The fine for using a phone while driving trusts the phone, because the server cannot see a phone screen. It costs a cheater's victims nothing, so the only harm is one missed fine.

## The story campaign (M12)

**D-818 One story per account.** The hero is the account's first character. Other characters of the same player do not play it.

**D-819 The present-day story runs on the city server.** During the Prologue the hero and other players cannot see, push or harm each other, and no fines are given. After it, missions run in the shared city.

**D-820 The voice set decides the Hindi grammar.** There are two male and two female sets. Subtitles in Hinglish repeat the English text.

**D-821 Ancestors.** Vasu follows the hero's gender and the others have their own. In co-op every player is their own family's ancestor. Children keep their own height and weight, so only the face is blended.

**D-822 Quit India opens after Act 1 at launch,** though the story tells it last. It is the only finished chapter besides Kalinga.

**D-823 Kalinga is for 4 players, not 8,** as every chapter now is.

**D-824 The Prologue lends what it needs.** The city's own rules asked for an auto licence, level 10 and ₹2,000 rent, which a newcomer cannot have. So the auto needs no licence until the Prologue ends. Shanta Tai's room costs ₹600 for the first week, from level 1, and can be rented by everyone at once. Later weeks cost the normal rent.

**D-825 What the story pays.** Cosmetics and reputation, from Nakama. Fares earned during a mission are ordinary job pay.

**D-826 A failed objective restarts alone.** Everything before it stays done.

**D-827 Chapters start from the Bahi, anywhere in the city.** The walk at the real site today is the first scene inside the chapter, because most sites are far from Mumbai. Nobody is armed at the site today.

**D-828 Signatures belong to one exact script.** Each is tied to a hash of the words and rules, so any edit cancels it. A release build and the live server both refuse an unsigned chapter.

**D-829 Creator names.** The creator asks for a first name and a family name in two fields. Characters made earlier keep their names.

**D-830 Street races are not built,** so the own-page milestone for a first win waits for them.

**D-831 Global lighting: the moving sun and sky, for now.** Method A is a dynamic sun and sky light, with the sky captured again every 30 seconds on High and 12 on Ultra, and baked occlusion. Method B is light baked at four hours and blended. Both are built, behind `dabdaba.Look.GlobalLight`. A was chosen because chapters and weather change the light freely, and B adds a texture to every building. **This still has to be measured on phones** (docs/manual/M13_look.md, step 4).

**D-832 Exposure is manual.** Each preset sets its own, so a passing headlight never darkens the street.

**D-833 Chapters bring their own weather.** It replaces the city's on the server and on every phone. The site today keeps the chapter's date and hour, so only the century changes. The sun uses the year 2026 for every era: its path on a date hardly changes over the centuries.

**D-834 The server decides how wet people are.** It knows who is under a roof. Rain, wind, flood level and vehicle wear need no messages, because each phone works them out from the server clock and the seed.

**D-835 Clutter has three levels.** Standard shows level 1, High 1 and 2, Ultra all three. Hidden clutter still takes memory, so level 2 and 3 props must stay small.

**D-836 Crowd rings.** Full people to 60 m, simple Mass Entity walkers to 150 m, flat cards to 400 m or the tier's draw distance. The far crowd is on each phone only and nobody can touch it.

**D-837 Skin in crowds.** At least 80% of the crowd has medium to deep brown skin, checked by the data build.

**D-838 Taxis and lorries are not dressed yet,** because they are not in the vehicle table. Their paint surfaces exist.

**D-839 What counts as a pass in the photo-match test.** Each person sees a pair for 5 seconds and may answer "I can't tell". A shot passes when at most 2 of 5 pick out the game. Answers belong to the two exact pictures, so a new picture needs a new test.

**D-840 The photos stay out of Git,** because the repository is public and people can be recognised in them. The five testers are numbers only, so no new personal data is stored.

**D-841 The gate.** The data build refuses a tick beside Photo match or History chapters in `RELEASE_CHECKLIST.md` before their checks pass. `Scripts\build_android.bat -clientconfig=Shipping` also refuses. Development builds for testers are not blocked.

**D-842 The capture tool starts the real game.** A commandlet cannot draw game frames, so it runs the game once per tier with the phone renderer. The same switch works on a phone, whose pictures are the ones to judge.

**D-843 The art plan is data.** `data/art_plan.json` holds the assets and prices, and the data build writes `ART_PRODUCTION.md`. A test fails when the game uses an asset path that the plan does not cover.

**D-844 The launch art does not fit the budget.** I estimate ₹58.6 lakh against ₹50 lakh, and the prices are estimates. I left the numbers as they are and marked a First set that fits with its reserve. Some items moved to after launch, such as the second landmark, street animals and festival effects.

**D-845 Landmarks are designed, not scanned.** The station, the docks and places of worship are left out of the scan plan, because they need permission or must stay fictional.

**D-846 Motion matching where the phone can afford it.** Your own character always uses motion matching (Pose Search, part of Unreal). Other people use it on High and Ultra up close, and blend spaces otherwise. Far characters update less often, and off-screen ones play montages only. The rules are in `AnimLodFor` and tested.

**D-847 Procedural layers instead of more clips.** Feet on kerbs, lean, look-at, breathing, shivering, flinches, rider lean and cabin sway are made in code each frame. They need no artist, work on every skeleton, and react to the game: stamina, rain, injuries and the vehicle.

**D-848 The animation list is data, and the art plan pays for it.** The data build fails when the mocap or Fab counts in `data/art_plan.json` differ from `animations.json`. That raised the launch estimate to ₹58.8 lakh. Clean-up of the priority 2 and 3 captures moved to the Second set, so the First set still fits.

**D-849 Animation never decides anything.** Players can start only social clips themselves, and the server checks those requests again. Jobs, arrests and first aid start their clips on the server after the game has decided. Hit flinches follow health that has already changed.

**D-850 History clips follow the history rules.** Fighting clips are marked `army` and are refused for any chapter that is not a battle between armies. Witness and non-violent clips never fight. Names that point to a figure or place of worship are refused by the data build.

## First playable (founder, 22 December 2026)

**D-851 Founder decisions for the first playable run.**
- **First target:** an app installed directly on phones, not a store release.
- **First chapter:** Kalinga. Quit India moves to after launch, as `ART_PRODUCTION.md` recommends.
- **Stand-in art:** simple shapes, Unreal's own mannequins, and free assets whose licence allows use in a commercial Unreal game. Nothing is bought.
- **Characters:** mannequins until Gate 6. MetaHumans come only after the frame rate is proven.
- **Off:** voice, store purchases and ads.
- **Servers:** the founder's PC only, with no paid hosting.
- **Git:** work on `feat/first-playable`, push that branch, and never push to `main`.
- **No new features until Gate 5 passes.** Code is written only to compile, run, perform or pass tests.

**D-852 Engine moves from 5.7 to 5.8 (founder-approved, one change).**
- **Why:** Google Play requires target API 36 for new apps and updates from 31 August 2026. 5.7 has no official API 36 support: users report patching Gradle and billing themselves.
- **Why 5.8:** the 5.8.2 hotfix notes say "Bumped up Target SDK to API 36", and 5.8.4 is its latest hotfix.
- **Why not 5.9:** 5.9.0 came out on 10 December 2026, with no hotfix and no Android notes confirmed. Revisit it at 5.9.1 if Gate 1 has not started.
- **What changed:** `EngineAssociation` is 5.8, `TargetSDKVersion` is 36, and `Scripts/env.bat` points to `UE_5.8`.
- **Not settled:** Epic's Android page still says SDK 35 is recommended for 5.8, so the built manifest decides it (task G0-2).
- **No change to CLAUDE.md was needed,** because it says "Unreal Engine 5" without a minor version.

**D-853 Gate 0 stops on hardware.** This PC has 7.7 GB of memory, integrated Intel graphics, a 15 W i3, and no Unreal, Visual Studio, Android tools or WSL.
- **The three options** (more memory, a new desktop, a rented cloud PC) are in `artifacts/gates/0/RESULT.md`. All of them cost money, so the founder chooses.
- **Recommended:** a desktop, because phones need a local PC at Gate 5 anyway.
- **Until then,** no game code is written.

**D-854 Build PC: option A, more memory in this laptop (founder, 22 December 2026).**
- **What to buy:** a matched 2 × 16 GB DDR4-3200 SO-DIMM kit that replaces the single 8 GB module, for 32 GB in dual channel. The founder buys and fits it; nothing was bought by Claude Code.
- **Will it work:** Dell officially lists 16 GB for the Vostro 3520. The i3-1215U supports up to 64 GB, the board reports 64 GB, and Dell's community staff and users report that a matched 2 × 16 GB pair works.
- **So:** buy from a seller that takes returns, and keep the old module.
- **Expected limits:**
  - The editor will be slow on Intel UHD graphics.
  - The first shader build may take many hours.
  - Gate 3 map work and Android cooking will be the hardest.
- **When to revisit:** if a gate cannot finish on this laptop, the RESULT.md for that gate will say so, and option B comes back.
