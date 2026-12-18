-- Play Integrity: the nonce a phone was given, and what Google said about the app and device.
CREATE TABLE IF NOT EXISTS integrity_checks (
	user_id     text PRIMARY KEY,
	nonce       text NOT NULL,
	nonce_ms    bigint NOT NULL,
	verdict     text CHECK (verdict IN ('genuine', 'suspicious')),
	detail      text NOT NULL DEFAULT '',
	checked_ms  bigint
);
