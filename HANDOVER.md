# Handover

## What can be played today?

**Nothing.** No part of the game has been compiled. This PC cannot build it: it has 7.7 GB of memory and Intel graphics built into the processor, and no Unreal. The run to a first playable is stopped at Gate 0 until 32 GB of memory is fitted in this laptop (D-854) and the build tools are installed. See [artifacts/gates/0/RESULT.md](artifacts/gates/0/RESULT.md) for the options and prices, and [MANUAL_STEPS.md](MANUAL_STEPS.md) for what to do first. The only things that run are the offline tests, which all pass, and the Dev Portal.

All planned code for milestones M0 to M15 is written. **None of the Unreal code has ever been compiled**, because this PC has no Unreal Engine. The backend has only run against a test database, never a real Nakama server. Treat this as a first full draft that needs a compile, art and play testing, not as a game ready to release.

Start with [MANUAL_STEPS.md](MANUAL_STEPS.md). It lists everything you need to do, in order. [RELEASE_CHECKLIST.md](RELEASE_CHECKLIST.md) says what must be true before launch.

## Where it stands

| Question | Answer |
| --- | --- |
| What is written? | The Prologue, Act 1, Kalinga and Quit India, from start to end: 12 missions. They need a compiled game, maps and art. 30 more missions are outlines. Kalinga is the first chapter; Quit India moves to after launch (D-851) |
| What is checked? | Rules, data, backend logic, map tools and the Dev Portal, by automatic tests on this PC |
| What needs Unreal? | Compiling, 99 automation tests, maps, materials, the Animation Blueprint, screens and packaging |
| What needs artists? | Every model, animation, sound and voice: [ART_PRODUCTION.md](ART_PRODUCTION.md) and [SCAN_PLAN.md](SCAN_PLAN.md) |
| What needs phones? | Frame rate, the choice of lighting method and the photo-match test |
| What needs reviewers? | Two historians and a community reading for each chapter, a lawyer, native speakers and five people from Mumbai |

## What was built

| Part | Contents |
| --- | --- |
| Backend (`Server/nakama`) | Accounts, age gate, consent, money ledger, shops, jobs, property, factions, law, store, moderation, history sessions, data export and deletion |
| Map tools (`Tools/MapPipeline`) | OpenStreetMap to Unreal tiles for Mumbai and 1942 Bombay, import of 128 history places |
| Body and life | Movement, needs, injuries, skills, appearance |
| Vehicles | 10 vehicles, fuel, damage, breakdowns, garages, papers, licence tests, traffic, signals, weather |
| Law and crime | Fines, wanted levels, arrest, jail, police, robbery, heist, weapons |
| Jobs | Auto driver, delivery, vendor, mechanic, police, courier, tourist guide |
| Phone and interface | 16 phone apps, HUD, store, reporting, moderation panel, English, Hindi and Hinglish |
| History | Kalinga and Quit India in full, and outlines for 11 more chapters |
| Story | 42 missions in data, 12 of them playable, with choices, endings, the Bahi app and the ancestor's face |
| Look | Real sun, seven kinds of light, rain, floods, wet people, worn vehicles, street clutter, crowds, 13 era looks, a material checker |
| Photo-match | Capture tool for 12 shots, the Look page with a blind test, and a release gate |
| Animation | 172 animations in data: 17 made in code every frame, 20 free from Epic's Game Animation Sample, 61 from Fab, 73 to capture, faces from MetaHuman Animator. Motion matching where the phone can afford it. [M16](docs/manual/M16_animation.md) |
| Dev Portal | Local pages for progress, documents, story, look, data and backend: `Scripts/dev_up` |
| Release | Build scripts, CI, Edgegap files, privacy and store documents |

## Test results

Last run on 22 December 2026 with `bash Scripts/test_all.sh`.

| Suite | Result |
| --- | --- |
| Backend | 142 of 142 pass |
| Game rules | 223 of 223 pass |
| Map and editor scripts | 95 of 95 pass |
| History tools | 9 of 9 pass |
| Data build | 33 of 33 pass |
| Dev Portal | 11 of 11 pass |
| Material checker, static Unreal check, performance tools | Pass |
| Unreal compile, shaders and 99 Unreal tests | **Not run** |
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

- **Voice chat** is written and opens only for players verified as 18 or over. It needs an Epic account, which you have to set up ([WS-G](docs/manual/WS-G.md), part 8).
- **Chirp** posts are text only. Pictures need paid storage and people to check them (D-817).
- **Phone use while driving** is reported by the phone itself, so a modified app could hide it (D-817).
- **Art, sound, fonts and animation** do not exist yet. Traffic shows as plain boxes. The plan for it is in ART_PRODUCTION.md.
- **The lighting method** is a first choice. It must be measured on three phones (D-831).
- **Taxis, buses and lorries** are not in the vehicle table yet (D-838).

## Decisions for you

Reasons for every choice are in [DECISIONS.md](DECISIONS.md).

1. **The art budget.** All launch art comes to about ₹58.6 lakh by my estimate, over the ₹50 lakh budget, and servers, lawyers and reviewers are extra. I suggest launching with Kalinga only and ordering the Second set after the closed test. Get quotes first.
2. **Real people in Quit India.** Usha Mehta, Gandhi and others are shown. Ask a lawyer before paying for those characters.
3. **Starting values I chose:** flat prices and season dates (first season 25 October 2027).
4. **Seven history places** marked High sensitivity name a mission type (H026, H045, H059, H080, H095, H104, H114). They stay as data only until you approve each one.
5. **Costs.** Nakama hosting, Edgegap, Google Play and any Fab purchase need your approval. Nothing has been bought.
6. **The package name.** `com.dabdaba.game` is my choice (D-801). Change it before the first Play upload if you want your own domain in it.
7. **The GitHub repository is public.** Make it private if the story and code should not be read by others.
