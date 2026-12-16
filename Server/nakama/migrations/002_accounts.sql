-- 002: accounts, consent, playtime limits, characters, blocks and DPDP data requests.

CREATE TABLE IF NOT EXISTS account_profiles (
	user_id              text PRIMARY KEY,
	birth_year           integer NOT NULL CHECK (birth_year BETWEEN 1900 AND 2100),
	consent_version      text NOT NULL,
	consents             jsonb NOT NULL DEFAULT '{}'::jsonb,
	verified_adult       boolean NOT NULL DEFAULT false,
	daily_limit_s        integer NOT NULL DEFAULT 0 CHECK (daily_limit_s >= 0),
	parental_pin_hash    text,
	parental_pin_salt    text,
	pin_failures         integer NOT NULL DEFAULT 0,
	pin_locked_until_ms  bigint NOT NULL DEFAULT 0,
	total_playtime_s     bigint NOT NULL DEFAULT 0,
	gold_debt            bigint NOT NULL DEFAULT 0 CHECK (gold_debt >= 0),
	chat_muted_until_ms  bigint NOT NULL DEFAULT 0,
	shadow_muted         boolean NOT NULL DEFAULT false,
	strikes              integer NOT NULL DEFAULT 0,
	deletion_scheduled_ms bigint,
	created_ms           bigint NOT NULL,
	updated_ms           bigint NOT NULL
);

-- Every consent change is kept so we can show what a player agreed to and when (DPDP Act).
CREATE TABLE IF NOT EXISTS consent_log (
	id               bigserial PRIMARY KEY,
	user_id          text NOT NULL,
	consent_version  text NOT NULL,
	consents         jsonb NOT NULL,
	created_ms       bigint NOT NULL
);
CREATE INDEX IF NOT EXISTS consent_log_user_idx ON consent_log (user_id, id);

-- Daily play time per IST calendar day (2026 Online Gaming Rules time limits).
CREATE TABLE IF NOT EXISTS playtime_daily (
	user_id  text NOT NULL,
	day      text NOT NULL,
	seconds  integer NOT NULL DEFAULT 0,
	PRIMARY KEY (user_id, day)
);

CREATE TABLE IF NOT EXISTS characters (
	id               text PRIMARY KEY,
	user_id          text NOT NULL,
	slot             integer NOT NULL CHECK (slot BETWEEN 1 AND 3),
	server_id        text NOT NULL,
	name             text NOT NULL,
	name_key         text NOT NULL,
	appearance       jsonb NOT NULL DEFAULT '{}'::jsonb,
	state            jsonb NOT NULL DEFAULT '{}'::jsonb,
	level            integer NOT NULL DEFAULT 1 CHECK (level BETWEEN 1 AND 100),
	xp               bigint NOT NULL DEFAULT 0,
	street_rep       integer NOT NULL DEFAULT 0 CHECK (street_rep BETWEEN -100 AND 100),
	civic_rep        integer NOT NULL DEFAULT 0 CHECK (civic_rep BETWEEN -100 AND 100),
	created_ms       bigint NOT NULL,
	saved_ms         bigint NOT NULL DEFAULT 0,
	deleted_ms       bigint,
	permanent_death  boolean NOT NULL DEFAULT false
);
CREATE INDEX IF NOT EXISTS characters_user_idx ON characters (user_id);
CREATE UNIQUE INDEX IF NOT EXISTS characters_server_name_uq ON characters (server_id, name_key) WHERE deleted_ms IS NULL;
CREATE UNIQUE INDEX IF NOT EXISTS characters_user_slot_uq ON characters (user_id, slot) WHERE deleted_ms IS NULL;
CREATE UNIQUE INDEX IF NOT EXISTS characters_user_server_uq ON characters (user_id, server_id) WHERE deleted_ms IS NULL;

CREATE TABLE IF NOT EXISTS blocks (
	user_id         text NOT NULL,
	target_user_id  text NOT NULL,
	created_ms      bigint NOT NULL,
	PRIMARY KEY (user_id, target_user_id)
);

CREATE TABLE IF NOT EXISTS data_requests (
	id            text PRIMARY KEY,
	user_id       text NOT NULL,
	kind          text NOT NULL CHECK (kind IN ('export', 'delete')),
	status        text NOT NULL CHECK (status IN ('done', 'scheduled', 'cancelled', 'completed')),
	requested_ms  bigint NOT NULL,
	scheduled_ms  bigint,
	completed_ms  bigint
);
CREATE INDEX IF NOT EXISTS data_requests_user_idx ON data_requests (user_id, requested_ms);
CREATE INDEX IF NOT EXISTS data_requests_due_idx ON data_requests (status, scheduled_ms);

-- Player-to-player transfer totals per IST day, for the daily trade cap (economy.json transfers).
-- Updated inside the transfer's ledger transaction with a guarded upsert, so concurrent transfers
-- cannot pass the cap together.
CREATE TABLE IF NOT EXISTS transfer_daily (
	character_id  text NOT NULL,
	day           text NOT NULL,
	direction     text NOT NULL CHECK (direction IN ('out', 'in')),
	total         bigint NOT NULL DEFAULT 0,
	PRIMARY KEY (character_id, day, direction)
);
