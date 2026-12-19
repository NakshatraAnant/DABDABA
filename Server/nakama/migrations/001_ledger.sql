-- 001: append-only money ledger, wallet cache, item ledger, and the one function that moves value
-- (docs/dev/CONTRACTS.md section 5, DECISIONS.md D-009). Idempotent: safe to run more than once.

CREATE TABLE IF NOT EXISTS ledger_groups (
	entry_group      uuid PRIMARY KEY,
	idempotency_key  text NOT NULL,
	reason           text NOT NULL,
	ref              jsonb NOT NULL DEFAULT '{}'::jsonb,
	result           jsonb NOT NULL DEFAULT '{}'::jsonb,
	response         jsonb,
	created_ms       bigint NOT NULL,
	created_at       timestamptz NOT NULL DEFAULT now(),
	CONSTRAINT ledger_groups_idem_uq UNIQUE (idempotency_key)
);

CREATE TABLE IF NOT EXISTS ledger_entries (
	id               bigserial PRIMARY KEY,
	entry_group      uuid NOT NULL REFERENCES ledger_groups(entry_group),
	idempotency_key  text NOT NULL,
	owner_kind       text NOT NULL CHECK (owner_kind IN ('character', 'account', 'faction', 'system')),
	owner_id         text NOT NULL,
	currency         text NOT NULL CHECK (currency IN ('cash', 'bank', 'gold')),
	delta            bigint NOT NULL CHECK (delta <> 0),
	balance_after    bigint NOT NULL,
	reason           text NOT NULL,
	ref              jsonb NOT NULL DEFAULT '{}'::jsonb,
	created_ms       bigint NOT NULL,
	created_at       timestamptz NOT NULL DEFAULT now()
);
CREATE INDEX IF NOT EXISTS ledger_entries_owner_idx ON ledger_entries (owner_kind, owner_id, currency, id);
CREATE INDEX IF NOT EXISTS ledger_entries_group_idx ON ledger_entries (entry_group);
CREATE INDEX IF NOT EXISTS ledger_entries_idem_idx ON ledger_entries (idempotency_key);

-- Cache of SUM(delta) per owner and currency, written in the same transaction as the ledger rows.
-- Only system accounts (the mint that pays jobs, the sink that takes fees) may go below zero.
CREATE TABLE IF NOT EXISTS wallet_balances (
	owner_kind  text NOT NULL,
	owner_id    text NOT NULL,
	currency    text NOT NULL,
	balance     bigint NOT NULL DEFAULT 0,
	updated_ms  bigint NOT NULL DEFAULT 0,
	PRIMARY KEY (owner_kind, owner_id, currency),
	CONSTRAINT wallet_balances_non_negative CHECK (balance >= 0 OR owner_kind = 'system')
);

-- Items: an append-only item ledger and the inventory cache it feeds.
CREATE TABLE IF NOT EXISTS item_ledger (
	id              bigserial PRIMARY KEY,
	entry_group     uuid NOT NULL REFERENCES ledger_groups(entry_group),
	character_id    text NOT NULL,
	item_id         text NOT NULL,
	delta           bigint NOT NULL CHECK (delta <> 0),
	quantity_after  bigint NOT NULL,
	reason          text NOT NULL,
	created_ms      bigint NOT NULL,
	created_at      timestamptz NOT NULL DEFAULT now()
);
CREATE INDEX IF NOT EXISTS item_ledger_owner_idx ON item_ledger (character_id, item_id, id);

CREATE TABLE IF NOT EXISTS inventory (
	character_id  text NOT NULL,
	item_id       text NOT NULL,
	quantity      bigint NOT NULL DEFAULT 0,
	updated_ms    bigint NOT NULL DEFAULT 0,
	PRIMARY KEY (character_id, item_id),
	CONSTRAINT inventory_non_negative CHECK (quantity >= 0)
);

-- Append-only guards. A ledger row is never changed or removed; corrections are new groups.
CREATE OR REPLACE FUNCTION dabdaba_reject_change() RETURNS trigger LANGUAGE plpgsql AS $$
BEGIN
	RAISE EXCEPTION 'DABDABA:ledger_append_only (% on %)', TG_OP, TG_TABLE_NAME;
END
$$;

-- ledger_groups may only gain its stored response once; nothing else in it ever changes.
CREATE OR REPLACE FUNCTION dabdaba_group_guard() RETURNS trigger LANGUAGE plpgsql AS $$
BEGIN
	IF TG_OP = 'UPDATE' AND OLD.response IS NULL AND NEW.response IS NOT NULL
		AND NEW.entry_group = OLD.entry_group AND NEW.idempotency_key = OLD.idempotency_key
		AND NEW.reason = OLD.reason AND NEW.ref = OLD.ref AND NEW.result = OLD.result
		AND NEW.created_ms = OLD.created_ms THEN
		RETURN NEW;
	END IF;
	RAISE EXCEPTION 'DABDABA:ledger_append_only (% on %)', TG_OP, TG_TABLE_NAME;
END
$$;

DROP TRIGGER IF EXISTS ledger_entries_append_only ON ledger_entries;
CREATE TRIGGER ledger_entries_append_only BEFORE UPDATE OR DELETE ON ledger_entries
	FOR EACH ROW EXECUTE FUNCTION dabdaba_reject_change();
DROP TRIGGER IF EXISTS ledger_entries_no_truncate ON ledger_entries;
CREATE TRIGGER ledger_entries_no_truncate BEFORE TRUNCATE ON ledger_entries
	FOR EACH STATEMENT EXECUTE FUNCTION dabdaba_reject_change();
DROP TRIGGER IF EXISTS item_ledger_append_only ON item_ledger;
CREATE TRIGGER item_ledger_append_only BEFORE UPDATE OR DELETE ON item_ledger
	FOR EACH ROW EXECUTE FUNCTION dabdaba_reject_change();
DROP TRIGGER IF EXISTS item_ledger_no_truncate ON item_ledger;
CREATE TRIGGER item_ledger_no_truncate BEFORE TRUNCATE ON item_ledger
	FOR EACH STATEMENT EXECUTE FUNCTION dabdaba_reject_change();
DROP TRIGGER IF EXISTS ledger_groups_guard ON ledger_groups;
CREATE TRIGGER ledger_groups_guard BEFORE UPDATE OR DELETE ON ledger_groups
	FOR EACH ROW EXECUTE FUNCTION dabdaba_group_guard();
DROP TRIGGER IF EXISTS ledger_groups_no_truncate ON ledger_groups;
CREATE TRIGGER ledger_groups_no_truncate BEFORE TRUNCATE ON ledger_groups
	FOR EACH STATEMENT EXECUTE FUNCTION dabdaba_reject_change();

-- Final balance per owner and currency touched by a group, as the group left them.
CREATE OR REPLACE FUNCTION ledger_group_balances(p_group uuid) RETURNS jsonb LANGUAGE sql STABLE AS $$
	SELECT coalesce(jsonb_agg(jsonb_build_object(
		'owner_kind', owner_kind, 'owner_id', owner_id, 'currency', currency, 'balance', balance_after)
		ORDER BY owner_kind, owner_id, currency), '[]'::jsonb)
	FROM (
		SELECT DISTINCT ON (owner_kind, owner_id, currency) owner_kind, owner_id, currency, balance_after
		FROM ledger_entries WHERE entry_group = p_group
		ORDER BY owner_kind, owner_id, currency, id DESC
	) last_rows;
$$;

-- ledger_post_group: the only way value moves. In one transaction it
--   1. claims the idempotency key (a repeat returns the first result and writes nothing),
--   2. runs the domain actions (row inserts and guarded updates prepared by the TypeScript module,
--      each with a single jsonb parameter; a guarded update that touches too few rows aborts with
--      its reason),
--   3. checks money entries balance to zero per currency, locks every owner row in a fixed order,
--      refuses any non-system balance below zero, and appends the ledger rows,
--   4. applies item entries to the inventory and the item ledger, refusing negative stock.
-- p_entries: [{owner_kind, owner_id, currency, delta}], p_items: [{character_id, item_id, delta}],
-- p_actions: [{sql, args, min_rows?, reason?, conflict?}].
CREATE OR REPLACE FUNCTION ledger_post_group(
	p_idem text, p_reason text, p_ref jsonb, p_entries jsonb,
	p_items jsonb DEFAULT '[]'::jsonb, p_actions jsonb DEFAULT '[]'::jsonb,
	p_result jsonb DEFAULT '{}'::jsonb, p_now_ms bigint DEFAULT NULL)
RETURNS jsonb LANGUAGE plpgsql AS $$
DECLARE
	v_group   uuid := gen_random_uuid();
	v_now     bigint := coalesce(p_now_ms, (extract(epoch FROM clock_timestamp()) * 1000)::bigint);
	v_old     ledger_groups%ROWTYPE;
	v_rows    integer;
	v_bal     bigint;
	v_net     bigint;
	a         jsonb;
	r         record;
BEGIN
	IF p_idem IS NULL OR length(p_idem) < 8 THEN
		RAISE EXCEPTION 'DABDABA:bad_idempotency_key';
	END IF;
	IF jsonb_typeof(coalesce(p_entries, '[]'::jsonb)) <> 'array' OR jsonb_typeof(coalesce(p_items, '[]'::jsonb)) <> 'array'
		OR jsonb_typeof(coalesce(p_actions, '[]'::jsonb)) <> 'array' THEN
		RAISE EXCEPTION 'DABDABA:bad_payload (entries, items and actions must be arrays)';
	END IF;

	INSERT INTO ledger_groups (entry_group, idempotency_key, reason, ref, result, created_ms)
	VALUES (v_group, p_idem, p_reason, coalesce(p_ref, '{}'::jsonb), coalesce(p_result, '{}'::jsonb), v_now)
	ON CONFLICT (idempotency_key) DO NOTHING;
	IF NOT FOUND THEN
		SELECT * INTO v_old FROM ledger_groups WHERE idempotency_key = p_idem;
		RETURN jsonb_build_object('group', v_old.entry_group::text, 'duplicate', true, 'result', v_old.result,
			'response', v_old.response, 'balances', ledger_group_balances(v_old.entry_group));
	END IF;

	-- 2. domain actions
	FOR a IN SELECT value FROM jsonb_array_elements(coalesce(p_actions, '[]'::jsonb)) LOOP
		BEGIN
			EXECUTE a->>'sql' USING coalesce(a->'args', '{}'::jsonb);
			GET DIAGNOSTICS v_rows = ROW_COUNT;
		EXCEPTION WHEN unique_violation THEN
			-- With a declared reason the race reads as that reason; otherwise the constraint name
			-- travels up and the module maps it (errors.ts).
			IF a ? 'conflict' THEN
				RAISE EXCEPTION 'DABDABA:%', a->>'conflict';
			END IF;
			RAISE;
		END;
		IF a ? 'min_rows' AND v_rows < (a->>'min_rows')::integer THEN
			RAISE EXCEPTION 'DABDABA:%', coalesce(a->>'reason', 'conflict');
		END IF;
	END LOOP;

	-- 3. money. Cash and bank are the same rupees in two places, so they balance together
	-- (a deposit moves cash to bank); Gold balances on its own and never meets rupees.
	FOR r IN
		SELECT CASE WHEN x.currency = 'gold' THEN 'gold' ELSE 'rupees' END AS currency, sum(x.delta) AS total,
			bool_or(x.delta IS NULL OR x.delta = 0 OR coalesce(x.currency, '') NOT IN ('cash', 'bank', 'gold')) AS bad,
			bool_or(coalesce(x.owner_kind, '') NOT IN ('character', 'account', 'faction', 'system') OR coalesce(x.owner_id, '') = '') AS bad_kind
		FROM jsonb_to_recordset(coalesce(p_entries, '[]'::jsonb)) AS x(owner_kind text, owner_id text, currency text, delta bigint)
		GROUP BY 1
	LOOP
		IF r.bad OR r.bad_kind THEN
			RAISE EXCEPTION 'DABDABA:bad_amount (malformed ledger entry)';
		END IF;
		IF r.total <> 0 THEN
			RAISE EXCEPTION 'DABDABA:ledger_unbalanced (% sums to %)', r.currency, r.total;
		END IF;
	END LOOP;

	-- Lock owners in a fixed order so two groups touching the same wallets cannot deadlock.
	FOR r IN
		SELECT x.owner_kind, x.owner_id, x.currency, sum(x.delta) AS net
		FROM jsonb_to_recordset(coalesce(p_entries, '[]'::jsonb)) AS x(owner_kind text, owner_id text, currency text, delta bigint)
		GROUP BY x.owner_kind, x.owner_id, x.currency
		ORDER BY x.owner_kind, x.owner_id, x.currency
	LOOP
		INSERT INTO wallet_balances (owner_kind, owner_id, currency, balance, updated_ms)
		VALUES (r.owner_kind, r.owner_id, r.currency, 0, v_now)
		ON CONFLICT (owner_kind, owner_id, currency) DO NOTHING;
		SELECT balance INTO v_bal FROM wallet_balances
		WHERE owner_kind = r.owner_kind AND owner_id = r.owner_id AND currency = r.currency FOR UPDATE;
		IF r.owner_kind <> 'system' AND v_bal + r.net < 0 THEN
			RAISE EXCEPTION 'DABDABA:insufficient_funds (%:% % has %, needs %)', r.owner_kind, r.owner_id, r.currency, v_bal, -r.net;
		END IF;
	END LOOP;

	-- Credits are written before debits, so the running balance never dips below the final one.
	FOR r IN
		SELECT x.owner_kind, x.owner_id, x.currency, x.delta, t.n
		FROM jsonb_array_elements(coalesce(p_entries, '[]'::jsonb)) WITH ORDINALITY AS t(e, n),
			jsonb_to_record(t.e) AS x(owner_kind text, owner_id text, currency text, delta bigint)
		ORDER BY (x.delta > 0) DESC, t.n
	LOOP
		UPDATE wallet_balances SET balance = balance + r.delta, updated_ms = v_now
		WHERE owner_kind = r.owner_kind AND owner_id = r.owner_id AND currency = r.currency
		RETURNING balance INTO v_bal;
		INSERT INTO ledger_entries (entry_group, idempotency_key, owner_kind, owner_id, currency, delta, balance_after, reason, ref, created_ms)
		VALUES (v_group, p_idem, r.owner_kind, r.owner_id, r.currency, r.delta, v_bal, p_reason, coalesce(p_ref, '{}'::jsonb), v_now);
	END LOOP;

	-- 4. items
	FOR r IN
		SELECT x.character_id, x.item_id, x.delta, t.n
		FROM jsonb_array_elements(coalesce(p_items, '[]'::jsonb)) WITH ORDINALITY AS t(e, n),
			jsonb_to_record(t.e) AS x(character_id text, item_id text, delta bigint)
		ORDER BY x.character_id, x.item_id, t.n
	LOOP
		IF r.delta IS NULL OR r.delta = 0 OR r.character_id IS NULL OR r.item_id IS NULL THEN
			RAISE EXCEPTION 'DABDABA:bad_amount (malformed item entry)';
		END IF;
		INSERT INTO inventory (character_id, item_id, quantity, updated_ms) VALUES (r.character_id, r.item_id, 0, v_now)
		ON CONFLICT (character_id, item_id) DO NOTHING;
		SELECT quantity INTO v_net FROM inventory WHERE character_id = r.character_id AND item_id = r.item_id FOR UPDATE;
		IF v_net + r.delta < 0 THEN
			RAISE EXCEPTION 'DABDABA:insufficient_items (% has % of %)', r.character_id, v_net, r.item_id;
		END IF;
		UPDATE inventory SET quantity = quantity + r.delta, updated_ms = v_now
		WHERE character_id = r.character_id AND item_id = r.item_id RETURNING quantity INTO v_net;
		INSERT INTO item_ledger (entry_group, character_id, item_id, delta, quantity_after, reason, created_ms)
		VALUES (v_group, r.character_id, r.item_id, r.delta, v_net, p_reason, v_now);
	END LOOP;

	RETURN jsonb_build_object('group', v_group::text, 'duplicate', false, 'result', coalesce(p_result, '{}'::jsonb),
		'response', NULL, 'balances', ledger_group_balances(v_group));
END
$$;

-- Audit (run by the tests and nightly): every cached balance must equal SUM(delta) of its ledger
-- rows, the newest balance_after must equal the cache, every group must sum to zero per currency,
-- and every inventory quantity must equal its item-ledger sum. No rows means the books are clean.
CREATE OR REPLACE FUNCTION ledger_verify()
RETURNS TABLE (problem text, owner_kind text, owner_id text, currency text, cached bigint, ledger_sum bigint)
LANGUAGE sql STABLE AS $$
	SELECT 'balance_mismatch', coalesce(w.owner_kind, s.owner_kind), coalesce(w.owner_id, s.owner_id),
		coalesce(w.currency, s.currency), coalesce(w.balance, 0), coalesce(s.total, 0)
	FROM wallet_balances w
	FULL OUTER JOIN (
		SELECT e.owner_kind, e.owner_id, e.currency, sum(e.delta)::bigint AS total
		FROM ledger_entries e GROUP BY e.owner_kind, e.owner_id, e.currency
	) s ON s.owner_kind = w.owner_kind AND s.owner_id = w.owner_id AND s.currency = w.currency
	WHERE coalesce(w.balance, 0) <> coalesce(s.total, 0)
	UNION ALL
	SELECT 'last_balance_after_mismatch', w.owner_kind, w.owner_id, w.currency, w.balance, l.balance_after
	FROM wallet_balances w
	JOIN LATERAL (
		SELECT e.balance_after FROM ledger_entries e
		WHERE e.owner_kind = w.owner_kind AND e.owner_id = w.owner_id AND e.currency = w.currency
		ORDER BY e.id DESC LIMIT 1
	) l ON true
	WHERE l.balance_after <> w.balance
	UNION ALL
	SELECT 'group_unbalanced', 'group', e.entry_group::text, CASE WHEN e.currency = 'gold' THEN 'gold' ELSE 'rupees' END, 0::bigint, sum(e.delta)::bigint
	FROM ledger_entries e GROUP BY e.entry_group, CASE WHEN e.currency = 'gold' THEN 'gold' ELSE 'rupees' END HAVING sum(e.delta) <> 0
	UNION ALL
	SELECT 'negative_balance', w.owner_kind, w.owner_id, w.currency, w.balance, w.balance
	FROM wallet_balances w WHERE w.balance < 0 AND w.owner_kind <> 'system'
	UNION ALL
	SELECT 'inventory_mismatch', 'character', coalesce(i.character_id, s.character_id), coalesce(i.item_id, s.item_id),
		coalesce(i.quantity, 0), coalesce(s.total, 0)
	FROM inventory i
	FULL OUTER JOIN (
		SELECT l.character_id, l.item_id, sum(l.delta)::bigint AS total FROM item_ledger l GROUP BY l.character_id, l.item_id
	) s ON s.character_id = i.character_id AND s.item_id = i.item_id
	WHERE coalesce(i.quantity, 0) <> coalesce(s.total, 0);
$$;
