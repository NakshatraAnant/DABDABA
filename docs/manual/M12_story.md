# Manual steps: the story campaign

These need the Unreal Editor, artists, a studio or reviewers. Do them in order. The story runs without the art: missing sounds are skipped, missing page art shows as plain paper.

## 1. Run the tests

```
UnrealEditor-Cmd.exe <repo>\Game\Dabdaba.uproject -ExecCmds="Automation RunTests Dabdaba.Story+Dabdaba.History; Quit" -unattended -nullrhi
```

In a test build, `Dabdaba.Story` in the console shows the story, `Dabdaba.Story reset` starts it again and `Dabdaba.Story through <mission id>` skips ahead. The backend allows this only with `DABDABA_STORY_DEBUG=on`, which must never be set on the live server.

## 2. Place the story points

In the Mumbai map, place a **Dabdaba Story Point** actor for each row and set its **Point Id**. Where a row asks for several points, give each its own **Index**. Turn the arrow the way a person standing there should face.

| Point Id | Where | What it is |
| --- | --- | --- |
| `story_platform_phone` | Terminus Square, Platform 1 | Where the hero steps off the train and the phone rings |
| `story_auto_stand` | Terminus Square | The auto stand outside the station. Set **Vehicle Row** to `auto_cng`: the lent auto appears here |
| `story_auto_loop` | Terminus Square | 4 points, Index 0 to 3, in the order of the driving lesson |
| `story_seaface_drop` | Sea Face | Where the first fare gets out |
| `story_mess` | Chawl Blocks | Shanta Tai's mess |
| `story_courtyard` | Chawl Blocks | The chawl courtyard |
| `story_ward` | Business Strip, city hospital | The ward door |
| `story_bedside` | Business Strip, city hospital | Beside Aaji's bed. Used in the Prologue and in Act 1 |
| `story_hospital_gate` | Business Strip | Outside the hospital |
| `story_tea_stall` | Bazaar Lanes | The tea stall in the lane |
| `story_back_wall` | Bazaar Lanes | Behind the sealed house, past the watchmen |
| `story_house_clue` | Bazaar Lanes | 3 points, Index 0 to 2, inside the sealed house |
| `story_lane_exit` | Bazaar Lanes | The way out, past the watchmen |
| `story_trunk` | Chawl Blocks | The tin trunk in the hero's room |
| `story_museum_lab` | As the zone in the data | The museum laboratory |
| `story_records_office` | Business Strip | The records office counter |
| `story_deed_clue` | Business Strip | 3 points, Index 0 to 2, in the records office |
| `story_records_steps` | Business Strip | The steps outside |
| `story_chamber` | Business Strip | Advocate Shaikh's chamber |
| `story_neighbour` | Bazaar Lanes | 3 points, Index 0 to 2, at three neighbours' doors |
| `story_court_steps` | Business Strip | The court steps |
| `story_plate_hiding` | Bazaar Lanes | Where the copper plate is hidden |
| `story_bucket_passed` | Bazaar Lanes | Points along the bucket chain. Set **Event Id** to `story_bucket_passed` on each |

1. Place **Dabdaba Story Guard** actors on both watchmen's routes: between `story_tea_stall` and `story_back_wall`, and again before `story_lane_exit`. Leave one path out of their sight.
2. Give every point that a person speaks from a skeletal mesh in **Figure**.
3. Make Shanta Tai's upstairs room and put a spawn point with the tag `Home.room_shanta_tai` inside ([WS-D](WS-D.md), homes). Many players rent it at once and can meet in it, so leave space to stand.
4. Play the Prologue and Act 1 with a new account. Each objective's distance on the screen must lead to its point.

## 3. The Bahi

1. Download these fonts from Google Fonts. They are free, under the SIL Open Font Licence: Noto Sans Brahmi, Noto Serif Tamil, Noto Serif Devanagari, Noto Nastaliq Urdu, Noto Sans Modi, Noto Serif Bengali, Noto Serif Kannada.
2. Import each into `/Game/UI/Fonts/Bahi/`. The exact asset names are under `scripts` in `data/tables/bahi_pages.json`.
3. Check that letters join and stack correctly in Nastaliq, Modi and Bengali on a phone, not only in the editor.
4. Make the aged-paper materials named under `materials` in the same file. Paint paper, stains and edges only. Never paint words: the game writes them.
5. Open every page in the app and have a reader of each script check it.

## 4. The family mark

The skin materials draw the mark. Add these to the face and the body master material:

1. A vector parameter `FamilyMarkFaceRect` (face) or `FamilyMarkBodyRect` (body): left, top, right and bottom in texture space. All zero means no mark here.
2. A scalar `FamilyMarkShape`: 0 draws nothing, and 1 or more picks a cell of the mark atlas, in the order of the shapes in `data/tables/appearance_options.json`.
3. Check the same mark in the character creator, on Vasu and on Kamla. It must sit in the same place on all three.

## 5. Levels of the two chapters

1. **Kalinga:** build the level named in `level` for `flagship_01_kalinga`, and dress the same terrain as Dhauli today. Step 3 separates the two.
2. **Quit India:** [WS-H](WS-H.md), steps 2 to 4. Kamla is 12, so check every hiding place at a child's height.
3. Tag actors that exist only in the past `Dabdaba.History.Period` and those only in the present `Dabdaba.History.Today`.
4. The Kalinga aftermath shows grief, not injury. No body may be touched, searched or harmed, and no weapon is in the player's hands.
5. Play each chapter with one player and with four. Each player must see their own ancestor's face.

## 6. Sound

1. **Lullaby:** one tune with 14 versions, at the paths under `lullabies` in `data/tables/campaign.json`. Use an original tune and keep the composer's written licence.
2. **Voices:** record each line of `docs/story/` in Hindi. Save as `/Game/Audio/Story/Voice/<voice set or speaker>/VO_<line>_<M or F>`. The hero needs all four voice sets. The subtitle waits for a recording that is longer than its reading time.
3. Get a written agreement from every actor, including for any use of synthetic voice.

## 7. Historian reviews

A chapter cannot ship until two different historians have signed the same script.

1. Send each reviewer the script from `docs/story/` and the sources and disagreements of its mission in `data/tables/history_missions.json`.
2. Print the script hash:

```
node Tools/DataBuild/story_reviews.mjs
```

3. In `data/tables/campaign_reviews.json`, add the reviewer, role, date and that hash to `sign_offs`. Add only real reviews.
4. After the community reading and the legal check, set both to `done` and `state` to `approved`.
5. Confirm that `node Tools/DataBuild/build.mjs --release` no longer lists the chapter. Any change to a script cancels its signatures.
