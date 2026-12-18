# CLAUDE.md: permanent rules for this repository

This is DABDABA, a realistic, online, open-world roleplay game set in India, for Android first, rated 16+. The design is fixed in `docs/`. Read the relevant document before working on any system, and follow it.

## Fixed technical choices

- Unreal Engine 5, C++ with Blueprint wrappers. Mobile renderer on Vulkan, 30 fps on every tier.
- World Partition, Large World Coordinates, HLOD, PCG, Chaos Vehicles, Physics and Cloth, Gameplay Ability System, State Trees, Iris replication. MetaHuman characters.
- Dedicated Unreal servers on Edgegap in the Mumbai region: persistent city servers of up to 100 players, plus on-demand session servers for history missions.
- Nakama with PostgreSQL in Mumbai. Nakama is the only authority for money and items, through an append-only ledger.
- Firebase for analytics, crash reporting and remote config. Google Play Billing.
- Graphics tiers: Standard 720p (4–6 GB), High 900p (6–8 GB), Ultra 1080p+ (8 GB+). Arm ASR or Snapdragon GSR upscaling. HD packs through Play Asset Delivery.
- Map from OpenStreetMap and elevation data through `Tools/MapPipeline`. ODbL attribution required.
- Code layout as in "Code structure, tools and workflow" in `docs/02_Technical_design.md`.
- Content is data: jobs, vehicles, items, prices, fines, events and missions live in DataTables and remote config.

## Engineering rules

- The client never decides money, items, damage, arrests or evidence. The server validates everything.
- No secrets in code. Use environment variables and `.env.example`.
- Every system has automation tests and a console debug command in test builds.
- Commit after each finished task. Keep `PROGRESS.md`, `PLAN.md` and `DECISIONS.md` up to date.
- No stubs or TODOs left behind. Anything that needs the Unreal Editor or a device goes in `MANUAL_STEPS.md`.

## Legal rules

- No real-money gambling, cash-out, betting, or paid loot boxes (Online Gaming Act 2025 and its 2026 Rules).
- No real brand logos, car designs, police insignia or the State Emblem. Institutions are fictional.
- Never draw India's national boundary on any map in the game.
- India-hosted data, DPDP Act consent, and a list of everything the game collects.
- Proximity voice only for verified 18+ players. Report, mute and block everywhere.

## Sensitive history rules (from `docs/05_History_and_heritage.md`)

- Battles between armies, sieges, uprisings and non-violent movements are playable.
- Killing unarmed civilians and communal riots are never playable. They appear only as witness missions, where the player commits no violence, or as lore.
- Places of worship of every faith are safe zones in every era. No gameplay damages them.
- Gods, the Buddha and other figures of worship are never playable and never fight. The Sikh Gurus are never shown in visual form.
- Enemies are armies with named commanders, never a religion or community.
- Each flagship mission ends at the real site as it is today.

## Hard stops (the only times to stop and ask the founder)

- Adding a paid service, or a library with a licence fee.
- Changing any fixed technical choice above.
- Building gameplay for a dataset entry rated High sensitivity beyond its data row.
- Collecting a new kind of personal data.
- Deleting files that you did not create.
- Anything that would spend money or publish anything outside this machine.
