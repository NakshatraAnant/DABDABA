# Dabdaba backend (Nakama 3, TypeScript)

The only authority for money, items, purchases, licences, moderation and history rewards. The RPC contract is in `docs/dev/CONTRACTS.md`; gameplay numbers come from `data/tables` through `src/generated/data.ts` (generated, never edited).

## Commands

| Command | What it does |
| --- | --- |
| `npm ci` | Install tools |
| `npm run data` | Regenerate `src/generated/data.ts` after a table changes |
| `npm run lint` | Strict type check of sources and tests |
| `npm run build` | Bundle to `build/index.js` (flat ES2015) |
| `npm run check-bundle` | Load the bundle as Nakama does and check every registered function is top-level (D-049) |
| `npm test` | Unit tests, and integration tests on real PostgreSQL in WebAssembly (PGlite) |
| `npm run verify` | All of the above except `data` |
| `npm run dev-env` | Write `.env` with random development keys |
| `npm run test:live` | Tests against a running Nakama; skipped unless `DABDABA_NAKAMA_URL` is set |

Run it locally: `npm ci && npm run build && npm run dev-env && docker compose up --build`. The client API is on port 7350 and the console on http://127.0.0.1:7351. After a code change, run `npm run build` and `docker compose restart nakama`.

Set `DABDABA_TEST_LOG=1` with `npm test` to print why calls were rejected.

## Layout

| Path | Contents |
| --- | --- |
| `migrations/` | SQL, run in order when Nakama starts and recorded in `dabdaba_schema_migrations`. Never edit one that has run on a shared server; add the next number and list it in `src/migrate.ts` |
| `src/main.ts` | `InitModule`: migrations, content check, registrations |
| `src/registry.ts` | The same RPC table for the tests |
| `src/rpc/` | One file per area, each RPC a top-level `rpcXxx` function |
| `src/domain/` | Rules with no database access |
| `src/ledger.ts` | Posting money and items |
| `src/handler.ts` | Session and server checks, errors, logging |
| `src/errors.ts` | Stable error reasons that the game reads |

## Money

Every change goes through the SQL function `ledger_post_group`, in one statement: it checks the idempotency key, runs the guarded side effects, posts entries that sum to zero, updates the wallet cache and stores the response. New Cash comes from the system owner `mint` and spent Cash goes to `sink`. Cash and bank balance together as rupees; Gold balances alone and never becomes Cash. Ledger tables refuse `UPDATE` and `DELETE`.

Audit at any time (no rows means the books are right):

```sql
SELECT * FROM ledger_verify();
```

## Adding an RPC

1. Write the handler and an exported `rpcXxx` function in `src/rpc/`, using `clientRpc` or `serverRpc`.
2. Register it in `src/main.ts` with a literal id, and in `src/registry.ts`.
3. Add it to `docs/dev/CONTRACTS.md` and write a test.

Names that start with `srv_` accept only the server's HTTP key. The authorisation test checks this for every entry in the registry.
