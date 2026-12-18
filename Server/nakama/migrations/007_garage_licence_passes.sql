-- Fuel and damage of an owned vehicle between drives, written by the game server.
ALTER TABLE owned_vehicles ADD COLUMN IF NOT EXISTS condition jsonb NOT NULL DEFAULT '{}'::jsonb;

-- Tests passed at the RTO whose licence has not been collected yet (the fee receipt was missing).
CREATE TABLE IF NOT EXISTS licence_passes (
	character_id   text NOT NULL,
	licence_class  text NOT NULL,
	kind           text NOT NULL CHECK (kind IN ('learner', 'full')),
	passed_ms      bigint NOT NULL,
	CONSTRAINT licence_passes_pkey PRIMARY KEY (character_id, licence_class, kind)
);
