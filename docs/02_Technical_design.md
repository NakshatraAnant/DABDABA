# Technical design

## Architecture at a glance

**The phone sends inputs and draws the world. A dedicated Unreal server in Mumbai runs the city, and only the backend can create or move money and items.** That split is what makes realistic combat, injuries and evidence fair on hackable phones.

*Diagram: The server runs the city; the backend decides who owns what (system architecture · version 1)*

Ambient traffic and crowds stay on the phone to save bandwidth. Everything that can hurt, pay or convict a player runs on the server.

## Engine and project setup

**Unreal Engine 5 replaces Unity: it is the strongest engine for realistic mobile games, and the switch is free now because no code has been written.** Mumbai Gullies lost months changing engines in the middle of development. Choosing once, before the first line of code, avoids that.

**Why Unreal for this game:**

- **Free realistic humans:** MetaHuman is part of the standard Unreal licence, free for anyone under $1 million in revenue. Faces and bodies don't have to be built from scratch.
- **Free scanned materials:** Epic made the full Megascans library free again in November 2026, about 23,000 3D-scanned assets. That gives real stone, tar, brick, plants and props.
- **Mobile at the top end:** Qualcomm has shown Unreal Engine 5 game content running at high settings at 30 fps on its Snapdragon 8 Elite Gen 5 chip. Unreal also has scalability tiers and device profiles for weaker phones.
- **Built-in multiplayer:** Unreal's replication and dedicated servers are built in, which BGMI-class shooters rely on.

**The cost:** all lifetime revenue above $1 million carries a 5% royalty to Epic. Code is C++ and Blueprints, which AI assistants handle well but more slowly than C#. Use Blueprints for gameplay and C++ for systems.

| Setting | Choice | Why |
| --- | --- | --- |
| Engine | Unreal Engine 5 (latest stable 5.x), installed from the launcher; source build only when servers need it | Realism, MetaHuman, Megascans, mobile tooling |
| Renderer | Mobile renderer (Vulkan); deferred shading on High and Ultra, forward on Standard | Scales across phone tiers |
| Upscaling | Arm Accuracy Super Resolution / Snapdragon GSR on supported phones | Renders below native resolution, then sharpens |
| Target | Android 10+ (API 29), ARM64, Vulkan; quality tiers by device profile | Covers 4 GB to flagship phones sold in India |
| Frame rate | 30 fps locked on every tier; 60 fps option on Ultra phones | Steady beats fast; saves battery and heat |
| World | World Partition with Large World Coordinates (no floating origin needed) and data layers | Built for very large maps |
| Characters | MetaHuman with mobile LODs; Chaos Cloth on High and Ultra only | Realistic faces that scale |
| Vehicles and physics | Chaos Vehicles and Chaos Physics; Chaos Destruction only for small props | Realistic handling and damage |
| Procedural | PCG framework to dress generated streets with props | Fills an all-India map |
| Build | App bundle + Play Asset Delivery; separate texture packs per quality tier | Small first download; HD packs only for phones that use them |
| Version control | Perforce (free for small teams) or Git LFS; daily backups | Unreal's large binary files |

**Rule:** every week, build to three test phones (4 GB, 6–8 GB and a flagship) and record fps, memory and temperature. A drop of more than 10% on any tier blocks the next feature until it's fixed.

## Networking and servers

**Each city server is a persistent Unreal dedicated server of up to 100 players, running in a Mumbai-region data centre. The server owns physics, damage and evidence; the phone only sends inputs and draws the result.** Realistic combat and injuries need this from day one, so the earlier plan of starting with Photon's relay is dropped.

- **Replication:** Unreal's built-in replication with the Iris system and per-player relevancy, so each phone only receives what is near it.
- **Hosting:** Edgegap, a game-server host with an Unreal plugin. It charges per minute of server use from $0.00115 per vCPU-minute, and nothing while no servers run. A persistent city server stays up 24/7, so for always-on servers the price to compare is Edgegap's reserved bare-metal hosts at about $280 a month on a 12-month term.
- **Client prediction:** your own movement, driving and shots feel instant on the phone, and the server corrects them, so the game works on 60–120 ms Indian 4G.

**What is networked and what is not:**

| Networked (server-authoritative) | Local only (each phone simulates its own) |
| --- | --- |
| Players, their vehicles, shots, hits, injuries | Most ambient NPC traffic and pedestrians |
| Doors, shops, job objects, evidence (CCTV clips, prints, casings) | Birds, litter, rain particles |
| Wanted level, police NPCs that chase you, ambulances | Radio music, ambient sound |

Ambient crowds and traffic are generated on each phone from a shared seed per map tile and the server clock, so every phone sees similar traffic without sending it. NPCs only become networked when a player interacts with them, for example in a crash, a robbery or a witness statement.

**Numbers to start with** (tune them in testing):

- Server tick: 30 Hz
- Relevancy radius: about 250 m for players and vehicles, 80 m for small objects
- Bandwidth target: under 30 KB/s per player down
- Server size: about 4 vCPU per 100-player city server (to be measured)

**Shards and voice:** each city is its own server group. Moving between cities is a train, bus or flight with a loading screen and a handover to the next server. Proximity voice uses a voice service that works with Unreal, such as Vivox or Epic Online Services voice; choose one in month 2.

## Backend, data and economy authority

**A Nakama server (open source, Go) with PostgreSQL, hosted in a Mumbai-region cloud, owns every account, wallet, item, property and faction record.** The game client only asks; the backend decides.

| Service | Built with | Owns |
| --- | --- | --- |
| Accounts and login | Nakama auth: Google Play Games, phone number + OTP, device ID for guests | Identity, age declaration, bans |
| Economy | Nakama server functions (TypeScript or Go) | Cash and Gold wallets, all prices, pay-outs, taxes, trade limits |
| Inventory and property | Nakama storage + Postgres tables | Items, vehicles owned, homes, garage slots |
| Factions | Nakama groups + custom functions | Ranks, duty status, faction bank, turf ownership |
| Chat and social | Nakama chat channels | Text chat, friends, crews, moderation logs |
| Payments | Google Play Billing + server-side receipt check | Gold purchases, pass, VIP; refunds revoke items |
| Live ops | Remote config + event scheduler | Prices, events, season pass, store rotation |
| Telemetry | Firebase Analytics + Crashlytics, or GameAnalytics | Funnels, retention, crashes, performance |

**Economy authority:** when a shift ends, the phone sends an event ("fare completed": distance, time, damage). The server checks it against limits: max pay per minute, plausible speed, job cooldowns. Only then does the server credit Cash. A purchase is a server transaction that checks the price, the balance and the stock, then writes one ledger row. Balances are always the sum of the ledger, so an exploit can be traced and rolled back.

**Storage rules:**

- Every wallet change goes to an append-only ledger table.
- Nightly database backups are kept for 30 days.
- Player data, logs and traffic data are stored on servers in India, in line with the 2026 Online Gaming Rules' data retention requirement.

## The all-India map pipeline

**The map of India is generated from OpenStreetMap data and elevation data, then dressed with regional building kits and hand-polished where players gather. No one hand-builds every road, and one person can grow it state by state.**

Using OSM data this way is allowed. Under its licence (the ODbL), a game built from OSM data is a "produced work" that may carry any licence, including a commercial one. But the game must show attribution to OpenStreetMap that makes clear the data is under the Open Database License. If a recipient asks, we must also supply the OSM data and any derivative database we used.

**Pipeline, run once per region and again on each update:**

1. **Extract:** download the India extract of OSM for the target area, plus open elevation data (DEM) for terrain.
2. **Clean and simplify** (Python offline tool): keep roads, rail, water bodies, coastlines, parks, land use and building footprints. Merge tiny roads, snap junctions, and drop private and sensitive sites.
3. **Scale:** cities keep their real road layout at a compressed scale (start at 1 : 2 inside a city). Highways and countryside are compressed much more (about 1 : 20), so a drive between cities takes minutes, not hours.
4. **Generate:** an Unreal editor tool (Python plus the PCG framework) turns each 256 m × 256 m tile into:
   - road meshes with markings and footpaths
   - terrain from the elevation data
   - water planes for lakes, rivers and the sea
   - buildings extruded from footprints, using the region's building kit (Mumbai chawl and Art Deco, Delhi colony, Rajasthan haveli and so on)
   - props: stalls, poles, wires, trees, hoardings with fictional brands
5. **Navigation data:** traffic lanes, pedestrian paths and parking spots are generated from the road graph.
6. **Polish layer:** hand-made landmark buildings, interiors, job locations and turf blocks are placed over the generated tile and stored in separate files, so regenerating a tile never deletes hand work.
7. **Bake and package:** LODs, HLODs and collision are built per World Partition cell. City packs ship through Play Asset Delivery, with a separate HD texture pack downloaded only by High and Ultra phones.
8. **Attribution and compliance check** (next section)

**India's map rules are a hard requirement.** Any screen that shows the outline of India (world map, loading screens, the intercity map) must match the official Survey of India boundary exactly, including Jammu and Kashmir, Ladakh, Arunachal Pradesh and all islands. In April 2025 the government had Google take down a Chinese app over a map that got Jammu and Kashmir and Ladakh wrong and left out Lakshadweep entirely. A 1990 law makes wrong depictions of India's map punishable with up to six months in jail, a fine, or both. **Safer design:** the in-game map shows only the cities and corridors the player can visit, and no international borders, until a lawyer has checked the national map.

## Graphics tiers, world streaming and performance budgets

**One game, three looks: the same world and rules on every phone, with realism scaled to what each phone can carry.** The tier is picked automatically on first launch from the chipset, RAM and a 15-second benchmark, and players can change it.

|  | Standard | High | Ultra |
| --- | --- | --- | --- |
| Phones | 4–6 GB RAM, budget chipsets | 6–8 GB, mid-range | 8 GB+, flagship chipsets |
| Render resolution | 720p | 900p + upscaling | 1080p+ with upscaling |
| Lighting | Forward shading, one sun, baked sky light, blob shadows for NPCs | Deferred shading, dynamic shadows, screen-space reflections on wet roads | Deferred, longer shadow range, volumetric fog and rain light shafts, better reflections |
| Characters | MetaHuman low LOD, simple hair cards | Mid LOD, better skin shading | Highest mobile LOD, cloth simulation, detailed hair |
| Materials | Megascans at 512–1K | 1K–2K | 2K, plus detail normal maps |
| NPCs and cars on screen | 30 / 25 | 50 / 35 | 70 / 45 |
| Draw distance | 400 m with fog | 700 m | 1,000 m + HLOD skyline |
| Download | Base game about 1 GB | + HD pack about 1 GB | + Ultra pack about 1.5 GB |

All figures are targets to confirm on real phones in month 3.

**Streaming:**

- World Partition loads cells around the player, with HLOD stand-ins for the distance.
- Large World Coordinates keep precision across an all-India map.
- Streaming budgets are set per tier, so cheap phones load fewer cells at once.

**Hard limits per tier** (Standard / High / Ultra):

- Frame time: 33 ms on every tier (30 fps), with 8 ms reserved for game logic and networking.
- Draw calls: 200 / 400 / 700.
- Triangles on screen: 400k / 900k / 1.8M.
- App memory: 1.8 GB / 3 GB / 4.5 GB.
- Every new asset is profiled on all three test phones before it is merged.

## Anti-cheat, security and privacy

**Assume the phone is hacked: money and items are decided on the server, and movement and combat are checked for impossible values.**

| Threat | Defence in version 1 | Upgrade later |
| --- | --- | --- |
| Money or item hacks | Backend economy, ledger, rate limits per job | Automatic anomaly alerts |
| Speed, teleport and physics hacks | The dedicated server simulates movement and vehicles and rejects impossible moves | Replays for disputed cases |
| Aimbots and damage hacks | The server checks every hit: range, line of sight, fire rate, recoil | Statistical aimbot detection |
| Modified apps | Google Play Integrity API at login; shipping builds with obfuscation | Commercial anti-tamper |
| Account theft | Google or OTP login; new-device alert | Two-step check for high-value trades |
| Real-money trading | Trade caps, level gates, pattern detection, bans | Machine-learning flags |
| Server attacks (DDoS) | The host's network protection | Paid protection tier |

**Privacy:** collect only what's needed: account ID, age declaration, device and gameplay data. Have a clear privacy policy and the Play data safety form, and give in-game data download and delete requests. India's personal data protection law (the DPDP Act, 2023) applies, so get a lawyer to confirm consent and retention terms before launch. Voice is not recorded except in the 60-second clip attached to a player report, which is deleted after 30 days.

## Code structure, tools and workflow

**Content is data, not code: jobs, vehicles, items, prices, fines and events live in Data Assets and data tables plus remote config, so most updates need no new build.**

```
Game/
  Source/Dabdaba/            C++ modules (name to change with the game)
    Core/                   game instance, subsystems, save, config
    Net/                    replication helpers, relevancy, server travel
    Backend/                Nakama client, economy calls, auth
    Character/              movement, needs, injuries, skills
    Vehicles/               Chaos vehicle setups, fuel, breakdowns, documents
    Combat/                 weapons, ballistics, hit validation, armour
    Law/                    challans, FIR, evidence, wanted level, police AI
    World/                  traffic and crowd sims, time and weather, PCG rules
  Content/
    Blueprints/Jobs/        one folder per job: AutoDriver, Delivery, Vendor, ...
    Characters/             MetaHuman setups, clothing
    Vehicles/  Weapons/  UI/  Audio/
    Maps/Mumbai/            World Partition map, data layers per zone
    Data/                   DataTables: Items, Vehicles, Jobs, Prices, Fines, Events
Tools/MapPipeline/          Python: OSM extract, clean, scale; editor import tools
Server/nakama/              server functions (TypeScript), SQL migrations
```

**Patterns:**

- Gameplay Ability System for injuries, weapons and abilities.
- Subsystems instead of singletons.
- State Trees for NPC routines and police AI.
- Every system ships with a console debug command in test builds.

**Working with AI:**

- One feature per conversation, with this document as context.
- Ask for C++ with matching Blueprint wrappers, plus automation tests.
- Never paste secrets into a prompt.
- Review every change yourself: read the diff, run it on the three phones, then merge.

**Tools:**

- Unreal Engine 5
- Visual Studio or Rider
- Perforce or Git LFS
- Unreal Insights and Arm or Snapdragon profilers
- Edgegap plugin
- Nakama console
- Firebase
- Blender, MetaHuman Creator, Fab/Megascans and RealityScan for photogrammetry (see the Art and UI tab)

## Running costs

**Dedicated servers cost more than a relay, but under Edgegap's pricing a city server costs only while it runs during development, then one reserved host carries the first few hundred players.** Edgegap's cloud rate is $0.00115 per vCPU-minute. Its reserved hosts are about $280 a month on a 12-month term, each with 15 vCPU and 6 TB of traffic included. The server sizes and backend figures below are planning estimates (assuming about 4 vCPU per 100-player city server) to confirm in testing.

| Stage | Peak players online | Game servers (estimate) | Backend (estimate) |
| --- | --- | --- | --- |
| Building and testing | up to 20 | Cloud servers only while testing (\~4 h a day): about $35 a month | One small VM + database, about ₹3,000–5,000 a month |
| Closed test | up to 200 | One reserved host (3 city servers): about $280 a month | About ₹8,000–12,000 a month |
| Soft launch | up to 300 | One host + cloud overflow at peaks: about $300–400 a month | About ₹15,000–25,000 a month |
| Growth | up to 1,000 | 4 reserved hosts + overflow: about $1,100–1,400 a month | About ₹30,000–50,000 a month |

**Also budget for:**

- a voice chat service (price depends on the provider chosen in month 2)
- Unreal's 5% royalty on lifetime revenue above $1 million
- the Play Store's fee on in-app purchases

## Legal and compliance checklist

**These rules shape the build. Each one is cheap to design in now and expensive to fix after launch.** This is not legal advice; have a lawyer review it before the soft launch.

- [ ] **Age rating:** complete the IARC questionnaire in the Play Console honestly. Every app on Google Play needs an IARC content rating, and ads inside the game must not be much more mature than the game itself.
- [ ] **Mature downloads:** Google has started requiring proof of age (18+) before mature-rated games can be downloaded. It began with US state laws and plans a worldwide rollout in 2027. Budget for a smaller top of funnel.
- [ ] **India's age-rating standard:** the Bureau of Indian Standards issued IS 19690:2026 for game age ratings and content descriptor labels. It is not mandatory yet, but follow its label format on the store page and in ads, because it may become required.
- [ ] **Online Gaming Act (PROGA) and the 2026 Rules:** no money games, no cash-out and no betting mechanics. Registration is optional for social games, but tournaments with prizes count as esports and need registration. Add the time limits and parental controls the Rules set out.
- [ ] **Maps:** OSM attribution on the map screen and in the credits; an exact Survey of India boundary on any national map (see the map pipeline section).
- [ ] **Brands and emblems:** no real logos, car designs, police insignia or the State Emblem; use fictional uniforms and badges.
- [ ] **Data:** a privacy policy, the Play data safety form, India-hosted data, and DPDP Act consent.
- [ ] **Music and voices:** written licences for every track and voice actor, plus the terms of every AI tool used for assets.

## Sources

- [Unreal Engine licensing](https://www.unrealengine.com/license) and [MetaHuman licence](https://www.metahuman.com/license)
- [Megascans free again (CG Channel, Nov 2026)](https://cgchannel.com/2026/11/epic-has-made-megascans-free-again-for-good-this-time)
- [Qualcomm: Unreal Engine 5 content at 30 fps on Snapdragon](https://www.qualcomm.com/developer/blog/2026/01/run-unreal-engine-5-content-30fps-snapdragon-mobile)
- [Unreal Engine mobile performance guidelines](https://dev.epicgames.com/documentation/en-us/unreal-engine/performance-guidelines-for-mobile-devices-in-unreal-engine) and [Arm upscaling for UE mobile](https://www.unrealengine.com/en-US/tech-blog/bringing-stunning-visuals-to-ue-mobile-games-with-arm-accuracy-super-resolution)
- [Edgegap pricing](https://edgegap.com/pricing) and [Edgegap for indies](https://edgegap.com/gaming/indies)
- [OSMF Licence and Legal FAQ](https://osmfoundation.org/wiki/Licence_and_Legal_FAQ) and [OSM Attribution Guidelines](https://osmfoundation.org/wiki/Attribution)
- [Government directs Google to remove app over wrong map of India](https://www.dtnext.in/news/national/govt-directs-google-to-remove-chinese-app-for-showing-wrong-map-of-india-830765) (Apr 2025)
- [Google Play content ratings policy](https://support.google.com/googleplay/android-developer/answer/9898843) and [Play Store age checks for mature games](https://respawn.outlookindia.com/gaming/gaming-news/you-now-need-to-declare-your-age-before-downloading-mature-games)
- [India's age rating standard IS 19690:2026](https://law.asia/india-gaming-age-ratings/)
- [Online Gaming Rules 2026 (Khaitan & Co)](https://www.khaitanco.com/sites/default/files/2026-04/29%20April%202026_ERGO_Online%20Gaming%20Rules_2026.pdf)

Server sizes, tier targets and backend costs are planning estimates, not quotes.
