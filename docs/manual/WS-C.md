# Manual steps: Nakama backend

These need Docker, an online console or a person's decision. Do them in order. Steps 1 and 2 cost nothing. Steps 3 to 5 use paid or external accounts, so the founder approves them first.

## 1. Run the backend on your PC

1. Start Docker Desktop and wait until it says the engine is running.
2. In a terminal:

```
cd Server/nakama
npm ci
npm run build
npm run dev-env
docker compose up --build
```

3. Wait for the log line with `"event":"module_ready"`. If the image tag in `.env` (`NAKAMA_VERSION`) is not the newest 3.x release on Docker Hub, change it there and in `Dockerfile`, then repeat steps 2 and 3.
4. Open http://127.0.0.1:7351 and sign in with `NAKAMA_CONSOLE_USERNAME` and `NAKAMA_CONSOLE_PASSWORD` from `.env`.

## 2. Run the live tests

With the stack running, in a second terminal (PowerShell):

```
cd Server/nakama
$env:DABDABA_NAKAMA_URL = "http://127.0.0.1:7350"
npm run test:live
```

Expect 4 passed. They cover parallel payments on the real runtime, which the offline tests cannot. Do not launch before they pass.

## 3. Edgegap, for history sessions

1. In the Edgegap dashboard, create the application and version for the history session server. Name its port `gameport` (UDP).
2. Restrict the deployment locations to Mumbai.
3. Create an API token. Put it in the backend's secret store as `EDGEGAP_API_TOKEN`, and set `EDGEGAP_APP_NAME` and `EDGEGAP_APP_VERSION`.
4. Remove `DABDABA_HISTORY_LOCAL_SERVER`, start one mission, and check that the reply holds a host and port.

## 4. Google Play Billing

1. In Play Console, create the products with exactly the ids in `data/tables/store.json` (Gold packs, `season_pass_premium`, the two VIP products, `starter_pack`). Create them as one-time products, VIP included: it lasts 30 days and does not renew.
2. In Google Cloud, create a service account, and in Play Console under **Users and permissions** give it permission to view financial data and manage orders.
3. Store its JSON on one line as `GOOGLE_PLAY_SERVICE_ACCOUNT_JSON`, and set `GOOGLE_PLAY_PACKAGE_NAME`.
4. For refunds, set `GOOGLE_IAP_CLIENT_EMAIL`, `GOOGLE_IAP_PRIVATE_KEY` and a long random `GOOGLE_IAP_NOTIFICATIONS_ID`. In Play Console under **Monetisation setup**, point real-time notifications at the address that Nakama's in-app purchase documentation gives for Google.
5. Set `GOOGLE_PLAY_PACKAGE_NAME` in every environment that sells anything. Without it, every purchase is refused.
6. Buy and refund one pack with a licence tester account. The Gold must appear and then go. This also checks the receipt format Unreal sends (D-226), which was written from memory.

## 5. Production hosting

1. Use a Mumbai region for Nakama, PostgreSQL 16, backups and logs. Turn on point-in-time recovery.
2. Put every required value from `.env.example` in the host's secret store. Use new values, never the development ones.
3. Put TLS in front of port 7350. Keep 5432 and 7351 off the internet.
4. Schedule two server calls with the HTTP key: `srv_process_deletions` every hour, and `SELECT * FROM ledger_verify()` every night with an alert if it returns a row.
5. Name the first moderator with `srv_mod_grant` `{"user_id": "...", "role": "admin"}`.

## 6. Human review

1. Ask native speakers to review the slur, name and impersonation lists in `src/domain/wordlists.ts` for Hindi, Marathi and the other launch languages.
2. Ask counsel to confirm the 7-day deletion grace period and the records kept after deletion (ledger, purchases, moderation, with the name removed).
