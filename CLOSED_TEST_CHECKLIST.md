# Closed test build checklist

Run top to bottom for every closed-test build. A failed line blocks the release; record the result and the build number.

Build: ______  Date: ______  Tester: ______

## 1. Code and data

- [ ] `git status` clean, on `main`, tagged `closed-test-<n>`.
- [ ] `node Tools/DataBuild/build.mjs --check` passes (generated data current).
- [ ] CI `ci` workflow green (data, rules, Python, perf tools, backend incl. live Nakama tests).
- [ ] CI `unreal` workflow green: editor compiles with no warnings; all `Dabdaba.*` automation tests pass.
- [ ] `ledger_verify()` returns no mismatches on the staging database.

## 2. Backend (staging, Mumbai region)

- [ ] Nakama and Postgres running in an India region; nightly backups enabled and a restore tested this month.
- [ ] `runtime.http_key`, server key, console password and database password are not the defaults (`Server/nakama/.env`).
- [ ] Google Play service account set for receipt validation; a test purchase validates and a refund revokes.
- [ ] Remote config defaults published in Firebase (`law.max_fir_level = 4`).

## 3. Game servers (Edgegap)

- [ ] Linux server built from the tagged commit (`Scripts\build_server_linux.bat`), image pushed, app version created.
- [ ] Server environment: `DABDABA_NAKAMA_URL`, `DABDABA_NAKAMA_HTTP_KEY`, `DABDABA_SERVER_ID`, `DABDABA_CLIP_STORAGE_DIR` set.
- [ ] City server reachable from a 4G phone in India; ping under 60 ms in Mumbai.
- [ ] History session server starts on demand from the Quit India plaque and returns players to the same spot.

## 4. Client (three test phones: 4 GB, 6–8 GB, flagship)

- [ ] App bundle built (`Scripts\build_android.bat`), signed with the upload key, version code incremented.
- [ ] Each phone picks the expected tier on first launch (Standard, High, Ultra); manual override works.
- [ ] `Scripts\perf_capture.bat <tier>` passes on each phone, and no metric regressed more than 10% from the previous build.
- [ ] Phone temperature after 20 minutes of play recorded; no thermal throttling below 30 fps.
- [ ] HD texture pack downloads only on High and Ultra (Play Asset Delivery).

## 5. First-hour flow (fresh account on each phone)

- [ ] Age gate and consent screens; declining analytics leaves Firebase collection off.
- [ ] Arrival, character creator (name filter blocks a slur and a real public figure), first auto fare, phone opens, job picked, first pay, first purchase, crime brush, crew invite, first daily task.
- [ ] "New in town" tag visible; robbery of a new player refused.
- [ ] Starter pack is not offered before 60 minutes of play.

## 6. Rules spot checks

- [ ] Riding without a helmet past a junction camera issues a ₹1,000 e-challan in Kaagaz.
- [ ] Three serious offences suspend the licence for one game week.
- [ ] Shop robbery raises FIR level 3; it clears after 10 minutes out of sight.
- [ ] Handgun downs an unarmoured player in 2–3 torso hits or 1 head hit; armour stops handgun rounds to the torso.
- [ ] Weapons cannot be drawn in safe zones (station, hospital, places of worship, job centre, near homes).
- [ ] Bank transfer charges the 5% fee and is refused below level 10.
- [ ] Quit India mission completes without any player violence and rewards only a badge and period clothing.

## 7. Safety and legal

- [ ] Report sends a 60-second clip and chat excerpt to the moderation queue; mute and block work in chat and voice.
- [ ] Voice is unavailable on an account that is not verified 18+.
- [ ] Map screen shows "Map data © OpenStreetMap contributors, ODbL"; credits list OSM, fonts and licences.
- [ ] No national boundary appears on any screen.
- [ ] Privacy policy URL live; data export and delete tested.
- [ ] Data safety form and IARC answers match this build.

## 8. Release

- [ ] Uploaded to the Play Console closed testing track with release notes.
- [ ] Tester list and feedback channel ready; crash-free sessions monitored in Crashlytics for 48 hours.
