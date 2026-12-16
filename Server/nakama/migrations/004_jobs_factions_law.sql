-- 004: job shifts and task log (rate caps), factions, criminal records, robbery and heist cooldowns.

CREATE TABLE IF NOT EXISTS job_shifts (
	id              text PRIMARY KEY,
	character_id    text NOT NULL,
	job_id          text NOT NULL,
	started_ms      bigint NOT NULL,
	last_task_ms    bigint NOT NULL,
	paid_total      bigint NOT NULL DEFAULT 0,
	tips_total      bigint NOT NULL DEFAULT 0,
	bonus_total     bigint NOT NULL DEFAULT 0,
	task_count      integer NOT NULL DEFAULT 0,
	salary_paid_ms  bigint NOT NULL DEFAULT 0,
	tips_doubled    boolean NOT NULL DEFAULT false
);
CREATE INDEX IF NOT EXISTS job_shifts_character_idx ON job_shifts (character_id, last_task_ms DESC);

CREATE TABLE IF NOT EXISTS job_tasks (
	id            bigserial PRIMARY KEY,
	shift_id      text NOT NULL,
	character_id  text NOT NULL,
	job_id        text NOT NULL,
	kind          text NOT NULL,
	facts         jsonb NOT NULL,
	pay           bigint NOT NULL,
	tip           bigint NOT NULL DEFAULT 0,
	units         integer NOT NULL DEFAULT 0,
	capped        boolean NOT NULL DEFAULT false,
	started_ms    bigint NOT NULL,
	created_ms    bigint NOT NULL
);
CREATE INDEX IF NOT EXISTS job_tasks_character_idx ON job_tasks (character_id, job_id, created_ms);

-- One bonus per (kind, ref): an arrest or a challan pays a police bonus once.
CREATE TABLE IF NOT EXISTS police_bonus_claims (
	kind          text NOT NULL,
	ref           text NOT NULL,
	character_id  text NOT NULL,
	shift_id      text NOT NULL,
	amount        bigint NOT NULL,
	created_ms    bigint NOT NULL,
	CONSTRAINT police_bonus_claims_pkey PRIMARY KEY (kind, ref)
);

-- Seats are per city server (docs/01_Game_design.md: police 20, two gangs 15 each at launch).
CREATE TABLE IF NOT EXISTS factions (
	id            text PRIMARY KEY,
	kind          text NOT NULL CHECK (kind IN ('government', 'crime', 'civil')),
	display_name  text NOT NULL,
	seats         integer NOT NULL CHECK (seats > 0),
	min_level     integer NOT NULL DEFAULT 1,
	active        boolean NOT NULL DEFAULT true
);
INSERT INTO factions (id, kind, display_name, seats, min_level) VALUES
	('police', 'government', 'City Police', 20, 5),
	('bichhoo_company', 'crime', 'Bichhoo Company', 15, 5),
	('laal_topi', 'crime', 'Laal Topi', 15, 5)
ON CONFLICT (id) DO NOTHING;

CREATE TABLE IF NOT EXISTS faction_members (
	character_id   text NOT NULL,
	faction_id     text NOT NULL REFERENCES factions(id),
	server_id      text NOT NULL,
	rank           integer NOT NULL CHECK (rank BETWEEN 1 AND 10),
	on_duty        boolean NOT NULL DEFAULT false,
	duty_since_ms  bigint NOT NULL DEFAULT 0,
	joined_ms      bigint NOT NULL,
	CONSTRAINT faction_members_pkey PRIMARY KEY (character_id)
);
CREATE INDEX IF NOT EXISTS faction_members_seat_idx ON faction_members (server_id, faction_id);

CREATE TABLE IF NOT EXISTS faction_applications (
	id            text PRIMARY KEY,
	character_id  text NOT NULL,
	faction_id    text NOT NULL REFERENCES factions(id),
	server_id     text NOT NULL,
	status        text NOT NULL CHECK (status IN ('pending', 'approved', 'rejected', 'withdrawn')),
	created_ms    bigint NOT NULL,
	reviewed_by   text,
	reviewed_ms   bigint
);
CREATE UNIQUE INDEX IF NOT EXISTS faction_applications_pending_uq ON faction_applications (character_id) WHERE status = 'pending';
CREATE INDEX IF NOT EXISTS faction_applications_queue_idx ON faction_applications (server_id, faction_id, status);

CREATE TABLE IF NOT EXISTS criminal_records (
	id                    text PRIMARY KEY,
	character_id          text NOT NULL,
	charges               jsonb NOT NULL,
	fir_level             integer NOT NULL CHECK (fir_level BETWEEN 1 AND 5),
	arresting_officer     text NOT NULL,
	warrant_id            text,
	bail_item             text,
	bail_amount           bigint NOT NULL DEFAULT 0,
	jail_minutes          integer NOT NULL,
	jail_minutes_skipped  integer NOT NULL DEFAULT 0,
	status                text NOT NULL CHECK (status IN ('open', 'bailed', 'served')),
	created_ms            bigint NOT NULL,
	closed_ms             bigint
);
CREATE INDEX IF NOT EXISTS criminal_records_character_idx ON criminal_records (character_id, created_ms DESC);

-- Server-wide cooldowns for shop tills and heists, per city server.
CREATE TABLE IF NOT EXISTS robbery_cooldowns (
	server_id           text NOT NULL,
	target_id           text NOT NULL,
	available_after_ms  bigint NOT NULL,
	PRIMARY KEY (server_id, target_id)
);

-- Heat events from the dedicated server (random killing flags, street-rep penalties).
CREATE TABLE IF NOT EXISTS heat_events (
	id            bigserial PRIMARY KEY,
	character_id  text NOT NULL,
	kind          text NOT NULL,
	street_rep_delta integer NOT NULL DEFAULT 0,
	flagged       boolean NOT NULL DEFAULT false,
	created_ms    bigint NOT NULL
);
CREATE INDEX IF NOT EXISTS heat_events_character_idx ON heat_events (character_id, created_ms);
