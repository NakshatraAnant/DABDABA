# Handover

All planned code for milestones M0 to M10 is written. **None of the Unreal code has ever been compiled**, because this PC has no Unreal Engine. The backend has only run against a test database, never a real Nakama server. Treat this as a first full draft that needs a compile, art and play testing, not as a game ready to release.

Start with [MANUAL_STEPS.md](MANUAL_STEPS.md). It lists everything you need to do, in order.

## What was built

| Part | Contents |
| --- | --- |
| Backend (`Server/nakama`) | Accounts, age gate, consent, money ledger, shops, jobs, property, factions, law, store, moderation, history sessions, data export and deletion |
| Map tools (`Tools/MapPipeline`) | OpenStreetMap to Unreal tiles for Mumbai and 1942 Bombay, import of 128 history places |
| Body and life | Movement, needs, injuries, skills, appearance |
| Vehicles | 10 vehicles, fuel, damage, breakdowns, garages, papers, licence tests, traffic, signals, weather |
| Law and crime | Fines, wanted levels, arrest, jail, police, robbery, heist, weapons |
| Jobs | Auto driver, delivery, vendor, mechanic, police, courier |
| Phone and interface | 16 phone apps, HUD, store, reporting, moderation panel, English, Hindi and Hinglish |
| History | The Quit India mission in full, and outlines for 12 more |
| Release | Build scripts, CI, Edgegap files, privacy and store documents |

## Test results

Last run on 19 December 2026 with `bash Scripts/test_all.sh`.

| Suite | Result |
| --- | --- |
| Backend | 109 of 109 pass |
| Game rules | 188 of 188 pass |
| Map tools | 88 of 88 pass |
| History tools | 9 of 9 pass |
| Data tables, static Unreal check, performance tools | Pass |
| Unreal compile and 84 Unreal tests | **Not run** |
| Live Nakama tests | **Not run** |
| Phones, Google Play, Firebase, Edgegap, real map data | **Not tried** |

## How to build and run

| Task | Command |
| --- | --- |
| Editor | `Scripts\build_editor_win64.bat` |
| Unreal tests | `Scripts\run_automation_tests.bat` |
| Android app | `Scripts\build_android.bat` |
| Linux server | `Scripts\build_server_linux.bat` (needs a source-built engine) |
| Backend | `docs/manual/WS-C.md`, step 1 |
| All offline tests | `bash Scripts/test_all.sh` |

## Not finished

- **Voice chat** is off for everyone. The backend cannot yet prove that a player is an adult or issue voice room passes.
- **Chirp** posts are text only, without pictures.
- **Faction leaders** cannot promote members from the phone. The backend supports it, but there is no screen.
- **The bank app** shows balances but no statement.
- **Item, shop and vehicle names** are in English in every language.
- **Police cases still open** are lost if a city server restarts.
- **The tourist-guide licence** is earned, but there is no paid guide job yet.
- **Phone use while driving** is reported by the phone itself, so a modified app could hide it.
- **Public radio and Chirp rooms** can be joined by anyone who knows the room name. The word filter still applies.
- **Art, sound, fonts and animation** do not exist yet. Traffic shows as plain boxes.

## Decisions for you

Reasons for every choice are in [DECISIONS.md](DECISIONS.md).

1. **Players aged 16 and 17.** The law treats them as children and asks for a parent's consent, which the game does not collect. Either raise the minimum age to 18 or have a lawyer approve a consent step. This blocks launch.
2. **VIP and "looks only".** The design says nothing sold affects play, but VIP gives 5% or 10% more XP. I kept the bonus and made the store say so. Keep it or drop it?
3. **Rewarded ads.** They bring Google's advertising id into the app. Use them at launch or not?
4. **Starting values I chose:** two garage slots per player, speed limits, flat prices, season dates (first season 25 October 2027).
5. **Seven history places** marked High sensitivity name a mission type (H026, H045, H059, H080, H095, H104, H114). They stay as data only until you approve each one.
6. **Costs.** Nakama hosting, Edgegap and Google Play all need your approval. Nothing has been bought, published or uploaded.
7. **The package name.** `com.dabdaba.game` is my choice (D-701). Change it before the first Play upload if you want your own domain in it.
