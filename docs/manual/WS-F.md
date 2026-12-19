# Manual steps: jobs, economy client, crime, police and combat

Do them in order. Nothing here costs money. Steps 1 to 3 come first because later steps depend on them.

## 1. Before you compile

The shared-file edits are done. The jobs and law code includes `Vehicles/DabdabaVehiclePawn.h` from the vehicles workstream, so it compiles only once that is merged.

## 2. Compile and run the tests

1. Build the editor target.
2. **Tools > Session Frontend > Automation**: tick `Dabdaba.Law`, `Dabdaba.Combat`, `Dabdaba.Jobs`, `Dabdaba.Heist`, then **Start Tests**.

## 3. Input and interaction

1. Add input actions `IA_Fire`, `IA_Aim`, `IA_Reload`, `IA_Interact`, `IA_HandsUp` in `/Game/Input` and map them in `IMC_OnFoot`.
2. In the player Blueprint: `IA_Fire` held calls `Pull Trigger` on **Dabdaba Combat Component**; `IA_Aim` calls `Server Set Aiming`; `IA_Reload` calls `Server Reload`; `IA_HandsUp` calls `Server Set Hands Up` on **Dabdaba Arrest Component**.
3. `IA_Interact`: the HUD traces the **Interaction** channel and calls `GetInteractionLabel` and `Interact` of `IDabdabaInteractable` (C++).
4. Aim assist, auto-fire and cover snap are on the combat component (`Compute Aim Assist`, `Should Auto Fire`, `Find Cover Snap Point`); player settings are in `UDabdabaCombatPreferences`.

## 4. Surfaces that bullets can go through

Bullet penetration reads the material. Use one of these, with an id from `materials_penetration_mm_steel_equivalent` in `data/tables/weapons.json`:

- Actor or component tag `Penetration.<id>`.
- Physical material named `PM_<id>`.

Surfaces without either stop every bullet.

## 5. Places in the city map

| Actor | Where | Settings |
|---|---|---|
| `DabdabaSafeZoneVolume` | Spawn station, hospital, job centre, player homes and **every place of worship of every faith** | `Kind`, `Display Name`, box size. Player homes take their radius from economy.json. |
| `DabdabaShopActor` (Blueprint child per shop look) | One counter per Shops row | `Shop Id` |
| `DabdabaCctvCamera` | Over shop counters, junctions, the jeweller | `Range M`, `Half Fov Deg`, `Shop Id` |
| `DabdabaJailPoint` | Police headquarters | At least one each of `Lockup`, `JailYard`, `Release` |
| `DabdabaJobPoint` | Kerbs on drivable roads | `Kind`, `Display Name`. At least 20 `Fare`, 10 `DeliveryPickup`, 20 `DeliveryDrop`, 5 `CourierPickup`, 10 `CourierDrop`, 3 `RepairBay`, with gaps of 250 to 2,500 m |
| `DabdabaPatrolRoute` | Busy streets | Drag the point handles into a loop |
| `DabdabaHeistStageTrigger` | Five per heist | `Heist Id` = `heist_jeweller`, `Stage` = `scout` (across the road), `gear` (safe house), `entry` (back door), `vault`, `getaway` (at least 1 km away) |

A heist stage without its trigger ends the heist and writes an error to the log.

**Navigation**: add a `NavMeshBoundsVolume` per streaming cell, set **Project Settings > Navigation Mesh > Runtime Generation** to `Dynamic Modifiers Only`, and add a `Navigation Invoker` component to `BP_NpcConstable` and `BP_PoliceJeep`. Police only spawn on navigable ground.

## 6. Police Blueprints

1. `BP_PoliceAI`: child of `DabdabaPoliceAIController`.
2. `BP_NpcConstable`: child of `BP_DabdabaCharacter`. **AI Controller Class** = `BP_PoliceAI`, **Auto Possess AI** = `Disabled`. Use a generic khaki uniform without real insignia or the State Emblem.
3. `BP_NpcSpecialUnit`: child of `BP_NpcConstable` with a vest.
4. `BP_PoliceJeep`: child of the vehicle pawn, **Auto Possess AI** = `Disabled`.
5. `BP_Roadblock`: child of `DabdabaRoadblock`. Set the `Barrier` mesh. The actor's X axis points along the road, so barriers stand along Y.
6. `BP_Casing`: child of `DabdabaEvidenceActor`. `BP_VendorCart`: child of `DabdabaVendorCart` with a mesh.
7. **Project Settings > Game > Dabdaba Law**: set the classes above.

Without `Npc Police Class` the game runs with player police only and logs one warning.

## 7. State Tree for NPC police

1. **Add > Artificial Intelligence > State Tree**, schema **StateTree AI Component**, name `/Game/AI/ST_Police`.
2. Schema settings: **AI Controller Class** = `DabdabaPoliceAIController`, **Context Actor Class** = `Pawn`. It must be Pawn, because the controller drives a jeep first and an officer afterwards.
3. Evaluators: add **Police Knowledge**.
4. Build exactly this tree. States are tried from top to bottom.

```
Root
├─ Chase                  enter: Police Question (HasSuspect)
│  ├─ Drive               enter: Police Question (IsDriving)
│  │     task: Police Pursue In Vehicle
│  │     On State Completed -> Root
│  ├─ Engage              enter: Police Question (MayUseForce)
│  │                         AND Police Suspect Level And Range (MinFirLevel 2, MaxDistanceM 60)
│  │     task: Police Engage
│  │     On State Completed -> Chase
│  ├─ Arrest              enter: Police Suspect Level And Range (MinFirLevel 1, MaxDistanceM 2)
│  │     task: Police Arrest
│  │     On State Succeeded -> Root
│  │     On Tick, if Police Suspect Level And Range (1, 3 m) is false (Invert) -> Chase
│  ├─ PursueOnFoot        enter: Police Question (SeesSuspect)
│  │     task: Police Pursue On Foot
│  │     On State Completed -> Chase
│  │     On Tick, if Police Question (MayUseForce) -> Engage
│  │     On Tick, if Police Question (SeesSuspect, Invert) -> Respond
│  └─ Respond             no condition
│        task: Police Respond
│        On State Completed -> Search
│        On Tick, if Police Question (SeesSuspect) -> Chase
├─ Search                 enter: Police Question (HasSuspect)
│     task: Delay Task (4 s)
│     On State Completed -> Root
│     On Tick, if Police Question (SeesSuspect) -> Chase
└─ Patrol                 no condition
      task: Police Patrol
      On Tick, if Police Question (HasSuspect) -> Chase
```

The level condition has no invert switch; use the engine's **Operand** "NOT" on it in the transition.

5. In `BP_PoliceAI`, component **StateTree**: set **State Tree** to `ST_Police`. Leave **Start Logic Automatically** off; the controller starts it on possession.
6. Test with two players on a local server: `Dabdaba.Law.SetFir 3` on the suspect, then `Dabdaba.Police.Dispatch`.

## 8. Jobs

Content goes in `Content/Blueprints/Jobs/<Job>/`, one folder each for `AutoDriver`, `Delivery`, `Vendor`, `Mechanic`, `Police`, `Courier`. Each holds the job's widget, sounds and props only. The logic is C++.

All screens read `Get Task State` and `On Task State Changed` on **Dabdaba Job Component** and send `Server Job Action`:

| Job | Actions |
|---|---|
| Auto driver | `RequestTask`, `AcceptMeter`, `AcceptBargain` (Value = percent over the meter), `AbandonTask`. A player passenger calls `Server Request Ride`. |
| Delivery, courier | `RequestTask`, `AbandonTask` |
| Vendor | `PlaceCart`, `SetPrice` (Arg = item, Value = percent), `ServeCustomer`. Customers call `Server Buy From Cart`. |
| Mechanic | `StartRepair` (Target = vehicle or repair bay, Arg = repair kind), `MinigameTap` (Value = server clock time of the tap). Customers call `Server Approve Repair`. |
| Police | Start and end the shift only |

Tourist guides: the job board calls `Can Work As Guide` on the job subsystem with the site's place id.

Bind the shop screen to `On Shop Open Requested` on **Dabdaba Economy Subsystem**, and the heist board to `Get Heist View` on **Dabdaba Crime Component**.

## 9. Test on a device

- Two-client test at 150 ms lag: `NetEmulation.PktLag 150`, shoot a running player, check that hits register and a shot at someone behind a wall does not.
- `Dabdaba.Combat.Ttk`: note the printed times to down per weapon and distance, and compare them with how fights feel on a phone.
- One full arrest, jail, bail and rejoin with the local Nakama stack.

## Debug commands

`Dabdaba.Combat.Give`, `Dabdaba.Combat.Ttk`, `Dabdaba.Economy.Buy`, `Dabdaba.Economy.Wallet`, `Dabdaba.Evidence.Dump`, `Dabdaba.Heist.Status`, `Dabdaba.Jobs.Start`, `Dabdaba.Law.Crime`, `Dabdaba.Law.ReleaseAll`, `Dabdaba.Law.SetFir`, `Dabdaba.Law.Status`, `Dabdaba.Police.Dispatch`. They do not exist in Shipping builds.

## Tunables

Timings, ranges and tolerances that the data tables do not hold. Set a remote-config key of the same name to change one.

| Remote-config key | Default | Note |
|---|---|---|
| `law.police_sight_m` | 60 | how far an officer notices a wanted player in the open |
| `law.player_police_per_npc_unit` | 2 | two on-duty players replace one NPC unit |
| `law.npc_police_max` | 16 | NPC police on one server at once (mobile CPU budget) |
| `law.npc_arrest_yield_m` | 40 | an NPC hands an arrest to a player officer this close |
| `law.rp_context_window_s` | 120 | how long an attack, aim or talk counts as roleplay context |
| `law.cuff_seconds` | 2.5 | cuffing channel |
| `law.cuff_range_cm` | 200 |  |
| `law.frisk_range_cm` | 200 |  |
| `law.escort_offset_cm` | 90 |  |
| `law.lockup_radius_m` | 8 | booking needs the suspect at the lock-up |
| `law.roadblock_lead_s` | 8 |  |
| `law.roadblock_min_ahead_m` | 120 |  |
| `law.roadblock_lifetime_s` | 180 |  |
| `law.warrant_valid_game_days` | 1 |  |
| `law.dispatch_interval_s` | 2 |  |
| `law.special_unit_officers` | 2 | NPC officers a rank 6+ player brings with one call |
| `law.special_unit_cooldown_s` | 120 |  |
| `law.npc_spawn_distance_m` | 90 | far enough to arrive instead of popping into view |
| `law.npc_despawn_s` | 45 | idle response units leave after this |
| `law.npc_transport_s` | 8 | a cuffed suspect waits this long for the NPC police van |
| `law.npc_reuse_m` | 150 | an idle unit this close answers before a new one is sent |
| `law.patrol_active_m` | 200 | patrol officers exist while a player is this close |
| `law.npc_inaccuracy_deg` | 3.5 |  |
| `law.npc_engage_range_m` | 30 |  |
| `law.vehicle_dismount_m` | 15 |  |
| `law.ad_reward_poll_s` | 15 | how often a jail sentence checks for an earned ad minute |
| `robbery.till_seconds` | 20 | holding a shop at gunpoint until the till is emptied |
| `robbery.max_distance_cm` | 600 | robber must stay in the shop |
| `robbery.shop_cooldown_s` | 14400 | one game day, the same as Nakama's own per-shop cooldown |
| `heist.scout_seconds` | 60 |  |
| `heist.entry_seconds` | 45 |  |
| `heist.vault_seconds` | 90 |  |
| `heist.getaway_timeout_s` | 900 |  |
| `combat.aim_tolerance_deg` | 3 | latency slack on top of spread and recoil |
| `combat.muzzle_tolerance_cm` | 150 | client muzzle may be this far from the server's view |
| `combat.limb_fracture_damage_ref` | 50 |  |
| `combat.melee_tolerance_cm` | 40 |  |
| `combat.fire_burst_capacity` | 2 |  |
| `combat.projectile_step_s` | 0.0333 | one server tick per ballistic segment |
| `combat.suspicious_shots_flag` | 20 | rejected shots per session before a moderation flag |
| `combat.max_exit_search_cm` | 120 | thickest obstacle we look through for an exit point |
| `combat.aim_assist_cone_deg` | 8 |  |
| `combat.aim_assist_max_m` | 60 |  |
| `combat.aim_assist_pull_deg_s` | 30 |  |
| `combat.cover_snap_cm` | 150 |  |
| `combat.holster_seconds` | 0.4 |  |
| `jobs.crash_speed_drop_kmh` | 15 | sudden loss of speed in one sample counts as a crash |
| `jobs.sample_interval_s` | 0.5 |  |
| `jobs.pickup_min_m` | 250 | nearest and farthest trips the dispatcher offers |
| `jobs.pickup_max_m` | 2500 |  |
| `jobs.stopped_speed_kmh` | 5 |  |
| `jobs.fast_trip_kmh` | 25 | straight-line average that earns the "fast" tip |
| `jobs.salary_reminder_s` | 900 |  |
| `jobs.arrive_radius_m` | 20 |  |
| `jobs.guide_stop_radius_m` | 4 | how close to a stop the guide must stand |
| `jobs.guide_group_radius_m` | 10 | how close to the guide a visitor must be to count |
| `jobs.guide_attendance_min` | 0.6 | share of the talking time a visitor must hear |
| `jobs.vendor_npc_customers_per_minute` | 4 |  |
| `jobs.vendor_cart_spacing_m` | 15 |  |
| `jobs.vendor_queue_max` | 5 |  |
| `jobs.vendor_customer_range_cm` | 400 |  |
| `jobs.mechanic_steps` | 5 |  |
| `jobs.mechanic_step_interval_s` | 1.2 |  |
| `jobs.mechanic_window_s` | 0.35 |  |
| `jobs.mechanic_range_cm` | 400 |  |
| `jobs.courier_search_range_cm` | 250 |  |
| `jobs.fare_offer_timeout_s` | 30 |  |
