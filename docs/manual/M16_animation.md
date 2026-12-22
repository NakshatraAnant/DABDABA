# M16: character animation

Nothing here has run in Unreal yet. Do it after [WS-D](WS-D.md) step 2, when the character and its MetaHuman body exist.

The game's animations are listed in `data/tables/animations.json`, 172 rows, plus 40 emotes in `emotes.json`:

| Source | Rows | Where they come from |
| --- | --- | --- |
| Procedural (code) | 17 | Made every frame by `Rules/AnimRules.h`. Includes feet on kerbs and slopes, lean, look-at, breathing, shivering, hit flinches, rider lean, steering hands and cabin sway. No clip is needed. |
| Game Animation Sample | 20 | Epic's free sample (motion matching, traversal). Free with Unreal. |
| Fab, driving pack | 16 | Two-wheeler and car clips. |
| Fab, combat pack | 30 | Weapons, arrest and injury. |
| Fab, history pack | 15 | Spear, sword, bow, musket, cannon, horse, rowing. |
| Motion capture | 73 | Indian movement: auto posture, head loads, chai pour, jobs, police work, social actions, crowds, history witness and non-violent clips. |
| MetaHuman Animator | 1 set | Faces for the spoken story lines. |

The data build checks that the art plan pays for exactly these mocap and Fab counts.

## 1. Get the base animations (free)

1. In the Epic Games Launcher, open **Unreal Engine > Samples** and add **Game Animation Sample Project** for 5.8. Create it in a folder **outside** this repository.
2. Open it. In the Content Browser, right-click `Characters/UEFN_Mannequin/Animations` and choose **Asset Actions > Migrate**. Migrate it into `Game/Content/Characters/Animations/Locomotion/GASP`. Do the same for the Pose Search databases and schemas in `Blueprints/Data` (or wherever the sample keeps them in your version).
3. Check the licence in the sample's documentation: Epic content is for use in Unreal Engine projects. Do not put these files in any other engine.

## 2. Retarget to the MetaHuman body

1. Create an **IK Retargeter** from the UEFN mannequin to the MetaHuman body (`metahuman_base_skel`). Use the IK Rigs from the sample.
2. Batch-retarget the migrated sequences into `Characters/Animations/Locomotion`.
3. Open each one and check that the feet do not slide and the hands do not clip the hips. Fix with the retarget chain settings.

## 3. Name the assets from the table

Each row's `asset` is the exact package path. For example, `loc_db_walk` is `/Game/Characters/Animations/Locomotion/PSD_Walk`. Prefixes: `PSD_` pose search database, `AM_` montage, `A_` sequence, `BS_` blend space. The game finds clips only by these paths. `Dabdaba.Anim.List <set>` in the console lists them.

## 4. Build ABP_DabdabaCharacter

1. Create an Animation Blueprint for the MetaHuman body skeleton. Name it `/Game/Characters/ABP_DabdabaCharacter`. In **Class Settings**, set the parent class to **DabdabaAnimInstance**.
2. In the Anim Slot Manager, add the slot group **DefaultGroup** with slots **FullBody** and **UpperBody**.
3. Build the anim graph in this order:
   1. **Locomotion:** a **Blend Poses by bool** on `bMotionMatching`. Put **Motion Matching** with the databases `PSD_Idle` to `PSD_Crouch` on True. Put the blend space `BS_WalkRun` on False, driven by `SpeedCmS` and `DirectionDeg`. Phones on Standard use the False branch for everyone except you.
   2. **Stride Warping** and **Orientation Warping** (AnimationWarping plugin), with `StrideScale` and `DirectionDeg`. Set the play rate from `PlayRate`.
   3. **Vehicle:** a **Blend Poses by bool** on `bInVehicle`. On a two-wheeler use `veh_2w_ride` driven by `BikeLeanDeg`. In a car use `veh_car_drive`, plus two **Two Bone IK** nodes for the hands to `LeftHandOnWheel` and `RightHandOnWheel` in the wheel's socket space.
   4. **Arrest:** layer `arr_hands_up` on `bHandsUp` and `arr_cuffed_idle` on `bCuffed` (upper body, **Layered blend per bone** from `spine_01`).
   5. **Injury:** blend `inj_limp_walk` in when `bLimp` is set. Use `inj_downed_idle` when `bDowned` is set.
   6. **Slots:** `UpperBody` with layered blend per bone from `spine_01`, then `FullBody`.
   7. **Dabdaba Procedural Layer** (the node from this project). Wire `Procedural` into its **Pose** pin. Check the bone names in its details against your skeleton.
   8. **Control Rig** or nothing more. The cloth on Ultra runs from `bClothSim`.
4. Set **Use Multi-Threaded Animation Update** on. The anim instance does its work on the game thread, and its sums are small.
5. In `BP_DabdabaCharacter`, set the mesh's **Anim Class** to `ABP_DabdabaCharacter` and switch on **Enable Update Rate Optimizations**.

## 5. Traversal

1. Add a **Motion Warping** component to `BP_DabdabaCharacter`.
2. Give `AM_VaultLow`, `AM_MantleHigh` and `AM_Hurdle` the warp targets from the sample. Copy the sample's traversal trace logic into a Blueprint function on the character, and use the same thresholds.

## 6. Capture and Fab

1. Buy the three Fab packs named in [ART_PRODUCTION.md](../../ART_PRODUCTION.md) **(cost)**. Retarget them as in step 2, and save each clip at its `asset` path.
2. Give the mocap studio the list of rows with `source` `mocap` and the 40 emotes. Priority 1 first. Every actor signs a release. No figure of worship and no violence against civilians is captured.
3. History clips go to a historian with the chapter before they are used (Part 8 of [MANUAL_STEPS.md](../../MANUAL_STEPS.md)).

## 7. Check it

1. Run the automation tests `Dabdaba.Anim.Tables`, `Dabdaba.Anim.Actions` and `Dabdaba.Anim.Rules`. All must pass.
2. Play in the editor and type `Dabdaba.Anim.Debug 1`. Walk up a kerb and stairs: the pelvis value should drop and the feet should sit flat. Turn sharply: lean should show. Stand next to another player: the look value should change.
3. `Dabdaba.Anim.Hit left 1` shows a flinch. `Dabdaba.Anim.Play soc_sit_bench` sits. `Dabdaba.Anim.Stop` stops it.
4. On a phone of each tier, play for 20 minutes in a crowd (Part 7 of `MANUAL_STEPS.md`). Animation must stay under 3 ms of game-thread time on Standard. If it does not, lower the distances in `AnimLodFor` (`Rules/AnimRules.cpp`) and run the rules tests again.
