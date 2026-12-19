-- The story campaign (docs/06_Story_campaign.md). Progress belongs to the account: its hero is the player's first character.
-- Only srv_* calls from game servers write here, so a phone can never hand itself story progress or rewards.
CREATE TABLE IF NOT EXISTS campaign_heroes (
	user_id       text PRIMARY KEY,
	character_id  text NOT NULL REFERENCES characters(id) ON DELETE CASCADE,
	ending_id     text,
	ended_ms      bigint
);

CREATE TABLE IF NOT EXISTS campaign_progress (
	user_id       text NOT NULL,
	mission_id    text NOT NULL,
	status        text NOT NULL CHECK (status IN ('active', 'done')),
	-- Objective id to count reached.
	objectives    jsonb NOT NULL DEFAULT '{}'::jsonb,
	-- Last objective that saves the game; the story restarts after it.
	checkpoint    text,
	started_ms    bigint NOT NULL,
	-- When the last objective was finished: the next one cannot be finished sooner than its shortest possible time.
	step_ms       bigint NOT NULL,
	completed_ms  bigint,
	PRIMARY KEY (user_id, mission_id)
);

CREATE TABLE IF NOT EXISTS campaign_flags (
	user_id     text NOT NULL,
	flag        text NOT NULL,
	created_ms  bigint NOT NULL,
	PRIMARY KEY (user_id, flag)
);

CREATE TABLE IF NOT EXISTS campaign_choices (
	user_id     text NOT NULL,
	choice_id   text NOT NULL,
	option_id   text NOT NULL,
	created_ms  bigint NOT NULL,
	PRIMARY KEY (user_id, choice_id)
);

-- The player's own page of the Bahi: first-time milestones, each written once.
CREATE TABLE IF NOT EXISTS bahi_own_page (
	user_id     text NOT NULL,
	entry_id    text NOT NULL,
	created_ms  bigint NOT NULL,
	PRIMARY KEY (user_id, entry_id)
);
