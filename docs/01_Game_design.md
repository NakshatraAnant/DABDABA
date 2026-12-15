# &#91;Working title\]: game design bible

Dec 15, 2026 · @Anant

## Overview

&#91;Working title\] is a free-to-play, mature-rated (16+) online roleplay game for Android phones. Players live a second life in India, starting with nothing and building a career, a reputation and a crew. This bible is the single source of truth for building it, and it is split into four tabs:

| Tab | What it decides |
| --- | --- |
| Game design (this tab) | Pillars, loops, jobs, economy, crime and police, combat, social systems, monetization, live ops, version 1 scope |
| Technical design | Engine, networking, servers, data, the all-India map pipeline, performance budgets, anti-cheat, code structure |
| World and story | The map of India in tiers, the launch city, districts, factions, characters, missions, radio and voice |
| Art and UI | Visual style, palettes, asset budgets, lighting, the HUD and phone UI, accessibility |

**The world is all of India, built in tiers.** The long-term map covers India's cities, towns, highways, rivers and lakes, generated from open map data and polished by hand where players spend the most time. Version 1 ships one fully detailed district of the launch city in six months. Each later update adds more of the city, then the state, then the next states. The game is designed so that every later piece slots in without a rewrite.

Decisions locked so far:

- **Tone:** mature 16+.
- **Realism:** very realistic in everything: graphics, driving and physics, city life systems, and combat and injuries.
- **Graphics:** scalable, near-photoreal on 8 GB+ phones and simplified on 4–6 GB phones, in the same game.
- **Engine:** Unreal Engine 5.
- **Networking:** dedicated servers.
- **Launch:** Android, India first.

## Vision and design pillars

**Vision: the India you know, as a city you can live in with a hundred real people.** It is not a 60-hour story. It's a living place where players invent the stories themselves, and the best ones end up on YouTube.

Every feature must serve at least one of these five pillars. If it serves none, it is cut.

1. **Live a life, not a mission list.** Jobs, homes, friendships, rivalries and reputation matter more than scripted missions. Players should be able to say "I'm an auto driver who moonlights for a gang" and have the game support it.
2. **An India you recognise.** Traffic that honks, chai stalls, local trains, monsoon floods, festival lights, Hinglish on every sign. Specific beats generic: a Mumbai street should never look like a European city with Indian names.
3. **Real, on every phone.** Near-photoreal on 8 GB+ phones, and still a steady 30 fps on a 4 GB phone with simpler visuals, on patchy 4G. A feature that breaks the low-end budget gets a cheaper version there, never a broken one.
4. **Fair: you buy status, not power.** Money buys looks, style and convenience, never a stronger gun or a faster job. A free player can earn everything that affects winning.
5. **Made for clips.** Moments that look great on Shorts: police chases, auto-rickshaw stunts, gang standoffs, weddings that go wrong. Every system asks: "would someone record this?"

**Tone (mature 16+).** Street-level crime drama with humour, in the spirit of Indian crime cinema rather than splatter. Guns, fights, blood hits and strong language are in. Gore, sexual content, drug use, torture, terrorism, religious or caste conflict and real politicians are out. Places of worship are always safe zones.

## Realism: what "very realistic" means here

**Everything should behave the way it does in real India, unless a real rule would make the game no fun to play. Then the game keeps the feel and compresses the time.** That is the single test for every system.

| Area | Realistic | Compressed for fun |
| --- | --- | --- |
| Graphics | Scanned materials, realistic faces and skin, physically based lighting, real monsoon weather | Quality scales down on cheaper phones |
| Driving | Real vehicle weight, braking distances, gears, tyre grip, fuel use, punctures, breakdowns | Repairs take minutes, not days |
| Traffic law | Real rules: signals, helmets, seatbelts, one-ways, licence and documents; challans modelled on the Motor Vehicles Act | Fines are paid in game Cash |
| City life | Prices pegged to real Indian prices, real festival dates, rush hours, NPC daily routines | 1 game day = 4 real hours |
| Combat | Real handling, recoil, ballistics, injuries per body part, no health regeneration | Healing takes minutes with treatment |
| Crime and law | FIRs, evidence, arrests, bail, court cases run by players | Jail is minutes, not years |
| Death | Treatment, hospital bills and recovery; a character can permanently die only by its player's choice | Respawn at hospital |

Realism serves roleplay. A real-feeling city makes players act like real people, and that produces the stories and clips the game lives on.

## Player experience and core loop

**Players arrive with nothing, work, earn, own, belong, and come back for status.** The first session runs like this. You step off a train at the city's main station with ₹500 of in-game cash, a basic phone and one outfit. Within ten minutes you are driving your first auto-rickshaw fare, and you have seen a police chase go past.

*Diagram: Status pulls players back to work for the next goal (core loop · 5 stages, 1 loop back)*

Owning and belonging are what keep players: a new bike or a faction rank gives them the reason to start the next shift.

| Time scale | What the player does | What pulls them back |
| --- | --- | --- |
| Minute to minute | Drive, walk, talk, do the next task of a job, dodge or join trouble | Handling that feels good, a chaotic street, other players nearby |
| One session (10–20 min) | Finish a job shift, buy something, meet the crew, one event | Cash and XP earned, a daily task done, a story to tell |
| Each day | Daily tasks, a faction duty slot, a server event at 9 pm IST | Streak rewards, crew plans, the evening crowd |
| Each week | Season pass tiers, faction rank exams, a heist weekend | Rank-ups, weekly leaderboard, the next big purchase |
| Each season (10 weeks) | A story arc, a festival, a new district or vehicle set | New content and a fresh season ladder |
| Long term | Property, a business, a faction leadership role, fame | Identity: who you are on the server |

**First-hour flow:**

1. Arrival cutscene (30 s, skippable), then the character creator (2 min).
2. A guided first fare in an auto-rickshaw teaches driving, the map and money.
3. The phone opens: jobs app, bank app, contacts. The player picks a starting job.
4. First shift, first pay, and the player buys an item of clothing in a shop.
5. A scripted brush with crime (a chase passes by) shows the other side of the city.
6. Invite to the crew or faction hall, then the first daily task. Session one ends.

**New-player protection:** for the first 3 hours of play, a player can't be robbed or attacked outside chosen roleplay, and wears a visible "New in town" tag.

## Characters, body, health and progression

**One character per server, with a real body: it gets hungry, tired and injured, and it heals with treatment, not over time.** Players can make up to 3 characters on an account, one per city server.

**Character creator:**

- Realistic faces built on MetaHuman technology.
- Indian face shapes and features, 24 presets with sliders, and 12 skin tones evenly represented.
- Real body proportions (4 body types, height, weight), hair, facial hair, tattoos and age lines.
- Clothing covers kurta-pyjama, saree and salwar, jeans and tees, office wear, uniforms and streetwear, with cloth that moves.
- Names are free text, with a filter for slurs, real public figures and impersonation.

**Body needs:** these are realistic but kept quick.

| Need | Drains in (real time) | Effect when low | Fixed by |
| --- | --- | --- | --- |
| Hunger | About 2 hours | Weaker stamina, then slow health loss | Food stalls, restaurants, home cooking |
| Thirst | About 1.5 hours; faster in summer heat | Blurred edges of the screen, stamina loss | Water, chai, juice |
| Energy | About 4 hours awake | Slower reactions, blurry driving at the extreme | Sleep at home or a rented room |
| Hygiene | About 6 hours | NPCs react, some jobs refuse you | Bath at home, public facilities |

**Injuries (no regenerating health):** damage lands on body parts, head, torso, arms and legs, and each has its own effects:

- **Bleeding:** health drops until bandaged.
- **Broken leg:** limp, no running, and you can't ride a two-wheeler.
- **Broken arm:** no aiming.
- **Head injury:** blurred vision.
- **Road crashes:** injuries depend on speed, helmet and seatbelt. Wearing them matters.

Treatment is a first-aid kit (stops bleeding), a medic player or the ambulance, then the hospital (fractures, surgery) with a bill in Cash.

**Death:** at critical health the character collapses and has 5 minutes for medics to reach them. If no one does, they wake in hospital after emergency treatment, with a bill and some memory loss of the event, a roleplay rule. **Permanent death** of a character happens only when its own player chooses it, for example to end a story.

**Progression:** city level 1–100 from XP; six skills (Driving, Shooting, Fitness, Mechanics, Charisma, Business) that grow by use and give small, capped perks; and two reputation axes, Civic and Street (−100 to +100). **Gates:** a learner's licence and driving test at the RTO for each vehicle class, a weapon licence through a police check (level 5+), renting a room (level 10), buying property (level 20) and owning a business (level 30).

## Jobs, businesses and economy

**Every rupee is earned by a job, spent through a sink, and checked by the server.** The game has two currencies, and they never convert into each other or into real money:

- **Cash (₹):** earned only by playing, spent on everything.
- **Gold:** bought with real money (or a little through the season pass), spent only on cosmetics and convenience.

**Version 1 jobs:**

| Job | Unlock | Gameplay | Pay band (Cash/shift) | Clip moment |
| --- | --- | --- | --- | --- |
| Auto-rickshaw driver | Level 1 | Pick up NPC or player fares, meter vs. bargaining, tips for speed and no crashes | 800–1,500 | Squeezing an auto through a traffic jam |
| Delivery rider | Level 1 | Scooter deliveries against a timer; rain doubles the pay | 700–1,400 | Monsoon run through a flooded lane |
| Street-food vendor | Level 2 | Run a chai or vada-pav cart: buy stock, set a spot, serve players and NPCs | 600–2,000 | Crowd at the cart after a server event |
| Mechanic | Level 4 | Repair and tune player cars at a garage, with a mini-game | 1,000–2,500 | Saving a car mid-chase |
| Police constable | Level 5 + application | Patrol, traffic stops, chases, arrests, paperwork (faction) | Salary 2,000 + bonuses | Chase ending in a dramatic arrest |
| Courier for the street | Level 5, street rep | Move "packages" for gangs, with a risk of police heat | 2,000–5,000 | Cops chasing a courier through the market |

**Later jobs:** taxi company owner, bus driver, truck driver (intercity), medic, firefighter, journalist, lawyer, film extra and actor, fisherman, farmer, real-estate agent and city official.

**Prices are pegged to real India.** In Cash, chai, a vada pav, a litre of petrol, rent and a used scooter all cost about what they cost in the real city. The economy designer updates the price table each season from public price data. Sinks then work the way real life does:

- fuel by the litre
- servicing and repairs
- rent
- food
- traffic challans
- vehicle insurance and pollution certificates (expired documents bring a fine)
- hospital bills and bail
- property tax
- a 5% fee on player-to-player transfers

One rule holds: median Cash per player should rise no more than 10% a week. If it does, raise the sinks before cutting pay.

**Businesses (from level 30):** a dhaba, a garage or a taxi company. The owner buys a plot, sets prices and hires players (wages paid automatically) or NPC staff. Each business earns a share of nearby activity, so players fight over good locations.

**Property:** rooms (rent), flats and bungalows (buy). A home gives a respawn point, storage, an outfit wardrobe and a place to host parties. Supply is limited per server, so houses carry real status.

**Anti-abuse:** trades require both players at level 10+. Daily trade value is capped. All money moves are logged server-side, and accounts that trade Cash for real money (RMT) are banned. This also keeps the game clearly outside India's ban on online money games.

## Factions, crime, police and wanted system

**Crime pays fast but draws heat; the law pays steady and has power. The two sides need each other.** Factions are player organisations with ranks 1–10, a hall, a radio channel, a shared bank and duty slots.

| Faction | Type | Seats per server (v1) | Role in play |
| --- | --- | --- | --- |
| City Police | Government | 20 | Patrols, chases, arrests, traffic fines, investigations |
| City Hospital (medics) | Government | 10 (from v1.1) | Revive the knocked-down, ambulance runs |
| City Hall | Government | 6 (from v1.2) | Mayor elected each season, sets tax and fine rates within limits |
| Khabar 24x7 (media) | Civil | 8 (from v1.2) | Players run a news feed, interviews, live events |
| Street gangs (2 at launch, 3 from season 2) | Crime | 15 each | Turf, courier runs, heists, rivalries |

**Wanted system ("FIR level", 1–5):**

| Level | Triggered by | Response |
| --- | --- | --- |
| 1 | Traffic offences, minor theft | A ticket if caught; clears in 3 min out of sight |
| 2 | Vehicle theft, assault | Player police notified, plus 1 NPC unit |
| 3 | Armed robbery of a shop | All on-duty police, NPC roadblocks |
| 4 | Shooting a police officer, a heist | Special unit (police rank 6+), helicopter in v1.2 |
| 5 | Repeated level 4 | Server-wide alert; no clearing until arrested or killed |

- **Real police procedure, compressed:**
  1. A crime creates an FIR.
  2. Evidence is left behind: CCTV clips on main roads and in shops, fingerprints on touched vehicles, shell casings, and witnesses (NPCs who saw it, and players who report it).
  3. Police players can investigate it, get an arrest warrant from a judge, and make the arrest.
- **Arrest and court:** arrest, a lock-up, then bail or a court date. Players can be lawyers and judges (season 5), with NPC courts as backup. Sentences are real minutes in jail, which has its own activities and a jail yard where players talk.
- **NPC police backfill** keeps crime risky when few police players are online, but player police always outrank and outperform NPCs.
- **Turf:** each gang can claim up to 3 of the launch slice's 6 turf blocks (12 once the full district opens). Turf gives a cut of nearby black-market sales. Turf wars are scheduled 2-hour windows (twice a week).
- **Heists:** crews of 3–6 take on a jeweller, a bank branch or a cargo depot. Each heist is a multi-step plan (scout, gear, getaway) on a server-wide cooldown, and the police are alerted at a chosen stage.
- **Safe zones** (no weapons, no crime): spawn station, hospitals, places of worship, the job centre and the first 50 m around player homes.
- **No reward for random killing.** Killing outside roleplay context costs heavy street-rep penalties and auto-flags the player for moderator review.

## Driving, traffic law, vehicles and combat

**Vehicles drive like the real thing and the city enforces real traffic law. Guns and injuries behave realistically too. Touch controls and assists keep it playable.**

**Driving physics** (Unreal's Chaos Vehicles, tuned per vehicle):

- **Weight and handling:** real mass, a real centre of gravity and real suspension. An overloaded auto-rickshaw tips in sharp turns.
- **Grip:** tyre grip changes with surface (tar, concrete, dirt, wet roads, potholes) and with tyre wear. Brakes lock without ABS on older vehicles.
- **Gears:** manual and automatic gearboxes. Automatic is the default on touch, with manual as an option for skilled players.
- **Two-wheelers:** real counter-steer and lean, a pillion rider who changes balance, and falls that injure the rider.
- **Breakdowns:** fuel use by engine and load, plus punctures, overheating in traffic jams, battery failure and engine wear. Servicing at a mechanic prevents breakdowns.
- **Damage:** body panels deform, and parts (lights, bumpers, mirrors, glass) break and detach. Engine and radiator damage affect driving.
- **Assists:** traction control, steering help and brake help can each be set from Full to Off. Realism stays the same; only the help changes.

**Traffic law, modelled on the Motor Vehicles Act:**

- NPC traffic police, junction cameras and player police issue challans.
- Unpaid challans block licence renewal, and 3 serious offences suspend the licence for one game week.
- Fine amounts mirror real ones. Real fines vary by state; these follow the national Act and Maharashtra where they differ:

| Offence | In-game challan (Cash) |
| --- | --- |
| Riding without a helmet | 1,000 |
| Driving without a seatbelt | 1,000 |
| Over-speeding (car) | 1,000–2,000 |
| Jumping a red signal | 500 (first offence); repeat offenders go to court |
| No insurance | 2,000 |
| Driving without a licence | 5,000 |
| Using a phone while driving | 5,000 |
| Drunk driving | 10,000, plus licence suspension |

Sources: [Delhi Traffic Police fine list](https://traffic.delhipolice.gov.in/en/node/24), [MV Act fines summary](https://loconav.com/vahan/?p=1677), [state variations](https://www.bankbazaar.com/driving-licence/traffic-fines).

**Documents:** the phone's "Kaagaz" app (fictional) holds the licence, registration, insurance and pollution certificate. Police players can check them at a stop.

**Version 1 vehicles:** all are fictional designs inspired by Indian classics, never copies of real models or logos.

| Class | Vehicles at launch |
| --- | --- |
| Two-wheelers | 100cc commuter bike, scooter, 350cc cruiser, sports bike |
| Three-wheelers | CNG auto-rickshaw |
| Cars | Hatchback, sedan, SUV |
| Service | Police jeep, ambulance (NPC-driven in v1) |

**Combat (realistic, readable on a phone):**

- **Weapon handling:** real magazine sizes and reloads, recoil patterns, bullet drop and travel time at long range, and penetration (a pistol round doesn't go through a car's engine block).
- **Injuries:** hits land on body parts (see Characters). Armour vests stop handgun rounds and reduce injury from rifles.
- **Weapons:** 6 at launch (2 pistols, a revolver, a shotgun, an SMG and the police carbine), plus melee with a lathi, bat or fists. Civilians need a weapon licence; unlicensed guns are a crime when found.
- **Time-to-kill:** a handgun downs an unarmoured player in 2–3 torso hits, or 1 to the head. Fights are short and dangerous, so players think before drawing.
- **Touch controls:** aim assist (adjustable), gyro aim, auto-fire on target as an option, and cover snapping.

**Controls:** left virtual joystick; right side for camera, fire, aim, jump and interact. A context button changes label (Enter, Talk, Buy, Arrest). The HUD is fully customisable, Bluetooth controllers are supported, and players can pick a one-thumb driving mode.

## Social and roleplay systems, safety and moderation

**Talking is the gameplay, so voice, the phone and the roleplay rules are core features, not extras.**

- **Proximity voice:** whisper (3 m), talk (12 m), shout (30 m). Voice is limited to verified 18+ accounts. Under-18 players get text chat and quick-chat phrases only. Players can mute anyone, and push-to-talk is the default.
- **Radio:** each faction has encrypted channels, and a player with a radio item can talk on public frequencies.
- **The in-game phone**, the main menu of the game:
  - Calls and messages to other players
  - Bank app (balance, transfers within the limits)
  - Jobs app
  - Map and GPS
  - Camera with a selfie mode and filters
  - "Chirp", a fictional social feed where players post screenshots
  - Taxi and food-delivery apps that create jobs for other players
- **Emotes and animations:** 40 at launch, including namaste, a dance set, an auto driver's head-wobble, and cricket shots.
- **Roleplay code:** short, shown at first login and on the loading screen:
  - No killing without a roleplay reason.
  - No ramming people with vehicles for fun.
  - Don't break character with abuse.
  - Respect safe zones.
  - Keep real-world religion, caste and politics out of character.

**Safety and moderation (planned in from day one):**

1. Text filters for Hindi, English and Hinglish, with slurs blocked and other profanity optional.
2. In-game report with an automatic 60-second replay clip and chat log attached.
3. Moderation tools: warn, mute, kick, temporary ban, permanent ban, and a review queue.
4. Volunteer moderators per server, managed by staff. As a solo founder, you are the final appeal.
5. A strike system with escalating bans, plus shadow-mute for repeat toxic voice.
6. No direct trading of accounts, and no real-money trading.

**Age:** the store rating is targeted at Mature (IARC 16/17+). The game asks every player for their age at sign-up, applies the 18+ voice rule above, and supports the time limits and parental controls that India's 2026 Online Gaming Rules introduce. See the Technical design tab for the legal checklist.

## Monetization design

**Free to play: Gold buys looks, a season pass and VIP perks, while rewarded ads earn from players who don't pay. Nothing sold affects who wins a fight, a race or a job.** Prices are starting points to test in the closed beta.

| Product | Starting price | Contents | Rule |
| --- | --- | --- | --- |
| Gold packs | ₹10, ₹49, ₹99, ₹199, ₹499, ₹999, ₹1,999 | Premium currency; first purchase doubled | Small UPI-sized packs first in the store |
| Season pass | Free track + Premium ₹149 | 50 tiers of clothes, vehicle skins, emotes and some Gold back | Premium never sells exclusive stat items |
| VIP (monthly) | ₹99 / ₹249 | Daily Gold, server queue priority, 2 extra garage slots, a VIP badge | No XP or Cash multiplier above +10% |
| Cosmetic store | 30–1,500 Gold | Outfits, vehicle paint and skins, house decor, emotes | Weekly rotation; festival collections |
| Starter pack | ₹49, once | Outfit, scooter skin, Gold | Offered after the first hour, never on first launch |
| Rewarded ads | Free | Double a shift's tips, skip a jail minute, free fuel top-up | Max 5 a day; never forced; no banner ads |

**Not in the game, by design:**

- Loot boxes or any random paid reward. They are out for player trust and to stay clearly clear of India's money-gaming ban.
- Selling Cash for real money.
- Pay-to-skip jail beyond the small ad option.
- Stat-boosting weapons or vehicles.
- Any cash-out.

**What we measure:** payer conversion, ARPPU, pass purchase rate, and the share of revenue from players under level 10 (a high share signals aggressive early selling).

## Live ops, seasons and events

**Each season runs 10 weeks: one story arc, one festival, one new piece of the map or a new vehicle set.** It is shipped as a data-driven update wherever possible, so most content needs no store update.

**Weekly rhythm:**

- **Monday:** store rotation.
- **Wednesday:** a community roleplay night, such as a wedding, a film shoot or an election debate.
- **Friday:** heist weekend opens.
- **Saturday:** turf war windows.
- **Sunday:** street race league finals.

Every evening at 9 pm IST there is a server event, such as a police raid, a VIP convoy or a flash market.

**Year-one season themes:** the months are approximate, and each festival update lands a week before its date.

| Season | Months | Theme and festival | New content |
| --- | --- | --- | --- |
| Season 1: Arrival | Launch month | Launch city opens | Version 1 district, 6 jobs |
| Season 2: Patang | Jan–Mar | Makar Sankranti kite battles on rooftops, then Holi colours | Medics faction, rooftops |
| Season 3: Stadium | Apr–May | Cricket season: street cricket mini-game, watch parties | Second district, buses |
| Season 4: Monsoon | Jun–Aug | Floods, landslides on the ghats, umbrella fashion | Weather events, boats |
| Season 5: Utsav | Sep–Nov | Ganesh pandals, Navratri garba nights, Diwali lights and fireworks | City Hall and elections, the full launch city |
| Season 6: Highway | Dec–Jan | The first intercity highway and the second city | Trucks, intercity travel |

**Tools needed:** a server-side event scheduler, remote config, a content calendar, and push notifications for opt-in players. Festival content treats every faith with respect: decorations, music, food and fashion, and never violence tied to a religious event.

## Version 1 scope and feature list

**Realism costs time, so version 1 is a smaller area built to full realism rather than a big area built cheaply.** It covers about 0.75 km² (Terminus Square, Bazaar Lanes and a strip of the Sea Face) for up to 100 players per server, about half the area planned before. A small district that looks and feels real sells the game, and it is also the demo that raises the money for the rest. Tick items off as they ship.

**World**

- [ ] Launch slice from the real-map pipeline, dressed with scanned materials; 6 turf blocks
- [ ] Day-night cycle (1 game day = 4 real hours), real IST date and season; clear, humid haze and monsoon rain
- [ ] NPC traffic and pedestrians with daily routines and rush hours; 3 landmark buildings hand-polished

**Player**

- [ ] Realistic character creator, 3 characters per account
- [ ] Hunger, thirst, energy, hygiene; body-part injuries; first aid and hospital
- [ ] City level, 6 skills, two reputation axes; RTO licence tests

**Jobs and economy**

- [ ] 6 jobs (auto, delivery, vendor, mechanic, police, courier)
- [ ] Real-pegged prices, Cash, Gold, bank, shops, fuel by the litre, servicing, rent, challans
- [ ] Rented rooms and 12 buyable flats

**Crime and law**

- [ ] Police faction, 2 gangs, FIR levels 1–4, evidence (CCTV, witnesses), arrest, bail, jail, safe zones
- [ ] Shop robberies and 1 heist (the jeweller)

**Vehicles and combat**

- [ ] 9 vehicles across 4 classes with realistic physics, deformation, breakdowns and documents
- [ ] Melee, 6 firearms with ballistics, licences, armour

**Social**

- [ ] Proximity voice (18+), text chat, faction radio, phone with its apps, 40 emotes
- [ ] Report, mute, moderation panel, roleplay code

**Business**

- [ ] Gold store, season pass, VIP, starter pack, rewarded ads
- [ ] Analytics, crash reporting, remote config, automatic graphics tiers

**Deliberately not in version 1:** the third gang, medics as a player faction, City Hall, media, courts with player judges, businesses, more heists, helicopters, trains, iOS and other cities. Each one is scheduled in the live-ops table above.
