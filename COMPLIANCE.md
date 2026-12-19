# Compliance checklist

The legal and compliance checklist from `docs/02_Technical_design.md`, turned into tracked items with where each is implemented. **These are planning notes, not legal advice. A lawyer must review this file, the privacy policy and the store answers before the soft launch.**

Status: **Built** = implemented in this repository; **Founder** = an action only you can do (see MANUAL_STEPS.md); **Lawyer** = needs legal review.

## Age rating and age checks

| Item | Status | Where |
| --- | --- | --- |
| Honest IARC questionnaire in the Play Console | Founder | `legal/IARC_ANSWERS.md` gives the answers |
| In-game ads no more mature than the game | Built | Rewarded ads only, no banners; ad content rating set to "Teen" max in AdMob (`legal/IARC_ANSWERS.md`, MANUAL_STEPS.md) |
| Age asked at sign-up | Built | Age gate screen (UI) → `account_bootstrap` stores birth year |
| Proximity voice only for verified 18+ | Built | `bVoiceEligible` from Play age signals (D-035); voice provider refuses otherwise |
| Google's proof-of-age for mature downloads (rolling out 2027) | Founder | Plan a smaller top of funnel; nothing to build in the game |
| IS 19690:2026 label format on the store page and in ads | Founder + Lawyer | `legal/STORE_LISTING.md` includes the label block to fill |

## Online Gaming Act (PROGA) and the 2026 Rules

| Item | Status | Where |
| --- | --- | --- |
| No real-money games, no cash-out, no betting | Built | Gold never converts to Cash or money; no withdrawal path exists (`Server/nakama` ledger, `data/tables/store.json` rules, DataBuild validation) |
| No paid loot boxes or random paid rewards | Built | Store sells fixed items only; validation rejects random paid rewards |
| Real-money trading banned and detected | Built | Trade caps, level gates, ledger logging, bans (`Server/nakama`) |
| Time limits | Built | `account_set_limits`, daily playtime heartbeat. Accounts are 18+, so there is no parental PIN (D-803) |
| Tournaments with prizes count as esports and need registration | Founder | None in v1; do not add prize events without registration |
| Registration optional for social games | Lawyer | Confirm the game qualifies as a social game |
| India-hosted data and log retention | Built + Founder | Nakama, Postgres, game servers and clip storage in Mumbai region (deploy configs); confirm hosting contracts |

## Maps

| Item | Status | Where |
| --- | --- | --- |
| OpenStreetMap attribution on the map screen and in credits | Built | Map app footer, `Credits.md`, `Tools/MapPipeline` attribution stage |
| Supply OSM data / derivative database on request | Built + Founder | Procedure in `Tools/MapPipeline/README.md`; you answer requests |
| Never draw India's national boundary (no Survey of India check done yet) | Built | Map pipeline boundary guard fails the build on admin boundaries; in-game map shows only visitable cities and corridors; history map draws no borders |

## Brands, emblems, people and history

| Item | Status | Where |
| --- | --- | --- |
| No real logos, car designs, police insignia, State Emblem | Built | Fictional names in all data tables (D-036); art briefs in MANUAL_STEPS.md |
| No real politicians, celebrities or criminals as characters | Built | Cast is fictional (docs/03); name filter blocks real public figures |
| History missions follow the sensitivity rules | Built | `DabdabaRules` history rules + tests over all 128 dataset rows; mission validation |
| Medium/High sensitivity missions get legal review against BNS 196 and 299 plus community readers | Lawyer | Flag on each mission row (`review_required`) |
| ASI / DGCA permissions before scanning monuments | Founder | Use public reference photos for modelling only until permitted |

## Data protection (DPDP Act 2023)

| Item | Status | Where |
| --- | --- | --- |
| Privacy policy | Lawyer | Draft in `legal/PRIVACY_POLICY.md` |
| Play data safety form | Founder | Answers in `legal/PLAY_DATA_SAFETY.md` |
| Consent before analytics, crash reporting and personalised ads | Built | Consent screen; Firebase collection disabled until consent (Platform subsystems) |
| List of everything collected | Built | `legal/DATA_INVENTORY.md` |
| In-game data download and delete | Built | `account_export_data`, `account_delete_request` (Settings > Privacy) |
| Voice not recorded; report clips deleted after 30 days | Built | D-044; clip storage cleanup job |
| Children's data (under 18) | Built + Lawyer | Accounts are 18+ (D-803): too young at sign-up saves nothing, and an under-18 signal from Play closes the account. Ask the lawyer whether a typed birth year is enough |

## Music, voices and assets

| Item | Status | Where |
| --- | --- | --- |
| Written licence for every track and voice actor | Founder | Keep licences in a private folder; never commit contracts |
| Terms of every AI tool used for assets | Founder | Record per asset in its metadata (docs/04) |
| Fonts (Teko, Mukta) under SIL OFL | Built | OFL notices in `Credits.md` |
| Unreal Engine EULA (5% royalty above $1M) and MetaHuman licence | Founder | Accept in the Epic launcher |

## Payments

| Item | Status | Where |
| --- | --- | --- |
| Google Play Billing only for digital goods | Built | `OnlineSubsystemGooglePlay` purchase flow + `iap_validate` |
| Server-side receipt checks; refunds revoke items | Built | `Server/nakama` purchases module |
| GST on in-app purchases | Lawyer | Google acts as the merchant of record for Play purchases in India; confirm your obligations |
