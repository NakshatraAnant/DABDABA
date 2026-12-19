# Manual steps: history missions

These need the Unreal Editor, real map data, artists or reviewers. Do them in order.

## 1. Build and run the tests

1. Build the `DabdabaEditor` target.
2. **Tools > Session Frontend > Automation**, filter `Dabdaba.History`, run all. Or:

```
UnrealEditor-Cmd.exe <repo>\Game\Dabdaba.uproject -ExecCmds="Automation RunTests Dabdaba.History; Quit" -unattended -nullrhi
```

## 2. Build the 1942 Bombay map

1. Export the tiles. This downloads public OpenStreetMap and elevation data; there is no cost or account.

```
cd Tools/MapPipeline
python -m mappipeline all --region quit_india_1942
```

2. Run these in the full editor, one at a time and in this order:

```
UnrealEditor.exe <repo>\Game\Dabdaba.uproject -ExecutePythonScript="<repo>\Game\Content\Python\dabdaba_create_maps.py --region quit_india_1942"
UnrealEditor.exe <repo>\Game\Dabdaba.uproject -ExecutePythonScript="<repo>\Game\Content\Python\dabdaba_map_import.py --region quit_india_1942"
UnrealEditor.exe <repo>\Game\Dabdaba.uproject -ExecutePythonScript="<repo>\Game\Content\Python\history_mission_quit_india.py"
```

Do not run `dabdaba_history_place.py` on this map: it places present-day heritage boards.

The last script can be run again at any time. It replaces only what it placed.

## 3. Finish the level by hand

- [ ] Open `QuitIndia1942`. Delete or lower buildings that did not exist in 1942. The map data has no reliable building years, so this needs a person with period photographs.
- [ ] Remove modern road markings and signs. Add tram lines near the maidan.
- [ ] Tag every place of worship `Dabdaba.History.PlaceOfWorship`.
- [ ] Add a **Nav Mesh Bounds Volume** over all streets and press **Build > Build Paths**. The vans and the courier need it.
- [ ] Walk the route from `pt_start` to each point. Move points that ended up inside a building. Each item must be reachable from 2.5 m away.
- [ ] Open `QuitIndia1942_Today` and compare the memorial with the real one at August Kranti Maidan.
- [ ] Set the weather to monsoon night for August and clear evening for November.

## 4. Make the missing art and characters

The script lists what it could not find. It needs these Blueprints in `/Game/Characters/History/QuitIndia/`:

- `BP_Madhav` (a fictional student) and `BP_Civilian1942`, both made from a Character.
- `BP_Courier`: also set **AI Controller Class** to `AIController` and **Auto Possess AI** to **Placed in World or Spawned**. Without it the optional escort fails at once.

Also needed: the radio set, its four parts, the trunk, a 1942 detection van, constables in plain khaki with no real insignia, the 14 `cos_period_...` outfits, and the memorial mesh. Replace the plain boxes in `QuitIndia/Blockout`.

## 5. Record the dialogue

The 41 lines are in `docs/history/quit_india_secret_radio.md`, in English and Hindi. Have a Hindi editor read them first. Use no imitation of a real person's voice without permission from the family or estate.

## 6. Reviews before release

- [ ] Two independent historians approve the script. They must settle the raid address, the names of the raiding officers, the date of the first broadcast, and the places used for the two stations (marked `approximate` in `quit_india_level.json`).
- [ ] Legal review under BNS sections 196 and 299, and community readers.
- [ ] Medium-sensitivity flagships need the same reviews before any of them changes from `outline` to `full`.

## 7. Try a session

Alone in the editor: open `QuitIndia1942` and press **Play**. No ticket is needed and nothing is earned. In a standalone game the mission id comes from the command line, so add `-HistoryMission=quit_india_radio_1942` to the editor's start command.

With a local backend:

1. Set `DABDABA_HISTORY_LOCAL_SERVER=127.0.0.1:7778` for Nakama.
2. Start a server: `DabdabaServer.exe -HistoryMission=quit_india_radio_1942 -port=7778 -log`.
3. In the city, stand at the Quit India heritage board and start the flashback from the phone, or run `Dabdaba.History.Start quit_india_radio_1942`.

- [ ] A second player with a ticket can join; a fifth player and an invalid ticket are refused.
- [ ] Pick up the parts, pass a check while walking and while running, and get searched once.
- [ ] Keep the dial on 42.34 m. Stay on air too long during the evening schedule and confirm that the vans find the station.
- [ ] No weapon can be drawn, and nobody can be hurt.
- [ ] The ending shows the maidan today. Finish the quiz; the badge and guide licence appear in the phone.
- [ ] You return to the spot you left. The empty server closes after two minutes.

Debug commands: `Dabdaba.History.List`, `.Validate`, `.Start`, `.Progress`, and on the server `.CompleteObjective [id]` and `.Fail <trigger>`.
