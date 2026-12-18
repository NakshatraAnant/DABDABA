# Engineering contracts

This file fixes the interfaces between the parts of the codebase so they can be built in parallel and still fit. The design documents in `docs/0*.md` decide *what* the game does; this file decides *how the pieces talk*. Change it only with a matching entry in `DECISIONS.md`.

## 1. Repository layout and ownership

```
Game/                         Unreal project (Bharat.uproject)
  Source/Bharat/              runtime game module (folders below, one per system)
    Core/  Net/  Backend/  Character/  Vehicles/  Combat/  Law/  World/
    Jobs/  Economy/  Social/  Phone/  UI/  Platform/  LiveOps/  History/
  Source/BharatRules/         engine-free C++17 rules (pure functions, no UObject), unit-tested natively
  Source/BharatEditor/        editor-only module: data import, map import commandlets
  Source/*.Target.cs          Game, Client, Server, Editor targets
  Plugins/BharatPlatform/     Android UPL bridge: Firebase, Play Integrity, Age Signals, rewarded ads
  Config/                     ini files, device profiles for Standard/High/Ultra
  Content/Data/Generated/     UE-format JSON built from data/tables (do not edit by hand)
  Content/Python/             editor Python scripts (map import, history placement, asset setup)
Server/nakama/                TypeScript runtime module, SQL migrations, tests, docker-compose
Server/edgegap/               Dockerfile and deploy scripts for the Linux dedicated server
Tools/MapPipeline/            Python OSM + DEM pipeline and history importer
Tools/DataBuild/              Node script: validates data/tables, emits UE and Nakama data
Tools/Perf/                   performance budget checks and the server cost estimator
data/tables/                  content source of truth (prices, fines, jobs, vehicles, ...)
data/india_history_places.json  history dataset (H001-H128), read-only input
```

Every C++ file lives in the folder of the system it belongs to. Tests live next to the code in a `Tests/` sub-folder and compile only with `WITH_DEV_AUTOMATION_TESTS`. Automation test names start with `Bharat.<System>.`.

## 2. Content is data

`economy.json` becomes one row named `default` in `EconomyRules.json`. Anything sold or rewarded as clothing needs a `clothing` row in `appearance.json`; the data build fails without it.

`data/tables/*.json` is the only place a price, fine, pay band, vehicle stat, weapon stat or FIR rule is written. `Tools/DataBuild` (run by `Scripts/build_data.*` and CI):

1. Validates every table (required fields, types, ranges, unique ids) and cross-references ids (a shop item must exist, a job vehicle must exist, a fine's vehicle class must exist, ...). The checks live in `Tools/DataBuild/validate.mjs`.
2. Writes `Game/Content/Data/Generated/<Table>.json` in Unreal DataTable JSON format (array of rows with a `Name` key). `UBharatContentSubsystem` turns these into `UDataTable`s at start-up with the registered row struct, then applies remote-config overrides. The editor script `Content/Python/bharat_import_data.py` also bakes them into `.uasset` DataTables for designers.
3. Writes `Server/nakama/src/generated/data.ts` so the backend prices things from the same numbers.

`Tools/MapPipeline` export writes `roads/tile_<x>_<y>.json` (schema `bharat.roadgraph/1`, metres, X east, Y south); the map import copies it to `Content/Data/Roads/<Map>/`. Zone speed limits in `zones.json` must equal `speed_limits_kmh` in `fines.json`.

Row structs are declared by the system that owns the table (for example `FBharatVehicleRow` in `Vehicles/BharatVehicleTypes.h`) and registered with `UBharatContentSubsystem::RegisterTable(TableId, RowStruct, FileName)` in the module start-up list in `Core/BharatContentRegistry.cpp`.

| Table id | Source file → array | Key | Owner (C++ row struct) |
| --- | --- | --- | --- |
| Prices | prices.json → items | id | Economy/BharatEconomyTypes.h `FBharatPriceRow` |
| Shops | shops.json → shops | id | Economy `FBharatShopRow` |
| Heists | shops.json → heists | id | Law `FBharatHeistRow` |
| Fines | fines.json → offences | id | Law `FBharatOffenceRow` |
| Vehicles | vehicles.json → vehicles | id | Vehicles `FBharatVehicleRow` |
| Jobs | jobs.json → jobs | id | Jobs `FBharatJobRow` |
| Firearms | weapons.json → firearms | id | Combat `FBharatFirearmRow` |
| Melee | weapons.json → melee | id | Combat `FBharatMeleeRow` |
| FirLevels | wanted.json → levels | level | Law `FBharatFirLevelRow` |
| Crimes | wanted.json → crimes | id | Law `FBharatCrimeRow` |
| Flats / Rooms | properties.json → flats / rooms | id | Economy `FBharatPropertyRow` |
| Cosmetics | store.json → cosmetics | id | LiveOps `FBharatCosmeticRow` |
| GoldPacks | store.json → gold_packs | sku | LiveOps `FBharatStoreProductRow` |
| Needs | needs.json → needs | id | Character `FBharatNeedRow` |
| Injuries | injuries.json → injuries | id | Character `FBharatInjuryRow` |
| Emotes | emotes.json → emotes | id | Social `FBharatEmoteRow` |
| Events | events.json → events | id | LiveOps `FBharatLiveEventRow` |
| DeviceTiers | device_tiers.json → tiers | id | Platform `FBharatDeviceTierRow` |
| HistoryMissions | history_missions.json → missions | id | History `FBharatHistoryMissionRow` |
| HistoryPlaces | ../india_history_places.json (root array) | id | History `FBharatHistoryPlaceRow` |
| Zones | zones.json → zones | id | World `FBharatZoneRow` |

Generated row format: the row key is `Name` (the source `id`, or `level`/`sku` where noted). Object-valued fields are flattened with `_` (`task.meter.base_fare` → `task_meter_base_fare`) and then written in PascalCase (`TaskMeterBaseFare`). Lists of numbers or strings become `TArray`; lists of objects are written as JSON strings in a `<Field>Json` column. Boolean fields get the Unreal `b` prefix (`serious` → `bSerious`). The source field `name` is written as `DisplayName` (because `Name` is the row key) and `id` is also kept as `Id`. `null` values are omitted so the struct default applies. A UE row struct declares exactly the columns it reads; extra columns are ignored by the importer.

## 3. Authority

| Decision | Who decides | How others learn it |
| --- | --- | --- |
| Movement, vehicle physics, hits, damage, injuries, deaths | Dedicated UE server | Replication |
| FIR level, evidence, arrests, jail timer | Dedicated UE server | Replication; persisted to Nakama via `srv_*` RPCs |
| Money, Gold, items, property, documents, challans, purchases | Nakama (append-only ledger) | RPC result; dedicated server caches read-only |
| Prices, fines, pay | `data/tables` → Nakama computes; nobody sends an amount except as an expected-total check | |
| Accounts, ages, consent, bans, faction membership | Nakama | RPC |
| Ambient traffic and crowds | Each phone, from tile seed + server clock | Not replicated until interacted with |

The client never calls an RPC that moves money on its own say-so except where the player is spending their own money in a shop/store screen; even then Nakama checks the price, stock, gates and balance.

## 4. Nakama RPCs

Transport: Nakama HTTP RPC. **Client RPCs** need a user session (`ctx.userId` set). **Server RPCs** (`srv_` prefix) are called by the dedicated server with the runtime `http_key` (env `BHARAT_NAKAMA_HTTP_KEY`) and reject any call that carries a user session. Every money-moving RPC takes an `idempotency_key` (UUID); a repeat returns the first result without a second ledger row.

All payloads are JSON objects; all money is integer rupees, all Gold integer. Errors use Nakama error codes with a stable `reason` string from `Server/nakama/src/errors.ts`.

### Client RPCs

| RPC | Request | Response |
| --- | --- | --- |
| `account_bootstrap` | `{birth_year, consent_version, consents:{analytics,crash_reports,personalised_ads}}` | `{profile}` |
| `account_get_profile` | `{}` | `{profile:{user_id, birth_year, is_adult, voice_eligible, new_player_until, consents, playtime_today_s, daily_limit_s}}` |
| `account_set_limits` | `{daily_limit_minutes, parental_pin?}` | `{profile}` |
| `account_export_data` | `{}` | `{export:{...all personal data...}}` |
| `account_delete_request` | `{confirm:true}` | `{scheduled_for}` |
| `character_list` | `{}` | `{characters:[...]}` |
| `character_create` | `{slot, name, server_id, appearance}` | `{character}` |
| `character_delete` | `{character_id, permanent_death:true}` | `{}` |
| `name_check` | `{name}` | `{ok, reason?}` |
| `wallet_get` | `{character_id}` | `{cash, bank, gold}` |
| `bank_deposit` / `bank_withdraw` | `{character_id, amount, idempotency_key}` | `{wallet}` |
| `bank_transfer` | `{character_id, to_character_id, amount, idempotency_key}` | `{wallet, fee}` |
| `shop_buy` | `{character_id, shop_id, item_id, quantity, pay_from:"cash"\|"bank", expected_total, idempotency_key}` | `{wallet, items}` |
| `inventory_list` | `{character_id}` | `{items, vehicles, documents}` |
| `integrity_nonce` / `integrity_submit` | `{}` / `{token}` | Play Integrity after sign-in. The verdict goes to moderators only |
| `property_list` | `{server_id}` | `{flats:[{id, owner?}], rooms:[...]}` |
| `property_buy_flat` | `{character_id, flat_id, idempotency_key}` | `{wallet, property}` |
| `property_rent_room` | `{character_id, room_id, idempotency_key}` | `{wallet, tenancy}` |
| `challan_list` | `{character_id}` | `{challans, licence:{status, serious_count, suspended_until}}` |
| `challan_pay` | `{character_id, challan_ids, idempotency_key}` | `{wallet, challans}` |
| `job_list` | `{character_id}` | `{jobs:[{id, unlocked, reason?}]}` |
| `faction_apply` | `{character_id, faction_id}` | `{application}` |
| `faction_review` | `{character_id, application_id, approve}` | `{member}` (rank ≥ 8 only) |
| `store_catalog` | `{}` | `{packs, cosmetics, pass, vip, starter_pack_offer?}` |
| `store_buy_cosmetic` | `{cosmetic_id, idempotency_key}` | `{gold, owned}` |
| `iap_validate` | `{sku, purchase_token, character_id?}` | `{granted}` |
| `pass_status` / `pass_claim` | `{}` / `{tier, track}` | `{pass}` |
| `vip_claim_daily` | `{}` | `{gold}` |
| `ads_claim_reward` | `{character_id, reward_id, ad_unit, ad_impression_id}` | `{reward}` |
| `report_player` | `{target_user_id, reason, details, clip_id?, chat_excerpt}` | `{report_id}` |
| `block_player` / `unblock_player` | `{target_user_id}` | `{}` |
| `block_list` | `{}` | `{blocked:[user_id]}` |
| `account_age_signal` | `{status, age_lower, age_upper}` | `{profile}`. Can only remove `verified_adult`, never grant it (D-223) |
| `account_delete_cancel` | `{}` | `{profile}` |
| `name_check` | `{name}` | Whether a character name is allowed and free |
| `property_pay_rent` / `property_pay_tax` | `{character_id, idempotency_key}` plus the property | `{wallet, ...}` |
| `faction_applications` / `faction_leave` / `faction_promote` / `faction_bank_deposit` / `faction_bank_withdraw` | see `Server/nakama/src/rpc/factions.ts` | Faction management; rank checks on the server |
| `history_session_status` | `{session_id}` | `{session_id, status, host, port, ticket}`; poll while `starting` |
| `history_progress` | `{}` | `{badges, completed_missions, guide_licences}` |
| `mod_queue` / `mod_action` | moderators only | review queue / `{action}` |

### Server RPCs (dedicated server → Nakama)

| RPC | Request | Purpose |
| --- | --- | --- |
| `srv_session_validate` | `{token, character_id, server_id}` | Check a joining player's session; returns `{user_id, username, character, flags, faction, licences, weapon_licence, home, jail, playtime, wallet}`. `character` also has `state` (the last save, `{}` if never saved) and `wardrobe` (ids the character may wear). Clients never see `state` |
| `srv_character_save` | `{character_id, state}` | Non-economic state: `{version, level, xp, reputation:{civic,street}, skills, needs, injuries:{parts,health,blood,collapsed,memory_loss_until}, position:{x,y,z,yaw}, appearance}`. Replaces the whole state. Money and item keys are dropped |
| `srv_job_task` | `{character_id, job_id, task:{...measured facts...}, idempotency_key}` | Nakama computes and caps pay from jobs.json and credits it |
| `srv_charge` | `{character_id, item_id, quantity, pay_from, reason, idempotency_key}` | Fuel, hospital, ambulance, repair, towing, bail: priced by Nakama |
| `srv_item_consume` | `{character_id, item_id, quantity}` | Eating, bandages, ammo |
| `srv_challan_issue` | `{character_id, offence_id, vehicle_id, issued_by, evidence:{kind, ref}, location}` | Records an e-challan; repeat and serious counts are computed by Nakama |
| `srv_robbery_payout` | `{character_ids, shop_id or heist_id, stage_completed, idempotency_key}` | Till or heist loot from data ranges, cooldowns enforced server-wide |
| `srv_cash_transfer` | `{from_character_id, to_character_id, amount, reason:"robbery", idempotency_key}` | Mugging; rejects targets under new-player protection |
| `srv_arrest_record` | `{character_id, charges, fir_level, arresting_officer, warrant_id?}` | Criminal record, bail amount, jail minutes |
| `srv_bail_pay` | `{character_id, idempotency_key}` | Charges bail item for the record's FIR level |
| `srv_police_bonus` | `{character_id, kind, ref, idempotency_key}` | Police bonuses, capped per shift |
| `srv_vehicle_documents` | `{character_id, vehicle_id}` | Licence/registration/insurance/PUC state for a police stop |
| `srv_history_complete` | `{user_id, mission_id, score, checkpoint_count, session_id}` | Badges, guide knowledge, period cosmetics; never Cash or weapons |
| `srv_playtime_heartbeat` | `{user_id, seconds}` | Daily time limits from the 2026 Rules |
| `srv_report_clip` | `{report_id, clip_uri, chat_log}` | Attaches the 60 s clip to a report |
| `srv_heat_event` | `{character_id, kind}` | Moderation flags (random killing) and street-rep penalties |
| `srv_inventory_list` | `{character_id}` | Item quantities, documents, and `wardrobe` (bought clothes and gear plus cosmetics not revoked) |
| `srv_jail_release` / `srv_licence_grant` / `srv_faction_duty` / `srv_faction_set_rank` | see `src/rpc/law.ts`, `src/rpc/factions.ts` | Jail end, licence after the test (`{character_id, licence_class, kind}`), police duty, rank |
| `srv_licence_collect` | `{character_id, idempotency_key}` | Issues the licence for a test passed earlier, once its fee receipt is held. `nothing_due` when no pass is waiting |
| `srv_vehicle_save` | `{character_id, vehicle_id, condition}` | Keeps fuel and damage of an owned vehicle (4 KB at most). `srv_vehicle_documents` returns it as `condition` |
| `srv_moderation_poll` | `{user_ids}` (1–200) | For each player on this server: `{user_id, muted, shadow_muted, banned, kick, reason}`. Each kick is reported once |
| `srv_ad_rewards_pending` | `{character_id}` | Collects fuel and jail-minute ad rewards to apply in the world |
| `srv_iap_refund` / `srv_pass_xp` | `{purchase_token}` / `{user_id, xp, source, idempotency_key?}` | Revokes a purchase; season pass XP |
| `srv_set_verified_adult` | `{user_id, verified}` | Only after a check the backend can trust |
| `srv_process_deletions` / `srv_mod_grant` | see `src/rpc/account.ts`, `src/rpc/social.ts` | Hourly deletions and data retention; moderator roles |

Details: `srv_heat_event` kinds are `crime` (with `crime_id`), `random_killing` and `hit_validation`, with optional `ref` and `rp_context`. `arresting_officer` is a police character id or `npc_police`. `srv_history_complete` also takes `quiz_passed` and returns `guides:[{place_id, knowledge, licensed}]`.

## 5. Ledger

* Table `ledger_entries` is append-only (a trigger rejects `UPDATE` and `DELETE`). Columns: `id bigserial`, `entry_group uuid`, `idempotency_key text`, `owner_kind ('character'|'account'|'faction'|'system')`, `owner_id`, `currency ('cash'|'bank'|'gold')`, `delta bigint`, `balance_after bigint`, `reason text`, `ref jsonb`, `created_at`.
* Cash and bank belong to a **character**; Gold belongs to the **account** (shared by its characters).
* Every money move is one SQL function call (`ledger_post_group`) that locks the owner rows, checks balances never go negative, and writes all rows of the move in one transaction (a transfer writes the debit, the credit and the 5% fee to `system:sink`).
* `wallet_balances` is a cache updated in the same transaction. The audit function `ledger_verify()` recomputes every balance as `SUM(delta)` and must match the cache; it runs in the test suite and nightly.

## 6. Unreal conventions

* Prefix everything `Bharat`: `UBharatNeedsComponent`, `FBharatVehicleRow`, `EBharatBodyPart`.
* Subsystems, not singletons. Game-instance subsystems for client services (backend, content, platform); world subsystems for server systems (law, traffic, evidence).
* Server RPCs validate inputs and never trust a client-sent value for money, damage, arrest or evidence.
* Every system adds a console command under `Bharat.<System>.` in test builds (`#if !UE_BUILD_SHIPPING`).
* Rule logic that can be written without engine types goes into `BharatRules` and is called from the UE component, so the same code is tested natively and in the engine.
* Blueprint wrappers: every component and subsystem exposes `BlueprintCallable`/`BlueprintPure` functions and `BlueprintAssignable` events for designers.
* Logging categories: `LogBharat<System>`.

## 7. Dedicated server ↔ client join

The client opens `<host>:<port>?nk=<session token>?char=<character id>`, plus `?returning=1` after a history mission. `ABharatGameMode::PreLoginAsync` calls `srv_session_validate`; banned or invalid sessions are rejected with a readable reason. The server keeps the validated profile in `ABharatPlayerState`.

## 8. Environment variables

| Name | Used by |
| --- | --- |
| `BHARAT_NAKAMA_URL` | dedicated server, tools |
| `BHARAT_NAKAMA_HTTP_KEY` | dedicated server (server RPCs) |
| `BHARAT_NAKAMA_SERVER_KEY` | client builds (public socket key; not a secret) |
| `BHARAT_SERVER_ID` | dedicated server (e.g. `mumbai-1`) |
| `BHARAT_CLIP_STORAGE_DIR` / `BHARAT_CLIP_STORAGE_URL` | dedicated server report clips |
| `NAKAMA_*`, `POSTGRES_*` | docker compose (see `Server/nakama/.env.example`) |
| `EDGEGAP_API_TOKEN`, `EDGEGAP_APP_NAME`, `EDGEGAP_APP_VERSION`, `EDGEGAP_REGISTRY` | deploy scripts |
| `GOOGLE_PLAY_SERVICE_ACCOUNT_JSON` | Nakama IAP validation |
| `GOOGLE_IAP_CLIENT_EMAIL`, `GOOGLE_IAP_PRIVATE_KEY` | Nakama refunds and Play Integrity |
| `BHARAT_FACTION_RADIO_KEY` | dedicated server (secret, 16+ characters); without it faction radio is off |
| `BHARAT_REMOTE_CONFIG_FILE` | dedicated server; JSON file with the same keys as Firebase Remote Config |

## 9. Shared classes and cross-system APIs

These names and signatures are fixed so workstreams can call each other before the other side exists. The owner implements exactly this surface (more is fine); callers use only this surface.

### Net and Character (WS-D)

| Class (header) | Must provide |
| --- | --- |
| `ABharatGameMode : AGameModeBase` (`Net/BharatGameMode.h`) | `PreLoginAsync` validation through `srv_session_validate`; spawn at the station for new characters, hospital after collapse, home if owned. `RespawnAtHospital(AController*)`. Event `OnPlayerReady(ABharatCharacter*, Payload)` passes the validate reply, including `jail`. |
| `ABharatGameState : AGameStateBase` (`Net/BharatGameState.h`) | Replicated `int64 ServerUnixSeconds` (1 Hz) that sets `UBharatTimeSubsystem::SetServerClockOffsetSeconds` on clients. |
| `ABharatPlayerState : APlayerState` (`Net/BharatPlayerState.h`) | `const FBharatPlayerProfile& GetProfile() const` (owner-only replication), `const FString& GetCharacterId() const`, `bool IsNewPlayerProtected() const`, `FText GetPublicName() const`, `EBharatFaction GetPublicFaction() const` (replicated to all). Server-only `void SetProfile(const FBharatPlayerProfile&)`. `UBharatProgressionComponent* GetProgression() const`. |
| `ABharatPlayerController : APlayerController` (`Net/BharatPlayerController.h`) | Modular receiver (`AddGameFrameworkComponentReceiver`). `ABharatCharacter* GetBharatCharacter() const` (also while driving). |
| `ABharatCharacter : ACharacter, IAbilitySystemInterface` (`Character/BharatCharacter.h`) | Modular receiver. `UBharatAbilitySystemComponent* GetBharatAbilitySystem() const`, `UBharatInjuryComponent* GetInjuries() const`, `UBharatNeedsComponent* GetNeeds() const`, `ABharatPlayerState* GetBharatPlayerState() const`, `bool IsDowned() const`, `AActor* GetCurrentVehicle() const`, server `void SetCurrentVehicle(AActor*)`, `bool IsWearingHelmet() const`, `bool IsWearingSeatbelt() const`, server `void ApplyBodyDamage(const FBharatDamageEvent&)`, event `OnDowned`, `OnRevived`, `OnVehicleChanged`. `UBharatAppearanceComponent* GetAppearance() const`, `AController* GetOwningController() const` (also while driving). |
| `UBharatBackendSubsystem` (`Backend/BharatBackendSubsystem.h`, game instance, clients) | `void CallRpc(const FString& RpcId, const TSharedRef<FJsonObject>& Payload, FBharatRpcComplete OnComplete)`; session state; `OnSessionChanged`. |
| `UBharatServerBackendSubsystem` (`Backend/BharatServerBackendSubsystem.h`, game instance, dedicated server) | `void CallServerRpc(const FString& RpcId, const TSharedRef<FJsonObject>& Payload, FBharatRpcComplete OnComplete)`; retries with the same idempotency key. |
| `FBharatRpcResult`, `FBharatRpcComplete` (`Backend/BharatBackendTypes.h`) | `struct FBharatRpcResult { bool bOk; int32 HttpStatus; FString Reason; TSharedPtr<FJsonObject> Payload; }`, `DECLARE_DELEGATE_OneParam(FBharatRpcComplete, const FBharatRpcResult&)`, `FString BharatNewIdempotencyKey()`. |
| `UBharatServerTravelSubsystem` (`Net/BharatServerTravelSubsystem.h`, game instance, clients) | `void TravelToSession(const FString& Host, int32 Port, const FString& Ticket, const FTransform& ReturnTransform)`, `void ReturnToCity()`; remembers the return spot. |

### Vehicles and World (WS-E)

| Class | Must provide |
| --- | --- |
| `ABharatVehiclePawn : AWheeledVehiclePawn` (`Vehicles/BharatVehiclePawn.h`) | `FName GetVehicleRowId() const`, `const FString& GetOwnedVehicleId() const`, `EBharatVehicleClass GetVehicleClass() const`, `ABharatCharacter* GetDriver() const`, `TArray<ABharatCharacter*> GetPassengers() const`, `float GetSpeedKmh() const`, `int32 GetGear() const`, `float GetFuelLitres() const`, `bool IsBrokenDown() const`, events `OnCrash(const FBharatCrashInfo&)`, `OnDriverChanged`. |
| `UBharatTrafficLawSubsystem` (`Law/BharatTrafficLawSubsystem.h`, world, server) | `void IssueChallan(ABharatCharacter* Offender, FName OffenceId, AActor* IssuedBy, FName EvidenceKind)` (calls `srv_challan_issue`, notifies the phone). |
| `UBharatZoneSubsystem` (`World/BharatZoneSubsystem.h`, world) | `EBharatZone GetZoneAt(const FVector&) const`, `FText GetZoneDisplayName(EBharatZone) const`. |
| `UBharatWeatherSubsystem` (`World/BharatWeatherSubsystem.h`, world) | `bool IsRaining() const`, `float GetRainIntensity() const`, `float GetTemperatureC() const`. |

- `UBharatTrafficLawSubsystem`: `IssueChallan`, `CheckDocuments`, `FineSeenOffence`, `GetSeenOffences`, `ReportPhoneUse`, `OnChallanIssued`.
- `UBharatVehicleInteractionComponent` (player controller): `ServerFineDriver`, `ServerSetPhoneInUse(bool)`, `ServerCollectFuelReward()`, `ServerTakeOutVehicle(Garage, VehicleId)`, `ServerStoreVehicle(Garage, Vehicle)`.
- `UBharatRtoTestComponent` (player controller): quiz and driving-test RPCs and events, `ServerCollectLicence(Desk)`.
- `ABharatVehiclePawn::FindOwned`, `SaveCondition`, `RestoreCondition`: owned vehicles enter the world only through a garage.

### Law, Combat, Jobs, Economy (WS-F)

| Class | Must provide |
| --- | --- |
| `UBharatLawSubsystem` (`Law/BharatLawSubsystem.h`, world, server) | `void ReportCrime(APawn* Offender, FName CrimeId, const FVector& Location, AActor* Victim = nullptr)`, `int32 GetFirLevel(const APawn*) const`, `bool IsInSafeZone(const FVector&) const`, event `OnFirLevelChanged(APawn*, int32 NewLevel)`. |
| `UBharatWantedComponent` (`Law/BharatWantedComponent.h`, on `ABharatCharacter`) | replicated `int32 FirLevel`, `bool bPoliceNearby`. |
| `UBharatEconomySubsystem` (`Economy/BharatEconomySubsystem.h`, game instance, clients) | `const FBharatWallet& GetWallet() const`, `void RefreshWallet()`, `void BuyItem(FName ShopId, FName ItemId, int32 Quantity, EBharatCurrency PayFrom, FBharatRpcComplete OnComplete)`, event `OnWalletChanged(const FBharatWallet&)`. |
| `UBharatJobSubsystem` (`Jobs/BharatJobSubsystem.h`, world, server) | `bool StartShift(ABharatCharacter*, FName JobId, FText& OutReason)`, `void EndShift(ABharatCharacter*)`, `FName GetActiveJob(const ABharatCharacter*) const`. |

### Phone, UI, Social, Platform (WS-G)

| Class | Must provide |
| --- | --- |
| `UBharatPhoneComponent` (`Phone/BharatPhoneComponent.h`, on `ABharatPlayerController`) | Server-callable `static void PushNotification(APlayerController* Target, const FBharatPhoneNotification& Notification)`; `FBharatPhoneNotification { FName App; FText Title; FText Body; EBharatNotificationSeverity Severity; }` in `Phone/BharatPhoneTypes.h`. |
| `UBharatAnalyticsSubsystem` (`Platform/BharatAnalyticsSubsystem.h`, game instance) | `void LogEvent(FName EventName, const TMap<FString, FString>& Params)` (respects consent). |
| `UBharatRemoteConfigSubsystem` (`Platform/BharatRemoteConfigSubsystem.h`, game instance) | `int32 GetInt(FName Key, int32 Default) const`, `float GetFloat(...)`, `bool GetBool(...)`, `FString GetString(...)`, event `OnRemoteConfigUpdated`. |
| `UBharatGraphicsTierSubsystem` (`Platform/BharatGraphicsTierSubsystem.h`, game instance) | `EBharatGraphicsTier GetTier() const`, `int32 GetMaxNpcs() const`, `int32 GetMaxCars() const`, `float GetDrawDistanceMeters() const`. |

### History (WS-H) and backend additions (WS-C)

| Item | Must provide |
| --- | --- |
| RPC `history_start_session` (client) | `{mission_id, party_user_ids[], return:{server_id, x, y, z, yaw}}` → `{session_id, host, port, ticket}`. Nakama deploys an Edgegap session server through the Edgegap API (`EDGEGAP_API_TOKEN` on the backend), or returns a fixed local server when `BHARAT_HISTORY_LOCAL_SERVER` is set. |
| `history_start_session` limits | The reply also has `status` (`ready` or `starting`). One start a minute and five an hour per leader, otherwise `cooldown` (D-227). |
| History session server | Reads `BHARAT_HISTORY_MISSION_ID` and `BHARAT_HISTORY_SESSION_ID`; the join URL option is `ticket`. `history_progress` returns lists of objects. Every damage path asks `UBharatLawSubsystem::CanPlayerHarm`, which asks `UBharatHistorySubsystem::IsDamageAllowed`; `ApplyBodyDamage` ignores actors that cannot be damaged. |
| RPC `srv_history_session_ticket` (server) | `{ticket}` → `{user_id, mission_id, session_id, return}`; the session server checks each joining player. |
| `UBharatHistorySubsystem` (`History/BharatHistorySubsystem.h`, world) | `bool CanStartMission(FName MissionId, FText& OutReason) const`, `void StartMission(FName MissionId)`, event `OnMissionCompleted`. |
