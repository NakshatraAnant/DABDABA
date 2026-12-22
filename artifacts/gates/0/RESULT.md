# Gate 0 result: STOP, this machine cannot build the game

Checked on 22 December 2026. Proof: `machine.txt` (hardware and tools) and `test_all.log` (offline tests), both in this folder.

## Verdict

**Gate 0 fails, so the gate says STOP.** It fails on three counts:

1. **Memory is 7.7 GB.** The gate requires at least 32 GB.
2. **No Unreal Engine** is installed.
3. **None of the build tools are installed:** Visual Studio, Android SDK, NDK, JDK, and WSL (which Docker needs).

The graphics chip is Intel UHD, integrated with the processor. Its memory is shared with the system.

Free disk space is 194 GB, which is enough for Gates 1 to 5 but not for an engine built from source (see below).

## Machine

| Item | Found | Needed |
| --- | --- | --- |
| Model | Dell Vostro 3520 laptop | |
| Processor | Intel Core i3-1215U: 6 cores (2 performance, 4 efficiency), 8 threads, 15 W | 8 or more full cores |
| Memory | 7.7 GB (one 8 GB DDR4-3200 module). 2 slots, board reports up to 64 GB | 32 GB minimum, 64 GB for the map and cooking |
| Graphics | Intel UHD Graphics (integrated), driver 32.0.101.7088 | A separate card with 8 GB or more |
| Disk | 194 GB free of 454 GB (512 GB NVMe) | About 150 GB for Gates 1 to 5, about 400 GB with a source engine |
| Windows | Windows 11 Home Single Language 10.0.26300 | Supported |
| Visual Studio | **Not installed** | 2022 with C++ game development |
| Unreal Engine | **Not installed** | 5.8 (D-852) |
| Android SDK, NDK | **Not installed** | SDK platform 36, NDK r27c (Epic's page for 5.8) |
| JDK | **Not installed** | OpenJDK 21 (Epic's page for 5.8) |
| Docker | Docker 29.7.2 installed, **cannot start: WSL not installed** | WSL 2 |
| Node | 24.16.0 | Yes |
| Python | **Not installed** (tests use Pyodide instead) | 3.11 or later for the editor scripts |
| Git, Git LFS | 2.55.0, LFS 3.7.1 | Yes |

## Engine and Google Play

| Fact | Source |
| --- | --- |
| Play requires API 36 for new apps and updates from 31 August 2026 | [Play Console help](https://support.google.com/googleplay/android-developer/answer/11926878) |
| Epic's Android page lists target SDK 35 as the recommendation for 5.7 and 5.8, and lists no version with 36 | [Android development requirements](https://dev.epicgames.com/documentation/en-us/unreal-engine/android-development-requirements-for-unreal-engine) |
| The 5.8.2 hotfix (25 August 2026) says "Bumped up Target SDK to API 36" | [5.8.2 hotfix](https://forums.unrealengine.com/t/5-8-2-hotfix-released/2746335) |
| 5.8.4 is the latest 5.8 hotfix (November 2026). I did not read its contents | [5.8.4 hotfix](https://forums.unrealengine.com/t/5-8-4-hotfix-released/2842775) |
| 5.9.0 was released on 10 December 2026. It has no hotfix yet, and its notes name no Android change | [5.9 release](https://forums.unrealengine.com/t/unreal-engine-5-9-released/2880274) |
| Users on 5.7 report getting API 36 working only by patching Gradle and the billing code themselves | [Forum thread](https://forums.unrealengine.com/t/android-16-api-level-36-by-aug31/2737382) |

**Choice: Unreal 5.8, latest hotfix (D-852).** It is the newest line whose own notes confirm API 36, and it has had four hotfixes. 5.9.0 is twelve days old, and nothing I read confirms its Android support. Move to 5.9 after its first hotfix if Gate 1 has not started by then.

Changed for this:
- `EngineAssociation` is now 5.8.
- `TargetSDKVersion` is now 36.
- `Scripts/env.bat` now points to `UE_5.8`.

The packaged manifest must be checked at Gate 5. Epic's page and the hotfix notes disagree, so that check is the only proof.

## 16 KB page size

Epic's page says 5.6 and later support 16 KB pages, with NDK r27c. This is **not run**: it will be checked at Gate 5 on the built APK with `zipalign -c -P 16` and the Android Studio APK analyser.

## Plugins on Android in 5.8

I could not confirm the status of these from Epic's pages: the 5.8 release notes page served no content to my reader. They are checked at Gate 1 in **Edit > Plugins**, which shows Beta or Experimental next to each plugin. That list is saved to `artifacts/gates/1/plugins.txt`.

| Plugin | Status in 5.8 | Android risk |
| --- | --- | --- |
| Iris | Not confirmed (a user claims Production-Ready) | Server side mostly; check the client on the phone |
| Chaos Vehicles | Not confirmed | Physics cost on Standard phones |
| State Tree, Gameplay State Tree | Not confirmed | Low |
| Gameplay Abilities | Not confirmed | Low |
| PCG | Not confirmed | The game uses it in the editor only; only the generated result ships |
| Pose Search, Motion Warping, Animation Warping, Chooser (M16) | Not confirmed | Motion matching is High and Ultra only (D-846) |
| Arm ASR, Snapdragon GSR | Separate free plugins, not part of the engine. A 5.8 build is not confirmed | If neither builds for 5.8, the game uses the engine's own upscaling |

## Offline tests (run, after `npm ci` in `Server/nakama` and `Tools/TestRunners`)

`bash Scripts/test_all.sh`: all 12 suites pass. Log: `test_all.log`.

| Suite | Result | Expected |
| --- | --- | --- |
| Backend | 142 of 142 | 142 |
| Game rules | 223 of 223 | 223 |
| Map pipeline | 95 of 95 | 95 |
| History tools | 9 of 9 | 9 |
| Data build | 33 of 33 | |
| Dev Portal | 11 of 11 | |
| Look | 4 of 4 | |
| Performance tools | 6 of 6 | |
| Data current, backend build, static Unreal check, material check | Pass | |

`npm ci` in `Server/nakama` reports 3 problems in Vitest, which is used only for tests: 2 critical and 1 moderate. The fix moves Vitest from 3 to 5, which can break the tests, so it is listed as task G0-1 in `PLAN.md`. Vitest never ships with the game or the server.

## Git LFS

- GitHub Free includes 10 GiB of LFS storage and 10 GiB of downloads a month. Past that it charges, so it is a **(cost)** item ([GitHub docs](https://docs.github.com/en/billing/concepts/product-billing/git-lfs)).
- No file is in LFS yet: `git lfs ls-files` lists 0 files.
- The whole repository is 3 MB.
- Stand-in art is small. Gate 7 art will not be: buy more LFS storage, or keep the art in a separate private store, before it arrives.

## What to buy, rent or install

**Before Gate 1 can start, you need one of these:**

| Option | What | Price (December 2026, check before you buy) | Good for | Limits |
| --- | --- | --- | --- | --- |
| A. More memory in this laptop | 2 × 16 GB DDR4-3200 SO-DIMM (the board reports 2 slots, up to 64 GB) | About ₹12,000 to ₹22,000 ([pricehistory](https://pricehistory.app/p/lexar-32gb-2x16gb-ddr4-3200mhz-sodimm-ram-yAH5Ww2h), [Amazon.in](https://www.amazon.in/32gb-ram-ddr4-3200mhz/s?k=32gb+ram+ddr4+3200mhz)) | Gate 1 compile and tests, which run without graphics (`-nullrhi`), and Gate 2 backend | The editor will be very slow on Intel UHD, and shader builds will take hours on a 15 W i3. Gate 3 map work and Android cooking will be painful. Passes the 32 GB rule but not the graphics need |
| B. A new desktop | Ryzen 7 9700X, RTX 5060 Ti 16 GB, 64 GB DDR5, 2 TB NVMe | About ₹1.7 to 2.3 lakh. CPU about ₹27,000 ([Kuro](https://kurogaming.com/p/amd-ryzen-7-9700x-processor-with-radeon-graphics)), GPU about ₹66,000 to ₹1,13,000 ([Pixlboard](https://www.pixlboard.in/price/rtx-5060-ti)), 64 GB memory about ₹60,000 ([PriceLatitude](https://pricelatitude.com/ram-pricing/india)), the rest about ₹30,000 | Every gate, for years | Memory prices are unusually high this year |
| C. A rented cloud PC with a graphics card | AWS g5.2xlarge in Mumbai, Windows: 8 vCPU, 32 GB, NVIDIA A10G 24 GB | About $1.82 an hour, about ₹155 ([trucost](https://trucost.cloud/instances/ec2/ap-south-1/g5.2xlarge)), plus disk. 160 hours a month is about ₹25,000 to ₹28,000 | Gates 1 to 4 without buying hardware | Phones cannot plug into it, so Gate 5 still needs a local PC. Pay only while it runs, and turn it off. Needs an AWS account **(cost)** |

**Chosen by the founder: A (D-854).** My recommendation was B, if you can afford it. It pays for itself after about seven months of option C, and it is needed for Gate 5 anyway, because phones connect over USB and local Wi-Fi.

If not, do **A now** (cheapest, starts Gate 1 and 2 this week) and decide on B before Gate 3.

Each of these spends money, so the choice is yours (CLAUDE.md hard stop).

**Free installs needed with any option** (exact steps in `MANUAL_STEPS.md`, Part 1):
- WSL
- Python
- Visual Studio 2022
- Unreal 5.8 with Android
- Android Studio, SDK 36, NDK r27c, JDK 21

As the gate instructs, no game code was written while this is blocked.
