# M14: photo-match test

Nothing here has run in Unreal yet. Do this after [M13](M13_look.md), once an area has its art.

## 1. Add the photos

Put 12 real photos in `References/photomatch/`. The [README there](../../References/photomatch/README.md) has the file names and rules. Git ignores the photos, so back them up yourself.

## 2. Place the cameras

1. Open `Mumbai_WP` and run **Tools > Dabdaba > Build look materials and lights**. It places one camera for each shot of the open map, in the middle of its zone.
2. In the Outliner, open the folder **Look/Photo match**. Select a camera and press Ctrl+Shift+P to look through it.
3. Move it until the view matches your photo: same eye height, same horizon, same distance. Running the menu again never moves a camera.
4. Do the same in `Frontend` (the face) and `Kalinga` (both Kalinga shots). For the face, put a finished MetaHuman in front of the camera.
5. Save the maps.

Each camera has the tag `LookShot.<shot name>`. The tool finds it by that tag.

## 3. Take the pictures

Close the editor, then run:

```
"C:\Program Files\Epic Games\UE_5.7\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "%CD%\Game\Dabdaba.uproject" -run=DabdabaLookCapture -unattended
```

It starts the game once for each tier and saves to `Game/Saved/LookCapture/<tier>/`. The log names any picture that is missing.

| Add this | To get |
| --- | --- |
| `-Tiers=High,Ultra` | Only these tiers |
| `-Shots=docks_dawn,station_rush` | Only these shots |
| `-AllPresets` | Every shot in all seven kinds of light as well, 96 pictures a tier |

The PC uses the phone renderer, but a phone can still look different. For the final test, take the pictures on a High and an Ultra phone:

1. Install a Development build.
2. Put `-LookCapture` in the app's `UECommandLine.txt`, and start the app. It closes when it is done.
3. Copy `Saved/LookCapture` from the phone to `Game/Saved/LookCapture`.

## 4. Run the blind test

1. Run `Scripts/dev_up` and open http://localhost:4000/look/. Compare each pair yourself first.
2. Find five people who live in Mumbai. Do not show them the Look page.
3. For each person, choose the tier and **Person 1** to **Person 5**, then press **Start the test** and hand over the mouse.
4. They see each pair for 5 seconds and say which one is the game, or that they can't tell.

A shot passes when at most two of the five pick out the game. A new game picture or photo needs a new test. The answers are in `data/look_scores.json`, with no names. Commit that file.

Do this for High and for Ultra. Standard is checked by eye, for readability only.

## 5. Close the gate

`node Tools/DataBuild/build.mjs --release` lists the shots that still fail. When there are none, tick **Photo match** in [RELEASE_CHECKLIST.md](../../RELEASE_CHECKLIST.md). The data build refuses the tick before that, and a Shipping build refuses to start.
