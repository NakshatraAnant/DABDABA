# Data inventory

Everything the game collects, why, where it is stored and for how long. This list is the source for the privacy policy, the Play data safety form and DPDP Act consent (docs/02_Technical_design.md, "Anti-cheat, security and privacy"; CLAUDE.md legal rules). Anything not on this list must not be collected; adding a new kind of personal data is a founder decision (CLAUDE.md hard stop).

Storage location: all servers in India (Mumbai region): Nakama + PostgreSQL, Edgegap game servers, report-clip storage. Firebase services process data under Google's terms; set the Firebase project's data location and retention as in MANUAL_STEPS.md.

| # | Data | Example | Collected by | Purpose | Legal basis (DPDP) | Retention | Shared with |
| --- | --- | --- | --- | --- | --- | --- | --- |
| 1 | Account identifier | Nakama user id, Google Play Games player id, device id for guests | Nakama | Sign-in, saving progress | Necessary to provide the game | Until account deletion (7-day grace period) | No one |
| 2 | Age declaration | Birth year | Nakama (`account_bootstrap`) | Accounts are for players aged 18 and over | Necessary / legal obligation | Until account deletion | No one |
| 3 | Verified-adult signal | `verified_adult` true/false, from Play's age signal bound to a signed app check, or set by support | Nakama | Unlock proximity voice; close accounts of players under 18 (D-807, D-808) | Consent | Until account deletion | No one |
| 4 | Consent record | Consent version, analytics/crash/ads choices, timestamp | Nakama | Prove and honour consent | Legal obligation | Until account deletion | No one |
| 5 | Character data | Names, appearance, level, skills, reputation, needs, injuries, position | Nakama, game server | Gameplay | Necessary | Until character/account deletion | No one |
| 6 | Economy records | Cash, Gold, bank ledger, items, property, challans, fines, bail | Nakama (append-only ledger) | Server authority, anti-cheat, refunds | Necessary | Ledger kept for account life; anonymised after deletion for audit | No one |
| 7 | Purchase records | Product id, order id, purchase token, price, refund state | Nakama, Google Play | Deliver purchases, handle refunds | Contract | 8 years (tax and accounting) | Google Play (processor) |
| 8 | Text chat | Messages in local, crew, faction channels | Nakama | Chat, moderation | Necessary | 30 days, then deleted unless attached to a report | No one |
| 9 | Proximity voice | Live audio | Voice provider (EOS) in real time | Voice chat (verified 18+ only) | Consent | Not recorded | Epic Games (processor): receives a random account id and the live audio, stores no audio. An Epic voice account is made only for a verified adult with voice turned on (D-809) |
| 10 | Player reports | Reporter, target, reason, 60-second replay clip (no voice), chat excerpt | Game server, Nakama | Safety and moderation | Legitimate use / legal obligation | Clip 30 days; report record 1 year | Moderators only |
| 11 | Moderation history | Warnings, mutes, bans, strikes | Nakama | Enforce rules, appeals | Legitimate use | Account life + 1 year | No one |
| 12 | Gameplay telemetry | Session start/end, level ups, purchases, funnel events | Firebase Analytics | Improve the game | Consent (off until accepted) | 14 months (Firebase setting) | Google (processor) |
| 13 | Crash reports | Stack traces, device model, OS, memory | Firebase Crashlytics | Fix crashes | Consent (off until accepted) | 90 days | Google (processor) |
| 14 | Device and performance data | Chipset, RAM, GPU, benchmark score, fps, temperature | Game client, Firebase | Pick graphics tier, performance budgets | Necessary (tier) / consent (analytics) | On device; analytics as row 12 | Google (processor) when consented |
| 15 | App integrity verdict | Play Integrity token result ("genuine" or "suspicious") | Nakama | Detect modified apps; shown to moderators beside reports | Legitimate use | 30 days | Google (processor) |
| 16 | Advertising identifier | **Not collected.** Rewarded ads are off at launch and the app has no permission to read it (D-805) | — | — | — | — | No one |
| 17 | Playtime | Daily seconds played | Nakama | The daily limit a player sets | Legal obligation | 90 days | No one |
| 18 | Support and data requests | Export and delete requests | Nakama | DPDP rights | Legal obligation | 1 year after completion | No one |
| 19 | Chirp posts | In-game screenshots the player chooses to post, captions, likes | Nakama storage | The in-game social feed | Necessary when the player posts | Until the player deletes the post or the account | Other players in the game |
| 20 | Faction log | Who accepted, promoted, demoted or removed whom | Nakama | Lets faction leaders and moderators settle disputes | Legitimate use | 1 year | Leaders of that faction, moderators |
| 21 | Guided tours | Which characters joined a paid tour on a day | Nakama | Stops the same visitor being paid for again and again | Legitimate use | 7 days | No one |
| 22 | Story progress | Finished missions, story choices, ending, and dated milestones on the hero's own Bahi page | Nakama | Saving the story | Necessary | Until account deletion | Accepted friends can read the hero's name and Bahi page |

Not collected: real names, phone contacts, precise location, photos (the in-game camera saves screenshots on the device only, unless the player posts to the in-game Chirp feed), payment card details (Google Play handles payment), government IDs.

Founder confirmation needed: the retention periods in this table. If rewarded ads are ever turned on, rewrite row 16, the privacy policy and the Play data safety form first.
