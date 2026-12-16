-- 003: vehicles and their documents, character documents, driving licences, challans, property.
-- Expiry times are absolute epoch milliseconds computed from game days (1 game day = 14,400 s, D-020).

CREATE TABLE IF NOT EXISTS owned_vehicles (
	id                  text PRIMARY KEY,
	character_id        text NOT NULL,
	vehicle_row         text NOT NULL,
	plate               text NOT NULL,
	registered_ms       bigint NOT NULL,
	insurance_until_ms  bigint NOT NULL DEFAULT 0,
	puc_until_ms        bigint NOT NULL DEFAULT 0,
	created_ms          bigint NOT NULL,
	CONSTRAINT owned_vehicles_plate_uq UNIQUE (plate)
);
CREATE INDEX IF NOT EXISTS owned_vehicles_character_idx ON owned_vehicles (character_id);

-- Non-vehicle documents: weapon licence, vendor permit. expires_ms NULL = does not expire.
CREATE TABLE IF NOT EXISTS character_documents (
	character_id  text NOT NULL,
	doc           text NOT NULL,
	issued_ms     bigint NOT NULL,
	expires_ms    bigint,
	PRIMARY KEY (character_id, doc)
);

CREATE TABLE IF NOT EXISTS licences (
	character_id   text NOT NULL,
	licence_class  text NOT NULL,
	kind           text NOT NULL CHECK (kind IN ('learner', 'full')),
	issued_ms      bigint NOT NULL,
	PRIMARY KEY (character_id, licence_class)
);

-- Serious offences count towards suspension (3 = suspended for 7 game days, fines.json and economy.json).
-- After a suspension ends the licence needs a renewal, which unpaid challans block.
CREATE TABLE IF NOT EXISTS licence_status (
	character_id        text PRIMARY KEY,
	serious_count       integer NOT NULL DEFAULT 0,
	suspended_until_ms  bigint NOT NULL DEFAULT 0,
	renewal_required    boolean NOT NULL DEFAULT false,
	suspensions         integer NOT NULL DEFAULT 0,
	updated_ms          bigint NOT NULL DEFAULT 0
);

CREATE TABLE IF NOT EXISTS challans (
	id              text PRIMARY KEY,
	character_id    text NOT NULL,
	offence_id      text NOT NULL,
	vehicle_id      text,
	amount          bigint NOT NULL CHECK (amount > 0),
	serious         boolean NOT NULL,
	is_repeat       boolean NOT NULL,
	court_referred  boolean NOT NULL DEFAULT false,
	issued_by       text NOT NULL,
	evidence_kind   text NOT NULL,
	evidence_ref    text NOT NULL,
	location        jsonb NOT NULL DEFAULT '{}'::jsonb,
	issued_ms       bigint NOT NULL,
	due_ms          bigint NOT NULL,
	paid_ms         bigint
);
CREATE INDEX IF NOT EXISTS challans_character_idx ON challans (character_id, paid_ms);
CREATE UNIQUE INDEX IF NOT EXISTS challans_evidence_uq ON challans (character_id, offence_id, evidence_kind, evidence_ref);

-- Each flat exists once per city server; a character owns at most one flat.
CREATE TABLE IF NOT EXISTS property_ownership (
	server_id          text NOT NULL,
	flat_id            text NOT NULL,
	character_id       text NOT NULL,
	price              bigint NOT NULL,
	bought_ms          bigint NOT NULL,
	tax_paid_until_ms  bigint NOT NULL,
	CONSTRAINT property_ownership_pkey PRIMARY KEY (server_id, flat_id),
	CONSTRAINT property_ownership_owner_uq UNIQUE (character_id)
);

-- Active room tenancies. A lapsed tenancy is removed when someone else rents the room.
CREATE TABLE IF NOT EXISTS tenancies (
	server_id      text NOT NULL,
	room_id        text NOT NULL,
	character_id   text NOT NULL,
	started_ms     bigint NOT NULL,
	paid_until_ms  bigint NOT NULL,
	CONSTRAINT tenancies_room_uq PRIMARY KEY (server_id, room_id),
	CONSTRAINT tenancies_character_uq UNIQUE (character_id)
);
