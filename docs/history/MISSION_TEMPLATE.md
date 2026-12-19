# Adding a history mission

A mission is one row in `data/tables/history_missions.json`, one script document and one level. The C++ code reads all of it as data. The Quit India mission (`quit_india_radio_1942`, `quit_india_secret_radio.md`, `quit_india_level.json`, `history_mission_quit_india.py`) is the complete example.

## 1. Check that the place may have a mission

Open its row in `data/india_history_places.json`.

| Row says | What you may build |
| --- | --- |
| Sensitivity **High** | Nothing beyond the data row. Stop and ask the founder (CLAUDE.md, hard stops). |
| Sensitivity **Medium** | A mission, with `review.legal_bns_196_299` and `review.community_readers` set to `true`. |
| Playable mission | `battle`, `siege`, `naval`, `uprising`, `nonviolent` or `story` |
| Witness mission | `witness` only: the player commits no violence |
| Exploration | `exploration` only |
| Lore or visit only | A plaque, no mission |

## 2. Write the script document

Create `docs/history/<mission>.md` with the same sections as the Quit India script: facts with sources, where historians disagree, sides and named commanders, objective graph, checkpoints, failure, realism, ending, rewards and quiz. Anything without a source is marked as dramatised.

## 3. Fill in the row

Copy `mission_template.json` into the `missions` list and replace every `<value>`.

- **`status`**: `outline` until the script, level and dialogue are done. An outline is checked by the rules but can never start. `full` makes it startable.
- **`sides`**: armies or movements, never a religion or community. Every army needs a named commander; `attested: false` is only for a name the record does not give.
- **`characters`**: gods, the Buddha and other figures of worship are never playable and never fight. The Sikh Gurus are `voice_only` or `narration_only`.
- **`objectives`**: each unlocks when everything in `requires` is complete. Exactly the last one has `final: true`; it is a `reach` at the real site today, and activating it loads `ending_level`.
- **`loadouts`**: `weapons` must be empty for the playable side in a non-violent or witness mission.
- **`rewards`**: badge, guide knowledge or period cosmetic. The rules reject Cash, Gold and weapons.
- **`ending`**: within 15 km of the dataset place.

| Objective kind | Completes when | Fails with |
| --- | --- | --- |
| `reach` | a player stands in the point | |
| `witness` | players have watched for `duration_s` | |
| `speak`, `interact` | a player uses the point `count` times | |
| `gather` | `count` items with the target's item id are picked up | |
| `stealth_avoid` | everyone carrying contraband reaches the point | `searched_with_contraband` |
| `escort` | the pawn tagged `Dabdaba.History.Escort` plus the objective id reaches the point | `escort_searched_with_contraband`, `escort_lost` |
| `defend` | players have held the point for `duration_s` | `defend_point_lost` after 15 s empty |
| `capture` | players hold the point for `duration_s` with no enemy in it | |
| `broadcast` | `count` segments go out on the right wavelength | `broadcast_slot_missed`, `direction_fix_before_history` |
| `defeat` | `count` enemies carrying the target as a tag are defeated | |

Other triggers, such as `navigation_off_course`, are raised by the level with `TriggerFail` on the game mode. A trigger without a matching `fail_states` entry restarts the last checkpoint.

## 4. Build the level

Place one `ADabdabaHistoryMissionPoint` for every point id the row uses, and tag actors so the rules protect the right ones:

| Tag | Use |
| --- | --- |
| `Dabdaba.History.Civilian`, `.PlaceOfWorship`, `.SacredFigure` | Can never be damaged, in any mission |
| `Dabdaba.History.Enemy`, `.EnemyVessel`, `.MilitaryStructure` | The only things players can damage, and only in fighting missions |
| `Dabdaba.History.Ally`, `.Escort` | No friendly fire |
| `Dabdaba.History.Period`, `.Today` | Hidden or shown when the ending switches to the present day |

Anything without a tag cannot be damaged.

## 5. Check it

```
node Tools/DataBuild/build.mjs
node docs/history/tools/generate_history_test_data.mjs
node Tools/TestRunners/run_rules_tests.mjs --only History
node Tools/TestRunners/run_python_tests.mjs docs/history/tools
```

Two historians review the script before `status` becomes `full`.
