// Runs against a real development Nakama. Skipped unless DABDABA_NAKAMA_URL is set, with
// NAKAMA_SERVER_KEY and NAKAMA_HTTP_KEY. It creates throw-away accounts: never aim it at production.
// It covers what PGlite cannot: the goja runtime, Nakama's SQL driver, and truly parallel requests.
import { randomUUID } from 'node:crypto';
import { existsSync } from 'node:fs';
import { beforeAll, describe, expect, it } from 'vitest';

// Keys come from the same .env the local stack uses; variables already set win.
if (existsSync('.env')) process.loadEnvFile('.env');

const url = (process.env.DABDABA_NAKAMA_URL || '').replace(/\/+$/, '');
const serverKey = process.env.NAKAMA_SERVER_KEY || '';
const httpKey = process.env.NAKAMA_HTTP_KEY || '';

interface Reply {
	ok: boolean;
	body: any;
}

async function post(path: string, headers: Record<string, string>, body: unknown): Promise<Reply> {
	const r = await fetch(url + path, { method: 'POST', headers: { 'Content-Type': 'application/json', ...headers }, body: JSON.stringify(body) });
	const text = await r.text();
	return { ok: r.ok, body: text ? JSON.parse(text) : {} };
}

async function signIn(): Promise<string> {
	const auth = 'Basic ' + Buffer.from(`${serverKey}:`).toString('base64');
	const r = await post('/v2/account/authenticate/device?create=true', { Authorization: auth }, { id: `live-test-${randomUUID()}` });
	expect(r.ok).toBe(true);
	return r.body.token;
}

const client = (token: string, id: string, payload: unknown) => post(`/v2/rpc/${id}?unwrap=true`, { Authorization: `Bearer ${token}` }, payload);
const server = (id: string, payload: unknown) => post(`/v2/rpc/${id}?unwrap=true&http_key=${encodeURIComponent(httpKey)}`, {}, payload);

describe.skipIf(!url)('live Nakama', () => {
	let token = '';
	let charId = '';

	beforeAll(async () => {
		token = await signIn();
		const boot = await client(token, 'account_bootstrap', {
			birth_year: 1995,
			consent_version: 'v1',
			consents: { analytics: false, crash_reports: false, personalised_ads: false },
		});
		expect(boot.ok).toBe(true);
		const letters = randomUUID().replace(/[^a-f]/g, '').slice(0, 8);
		const made = await client(token, 'character_create', { slot: 1, name: `Live ${letters}`, server_id: 'live-test', appearance: {} });
		expect(made.ok).toBe(true);
		charId = made.body.character.id;
	});

	it('validates the session that Nakama itself signed', async () => {
		const r = await server('srv_session_validate', { token, character_id: charId, server_id: 'live-test' });
		expect(r.ok).toBe(true);
	});

	it('refuses a user session on a server RPC with a stable reason', async () => {
		const r = await client(token, 'srv_charge', {});
		expect(r.ok).toBe(false);
		expect(JSON.stringify(r.body)).toContain('server_only');
	});

	it('parallel debits cannot overdraw', async () => {
		const w = (await client(token, 'wallet_get', { character_id: charId })).body;
		const amount = Math.floor(w.cash / 3) + 1;
		const out = await Promise.all(Array.from({ length: 20 }, () => client(token, 'bank_deposit', { character_id: charId, amount, idempotency_key: randomUUID() })));
		expect(out.filter((r) => r.ok).length).toBe(2);
		const after = (await client(token, 'wallet_get', { character_id: charId })).body;
		expect(after.cash).toBe(w.cash - 2 * amount);
		expect(after.bank).toBe(w.bank + 2 * amount);
	});

	it('parallel retries of one request move money once', async () => {
		const before = (await client(token, 'wallet_get', { character_id: charId })).body;
		const req = { character_id: charId, amount: 10, idempotency_key: randomUUID() };
		await Promise.all(Array.from({ length: 10 }, () => client(token, 'bank_withdraw', req)));
		const after = (await client(token, 'wallet_get', { character_id: charId })).body;
		expect(after.cash).toBe(before.cash + 10);
	});
});
