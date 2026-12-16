-- 005: purchases (Google Play tokens are unique; refunds revoke), season pass, VIP, starter pack,
-- rewarded-ad claims and owned cosmetics. Nothing here is random or paid-for-chance (no loot boxes).

CREATE TABLE IF NOT EXISTS purchases (
	id              text PRIMARY KEY,
	user_id         text NOT NULL,
	sku             text NOT NULL,
	purchase_token  text NOT NULL,
	transaction_id  text,
	character_id    text,
	granted         jsonb NOT NULL DEFAULT '{}'::jsonb,
	status          text NOT NULL CHECK (status IN ('granted', 'refunded')),
	created_ms      bigint NOT NULL,
	refunded_ms     bigint,
	CONSTRAINT purchases_token_uq UNIQUE (purchase_token)
);
-- A second guard: one Google order is granted once even if its token were ever read differently.
CREATE UNIQUE INDEX IF NOT EXISTS purchases_transaction_uq ON purchases (transaction_id) WHERE transaction_id IS NOT NULL;
CREATE INDEX IF NOT EXISTS purchases_user_idx ON purchases (user_id, sku);

CREATE TABLE IF NOT EXISTS season_pass (
	user_id  text NOT NULL,
	season   integer NOT NULL,
	premium  boolean NOT NULL DEFAULT false,
	xp       bigint NOT NULL DEFAULT 0,
	PRIMARY KEY (user_id, season)
);

CREATE TABLE IF NOT EXISTS pass_claims (
	user_id     text NOT NULL,
	season      integer NOT NULL,
	tier        integer NOT NULL,
	track       text NOT NULL CHECK (track IN ('free', 'premium')),
	created_ms  bigint NOT NULL,
	CONSTRAINT pass_claims_pkey PRIMARY KEY (user_id, season, tier, track)
);

CREATE TABLE IF NOT EXISTS vip_status (
	user_id          text PRIMARY KEY,
	sku              text NOT NULL,
	active_until_ms  bigint NOT NULL
);

CREATE TABLE IF NOT EXISTS vip_daily_claims (
	user_id     text NOT NULL,
	day         text NOT NULL,
	gold        integer NOT NULL,
	created_ms  bigint NOT NULL,
	CONSTRAINT vip_daily_claims_pkey PRIMARY KEY (user_id, day)
);

CREATE TABLE IF NOT EXISTS starter_packs (
	user_id      text NOT NULL,
	purchase_id  text NOT NULL,
	created_ms   bigint NOT NULL,
	CONSTRAINT starter_packs_pkey PRIMARY KEY (user_id)
);

CREATE TABLE IF NOT EXISTS ad_claims (
	id             bigserial PRIMARY KEY,
	user_id        text NOT NULL,
	character_id   text NOT NULL,
	reward_id      text NOT NULL,
	ad_unit        text NOT NULL,
	impression_id  text NOT NULL,
	day            text NOT NULL,
	value          jsonb NOT NULL DEFAULT '{}'::jsonb,
	applied        boolean NOT NULL DEFAULT false,
	created_ms     bigint NOT NULL,
	CONSTRAINT ad_claims_impression_uq UNIQUE (impression_id)
);
CREATE INDEX IF NOT EXISTS ad_claims_user_day_idx ON ad_claims (user_id, day);

CREATE TABLE IF NOT EXISTS cosmetics_owned (
	user_id      text NOT NULL,
	cosmetic_id  text NOT NULL,
	source       text NOT NULL,
	revoked      boolean NOT NULL DEFAULT false,
	created_ms   bigint NOT NULL,
	CONSTRAINT cosmetics_owned_pkey PRIMARY KEY (user_id, cosmetic_id)
);
