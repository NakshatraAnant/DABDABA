# Art and UI

## Visual style in one page

**Photorealism grounded in real India: scanned surfaces, realistic people, physically based light and real weather, scaled down gracefully on cheaper phones.** The test is a screenshot from an Ultra phone. A Mumbaikar should mistake it for a photo at a glance, and on a Standard phone it should still read as the same real street.

- **Reference first:** every zone starts from photographs and scans of real places. Shoot your own reference in the launch city (permission where needed) and use Megascans for generic surfaces.
- **Surfaces:** physically based materials from scans. Real wear tells the story: monsoon stains on chawl walls, oil on garage floors, faded paint on old taxis, betel stains on station stairs, kept tasteful.
- **People:** realistic skin, faces and clothing on MetaHuman bodies. Indian faces and body types are the default; crowds look like a real Mumbai crowd, not a stock-photo crowd.
- **Light and colour:** natural, physically based light and a neutral camera-like grade. Humid haze in the day, sodium-orange and LED streetlights at night, and wet reflections in the monsoon. No stylised colour pushing.
- **Density:** wires, signs, stalls, parked bikes, people. Realism in Indian streets comes from layers of real clutter, placed by the PCG tools and tuned by hand.
- **Signs and text:** hand-painted and printed signboards in Devanagari and English for fictional shops. No real brands, no political posters.
- **Never:** misery tourism, poverty used as scenery, or grime that looks dirty instead of lived-in.

## Colour palettes

**Each region gets its own world palette, so a screenshot tells you where you are. The UI keeps one palette everywhere.**

| Region | Key colours | Signature |
| --- | --- | --- |
| Mumbai (launch) | Sea teal, faded chawl pastels, monsoon grey, black-and-yellow taxis | Wet reflections, sodium streetlights |
| Delhi | Brick red, Mughal sandstone, winter haze | Smog-soft distance, marigold markets |
| Rajasthan | Pink sandstone, ochre, indigo doors | Hard sun, long shadows, desert dust |
| South India | Deep greens, temple ochre, sea blue | Coconut palms, laterite red roads |
| East and Northeast | River blues, misty greens, terracotta | Rain-washed hills, tea gardens |

**UI palette:**

| Role | Name | Hex | Use |
| --- | --- | --- | --- |
| Base | Ink | #14161C | Panels, HUD backgrounds (85% opacity) |
| Text | Paper | #F4EFE6 | Text on Ink |
| Primary | Saffron | #F2A33A | Main buttons, selection, Cash; dark text on it |
| Secondary | Teal | #2BB5A8 | Map routes, jobs, friendly players |
| Alert | Siren red | #E5484D | Wanted level, damage, danger |
| Law | Police blue | #4F8DF7 | Police players, police UI |
| Premium | Gold | #E8C547 | Gold currency and VIP only; dark text on it |

Colour never carries meaning alone: wanted level also shows stars, and friend or foe markers also differ in shape.

## Characters and clothing

**Every human is a MetaHuman: one shared skeleton, realistic faces, and mobile levels of detail chosen by the phone's tier.**

- **Creation:** MetaHuman Creator for faces and bodies. Start from Indian-looking presets, then adjust features, skin tone and age. Build 40 NPC faces per city to begin with, and blend them for variety.
- **Bodies:** 4 body types × weight and height, with real proportions. Skin uses the MetaHuman skin shader on High and Ultra and a cheaper version on Standard.
- **Clothes:**
  - Modular slots: top, bottom, footwear, outerwear, head, face, wrist, bag.
  - Garments are made in a cloth tool (for example Marvelous Designer) or bought as scanned garments, then reduced for mobile.
  - The saree and dupatta use cloth simulation on Ultra, and baked animation below that.
- **Clothing range at launch:** 120 items of everyday Indian wear, work uniforms, gang colours and 30 cosmetic store items. Fabric and print realism matters: cotton, khadi, polyester and denim each look different.
- **Animation:**
  - Motion capture is the source. Buy packs, plus a 1–2 day mocap session for Indian-specific movement: namaste, bargaining, auto-driver posture, carrying loads on the head, dancing.
  - AI video-to-motion tools fill gaps, then a person cleans them by hand.
  - Facial animation for story NPCs is captured with an iPhone and MetaHuman Animator.

## Vehicles and environment

**Vehicles are modelled to real-world detail and handle like the real class they're based on. Streets are assembled from scanned materials and photogrammetry of real places.**

**Vehicles:**

- Designs are fictional but believable: real proportions and real mechanical detail, inspired by Indian classics, with invented badges and names.
- Interiors are modelled for first-person driving on High and Ultra: dashboard, meter, mirrors and the auto-rickshaw's fare meter.
- **Damage:** deformable body (Chaos), detachable parts, and dirt and mud that build up with driving and wash off.
- **Sound:** recorded from real engines of the same class: 100cc, 350cc single-cylinder, CNG auto, diesel SUV.
- **Customisation:** paint (with real paint finishes), wheels, stickers, horn, seat covers and number-plate styles within legal formats.

**Environment sources, by priority:**

| Source | Used for |
| --- | --- |
| Your own photogrammetry (RealityScan app, permission where needed) | Signature Indian props: chai carts, autos' interiors, temple steps, chawl doors, hand-painted signs |
| Megascans (free) | Ground, walls, rocks, plants, generic props, decals |
| Generated buildings from the map pipeline | Most facades, dressed with scanned materials and regional kits |
| Hand-made landmarks | 3 in version 1, recognisable but altered |

**Regional kits** (walls, roofs, windows, balconies, shopfronts, signs, props, decals):

- **Version 1:** Mumbai chawl and old residential, Mumbai Art Deco and colonial, market and street props.
- **Later:** modern glass and concrete, docks and industrial, informal housing (shown with dignity and life), Delhi colony and old city, Rajasthan haveli and fort.

Each kit has a style sheet (real dimensions, material swatches, sign rules) so generated, scanned and hand-made pieces match.

## Lighting, time of day, weather and effects

**Physically based sun, sky and weather that follow the real Indian calendar; Ultra phones get the full treatment and Standard phones get a faithful, cheaper version.**

- **Time:** 1 game day = 4 real hours, so an evening session sees both daylight and night. The game date and season follow the real IST calendar.
- **Sun and sky:** a physical sun and sky at Mumbai's real latitude, so sunrise, sunset and shadow angles change through the year. Humidity haze is strongest in summer.
- **Lighting by tier:**
  - **Standard:** a baked sky light with dynamic sun shadows near the player only.
  - **High:** dynamic shadows and screen-space reflections on wet roads.
  - **Ultra:** longer shadows, volumetric fog and light shafts. Lit windows and streetlights stay real lights where it counts.
- **Weather from the real season:**
  - Dry winter haze (Nov–Feb)
  - Summer heat shimmer (Mar–May)
  - The monsoon (Jun–Sep): heavy rain, wet surfaces, puddles that build up, waterlogged low streets that stall small vehicles, and wet-road physics
  - Rare thunderstorms
- **Effects:**
  - Realistic gunfire, muzzle smoke and tyre smoke
  - Exhaust in cold mornings, dust from trucks
  - Festivals: real fireworks and diyas at Diwali, coloured powder that stays on clothes after Holi
- **Camera:** a neutral, filmic grade per tier; subtle lens effects on Ultra; no motion blur by default.

## Asset budgets by quality tier

**Every asset ships with three versions, Standard, High and Ultra, from one high-detail source.** An asset whose lowest version breaks the Standard budget doesn't go in. These are targets to confirm on the test phones in month 3.

| Asset | Standard (LOD0 tris / texture) | High | Ultra |
| --- | --- | --- | --- |
| Player character with clothes | 15k / 1K | 35k / 2K | 70k / 2K + detail maps |
| NPC | 5k / 512 | 12k / 1K | 25k / 1K |
| Two-wheeler | 8k / 1K | 20k / 2K | 40k / 2K |
| Car or auto-rickshaw (with interior on High+) | 15k / 1K | 40k / 2K | 80k / 2K |
| Weapon (in hand) | 4k / 512 | 10k / 1K | 20k / 2K |
| Building facade (generated) | 2k / shared kit | 5k / shared kit | 10k / shared kit + decals |
| Landmark | 30k / 2K | 80k / 2K | 150k / 4K virtual texture |
| Street prop (scanned, reduced) | 500–2k | 2–5k | 5–10k |

**Rules:**

- Textures use ASTC compression and a shared material library (about 20 master materials) so draw calls stay low.
- Megascans and photogrammetry assets are always reduced and re-baked for mobile, never imported raw.
- Tier switching is automatic through device profiles. Artists check all three versions side by side before merging.

## Realistic art pipeline (scan, generate, reduce)

**Real things are scanned or taken from Megascans; AI fills in the long tail; every asset is reduced for phones by hand. Realism comes from real data, not from guessing.**

1. **Capture:** photograph real objects with a phone and turn them into 3D with RealityScan, or pick the Megascans equivalent. Record where and when, and get permission on private property.
2. **Generate the long tail:** for props that are impossible to scan (a specific broken scooter, a stall at an angle), use AI image-to-3D (Meshy, Tripo, Hunyuan3D), always textured with real scanned materials.
3. **Reduce:** retopology and baking in Blender into the three tier versions (Standard, High, Ultra), with UVs, collision and pivots (1 unit = 1 cm in Unreal).
4. **Material:** assign one of the \~20 master materials with the asset's scanned textures.
5. **Engine check:** import with the preset, view it at all three tiers on real phones, then merge.

**People:** MetaHuman for every human. Motion capture and MetaHuman Animator for movement and faces.

**Freelancers:** realistic art needs more skilled hands than stylized art. Budget for a technical artist (reduction, materials, tiers) and a vehicle artist from month 2, plus a mocap day.

**Ownership:** keep a copy of the licence for every scan, Fab asset, AI tool and mocap pack. Record each asset's source in its metadata.

## HUD and UI system, type and icons

**The world is the screen: a thin HUD at the edges, and every menu lives inside the in-game phone.** Mockups of eight key screens (HUD, phone, map, character creator, store, title, health, Kaagaz documents) are on the [Game UI mockups canvas](https://claude.ai/artifact/R6H6HJTdTn53WRyp6aNBrh).

**HUD layout (landscape, 20:9 phone):**

| Position | Element | Notes |
| --- | --- | --- |
| Top-left | Minimap (circle, 180 px), zone name, time and weather | Taps open the full map in the phone |
| Top-centre | FIR level stars (only when wanted) | Siren red, plus pulsing when police are close |
| Top-right | Cash, Gold, phone button, voice indicator | The phone is the one menu button |
| Left half | Virtual joystick (appears where the thumb lands) | One-thumb driving mode puts steer and throttle together |
| Bottom-centre | Context button (Enter, Talk, Buy, Arrest), health and armour arc | Only one context action at a time |
| Right half | Camera drag, Fire, Aim, Jump/brake, Sprint, Weapon wheel | The layout changes between on foot and in a vehicle |
| Edges | Job task card, notifications, push-to-talk | Fade after 4 seconds |

**Realistic HUD rules:**

- **Health is shown on the body:** the HUD has no health bar by default. A small body silhouette shows injured parts (bleeding, fracture), and the screen shows pain, blur and breathing.
- **Readings come from the vehicle:** speed, gear and fuel are read off the vehicle's own dashboard in first-person, with a compact strip in third-person.
- **Immersive mode** hides everything except the context button. Many roleplay players will choose it.
- **Notifications arrive on the phone:** challans, messages and job offers come as phone notifications, as in real life.

**The phone (opens over the game, which keeps running):** home screen with app icons for Map, Jobs, Bank, Messages, Contacts, Chirp, Camera, Store, Faction and Settings. Apps use the UI palette on a dark phone theme. Players can change the wallpaper with an item from the cosmetic store.

**Type:**

- **Headings:** Teko, a condensed display face with Devanagari and Latin.
- **Body and UI:** Mukta, which also covers both scripts.
- Both are open-source (SIL OFL) and bundled in the build.
- Minimum sizes are 14 pt for body text and 12 pt for labels.

**Icons:**

- One line-icon set at a 24 px grid and 2 px stroke, filled when active.
- Every icon has a text label the first time it appears.
- Job, faction and shop map markers use distinct shapes, not only colours.

## Accessibility

**Accessibility settings are in version 1, because they also help players on small screens and in noisy places.**

- [ ] Text size: 3 steps (100%, 125%, 150%)
- [ ] Subtitles for all NPC speech, with speaker names
- [ ] Colour-blind modes (protanopia, deuteranopia, tritanopia) for map markers and the HUD; shapes back up every colour
- [ ] Control remapping and resizing; one-thumb driving; adjustable aim assist
- [ ] Haptics on/off; screen-shake slider; camera sensitivity
- [ ] Visual cues for important sounds: sirens, gunfire direction, a voice-chat speaker icon
- [ ] Text chat with quick phrases for players who can't or don't want to use voice
- [ ] Battery saver: 30 fps cap and reduced effects
