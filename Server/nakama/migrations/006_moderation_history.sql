-- 006: reports, moderation (actions, strikes, bans, events for game servers), history progress,
-- history session tickets.

CREATE TABLE IF NOT EXISTS reports (
	id                text PRIMARY KEY,
	reporter_user_id  text NOT NULL,
	target_user_id    text NOT NULL,
	reason            text NOT NULL,
	details           text NOT NULL DEFAULT '',
	clip_id           text,
	clip_uri          text,
	chat_excerpt      text NOT NULL DEFAULT '',
	chat_log          jsonb,
	status            text NOT NULL CHECK (status IN ('open', 'actioned', 'dismissed')),
	created_ms        bigint NOT NULL,
	resolved_ms       bigint,
	resolved_by       text
);
CREATE INDEX IF NOT EXISTS reports_queue_idx ON reports (status, created_ms);
CREATE INDEX IF NOT EXISTS reports_target_idx ON reports (target_user_id);

CREATE TABLE IF NOT EXISTS moderators (
	user_id     text PRIMARY KEY,
	role        text NOT NULL CHECK (role IN ('moderator', 'admin')),
	created_ms  bigint NOT NULL
);

CREATE TABLE IF NOT EXISTS moderation_actions (
	id              text PRIMARY KEY,
	target_user_id  text NOT NULL,
	moderator       text NOT NULL,
	action          text NOT NULL,
	reason          text NOT NULL,
	report_id       text,
	duration_s      bigint,
	strikes_after   integer NOT NULL,
	created_ms      bigint NOT NULL
);
CREATE INDEX IF NOT EXISTS moderation_actions_target_idx ON moderation_actions (target_user_id, created_ms);

-- The current ban per user. until_ms NULL is permanent.
CREATE TABLE IF NOT EXISTS bans (
	user_id     text PRIMARY KEY,
	until_ms    bigint,
	reason      text NOT NULL,
	created_ms  bigint NOT NULL
);

-- Kicks and mutes for the dedicated servers, which poll srv_moderation_poll.
CREATE TABLE IF NOT EXISTS moderation_events (
	id            bigserial PRIMARY KEY,
	user_id       text NOT NULL,
	kind          text NOT NULL,
	payload       jsonb NOT NULL DEFAULT '{}'::jsonb,
	created_ms    bigint NOT NULL,
	delivered_ms  bigint
);
CREATE INDEX IF NOT EXISTS moderation_events_pending_idx ON moderation_events (delivered_ms, id);

CREATE TABLE IF NOT EXISTS history_completions (
	user_id           text NOT NULL,
	mission_id        text NOT NULL,
	best_score        integer NOT NULL,
	checkpoint_count  integer NOT NULL,
	session_id        text NOT NULL,
	completed_ms      bigint NOT NULL,
	CONSTRAINT history_completions_pkey PRIMARY KEY (user_id, mission_id)
);

CREATE TABLE IF NOT EXISTS history_badges (
	user_id     text NOT NULL,
	badge_id    text NOT NULL,
	mission_id  text NOT NULL,
	created_ms  bigint NOT NULL,
	PRIMARY KEY (user_id, badge_id)
);

CREATE TABLE IF NOT EXISTS guide_licences (
	user_id     text NOT NULL,
	place_id    text NOT NULL,
	knowledge   integer NOT NULL DEFAULT 0,
	licensed    boolean NOT NULL DEFAULT false,
	updated_ms  bigint NOT NULL,
	PRIMARY KEY (user_id, place_id)
);

CREATE TABLE IF NOT EXISTS history_sessions (
	id              text PRIMARY KEY,
	mission_id      text NOT NULL,
	leader_user_id  text NOT NULL,
	party           jsonb NOT NULL,
	return_to       jsonb NOT NULL,
	provider        text NOT NULL CHECK (provider IN ('edgegap', 'local')),
	provider_ref    text,
	host            text NOT NULL DEFAULT '',
	port            integer NOT NULL DEFAULT 0,
	status          text NOT NULL CHECK (status IN ('starting', 'ready', 'failed', 'closed')),
	created_ms      bigint NOT NULL
);

-- One new session a minute per leader, even for calls that arrive together: each one is a paid server.
CREATE UNIQUE INDEX IF NOT EXISTS history_sessions_minute_uq ON history_sessions (leader_user_id, (created_ms / 60000));

CREATE TABLE IF NOT EXISTS history_tickets (
	ticket      text PRIMARY KEY,
	session_id  text NOT NULL REFERENCES history_sessions(id),
	user_id     text NOT NULL,
	created_ms  bigint NOT NULL,
	expires_ms  bigint NOT NULL,
	used_ms     bigint
);
CREATE INDEX IF NOT EXISTS history_tickets_session_idx ON history_tickets (session_id, user_id);
