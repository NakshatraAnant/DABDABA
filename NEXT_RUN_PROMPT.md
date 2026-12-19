# Next run: complete DABDABA, add the story campaign, make it look real

How to use:
1. Copy the `docs/` files from this pack into the repository's `docs/` folder (they replace `03_World_and_story.md` and add `06_Story_campaign.md` and `07_Look_bible.md`).
2. Open Claude Code in the repository folder and paste everything below the line.
3. The "Founder decisions" block is filled with the recommended choices. Change any line before you paste if you decide differently.

---

You are continuing as lead engineer, technical director and art-technology lead on DABDABA. The repository already holds milestones M0 to M10 (see HANDOVER.md, PROGRESS.md and DECISIONS.md). This run finishes everything that is still open, adds the Vanshavali story campaign, and builds the systems that make the game look real. Work autonomously, without waiting for me between steps.

## 0. Read first

Read CLAUDE.md, HANDOVER.md, PROGRESS.md, DECISIONS.md, MANUAL_STEPS.md, and every file in docs/. Pay special attention to the new and changed ones:
- docs/06_Story_campaign.md: the Vanshavali campaign (player-created hero, 13 ancestor chapters, 5 acts, 42 missions, 3 endings, the Bahi register, inherited ancestor faces and the family mark).
- docs/07_Look_bible.md: the target look, real photo references, materials, people, vehicles, history-era looks and the 12-shot photo-match test.
- docs/03_World_and_story.md: now points to the campaign; localisation uses Unreal String Tables.

Then add the new sections to PLAN.md as milestones M11 to M15 below, with tasks and the files each creates, and work through them in order.

## Founder decisions (apply these, and record them in DECISIONS.md)

- Accounts are 18+ only. The content rating stays 16+, but sign-up requires 18+. Remove every under-18 code path that is no longer needed, and keep the age gate.
- Remove the VIP XP bonus. VIP stays cosmetic and convenience only. Update the store text and tests.
- No rewarded ads at launch. Keep the code behind a remote-config flag that is off by default, and remove the advertising ID permission from the launch build.
- Keep the starting values: 50 km/h city and 20 km/h Bazaar Lanes speed limits, and 2 vehicles per player.
- Voice chat turns on for players whose 18+ status the server has verified.

## Run rules

- Do not stop to ask me anything. The only exceptions are CLAUDE.md's hard stops. Log every judgement call in DECISIONS.md.
- Usage limits: run at most 2 subagents at the same time. Finish, review and commit one workstream before starting the next. Keep PROGRESS.md current so any interruption can resume cleanly with "Resume from PROGRESS.md".
- Finish every task completely: no TODO stubs or placeholder functions. Anything that needs the Unreal Editor, a phone, an artist, a scan or an online console goes into MANUAL_STEPS.md as exact, ordered steps.
- Verify after every task with every check this machine allows (Scripts/test_all.sh, the rules harness, backend tests, data build, the static Unreal check, and the Dev Portal tests). If Unreal Engine is installed by the time you reach a milestone, compile with UnrealBuildTool, run the automation tests headless, and fix every error.
- Commits use my GitHub no-reply email. Push to origin main after each milestone and confirm with git ls-remote.
- History content follows the sensitivity rules in CLAUDE.md and docs/05_History_and_heritage.md without exception.

## M11: Finish what is open

1. **Rename (D-701):** rename the Unreal project, modules, targets, config, title screen, mockups, settings and package name from the working names to DABDABA. Add core redirects so nothing breaks. Do this before any editor assets are saved.
2. **Founder decisions:** apply every line in the block above, with tests.
3. **Voice:** server-side 18+ verification, then voice opens only for verified players. Keep the provider behind its interface.
4. **Faction promotions:** leaders promote, demote and remove members from the phone, with server checks, rank limits, an audit log and tests.
5. **Tourist-guide job:** as described in docs/05_History_and_heritage.md. Players who finish a site's mission and quiz can guide others for Cash, paid only by the server.
6. **Everything else in HANDOVER.md's gap list:** close each one or move it to MANUAL_STEPS.md with a reason.

## M12: The Vanshavali story campaign system

Build the whole campaign framework, and make the launch content fully playable: the Prologue, Act 1, and the Kalinga and Quit India chapters.

- **Story director:** a subsystem that runs a mission graph from DataAssets. It needs missions, objectives, checkpoints, branching choices (the Act 4 sale choice), and ending flags. Progress is saved on the server (Nakama), and the client can never award story rewards itself.
- **Campaign and online link:** the Prologue unlocks the online city. The campaign hero is the player's first online character. Endings grant only cosmetics and reputation, through the server.
- **Dialogue:** a dialogue system with a male and a female line variant for every Hindi line (gendered grammar), plus four selectable hero voice sets. Speaker and subtitle data live in String Tables, in English and Hindi.
- **Inherited ancestor faces:** take the player's character-creator parameters and blend them about 70/30 with era- and region-appropriate presets for each ancestor. The ancestor keeps the hero's chosen family mark (a birthmark), always in the same place. This is deterministic, so the same hero always gets the same ancestors. Write tests for the blend maths and the mark placement.
- **The Bahi app:** a new phone app that shows unlocked pages in their period script, with a translation beside each one. Use Google Noto fonts (OFL licence) for Brahmi, Tamil, Devanagari, Persian/Urdu (Nastaliq), Modi, Bengali and Kannada. The page art is aged-paper materials, and the text is real data so it can be localised. Online, the player's own page writes itself from server-verified milestones.
- **Chapters:** connect each chapter to the existing history mission system. A chapter starts at the real site today, fades into the past, and ends back at the site. It runs on a session server for co-op of up to 4 players. The Kalinga chapter is new and fully scripted: the battle, then a witness-only aftermath with no harm to civilians. The Quit India chapter is replayed as 12-year-old Kamla.
- **Scripts:** write the full scripts for the Prologue, Act 1, Kalinga and Quit India (scene by scene, every line in English and Hindi, both gender variants). Mark every history script "needs historian review" in data, so it cannot ship until two reviewers sign it off.
- **Later acts:** for Acts 2 to 5 and the other 11 chapters, the mission graphs, objectives and beat outlines go in as data, flagged not-yet-playable.
- **Music hook:** a family lullaby theme slot with per-era variants (the audio files themselves come later).
- **Dev Portal:** a Story page with the mission graph, chapter status and review status.

## M13: Make it look real (the technology)

The game has no art yet, so this milestone builds every system, tool and setting that real-looking art depends on, and tunes them against docs/07_Look_bible.md. Every feature needs a switch for each of the Standard, High and Ultra tiers, and must keep 30 fps.

- **Light:** a sun that follows the real solar position for Mumbai (about 18.94°N, 72.83°E) by in-game IST date and time, with Sky Atmosphere, skylight and exponential height fog. Add presets for each time and weather row in the Look bible (dawn, harsh noon, golden hour, blue hour and night, monsoon, pre-monsoon haze).
- **Global lighting:** profile two approaches on the test phones and pick one, recording the result in DECISIONS.md: (a) a fully dynamic sun and skylight with periodic sky recapture and baked ambient occlusion, or (b) lightmaps baked at four time-of-day keys and blended.
- **Camera and colour:** a filmic tonemapper with manual exposure per preset. Keep bloom subtle, and turn off chromatic aberration and heavy vignette. Add one LUT per weather and per history era, and physical camera defaults that look like a phone camera, not a film camera.
- **Master materials:** layered master materials for stone, plaster, metal, wood, fabric, asphalt and glass. Each one has a global wetness layer driven by a Material Parameter Collection, plus puddle masks, rain ripples and streaks, grime gathering low on walls, sun fade and sea-air rust.
- **PBR validator:** an editor utility that flags albedo, roughness and metallic values outside physical ranges, and texel density outside the standard. Run it in CI on exported material data.
- **Weather:** a monsoon weather system. Rain and splash effects (Niagara), puddles that build up over time, flood water in low streets, wind on cloth, laundry and trees, and wet clothing and skin. All of it is server-synced.
- **Street clutter:** PCG rules for each zone: overhead cables, signboards with fictional text, stalls, sacks, laundry and water tanks. Density comes from the Look bible's zone table, with tier-based density limits.
- **Characters:** MetaHuman mobile LOD settings for each tier, tiered skin shading, a library of Indian skin-tone presets, a sweat and wetness layer, and wrinkle normals on clothing. For crowds, use animation sharing for near crowds, Mass Entity for far crowds, and impostors beyond that.
- **Vehicles:** a car-paint material with clearcoat tiers, plus dirt and dent masks, sticker decals and accessory sockets (garlands, the lemon-and-chilli charm).
- **History eras:** an era look DataAsset for each of the 13 chapters (LUT, fog, sun, palette and material swaps), applied by the chapter loader.

## M14: Photo-match and look-check tools

- **Capture tool:** a capture commandlet that takes screenshots at 12 camera bookmarks, the 12 photo-match shots in the Look bible, on each tier and preset.
- **Comparison report:** a Look page in the Dev Portal that shows each capture side by side with my reference photo for that shot. The reference photos go in References/photomatch/ (I add my own photos there). Add a simple scoring form for the five-person blind test.
- **Gate:** the release checklist cannot be marked done until every shot has a passing score on the High and Ultra tiers.

## M15: Art production plan and handover

The art itself has to be made by people and scans, so plan it precisely:

- **ART_PRODUCTION.md:** every asset the launch content needs, by zone and chapter: buildings, props, materials, characters, clothing, vehicles, weapons, animations, effects, audio and voice. For each, give the source (a Fab/Megascans search term, a street scan, a MetaHuman, an artist commission, or recorded audio) plus its tier budget and a priority order. Estimate the cost in rupees against the ₹50 lakh budget.
- **SCAN_PLAN.md:** a street-capture plan for the launch slice. List the places, the times of day, and the equipment (a phone with RealityScan). It must cover the rules: no faces, no brand logos, no readable number plates, and ASI permission before scanning protected monuments.
- **Final update:** bring HANDOVER.md and MANUAL_STEPS.md up to date for M11 to M15, push, and give me a short summary in chat. It must say what is playable, what is verified, and what still needs Unreal, artists, phones or reviewers.

Start now with step 0.
