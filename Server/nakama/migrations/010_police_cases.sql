-- Open police cases and warrants of each city server, so a restart does not let every suspect go (replaces part of D-506).
-- One row per server: the game server owns the cases and saves them whole. Cases expire within game days, so nothing here
-- lives long; rows a server stopped saving are removed by the upkeep job.
CREATE TABLE IF NOT EXISTS police_case_books (
	server_id   text PRIMARY KEY,
	book        jsonb NOT NULL,
	updated_ms  bigint NOT NULL
);
