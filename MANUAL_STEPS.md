# Manual steps

Everything that needs you, the Unreal Editor, a phone, an online account or a person's judgement.

Labels:
- **(cost)** spends money.
- **(public)** publishes something outside this PC.

Decide both yourself. Each step gives the place to go, the value to use, how to check it worked, and about how long it takes.

## Blocking now: Gate 0

The run is stopped at Gate 0 ([result](artifacts/gates/0/RESULT.md)). This PC has 7.7 GB of memory and Intel graphics built into the processor, and none of the build tools are installed. Nothing else can start until steps 0.1 to 0.7 are done.

**0.1 Fit 32 GB of memory in this laptop (cost, chosen in D-854).**
- **Buy:** a matched kit of 2 × 16 GB DDR4-3200 SO-DIMM (laptop memory, 260 pins). It costs about ₹12,000 to ₹22,000. Buy from a seller that takes returns: Dell officially lists 16 GB for this model, although users report 32 GB works.
- **Fit:**
  1. Shut down the laptop and unplug it.
  2. Remove the bottom cover screws and lift the cover from the hinge side with a plastic pry tool.
  3. Release the two clips on the existing 8 GB module and take it out. Keep it.
  4. Push in both new modules at an angle until they click.
  5. Refit the cover.
- **Check:** the first start may show a black screen for a minute while it trains the memory. Then in PowerShell, `(Get-CimInstance Win32_ComputerSystem).TotalPhysicalMemory/1GB` prints about 31.7. Run Windows Memory Diagnostic once (Start, type "Windows Memory Diagnostic", **Restart now and check for problems**). It should report no errors.
- **Wait:** 1 to 7 days for delivery, then 20 minutes to fit and 30 minutes for the memory check.

Do steps 0.2 to 0.7 on the PC you will build on.

**0.2 WSL, so Docker can start.**
- **Do:** open PowerShell as administrator (Start, type PowerShell, then **Run as administrator**). Run the command below, then restart the PC:

  ```powershell
  wsl --install
  ```

- **Then:** open Docker Desktop and accept its prompts.
- **Check:** `wsl --status` shows default version 2, and `docker info` prints `Server Version`.
- **Wait:** about 20 minutes.

**0.3 Python 3.11 or later.**
- **Do:** download from python.org/downloads. In the installer, tick **Add python.exe to PATH**.
- **Check:** `python --version` prints 3.11 or later.
- **Wait:** about 5 minutes.

**0.4 Visual Studio 2022 Community.** It is free for individuals.
- **Do:** download from visualstudio.microsoft.com. In the installer, open **Workloads** and tick **Desktop development with C++** and **Game development with C++**. Then open **Individual components** and tick the newest **MSVC v143 x64/x86 build tools** and the newest **Windows 11 SDK**.
- **Check:** **Visual Studio Installer** lists "Visual Studio Community 2022" as installed.
- **Wait:** about 1 hour. It needs about 40 GB.

**0.5 Unreal Engine 5.8, with Android (D-852).**
- **Do:** open the **Epic Games Launcher**, then **Unreal Engine > Library**. Click the **+** next to **Engine Versions** and choose the newest **5.8.x**. Click **Install**, then **Options**: tick **Android** under Target Platforms, and leave **Editor symbols for debugging** unticked to save about 60 GB.
- **Check:** the folder `C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64` contains `UnrealEditor.exe`. If you installed it elsewhere, set `UE_ROOT` to that folder: **Start > Edit the system environment variables > Environment Variables > New**.
- **Wait:** 1 to 2 hours. It needs about 60 GB.

**0.6 Android tools.**
- **Do, first:** install Android Studio from developer.android.com/studio. Epic lists the Koala 2024.1.2 Patch 1 release for 5.8.
- **Do, then:** in a normal command prompt, run `"C:\Program Files\Epic Games\UE_5.8\Engine\Extras\Android\SetupAndroid.bat"`. It installs the SDK, the build tools and NDK r27c.
- **Do, last:** in Android Studio open **More Actions > SDK Manager**. On **SDK Platforms**, tick **Android 16 (API 36)**. On **SDK Tools**, tick **Android SDK Platform-Tools**. Click **Apply**.
- **Check:** `%LOCALAPPDATA%\Android\Sdk\platforms` contains `android-36`, and `%LOCALAPPDATA%\Android\Sdk\ndk` contains a `27.2…` folder.
- **Wait:** about 45 minutes.

**0.7 Run Gate 0 again.**
- **Do:** run the command below, then tell Claude Code "Gate 0 again".

  ```powershell
  bash Scripts/test_all.sh
  ```

- **Check:** every line says PASS.

## Start now: the long waits

None of these blocks Gate 1, but each takes weeks, so start them in parallel with the PC setup.

1. **Two historians for Kalinga, plus a community reading (cost).**
   - **Do:** send them the Kalinga script and history files in [M12](docs/manual/M12_story.md), step 7.
   - **Check:** their signed notes are in `docs/history/reviews/`. Until then, Kalinga keeps its "needs historian review" mark and is shown only to your test group.
   - **Wait:** 3 to 8 weeks.
2. **A lawyer (cost).** Ask about:
   - the privacy policy, the data list and its retention periods (`legal/`);
   - the 18+ age check by birth year typed in, under the DPDP Act;
   - Online Gaming Act status, GST, and sections 196 and 299 of the BNS for the history missions;
   - the real people shown in Quit India.

   **Wait:** 2 to 6 weeks.
3. **The name search for DABDABA and every fictional brand.**
   - **Do:** start free on the public search at ipindia.gov.in, under **Trade Marks > Public Search**, in classes 9, 28 and 41. Then have an attorney confirm it **(cost)**.
   - **Wait:** 1 to 3 weeks.
4. **The Google Play Console account (cost, US$25 once).**
   - **Do:** sign up at play.google.com/console. Identity checks take days.
   - **Watch out:** a **personal** account created after 13 November 2023 must run a closed test with at least **12 testers opted in for 14 days in a row** before it can release to the public. An **organisation** account avoids that, but needs a free D-U-N-S number, which takes up to 30 days.
   - **Timing:** this run installs the app directly on phones, so Play is not needed yet, but start the account now.
   - **Wait:** 2 days to 5 weeks.
5. **Phones.**
   - **Do:** have at least one 4 to 6 GB Android phone (Standard tier) for Gate 5. A 6 to 8 GB and an 8 GB+ phone are needed later.
   - **Check:** each phone runs Android 10 or newer, the game's minimum.

## Part 1. Set up the PC

Done by Gate 0, steps 0.2 to 0.6 above.

1. **The dedicated server for Edgegap only.** Building a Linux server needs Unreal built from source and Epic's Linux toolchain, which is about 250 GB more disk. **Leave this until hosting is approved.** On your PC, Gates 2 to 5 run the server from the editor with `-server` (`Scripts\run_lag_test.bat` shows how).
2. **WSL:** see step 0.2. This number stays for the Dev Portal's help link.

## Part 2. First compile (Gate 1)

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

## Part 3. Backend on your PC (Gate 2)

Guide: [WS-C](docs/manual/WS-C.md), steps 1 and 2.

1. Start Nakama and PostgreSQL with Docker. Check that the Nakama version in `.env` is a current 3.x release: 3.26.0 was written from memory.
2. Run the live tests and expect 4 passed. They are the only check of parallel payments on the real server, so do not launch without them.

## Part 4. Maps (Gate 3)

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

## Part 6. Play it locally (Gate 4)

1. Run the server from the editor with `-server` (see `Scripts\run_lag_test.bat`). The Linux build for Edgegap waits for hosting.
2. Two players on one PC: [WS-D](docs/manual/WS-D.md), step 5. Then the 150 ms lag test, step 6.
3. Traffic, police and fines: [WS-E](docs/manual/WS-E.md), step 9, and [WS-F](docs/manual/WS-F.md), step 9.
4. The Quit India mission: [WS-H](docs/manual/WS-H.md), step 7. Moved to after launch (D-851).
5. The Prologue, Act 1 and Kalinga, with a new account.

## Part 7. On phones (Gate 5)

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
