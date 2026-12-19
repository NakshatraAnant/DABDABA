# Manual steps: online core, character and body

Do them in order. Steps 1 to 7 cost nothing. Step 8 uploads to a paid service, so the founder decides about it.

## 1. Compile and run the automation tests

1. Apply the shared-file requests of workstream D first (the new lines in `Tools/DataBuild/tables.mjs`), then run `node Tools/DataBuild/build.mjs`.
2. Build the editor target (`Scripts/` build script, or **Build > Build Solution** in Visual Studio with `DabdabaEditor`, `Development Editor`).
3. In the editor: **Tools > Session Frontend > Automation**, tick `Dabdaba.Backend`, `Dabdaba.Character`, `Dabdaba.Injury`, `Dabdaba.Needs`, `Dabdaba.Net` and `Dabdaba.Progression`, then **Start Tests**.

## 2. Character Blueprint and input

1. Content Browser: **Add > Input > Input Action**, five times, in `/Game/Input`: `IA_Move` and `IA_Look` (Value Type **Axis2D**), `IA_Jump`, `IA_Sprint`, `IA_Walk` (**Digital**).
2. **Add > Input > Input Mapping Context** `IMC_OnFoot`. Map `IA_Move` to W, S, A, D and the left stick (S and A need the **Negate** modifier, W and S also **Swizzle Input Axis Values**), `IA_Look` to Mouse XY 2D-Axis and the right stick (**Negate** on Y), `IA_Jump` to Space, `IA_Sprint` to Left Shift, `IA_Walk` to Left Ctrl.
3. **Add > Blueprint Class > All Classes > DabdabaCharacter**, name it `/Game/Characters/BP_DabdabaCharacter`. In **Class Defaults > Input** set the mapping context and the five actions. On **Mesh** set the skeletal mesh and the animation Blueprint.
4. **Add > Blueprint Class > DabdabaGameMode**, name it `/Game/Core/BP_DabdabaGameMode`. Set **Default Pawn Class** to `BP_DabdabaCharacter`. In **Project Settings > Maps & Modes** choose it as Default GameMode.
5. Touch controls call `Move By Stick`, `Look By Drag` and `Request Gait` on the character directly.

## 3. MetaHuman faces, bodies and clothes

The code has no asset names. `data/tables/appearance.json` connects each option to content.

1. Import the MetaHuman body and face (**Window > Fab**, or MetaHuman Creator). Put them on `BP_DabdabaCharacter` as `Mesh` plus a child skeletal mesh for the face.
2. Give the meshes morph targets with the names used in the table (`face_jaw_width`, `body_weight_heavy`, `face_age_lines` and so on), or change the names in the table to yours.
3. The skin material needs a vector parameter `SkinTone`, the hair material a vector parameter `HairColour`, and the skin material a scalar parameter named after each tattoo row id.
4. For each hair, beard and clothing row write the skeletal mesh path in `asset`, for example `/Game/Wardrobe/SK_Kurta.SK_Kurta`. Clothing must use the body's skeleton. Run `node Tools/DataBuild/build.mjs`.
5. **Project Settings > Asset Manager**: add the wardrobe folders to the cooked directories. They are only referenced from JSON, so the cooker cannot find them by itself.

## 4. Arrival points in the city map

Open `Mumbai_WP`. Use **Place Actors > Basic > Player Start** and set **Player Start Tag** in Details:

| Tag | Where | How many |
| --- | --- | --- |
| `Station` | station platform and forecourt | at least 10 |
| `Hospital` | hospital ward, one per bed | at least 10 |
| `Home.<id>` | inside each flat and room, with the id from `data/tables/properties.json` | one each |

Switch off **Is Spatially Loaded** on them, so they exist before any cell loads.

Props and dropped items that only matter up close get the actor tag `DabdabaSmallObject`: they are sent up to 80 m instead of 250 m.

## 5. Local server with Nakama

1. Start Nakama (`docs/manual/WS-B.md` or `WS-C.md`, whichever covers the backend).
2. Set `DABDABA_NAKAMA_URL`, `DABDABA_NAKAMA_HTTP_KEY` (the `http_key` of your local Nakama) and `DABDABA_SERVER_ID` (the same id as in `character_create`) in the terminal that starts the server.
3. Start the dedicated server, then the game, sign in as guest, pass the age and consent steps, create a character and join.
4. Expect: arrival at the station; after walking and leaving, arrival at the last position; an unknown token is refused with a readable sentence.

Without Nakama, play-in-editor still works with a guest profile. A packaged development server needs `-DabdabaAllowGuests`; a Shipping server never accepts guests.

## 6. Lag test (150 ms)

1. Create `/Game/Maps/Test/LagTest`: a floor of 200 x 200 m, some steps and ramps, ten player starts tagged `Station`.
2. Run `Scripts/run_lag_test.bat`.
3. Walk, sprint until exhausted, jump and change direction for a minute. Type `Dabdaba.Net.Corrections` in the client console.
4. Pass: no visible snapping in ordinary movement, and fewer than 20 corrections in a minute.
5. `Dabdaba.Net.LagTest` runs the headless simulation; `Dabdaba.Net.Lag 75 10 1` sets the lag in a running game.

## 7. Console commands (test builds)

`Dabdaba.Net.Status`, `.Lag`, `.LagTest`, `.Corrections`, `.Relevancy`; `Dabdaba.Needs.Set hunger 5`; `Dabdaba.Injury.Hit 4 20 1 1`, `.Crash 60`, `.Hospital`, `.Status`; `Dabdaba.Progression.AddXp 500`; `Dabdaba.Backend.Status`, `.LoginGuest`, `.Rpc`, `.Chat`, `.ServerStatus`, `.ServerRpc`.

## 8. Google Play Games sign-in

Needs the Play Console account. Create the game in **Play Console > Grow > Play Games Services**, add a web client, and put its client id in the project's Google Play online-subsystem settings and its secret in Nakama's environment. Test on a phone with a tester account. Guest sign-in works without this.

## 9. Edgegap (costs money: founder's decision)

Follow `Server/edgegap/README.md`. `deploy.sh` without `--yes` only builds and prints.
