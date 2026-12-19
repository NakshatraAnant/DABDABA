-- 009: accounts are 18+ (D-803), faction leadership log (M11.4), tourist-guide tours (M11.5).

-- Parental PINs existed only for players under 18.
ALTER TABLE account_profiles DROP COLUMN IF EXISTS parental_pin_hash;
ALTER TABLE account_profiles DROP COLUMN IF EXISTS parental_pin_salt;
ALTER TABLE account_profiles DROP COLUMN IF EXISTS pin_failures;
ALTER TABLE account_profiles DROP COLUMN IF EXISTS pin_locked_until_ms;
-- Set when Google Play reports that the player is under 18. Support can clear it.
ALTER TABLE account_profiles ADD COLUMN IF NOT EXISTS age_blocked boolean NOT NULL DEFAULT false;

CREATE TABLE IF NOT EXISTS faction_log (
	id           bigserial PRIMARY KEY,
	server_id    text NOT NULL,
	faction_id   text NOT NULL REFERENCES factions(id),
	actor_id     text,
	target_id    text NOT NULL,
	action       text NOT NULL CHECK (action IN ('join', 'promote', 'demote', 'remove', 'leave', 'set_rank')),
	old_rank     integer,
	new_rank     integer,
	created_ms   bigint NOT NULL
);
CREATE INDEX IF NOT EXISTS faction_log_list_idx ON faction_log (server_id, faction_id, id DESC);

-- The log is evidence in faction disputes, so nobody edits a line. Old lines are only ever deleted by age.
CREATE OR REPLACE FUNCTION faction_log_no_update() RETURNS trigger LANGUAGE plpgsql AS $$
BEGIN
	RAISE EXCEPTION 'faction_log is append-only';
END $$;
DROP TRIGGER IF EXISTS faction_log_no_update ON faction_log;
CREATE TRIGGER faction_log_no_update BEFORE UPDATE ON faction_log FOR EACH ROW EXECUTE FUNCTION faction_log_no_update();

-- A player pays a guide's bonus once per place and day, so two friends cannot tour each other all night.
CREATE TABLE IF NOT EXISTS guide_visits (
	guide_user_id    text NOT NULL,
	visitor_user_id  text NOT NULL,
	place_id         text NOT NULL,
	day              text NOT NULL,
	created_ms       bigint NOT NULL,
	PRIMARY KEY (guide_user_id, visitor_user_id, place_id, day)
);
