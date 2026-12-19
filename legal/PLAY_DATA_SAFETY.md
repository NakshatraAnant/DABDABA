# Google Play data safety form: answer sheet

Fill the Play Console form (App content > Data safety) with these answers. They follow `legal/DATA_INVENTORY.md`. Check them against the SDK versions you ship (Firebase, Google Mobile Ads, EOS), because SDKs can collect more than the game itself. **Have a lawyer confirm before submitting.**

## Overview questions

| Question | Answer |
| --- | --- |
| Does your app collect or share any of the required user data types? | Yes |
| Is all of the user data collected by your app encrypted in transit? | Yes (HTTPS/TLS to Nakama and Firebase; game traffic to the dedicated server is UDP with Unreal's packet encryption enabled; see MANUAL_STEPS.md) |
| Do you provide a way for users to request that their data is deleted? | Yes: in-game (Settings > Privacy > Delete account) and by email to the Grievance Officer |
| Independent security review | No (optional) |
| Is your app designed for families? | No (rated 16+, accounts 18+) |

## Data types

| Play category > type | Collected | Shared | Optional? | Purposes |
| --- | --- | --- | --- | --- |
| Personal info > User IDs | Yes | No | Required | App functionality, Account management, Fraud prevention/security |
| Personal info > Other info (year of birth) | Yes | No | Required | App functionality, Compliance (age rules) |
| Financial info > Purchase history | Yes | No | Required for buyers | App functionality, Account management |
| Messages > Other in-app messages (text chat) | Yes | No | Optional (players can avoid chat) | App functionality, Fraud prevention/security (moderation) |
| Audio > Voice or sound recordings | No (live voice is not stored; answer "No" unless the voice provider stores audio) | — | — | — |
| Photos and videos > Photos (Chirp screenshots) | Yes | No | Optional | App functionality |
| App activity > App interactions | Yes | No | Optional (analytics consent) | Analytics |
| App activity > In-app search history | No | — | — | — |
| App activity > Other user-generated content (reports) | Yes | No | Required | Fraud prevention/security |
| App info and performance > Crash logs | Yes | No | Optional (crash consent) | Analytics |
| App info and performance > Diagnostics (performance, device tier) | Yes | No | Optional | Analytics, App functionality |
| Device or other IDs (Firebase instance id; no advertising id) | Yes | No | Optional | Analytics |
| Location | No | — | — | — |
| Contacts | No | — | — | — |
| Health and fitness | No (in-game health is game data, not real health) | — | — | — |
| Web browsing | No | — | — | — |
| Calendar | No | — | — | — |
| Files and docs | No | — | — | — |

"Shared" means transferred to a third party for its own use. Processing by service providers on our behalf (Firebase, Google Play, hosting) is not "sharing" under Play's definitions. The game shows no ads, so nothing goes to an ad network. In the separate **Advertising ID** form, answer that the app does not use one.
