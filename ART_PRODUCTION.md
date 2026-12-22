# Art production plan

<!-- Written by Tools/DataBuild from data/art_plan.json. Change that file, then run node Tools/DataBuild/build.mjs. -->

**All launch art costs about ₹58.8 lakh, which is ₹8.8 lakh more than the ₹50.0 lakh budget.** The First set alone needs ₹50.0 lakh. Both figures include a 15% reserve. Servers, lawyers, historians, test phones and marketing are not in them, so the budget does not cover everything as planned.

Ways to close the gap:

| Choice | Saves about |
| --- | ---: |
| Release Quit India as the first chapter after launch, not at launch | ₹3,77,000 |
| Dress the six zones yourself with the PCG tools | ₹2,10,000 |
| Order the Second set only after the closed test | ₹7,73,400 |

My advice is the first and the third. Kalinga alone shows what the history chapters are.

**These prices are my estimates, not quotes.** Public pay figures for 3D artists in India differ several times over, and I found only one public price for a day of motion capture (₹30,000, without clean-up). Get three quotes for each large item before you commit.

| Part | Cost |
| --- | ---: |
| First: needed for the Prologue, Act 1, both chapters and the photo-match test | ₹43,43,700 |
| Second: needed before launch, after the first set works on phones | ₹7,73,400 |
| Reserve, 15% | ₹7,67,565 |
| **Launch total** | **₹58,84,665** |
| After launch, without the levels and people of the other 11 chapters | ₹4,58,800 |

| Launch cost by source | Cost |
| --- | ---: |
| Fab or Megascans | ₹7,95,500 |
| Street scan | ₹4,94,200 |
| MetaHuman | ₹3,10,000 |
| Artist | ₹29,66,400 |
| Recorded | ₹5,51,000 |

## How to work

1. **Make one corner first.** Finish 50 metres of Bazaar Lanes with one stall, one chawl front, the auto and five people. Check it on three phones and against its photo before ordering anything else.
2. **Then go zone by zone:** Bazaar Lanes, Chawl Blocks, Terminus Square, Business Strip, Sea Face, Harbour Docks. This follows the story.
3. **Then the chapters.** Order Kalinga and Quit India art only after the historians have signed the scripts.
4. **The Second set comes last.** The story and the photo-match test do not need it.

## Rules for every asset

- No real brands, car designs, police badges, State Emblem, readable number plates or faces of passers-by.
- Use the exact asset names in the manual steps. The game finds assets by path.
- Keep the licence, the source and the date of each asset. Keep a signed agreement with each artist and actor that gives DABDABA all rights.
- Buy nothing on Fab without the founder's yes. **Check the price of Megascans first:** the design documents call it free, but Epic has charged for parts of it since 2025.
- The PBR check (`Tools/LookCheck`) must pass before an asset is merged.

## Every street

₹1,83,700

| Asset | Number | Source | What to search, scan or order | Limits: Standard / High / Ultra | Order | Cost |
| --- | ---: | --- | --- | --- | --- | ---: |
| City surfaces: roads, stone, plaster, tin, iron, wood, cloth, tiles, glass, car paint | 39 | Fab or Megascans | Megascans: asphalt cracked, concrete stained, plaster damaged, corrugated metal, rusted steel. Scan black basalt, Kota stone, mosaic tile, damp chawl plaster and hand-painted walls | Textures 512 / 1K / 2K | First | ₹70,200 |
| Street lamp, electric pole, traffic signal, bollard | 4 | Street scan | Street scan; leave out any municipal mark | 2k / 5k / 10k triangles; 1K / 1K / 2K | First | ₹14,000 |
| Decals: potholes, patches, stains, posters, rain streaks, road wear | 24 | Fab or Megascans | Fab: road damage decals, leak stain decals. Posters painted with fictional text | Textures 256 / 512 / 1K | First | ₹16,800 |
| Trees and low plants: gulmohar, peepal, palm, shrub, grass | 5 | Fab or Megascans | Fab: royal poinciana, sacred fig, fan palm, tropical shrub, grass tuft | 2k / 5k / 10k triangles; 1K / 1K / 2K | First | ₹20,000 |
| Roof water tank, blue tarpaulin, wall signboard frame | 3 | Street scan | Street scan of a black tank and a tied tarpaulin; plain frame for signs | 2k / 5k / 10k triangles; 1K / 1K / 2K | First | ₹9,000 |
| Painted shop signs in Devanagari, Latin and Urdu | 24 | Artist | A sign painter's own lettering of the fictional names in clutter.json | Textures 256 / 512 / 1K | First | ₹28,800 |
| Litter: leaves, paper, stones | 3 | Fab or Megascans | Megascans: dry leaves, crumpled paper, gravel | 2k / 5k / 10k triangles; 1K / 1K / 2K | Second | ₹2,400 |
| Rooftop hoarding and eight fictional advertisements | 9 | Artist | Illustrator; names from fictional_brands.json, never close to a real brand | Textures 256 / 512 / 1K | Second | ₹22,500 |

## Terminus Square

₹3,04,000

| Asset | Number | Source | What to search, scan or order | Limits: Standard / High / Ultra | Order | Cost |
| --- | ---: | --- | --- | --- | --- | ---: |
| Landmark: the Grand Terminus, with concourse and Platform 1 | 1 | Artist | Original design in the Victorian Gothic style. Do not copy or scan the real station | 30k / 80k / 150k triangles; 2K / 2K / 4K | First | ₹1,80,000 |
| Colonial building kit: arcade, window, corner, carved trim | 4 | Street scan | Scan plain basalt blocks and cornices on private buildings with consent; Fab: gothic arch window | 2k / 5k / 10k triangles; shared kit textures | First | ₹36,000 |
| Station props: trunk, news stand, bench, porter trolley, ticket window, departure board | 6 | Street scan | Scan a trunk and a news stand; Fab: railway bench, luggage trolley | 2k / 5k / 10k triangles; 1K / 1K / 2K | First | ₹18,000 |
| Local train, standing at the platform, with doorway interior | 1 | Artist | Fictional livery and numbers | 30k / 80k / 150k triangles; 2K / 2K / 4K | First | ₹70,000 |

## Bazaar Lanes

₹1,13,500

| Asset | Number | Source | What to search, scan or order | Limits: Standard / High / Ultra | Order | Cost |
| --- | ---: | --- | --- | --- | --- | ---: |
| Market building kit: shopfront, upper floor, corner | 3 | Street scan | Scan shutters, plinths and wooden shopfronts | 2k / 5k / 10k triangles; shared kit textures | First | ₹27,000 |
| Stalls and loads: cart, tarpaulin stall, handcart, sacks, bale, basket, crate, stool | 9 | Street scan | Street scan of a chai cart, handcart and gunny sacks | 2k / 5k / 10k triangles; 1K / 1K / 2K | First | ₹31,500 |
| Goods on stalls: fruit, spices, cloth, brass, toys, bangles | 20 | Street scan | Scan heaps at a market; Fab: fruit pile, spice, fabric roll | 2k / 5k / 10k triangles; 1K / 1K / 2K | First | ₹30,000 |
| Tea stall and lane of the sealed house, with its back wall | 1 | Artist | Story set for Act 1, built from the market kit | Street prop budget for each piece, 60 draw calls at most | First | ₹25,000 |

## Chawl Blocks

₹1,50,200

| Asset | Number | Source | What to search, scan or order | Limits: Standard / High / Ultra | Order | Cost |
| --- | ---: | --- | --- | --- | --- | ---: |
| Chawl building kit: ground floor, shared gallery, corner, railings, stairs | 5 | Street scan | Scan railings, doors and damp walls with the residents' consent | 2k / 5k / 10k triangles; shared kit textures | First | ₹45,000 |
| Courtyard props: laundry line, clothes line, bucket, water drum, gas cylinder, bicycle, broom, pot plant, brick wicket | 9 | Street scan | Street scan; cover any maker's name | 2k / 5k / 10k triangles; 1K / 1K / 2K | First | ₹25,200 |
| Shanta Tai's mess and the hero's upstairs room, with the tin trunk | 2 | Street scan | Scan steel plates, stove, cot and trunk; assemble as story sets | Street prop budget for each piece, 60 draw calls at most | First | ₹44,000 |
| Rented room and flat: one layout each, with furniture | 2 | Fab or Megascans | Fab: Indian interior, steel cupboard, ceiling fan, cot | Street prop budget for each piece, 60 draw calls at most | Second | ₹36,000 |

## Sea Face

₹1,17,000

| Asset | Number | Source | What to search, scan or order | Limits: Standard / High / Ultra | Order | Cost |
| --- | ---: | --- | --- | --- | --- | ---: |
| Landmark: the Art Deco row | 1 | Artist | Put together from the Deco kit, with original details | 30k / 80k / 150k triangles; 2K / 2K / 4K | First | ₹45,000 |
| Art Deco building kit: ground, balcony, curved corner | 3 | Artist | Modelled from photos; plaster from the shared surfaces | 2k / 5k / 10k triangles; shared kit textures | First | ₹27,000 |
| Promenade: tetrapod, bench, bin, sea wall, balloon seller's stand | 5 | Street scan | Scan one tetrapod from land at low tide, and a bench | 2k / 5k / 10k triangles; 1K / 1K / 2K | First | ₹15,000 |
| Sea: surface, foam line and distant skyline cards | 1 | Artist | Unreal Water for High and Ultra, a simple animated plane for Standard | 300 / 1,000 / 3,000 particles on screen | First | ₹30,000 |

## Harbour Docks

₹98,400

| Asset | Number | Source | What to search, scan or order | Limits: Standard / High / Ultra | Order | Cost |
| --- | ---: | --- | --- | --- | --- | ---: |
| Warehouse kit: wall, door, corner | 3 | Fab or Megascans | Fab: old warehouse modular, corrugated wall, sliding door | 2k / 5k / 10k triangles; shared kit textures | First | ₹18,000 |
| Dock props: container, fish crate, float, ice box, net pile, oil drum, pallets, rope | 8 | Fab or Megascans | Fab: shipping container, fishing net, oil drum, pallet stack, rope coil | 2k / 5k / 10k triangles; 1K / 1K / 2K | First | ₹14,400 |
| Two fishing boats and one rusted crane | 3 | Artist | Fictional boat names; plain flags, never a national flag used as decoration | 15k / 40k / 80k triangles; 1K / 2K / 2K | First | ₹66,000 |

## Business Strip

₹2,03,200

| Asset | Number | Source | What to search, scan or order | Limits: Standard / High / Ultra | Order | Cost |
| --- | ---: | --- | --- | --- | --- | ---: |
| Office kit: glass floor, lobby, corner | 3 | Fab or Megascans | Fab: modular glass office, lobby entrance | 2k / 5k / 10k triangles; shared kit textures | First | ₹18,000 |
| Story rooms: hospital ward, records office, advocate's chamber, museum laboratory | 4 | Fab or Megascans | Fab: hospital ward, old office, archive shelves, law books | Street prop budget for each piece, 60 draw calls at most | First | ₹88,000 |
| Planter, cash machine kiosk, road divider, security cabin | 4 | Fab or Megascans | Fab: concrete planter, ATM kiosk. Use fictional bank names only | 2k / 5k / 10k triangles; 1K / 1K / 2K | Second | ₹7,200 |
| Service rooms: police station, jail, bank, RTO office with test yard, garage | 5 | Fab or Megascans | Fab: office interior, workshop, jail cell. Fictional crests only | Street prop budget for each piece, 60 draw calls at most | Second | ₹90,000 |

## Family house and safe places

₹1,60,000

| Asset | Number | Source | What to search, scan or order | Limits: Standard / High / Ultra | Order | Cost |
| --- | ---: | --- | --- | --- | --- | ---: |
| The family house: veranda, carved brackets, tiled roof, rooms, tulsi planter | 1 | Street scan | Scan a wooden house with the owner's written consent, then change its plan and details | 30k / 80k / 150k triangles; 2K / 2K / 4K | First | ₹1,10,000 |
| The Bahi, brass key, copper plate and letters | 4 | Artist | Close-up props; the writing comes from the game's own fonts | 4k / 10k / 20k triangles; 512 / 1K / 2K | First | ₹32,000 |
| Places of worship kit, plain and shared by every faith | 2 | Artist | Simple lime-washed walls. No figure of worship and no copied building. Always a safe zone | 2k / 5k / 10k triangles; shared kit textures | Second | ₹18,000 |

## Characters

₹3,61,500

| Asset | Number | Source | What to search, scan or order | Limits: Standard / High / Ultra | Order | Cost |
| --- | ---: | --- | --- | --- | --- | ---: |
| Player base: 4 body types, 24 face presets, 12 skin tones, skin with sweat and rain | 1 | MetaHuman | MetaHuman Creator, then an artist sets the sliders in appearance.json | 15k / 35k / 70k triangles; 1K / 2K / 2K | First | ₹90,000 |
| Crowd faces | 40 | MetaHuman | MetaHuman Creator: Indian faces aged 18 to 80, mostly medium to deep brown skin. Never the face of a real person | 5k / 12k / 25k triangles; 512 / 1K / 1K | First | ₹80,000 |
| Story cast of the Prologue and Act 1 | 14 | MetaHuman | Dadi, Shanta Tai, Pinto, Rathore, Topi, Dr. Iyer, Shaikh, Sona, Kalra, nurse, clerk, guard, hawker, passenger | 5k / 12k / 25k triangles; 512 / 1K / 1K | First | ₹98,000 |
| Hair, beards and moustaches | 14 | Fab or Megascans | Fab: MetaHuman hair cards; a long braid and low bun made by an artist | 5k / 12k / 25k triangles; 512 / 1K / 1K | First | ₹56,000 |
| Far crowd: simple walkers and flat cards | 8 | Artist | Made from finished crowd people | 800 triangles, 256 texture; cards 2 triangles | First | ₹24,000 |
| Tattoos and the family mark atlas | 9 | Artist | Original drawings | Textures 256 / 512 / 1K | Second | ₹13,500 |

## Clothing

₹1,94,000

| Asset | Number | Source | What to search, scan or order | Limits: Standard / High / Ultra | Order | Cost |
| --- | ---: | --- | --- | --- | --- | ---: |
| Everyday wear: T-shirt, kurta, office shirt, saree, salwar set, jeans, pyjama, chappals, sneakers, cap, helmet, umbrella | 12 | Artist | Cloth tool, with cotton and denim scans. Colours and prints are variants | Inside the character budget | First | ₹96,000 |
| Uniforms: police, traffic police, ambulance, nurse, porter, guard, dabba carrier, fisher | 8 | Artist | Fictional badges. Must not match any real force | Inside the character budget | First | ₹56,000 |
| Store outfits for the opening season | 6 | Artist | Raincoat, hoodie, office, saree, kurta, cricket whites. The rest come with the season that sells them | Inside the character budget | Second | ₹42,000 |

## Vehicles

₹5,94,000

| Asset | Number | Source | What to search, scan or order | Limits: Standard / High / Ultra | Order | Cost |
| --- | ---: | --- | --- | --- | --- | ---: |
| Autorickshaw with interior and fare meter | 1 | Artist | Scan a seat and dashboard for detail; the body is an original design | 15k / 40k / 80k triangles; 1K / 2K / 2K | First | ₹80,000 |
| Commuter bike and scooter | 2 | Artist | Original designs, with dent shapes | 8k / 20k / 40k triangles; 1K / 2K / 2K | First | ₹90,000 |
| Hatchback, with interior | 1 | Artist | Original design | 15k / 40k / 80k triangles; 1K / 2K / 2K | First | ₹70,000 |
| Stickers, garland, lemon-and-chilli charm, roof fringe | 10 | Artist | Original sticker art; scan a garland and the charm | Textures 256 / 512 / 1K | First | ₹18,000 |
| Cruiser and sports bike | 2 | Artist | Original designs, sharing wheels, engine and controls with the commuter bike | 8k / 20k / 40k triangles; 1K / 2K / 2K | Second | ₹56,000 |
| Ambulance, on a shared van base | 1 | Artist | Original design; interior at the back only | 15k / 40k / 80k triangles; 1K / 2K / 2K | Second | ₹40,000 |
| Sedan and SUV, with interiors | 2 | Artist | Original designs, sharing interiors with the hatchback and the jeep | 15k / 40k / 80k triangles; 1K / 2K / 2K | Second | ₹80,000 |
| Traffic only: taxi, city bus, painted lorry | 3 | Artist | No interior. Each needs a row in vehicles.json first | 15k / 40k / 80k triangles; 1K / 2K / 2K | Second | ₹90,000 |
| Police jeep, with interior | 1 | Artist | Original design; fictional police marks | 15k / 40k / 80k triangles; 1K / 2K / 2K | Second | ₹70,000 |

## Weapons

₹90,000

| Asset | Number | Source | What to search, scan or order | Limits: Standard / High / Ultra | Order | Cost |
| --- | ---: | --- | --- | --- | --- | ---: |
| Police set: lathi, service pistol, service carbine | 3 | Artist | Fictional designs | 4k / 10k / 20k triangles; 512 / 1K / 2K | First | ₹30,000 |
| Cricket bat, compact pistol, revolver, shotgun, SMG, armour vest | 6 | Artist | Fictional designs | 4k / 10k / 20k triangles; 512 / 1K / 2K | Second | ₹60,000 |

## Animation

₹3,96,600

| Asset | Number | Source | What to search, scan or order | Limits: Standard / High / Ultra | Order | Cost |
| --- | ---: | --- | --- | --- | --- | ---: |
| Walking, running, climbing, driving and riding base set | 1 | Fab or Megascans | Unreal Game Animation Sample (free with Unreal); Fab: motorcycle riding, car driving | 30 frames a second, compressed; far people share | First | ₹40,000 |
| Motion capture, two days: daily life, auto posture, head loads, bargaining, jobs, police work, crowd idles and emotes | 2 | Recorded | Studio in Mumbai or Hyderabad; actors sign a release | 30 frames a second, compressed; far people share | First | ₹1,50,000 |
| Clean-up of captured clips, 40 emotes included | 94 | Artist | Animator; the clips are the priority 1 mocap rows of data/tables/animations.json and emotes.json | 30 frames a second, compressed; far people share | First | ₹1,12,800 |
| Clean-up of the captured clips needed later | 19 | Artist | Animator; the priority 2 and 3 mocap rows of data/tables/animations.json, captured on the same two days | 30 frames a second, compressed; far people share | Second | ₹22,800 |
| Faces for the spoken lines of the story | 94 | Recorded | MetaHuman Animator with an iPhone, filmed in the voice sessions | 30 frames a second, compressed; far people share | Second | ₹47,000 |
| Combat, injury, arrest and weapon handling | 30 | Fab or Megascans | Fab: pistol and rifle pack, melee pack, injured walk; the clip list is data/tables/animations.json (pack combat) | 30 frames a second, compressed; far people share | Second | ₹24,000 |

## Effects and colour

₹78,000

| Asset | Number | Source | What to search, scan or order | Limits: Standard / High / Ultra | Order | Cost |
| --- | ---: | --- | --- | --- | --- | ---: |
| Rain, ground splashes, spray behind wheels, roof drips | 4 | Artist | Niagara; parameters are in docs/manual/M13_look.md | 300 / 1,000 / 3,000 particles on screen | First | ₹32,000 |
| Colour tables: seven kinds of light and two launch chapters | 9 | Artist | Graded against the photo-match photos | 32 x 32 x 32 table | First | ₹18,000 |
| Muzzle flash, bullet marks, tyre smoke, exhaust, dust, sparks, kitchen steam, fire and smoke | 8 | Fab or Megascans | Fab: realistic muzzle flash Niagara, tyre smoke, fire and smoke | 300 / 1,000 / 3,000 particles on screen | First | ₹28,000 |

## Sound and music

₹2,80,000

| Asset | Number | Source | What to search, scan or order | Limits: Standard / High / Ultra | Order | Cost |
| --- | ---: | --- | --- | --- | --- | ---: |
| City background for six zones, by day, night and rain | 18 | Recorded | Record on the scan walks with a field recorder. No private talk that can be understood | 48 kHz masters, compressed for phones; 32 sounds at once | First | ₹36,000 |
| Engines and horns: 100 cc, scooter, 350 cc, CNG auto, petrol car, diesel | 6 | Recorded | Hire each vehicle for an hour; idle, pull, high speed, horn | 48 kHz masters, compressed for phones; 32 sounds at once | First | ₹42,000 |
| Footsteps, doors, cloth, weapons, rain, phone and interface sounds | 120 | Fab or Megascans | Fab or Freesound (CC0 only): footsteps concrete, shutter door, rain on tin | 48 kHz masters, compressed for phones; 32 sounds at once | First | ₹30,000 |
| Crowd voices in Hindi, Marathi, Gujarati and Urdu, and train announcements | 8 | Recorded | Voice group in a studio; general talk with no names | 48 kHz masters, compressed for phones; 32 sounds at once | First | ₹40,000 |
| The family lullaby: tune and the three launch versions | 3 | Artist | A composer's original tune, with written rights | 48 kHz masters, compressed for phones; 32 sounds at once | First | ₹60,000 |
| Music: title, tension, chase, city and one theme for each chapter | 6 | Artist | Original music, all rights bought | 48 kHz masters, compressed for phones; 32 sounds at once | First | ₹72,000 |

## Voice

₹2,36,000

| Asset | Number | Source | What to search, scan or order | Limits: Standard / High / Ultra | Order | Cost |
| --- | ---: | --- | --- | --- | --- | ---: |
| The hero in four voices, 35 lines each | 4 | Recorded | Two women and two men, in Hindi | 48 kHz masters, compressed for phones; 32 sounds at once | First | ₹48,000 |
| The other 15 speakers of the Prologue and Act 1, 59 lines | 15 | Recorded | Eight to ten actors can cover all of them | 48 kHz masters, compressed for phones; 32 sounds at once | First | ₹60,000 |
| Kalinga and Quit India, 74 lines | 14 | Recorded | Record only after the historians have signed the scripts | 48 kHz masters, compressed for phones; 32 sounds at once | First | ₹56,000 |
| Studio, director and editing | 6 | Recorded | Six studio days | 48 kHz masters, compressed for phones; 32 sounds at once | First | ₹72,000 |

## Interface art

₹1,02,500

| Asset | Number | Source | What to search, scan or order | Limits: Standard / High / Ultra | Order | Cost |
| --- | ---: | --- | --- | --- | --- | ---: |
| Title picture | 1 | Artist | Rendered from the finished game, then graded | Up to 1K, shared sheets | First | ₹12,000 |
| Bahi page papers | 7 | Street scan | Scan blank old paper, palm leaf and birch bark, or paint them. No writing | Up to 1K, shared sheets | First | ₹17,500 |
| Icons for the HUD, the phone apps and items | 90 | Artist | One set, following docs/04_Art_and_UI.md | Up to 1K, shared sheets | First | ₹45,000 |
| Fonts for interface and Bahi | 7 | Fab or Megascans | Google Fonts, Noto family, free under the Open Font Licence | Up to 1K, shared sheets | First | ₹0 |
| Phone wallpapers and home decorations | 14 | Artist | The names are in store.json and campaign.json | Up to 1K, shared sheets | Second | ₹28,000 |

## Chapter: Kalinga (261 BCE) and Dhauli today

₹3,12,500

| Asset | Number | Source | What to search, scan or order | Limits: Standard / High / Ultra | Order | Cost |
| --- | ---: | --- | --- | --- | --- | ---: |
| The plain by the Daya river, with the rock at Dhauli as it is today | 1 | Artist | Elevation data and photos. Scan the rock only with ASI permission; until then model it | Street prop budget for each piece, 60 draw calls at most | First | ₹90,000 |
| Camp, palisade, carts, banners, cooking fires | 10 | Artist | Fab: wooden palisade, ox cart, clay pots. Historians approve each | 2k / 5k / 10k triangles; 1K / 1K / 2K | First | ₹40,000 |
| Armies: Mauryan and Kalinga soldiers' clothing and two kinds of shield | 6 | Artist | From Bharhut and Sanchi reliefs, with a historian | Inside the character budget | First | ₹54,000 |
| Spear, bamboo bow, broad sword | 3 | Artist | Checked by a historian | 4k / 10k / 20k triangles; 512 / 1K / 2K | First | ₹24,000 |
| People: Ashoka, commander, Naga, captain, a woman of Kalinga, guide | 6 | MetaHuman | The player's ancestor is made from the player's own face | 5k / 12k / 25k triangles; 512 / 1K / 1K | First | ₹42,000 |
| Elephant and horse, with riders' gear | 2 | Fab or Megascans | Fab: Asian elephant animated, horse animated | 15k / 40k / 80k triangles; 1K / 2K / 2K | First | ₹40,000 |
| History fighting, marching, riding, rowing and carrying the wounded, for every chapter | 15 | Fab or Megascans | Fab: spear, shield, sword, bow, musket and cannon crew animations; grief and the scribe are captured on the mocap days; the list is data/tables/animations.json (pack history) | 30 frames a second, compressed; far people share | First | ₹22,500 |

## Chapter: Quit India Radio (Bombay, 1942)

₹3,77,000

| Asset | Number | Source | What to search, scan or order | Limits: Standard / High / Ultra | Order | Cost |
| --- | ---: | --- | --- | --- | --- | ---: |
| 1942 streets: period shopfronts, gas lamps, posters, tram, the maidan | 1 | Artist | Built from the colonial, Deco and chawl kits. Posters use text checked by historians | Street prop budget for each piece, 60 draw calls at most | First | ₹90,000 |
| Two secret radio rooms and the repair shop | 3 | Artist | Fab: 1940s radio, valve, morse key, wooden desk | Street prop budget for each piece, 60 draw calls at most | First | ₹60,000 |
| Transmitter, gramophone, tiffin carrier, vegetable basket, newspapers, whistle | 6 | Street scan | Scan real old pieces from a collector, with consent | 2k / 5k / 10k triangles; 1K / 1K / 2K | First | ₹27,000 |
| Period clothing: khadi kurta, khadi saree, school frock, police khaki | 4 | Artist | From dated photos | Inside the character budget | First | ₹32,000 |
| People: Usha Mehta, Aruna Asaf Ali, Gandhi, Jhaveri, Khakhar, Printer, Madhav, shopkeeper, lookout, constable, officer | 11 | Artist | MetaHuman base shaped from archive photos. A lawyer checks the use of each real person first | 5k / 12k / 25k triangles; 512 / 1K / 1K | First | ₹99,000 |
| Kamla, aged twelve | 1 | Artist | MetaHuman Creator makes adults, so this body is a commission. She is never shown hurt | 15k / 35k / 70k triangles; 1K / 2K / 2K | First | ₹45,000 |
| Period cars: police van and tram traffic | 2 | Fab or Megascans | Fab: 1940s van, vintage tram, with marks removed | 15k / 40k / 80k triangles; 1K / 2K / 2K | Second | ₹24,000 |

## People and tools for the whole production

₹7,65,000

| Asset | Number | Source | What to search, scan or order | Limits: Standard / High / Ultra | Order | Cost |
| --- | ---: | --- | --- | --- | --- | ---: |
| Technical artist, part time: tiers, materials, import, checks on phones | 8 | Artist | Eight months |  | First | ₹3,60,000 |
| Level dressing of the six zones | 6 | Artist | Environment artist, about three weeks a zone |  | First | ₹2,10,000 |
| Fab purchases | 1 | Fab or Megascans | An upper limit for paid assets. Each purchase needs the founder's yes |  | First | ₹1,50,000 |
| Scan kit and permissions | 1 | Street scan | See SCAN_PLAN.md. Fees for protected monuments are not included |  | First | ₹45,000 |

## After launch

₹4,58,800

| Asset | Number | Source | What to search, scan or order | Limits: Standard / High / Ultra | Order | Cost |
| --- | ---: | --- | --- | --- | --- | ---: |
| Colour tables of 11 eras | 11 | Artist | One with each chapter | 32 x 32 x 32 table | After launch | ₹22,000 |
| Lullaby in 11 more versions | 11 | Artist | One with each chapter | 48 kHz masters, compressed for phones; 32 sounds at once | After launch | ₹1,32,000 |
| Period clothing | 11 | Artist | The cos_period rows in appearance.json | Inside the character budget | After launch | ₹88,000 |
| Surfaces of the other eras | 19 | Fab or Megascans | Megascans: red sandstone, laterite, river mud, salt flat, hill grass | Textures 512 / 1K / 2K | After launch | ₹22,800 |
| Store outfits for later seasons | 8 | Artist | Each is finished before its season in store.json | Inside the character budget | After launch | ₹56,000 |
| Festivals: fireworks, diyas, gulal | 3 | Artist | Niagara | 300 / 1,000 / 3,000 particles on screen | After launch | ₹18,000 |
| Landmark: the Municipal Headquarters | 1 | Artist | Original design, outside only. Until then the colonial kit stands here | 30k / 80k / 150k triangles; 2K / 2K / 4K | After launch | ₹90,000 |
| Street animals: dog, cow, cat, crow, gull | 5 | Fab or Megascans | Fab: Indian street dog, zebu cow, crow, with animation | 5k / 12k / 25k triangles; 512 / 1K / 1K | After launch | ₹30,000 |
