# Manual steps

Everything that needs you, the Unreal Editor, a phone, an online account or a person's judgement. Work from top to bottom: later parts depend on earlier ones. Each part links to a detailed guide in `docs/manual/`.

**Nothing has been compiled in Unreal or run on a real server yet.** The build machine had no Unreal Engine, C++ compiler or working Docker. Expect compile errors in part 2. Claude Code can fix them once Unreal is installed.

Items marked **(cost)** or **(public)** spend money or publish something. Decide those yourself.

## Part 1. Set up the PC

1. Install Python 3.11 or later.
2. Install WSL: open PowerShell as administrator, run the line below, and restart. Then start Docker Desktop.

   ```powershell
   wsl --install
   ```

3. Install Visual Studio 2022 with **Desktop development with C++** and **Game development with C++**.
4. Install Unreal Engine 5.7 from the Epic Games Launcher, with **Android** under Options. If it is not in `C:\Program Files\Epic Games\UE_5.7`, set the `UE_ROOT` environment variable to its folder.
5. Install Android Studio, then run `Engine\Extras\Android\SetupAndroid.bat` in the engine folder.
6. The dedicated server needs an engine **built from source**; the launcher version cannot build server targets. Link your GitHub account to Epic, get the 5.7 source, build it, and install Epic's Linux cross-compile toolchain for 5.7. You can leave this until part 6.

Check: this runs every test that needs no Unreal, and each line should say PASS.

```powershell
bash Scripts/test_all.sh
```

## Part 2. First compile

1. Build the editor. Fix errors until it succeeds, or ask Claude Code to.

   ```powershell
   .\Scripts\build_editor_win64.bat
   ```

2. Run the Unreal tests.

   ```powershell
   .\Scripts\run_automation_tests.bat
   ```

3. Run **Tools > Dabdaba > Build Look Assets**. This is the first time the shaders are compiled, so expect errors here too.

Do not order art or build maps until these succeed.

## Part 3. Backend on your PC

Guide: [WS-C](docs/manual/WS-C.md), steps 1 and 2.

1. Start Nakama and PostgreSQL with Docker. Check that the Nakama version in `.env` is a current 3.x release: 3.26.0 was written from memory.
2. Run the live tests and expect 4 passed. They are the only check of parallel payments on the real server, so do not launch without them.

## Part 4. Maps

Guide: [WS-B](docs/manual/WS-B.md).

1. Download and build the Mumbai slice (public OpenStreetMap and elevation data, no account).
2. Import it with **Tools > Dabdaba**, then go through the checks in step 3 of the guide. No national or state boundary may appear anywhere.
3. Build the 1942 map: [WS-H](docs/manual/WS-H.md), steps 2 and 3.

## Part 5. Editor setup and art

**The art itself:** [ART_PRODUCTION.md](ART_PRODUCTION.md) lists every asset, its source, limits, order and cost. [SCAN_PLAN.md](SCAN_PLAN.md) is the plan for ten days of street scans. Finish one corner of Bazaar Lanes on three phones before you order the rest **(cost)**.

Do these in order. Designs must be fictional: no real brands, car designs, police insignia or State Emblem.

1. **Character, input, MetaHuman, clothes:** [WS-D](docs/manual/WS-D.md), steps 2 to 4.
2. **Vehicles, traffic, weather, signals, garages, RTO course:** [WS-E](docs/manual/WS-E.md), steps 2 to 7.
3. **Combat input, shops, safe zones, police, jobs, heist:** [WS-F](docs/manual/WS-F.md), steps 3 to 8. Put a safe zone on **every place of worship of every faith**.
4. **Fonts, interface art, sounds, upscaler:** [WS-G](docs/manual/WS-G.md).
5. **1942 characters, props and dialogue:** [WS-H](docs/manual/WS-H.md), steps 4 and 5.
6. **Story campaign:** [M12](docs/manual/M12_story.md), steps 2 to 6. Points, guards, fonts, pages, family mark, levels and sound.
7. **The look:** [M13](docs/manual/M13_look.md), steps 1 to 9. Master materials, light, rain, clutter, people and vehicles.
8. **Character animation:** [M16](docs/manual/M16_animation.md), steps 1 to 7. Free base animations, retargeting, the Animation Blueprint, traversal, then the Fab packs and motion capture.
9. **The photo-match test:** [M14](docs/manual/M14_photo_match.md). It needs finished art, 12 photos of yours and five people from Mumbai. A Shipping build refuses to start until every shot passes.

## Part 6. Play it locally

1. Build the server with the source engine (`Scripts\build_server_linux.bat`), or run one from the editor.
2. Two players on one PC: [WS-D](docs/manual/WS-D.md), step 5. Then the 150 ms lag test, step 6.
3. Traffic, police and fines: [WS-E](docs/manual/WS-E.md), step 9, and [WS-F](docs/manual/WS-F.md), step 9.
4. The Quit India mission: [WS-H](docs/manual/WS-H.md), step 7.
5. The Prologue, Act 1 and Kalinga, with a new account.

## Part 7. On phones

You need at least one phone per graphics tier: 4–6 GB, 6–8 GB and 8 GB or more of memory.

1. Build the Android package with `Scripts\build_android.bat`. Keep the signing key outside the repository, with a backup.
2. Play for 20 minutes in the evening rush with rain on each phone. Record it with `Scripts\perf_capture.bat`. The target is a steady 30 fps.
3. If the 4–6 GB phone is slower, lower `cars_per_tile` and `pedestrians_per_tile` in `data/tables/traffic.json`.
4. **Choose the lighting method.** Measure both on each phone: [M13](docs/manual/M13_look.md), step 4. Write the result in D-831 of `DECISIONS.md`.
5. Check each tier's look switches: [M13](docs/manual/M13_look.md), step 10.
6. Take the photo-match pictures on a High and an Ultra phone: [M14](docs/manual/M14_photo_match.md), step 3.

## Part 8. Reviews by people

Start these early, because they take weeks.

1. **Lawyer:**
   - The privacy policy, the data list and its retention periods (`legal/`).
   - **Age check.** Accounts are 18+, by the birth year a player types. Ask whether that is enough under the DPDP Act, and what proof support may accept before it opens voice for someone.
   - Online Gaming Act status, GST, and sections 196 and 299 of the BNS for the history missions.
2. **Two historians** for each of the Kalinga and Quit India scripts, plus a community reading: [M12](docs/manual/M12_story.md), step 7. A release build fails without them.
3. **Native speakers** for Hindi text, dialogue, and the blocked-word lists in `Server/nakama/src/domain/wordlists.ts`.
4. **An RTO expert** for the 34 questions in `data/tables/rto_questions.json`.
5. **Five people who live in Mumbai** for the photo-match test: [M14](docs/manual/M14_photo_match.md), step 4.
6. **Permission from ASI** before anyone scans a protected monument: [SCAN_PLAN.md](SCAN_PLAN.md).
7. **A trademark search** for every fictional brand and the game's name.

## Part 9. Online accounts

1. **Firebase:** create the project, choose an Indian location where offered, and follow [WS-G](docs/manual/WS-G.md).
2. **Google Play Console (cost):** create the app, Play Games sign-in ([WS-D](docs/manual/WS-D.md), step 8), products and refunds ([WS-C](docs/manual/WS-C.md), step 4).
3. **Privacy policy (public):** host the approved text and put its address in the project settings. The current address is a dummy.
4. **Play forms:** data safety answers are in `legal/PLAY_DATA_SAFETY.md`, the listing in `legal/STORE_LISTING.md`.
5. **Voice:** set up Epic Online Services with [WS-G](docs/manual/WS-G.md), part 8. Until then voice stays off.

## Part 10. Hosting in Mumbai

1. **Nakama and PostgreSQL (cost):** [WS-C](docs/manual/WS-C.md), step 5.
2. **Schedule `srv_process_deletions` every hour.** It deletes accounts on request and removes old chat, reports and play time. The privacy policy is untrue without it.
3. **Edgegap (cost):** `Server/edgegap/README.md`, then [WS-C](docs/manual/WS-C.md), step 3. `deploy.sh` only builds and prints unless you add `--yes`.

## Part 11. Release (public)

Work through [RELEASE_CHECKLIST.md](RELEASE_CHECKLIST.md) first. A Shipping build refuses to start until it is complete.

1. Upload to the Play **internal test** track first. Buy and refund one Gold pack with a tester account.
2. Run a closed test with real players and moderators on duty. Reports, mutes, bans and the block list must all work.
3. Check that the map credit appears on the map screen and in the credits.
4. Widen the release in steps, watching crashes and the nightly `ledger_verify()` result.

## Part 12. Left open, and why

1. **Chirp pictures.** They need image storage in India (cost) and people to check every picture before others see it. Decide whether you want them, then approve the storage cost. Until then posts are text only.
2. **Phone use while driving.** The server cannot see a phone screen, so it trusts the phone's own report. In the closed test, compare fines given with what officers see. If cheating is common, drop the automatic fine and let police players give it.
3. **Art, sound, fonts and animation.** They need artists and the Unreal Editor. The plan is in [ART_PRODUCTION.md](ART_PRODUCTION.md).
