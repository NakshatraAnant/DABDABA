# Manual steps: vehicles, traffic, traffic law, time and weather

These need the Unreal Editor, art or a device. The code is written but has never been compiled, because Unreal is not installed on the build machine. Do step 1 first.

## 1. Build and test

1. Hook up the data tables (the lead does this), then run `node Tools/DataBuild/build.mjs`. `TrafficSettings.json`, `VehiclePhysics.json` and `RtoQuestions.json` must appear in `Game/Content/Data/Generated`.
2. Build the editor target and fix any compile errors.
3. Run the tests:

```
UnrealEditor-Cmd.exe <repo>\Game\Dabdaba.uproject -unattended -nullrhi -ExecCmds="Automation RunTests Dabdaba.World+Dabdaba.Vehicles+Dabdaba.TrafficLaw; Quit"
```

## 2. Roads

Road-graph tiles come from the map pipeline and land in `Game/Content/Data/Roads/<Map>/tile_<x>_<y>.json` (schema `dabdaba.roadgraph/1`). `<Map>` must equal the level's name. `DefaultGame.ini` already packages that folder.

Check in play: `Dabdaba.Traffic.Roads` draws the lanes and `Dabdaba.Zones.Where` names the zone.

## 3. Traffic and crowd art

Create a data asset of class `DabdabaTrafficVisualSet` at `/Game/World/Traffic/DA_TrafficVisuals`.

| Field | What to put there |
| --- | --- |
| Vehicle Meshes | One light static mesh per vehicle id in `vehicles.json` |
| Promoted Vehicle Classes | The vehicle Blueprints from step 4 |
| Pedestrian Meshes, Pedestrian Anim Class | Crowd characters |
| Pedestrian State Tree | Optional, see below |

Until it exists, traffic shows plain boxes. Designs must be fictional: no real brands, logos or police insignia.

**State Tree.** Use the schema *State Tree AI Component* or *State Tree Component*, with states in this order: Flee (condition *Has Threat*), Seek Shelter (*Needs Rain Shelter*), Walk To Routine Goal, Idle. Without a tree the built-in routine runs.

## 4. Vehicle Blueprints

Make one Blueprint per vehicle, parent `DabdabaVehiclePawn`, and set **Vehicle Row Id** to its id. Mass, engine, gears and wheels come from the data; do not set them by hand.

| Skeleton item | Name |
| --- | --- |
| Wheels, two-wheeler | `Wheel_F`, `Wheel_R` |
| Wheels, auto | `Wheel_F`, `Wheel_RL`, `Wheel_RR` |
| Wheels, car | `Wheel_FL`, `Wheel_FR`, `Wheel_RL`, `Wheel_RR` |
| Seat sockets | `Seat_0` (driver), `Seat_1`, ... |
| Dent morph targets | `Dent_Front`, `Dent_Rear`, `Dent_Left`, `Dent_Right`, `Dent_Windscreen`, `Dent_Roof` |
| Parts that fall off | Bones `Part_<same names>` |

Assign the input mapping context and the eight input actions (throttle, brake, steer, handbrake, horn, shift up, shift down, exit). Steer is a 1D axis. Bind a horn sound to `OnHorn`.

## 5. Time and weather

1. Place one time-of-day actor in the level. Assign the sun, moon, sky light and height fog, all set to **Movable**. Set **North Yaw Degrees** if north is not -Y.
2. Create the material parameter collection `/Game/World/Weather/MPC_Weather` with scalars `Rain`, `Wetness`, `Puddles`, `FloodLevelM`, `Haze` and `TemperatureC`. Use them in the road, roof and rain materials.
3. Check with `Dabdaba.Weather.Show`, `Dabdaba.Weather.Rain` and `Dabdaba.TimeOfDay.Sun`.

## 6. Place in the map

- **Signals:** `DabdabaTrafficSignalActor` on each signal pole. Leave Signal Id empty to take the nearest signal, and set Group to the approach it faces. The material needs scalars `Red`, `Amber`, `Green` and `Walk`.
- **Cameras:** `DabdabaTrafficCamera` at major junctions, +X pointing at the stop line. Bind the light and sound to `OnFlash`.
- **Traffic police:** `DabdabaTrafficLawOfficer` at busy junctions, with a mesh in a fictional uniform and an animation Blueprint that reads `GetPose`.
- **No parking:** `DabdabaTrafficLawNoParkingZone` wherever the map data has none.
- **Fuel and garages:** `DabdabaFuelPump` and `DabdabaVehicleServicePoint`. Drag each garage's Exit marker to a clear 6 m spot facing the road, and turn off Stores Vehicles on roadside puncture shops. CNG pumps need their fuel list changed to `fuel_cng_kg`.

## 7. RTO

1. Place a `DabdabaRtoDesk` inside the RTO office.
2. Place four `DabdabaRtoCourse` actors, with Course Id `course_mcwog`, `course_mcwg`, `course_auto` and `course_lmv`.
3. Add gates in driving order, +X forwards. Include one hill start for the car, one signalled turn for each course, and no-foot-down gates for two-wheelers.
4. Give every cone actor the tag `RtoCone` and make it simulate physics with hit events on.
5. Have someone who knows the state's rules check the 34 questions and their Hindi text (`Dabdaba.Vehicles.RtoPaper 1` prints a paper with answers).

## 8. Screens

The UI team connects these, all on the player controller:

- `DabdabaRtoTestComponent`: quiz and driving-test events.
- `DabdabaVehicleInteractionComponent`: `ServerTakeOutVehicle` and `ServerStoreVehicle` at a garage, messages, papers, police fines, `ServerSetPhoneInUse` when the phone opens or closes, and `ServerCollectFuelReward` after a verified `fuel_topup` ad.

## 9. Try it with two players and on a phone

1. `Dabdaba.Vehicles.Spawn bike_commuter_100`, then ride, fall, pick it up and refuel.
2. Jump a red light in front of a camera. One challan should reach the phone, and the FIR level must not change. Do it again next to a traffic officer: the level becomes 1.
3. Let a police player check papers and fine an offence they saw. The officer gets one bonus.
4. Compare signal lights on two phones at one junction. They must match.
5. Measure 30 fps on a Standard-tier phone in evening rush with rain. If it is slower, lower `cars_per_tile` and `pedestrians_per_tile` in `traffic.json`.
6. Tune handling: the values in `vehicle_physics` are starting points and have never been driven.
