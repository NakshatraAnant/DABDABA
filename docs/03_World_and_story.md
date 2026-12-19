# World and story

## India in tiers

**The whole of India is the destination: cities, towns, highways, rivers, lakes and hills, all on one connected map. It is built in tiers so it can open city by city.** Generated tiers come from the map pipeline in the Technical design tab. Hand work goes only where players gather.

*Diagram: India opens one city at a time, on one map pipeline (India rollout · 5 phases, 4 tiers of detail)*

Each city is its own server group, joined to the others by playable highways and by trains and flights for fast travel. The dates after version 1 depend on player numbers and funding.

## Real places, fictional institutions: the rules

**Use real geography and real city names; invent every organisation, brand, person and badge.** This gives players the India they know while keeping the game out of trouble.

| Real (allowed) | Fictional (always) |
| --- | --- |
| Cities, neighbourhood and street names, rivers, lakes, hills, highways, railway lines | Gangs, companies, shops, brands, news channels, political parties |
| Building styles, street life, food, festivals, clothing | Police force name, uniforms, badges, ranks (no State Emblem, no real insignia) |
| Public landmarks as distant silhouettes or lightly altered versions | Every named character; no real politicians, celebrities or criminals |
| Places of worship, respectfully, as safe zones | Any crime or story tied to a real community, caste or religion |

**Three more rules:**

- **The national outline** follows the Survey of India boundary (see Technical design).
- **Landmark use:** famous buildings appear as recognisable but altered versions, never as places of violence.
- **Regional respect:** each city's language, food and festivals get a local reviewer before release. Stereotypes are cut, even when they'd be funny.

## Launch city and its districts

**Mumbai is the launch city, and version 1 opens a 0.75 km² slice (Terminus Square, Bazaar Lanes and part of the Sea Face), built to full realism, which then grows toward the harbour.** Mumbai packs the most roleplay into the least space: local trains, sea face, docks, markets, chawls, film studios and wealth side by side. The district names below are working names for the zones of that slice. The full city later uses real neighbourhood names.

| Zone (working name) | Feel | Gameplay | Turf blocks |
| --- | --- | --- | --- |
| Terminus Square | Grand old station, crowds, taxis, bus depot | Spawn and safe zone, job centre, auto stand | 0 (safe) |
| Bazaar Lanes | Narrow market streets, stalls, wires overhead | Vendor job, shops, pickpocket crime, chases on foot | 3 |
| Chawl Blocks | Old 4-storey chawls, courtyards, cricket in lanes | Rented rooms, crew hideouts, community events | 3 |
| Sea Face | Promenade, sunsets, joggers, street food | Dates, races at night, clip-friendly views | 1 |
| Harbour Docks | Cranes, containers, fishing boats, warehouses | Courier runs, smuggling, the heist getaway, gang turf | 3 |
| Business Strip | Glass offices, banks, jewellers, a police station | Jeweller heist, bank, police HQ, flats to buy | 2 |

**Season by season, the city grows:**

- **Season 3:** a second slice with suburbs, the film studio lot and a slum-redevelopment area, shown with dignity, never as a backdrop for crime.
- **Season 5:** the full city.
- **Season 6:** the Mumbai–Pune expressway and ghats lead to the second city.

**Signature systems for Mumbai:** the local train (rideable, on a timetable, standing room only at peak hours), monsoon flooding of low streets, and the evening sea-face crowd.

## Factions and lore

**Every faction wants something the others control, which keeps the city in motion without scripted missions.** All names are fictional working names.

| Faction | Colours and look | Wants | Base | Rivals |
| --- | --- | --- | --- | --- |
| City Police | Khaki-inspired fictional uniform, blue beret, star badge | Order, promotions, clean streets | Police HQ, Business Strip | All gangs; sometimes City Hall |
| Bichhoo Company | Black and red, scorpion tattoo | Control the docks and everything that moves through them | Harbour Docks warehouse | Laal Topi |
| Laal Topi | Red caps, modified bikes | Rule the streets and the night races; respect | Chawl Blocks garage | Bichhoo Company |
| Sona Syndicate | Gold rings, white linen, sharp cars | Quiet money: jewellers, loans, the bank | Business Strip penthouse | Police, then whoever is winning |
| Khabar 24x7 (season 5) | Press vests, mic flags | The story first, whatever it costs | News van and studio | Anyone hiding something |
| City Hall (season 5) | Formal whites and pastels | Votes, tax money, a clean image | City Hall | Everyone, quietly |

**City backstory (shown in the loading screens):** the harbour expansion brought money and new smuggling routes. The old chawls are being bought up block by block. A new police commissioner has promised to clean up the docks by the monsoon. Every player arrives just as the three gangs start fighting over what the redevelopment money will leave behind.

## Character cast

**Eight story NPCs give the city a face; they hand out career missions and react to what players do.** They are voiced in Hinglish, with short barks recorded and longer lines generated with licensed AI voices.

| NPC | Role | Personality | Gives the player |
| --- | --- | --- | --- |
| Shanta Tai | Runs the chawl's mess and the rooms | Sharp, generous, knows everyone's business | Onboarding guide, first room, gossip |
| Inspector Rathore | Senior police officer, police faction mentor | Tired, honest, bends rules for results | Police career arc |
| Pinto | Auto-stand boss at Terminus Square | Fast talker, loves old film songs | Auto and taxi career arc |
| Zoya Merchant | Owner of a struggling garage | Brilliant mechanic, owes money to Sona Syndicate | Mechanic career, a moral choice |
| Bichhoo ("Scorpion") | Head of Bichhoo Company | Calm, polite, frightening | Courier and dock crime arc |
| Raja "Topi" Kamble | Leader of Laal Topi | Hot-headed racer with a code of honour | Street racing and turf arc |
| Mr. Sona | Sona Syndicate's quiet boss | Never raises his voice; owns debts | Heist and white-collar arc |
| Nandini Rao | Khabar 24x7 reporter (season 5) | Fearless, ambitious | Journalism career, exposes |

In later seasons, on-device AI lets players talk to background NPCs in Hinglish (planned for year two, once phones and models allow it). Named story NPCs keep written dialogue, so their characters stay consistent.

## Onboarding story, career arcs and season stories

**The main story is the Vanshavali campaign (see the Story campaign tab). Inside the online city, story comes from a 20-minute arrival story (the campaign’s prologue), a 5-mission arc per career, and one 10-week story arc per season.**

**Arrival (all players):**

1. **"Platform 1":** the player arrives by train with a phone number scribbled on a paper. It's Shanta Tai's.
2. **"First Fare":** Pinto lends an auto for a driving lesson that turns into a ride through a police chase.
3. **"A Room of Your Own":** earn the first week's rent and move into a chawl room.
4. **"Choose Your Side":** Inspector Rathore and a Laal Topi rider both make offers. The player is free to take either, both or neither.

**Career arcs (5 missions each, unlocked by job level):**

- **Auto driver:** "Meter Down", from first fare to running Pinto's stand.
- **Police:** "Khaki", from constable to the dock raid.
- **Mechanic:** "Zoya's Garage", saving the garage from the Syndicate, or selling out.
- **Courier:** "Scorpion's Errand", from small packages to the night at the docks.
- **Racer:** "Red Cap", winning a place in the Laal Topi crew.

Each arc ends with a choice that changes the player's reputation and an NPC's attitude to them.

**Season arcs** are told through server events, radio news, posters and NPC lines, and the outcome depends on what players do across the server. For example, in Season 4 ("Monsoon") floods open a smuggling route under the docks. If the police faction seizes enough cargo by week 8, the Bichhoo Company loses a turf block for the next season. If not, the police lose budget.

## Radio, music, sound and voice

**All music is original or licensed in writing. No film songs without a licence, because one copyright strike can pull the game from the store.** Commission indie artists from India's independent scene for a flat fee plus credit, and give them in-game posters and a radio slot as promotion.

| Station (fictional) | Sound | Tracks at launch |
| --- | --- | --- |
| Radio Tapori 94.3 | Desi hip-hop and gully rap | 8 |
| Filmi FM | Original retro-Bollywood-style songs | 8 |
| Pind Beats | Punjabi pop and bhangra | 6 |
| Lo-Fi Local | Chill beats for driving at night | 6 |
| Khabar Radio | Talk, comedy ads for fictional brands, season news | 20 short clips |

**Sound design:**

- Layered city ambience per zone: horns, hawker calls, train announcements, temple bells at a distance, the sea.
- Every vehicle has its own engine and horn sound. Horns are part of gameplay, because NPC traffic reacts to them.
- Weather sounds: monsoon rain on tin roofs.

**Voice:**

- About 400 recorded barks across the 8 story NPCs and ambient crowd lines, in Hinglish at launch.
- AI voice tools only with written commercial terms and consenting voice actors.
- Players' own proximity voice is the most important audio in the game, so the mix ducks music and ambience when someone nearby speaks.

## Languages and localisation

**The game launches in English, Hindi and Hinglish. Each new city brings its own language, so the next state's players hear themselves on the streets.**

| Language | UI and text | Voice barks | When |
| --- | --- | --- | --- |
| English | Yes | — | Launch |
| Hindi (Devanagari) | Yes | Yes, as Hinglish | Launch |
| Marathi | Signs and NPC barks in Mumbai | Some | Season 3 |
| Tamil, Telugu, Bengali, Kannada | Full UI | With each city launch | Year two |

**Rules:**

- All strings live in Unreal String Tables from day one; nothing is hard-coded.
- Fonts cover Latin and Devanagari (see the Art and UI tab).
- UI layouts allow 40% text growth.
- Native speakers review every language before release. AI drafts the translation; a person signs it off.
