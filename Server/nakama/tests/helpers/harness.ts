// Integration harness: a fresh PGlite database with every migration applied, the fake runtime,
// a controllable clock, and helpers that call RPCs exactly as Nakama would.
import { randomUUID } from 'node:crypto';
import { SyncPg } from './syncPg';
import { FakeNk, fakeNk, silentLogger } from './fakeNk';
import { nkDb, Db } from '../../src/db';
import { runMigrations } from '../../src/migrate';
import { RPC_TABLE } from '../../src/registry';
import { setClock, setRandom } from '../../src/clock';

export interface RpcError {
	message: string;
	code: number;
}

export const SESSION_KEY = 'test-session-encryption-key';
export const PLAY_PACKAGE = 'com.dabdaba.game';

export class Harness {
	pg: SyncPg;
	nk: FakeNk;
	db: Db;
	now = Date.parse('2026-12-16T12:00:00+05:30');
	env: Record<string, string> = { DABDABA_SESSION_ENCRYPTION_KEY: SESSION_KEY, DABDABA_HISTORY_LOCAL_SERVER: '127.0.0.1:7777', GOOGLE_PLAY_PACKAGE_NAME: PLAY_PACKAGE, DABDABA_ALLOW_UNREVIEWED_STORY: 'on' };

	constructor() {
		this.pg = new SyncPg();
		this.nk = fakeNk(this.pg);
		this.db = nkDb(this.nk);
		setClock(() => this.now);
		setRandom(() => 0.5);
		runMigrations(this.db);
	}

	advance(ms: number): void {
		this.now += ms;
	}

	ctx(userId: string | null): nkruntime.Context {
		return { env: this.env, executionMode: 'rpc', node: 'test', userId: userId || '', clientIp: '10.0.0.1' };
	}

	/** Calls an RPC; returns the parsed response or throws the Nakama-style error object. */
	call<T = Record<string, any>>(id: string, userId: string | null, payload: unknown = {}): T {
		const fn = RPC_TABLE[id];
		if (!fn) throw new Error(`no rpc ${id}`);
		const out = fn(this.ctx(userId), silentLogger, this.nk, JSON.stringify(payload));
		return JSON.parse(out as string) as T;
	}

	/** Calls an RPC that must fail; returns its error reason. */
	fail(id: string, userId: string | null, payload: unknown = {}): string {
		try {
			this.call(id, userId, payload);
		} catch (e) {
			const err = e as RpcError;
			if (typeof err.message === 'string' && typeof err.code === 'number') return err.message;
			throw e;
		}
		throw new Error(`${id} succeeded but was expected to fail`);
	}

	srv<T = Record<string, any>>(id: string, payload: unknown = {}): T {
		return this.call<T>(id, null, payload);
	}

	/** A bootstrapped adult account with one character; level and reputation set directly. */
	player(opts: { story?: boolean; level?: number; server?: string; birthYear?: number; playtimeS?: number; street?: number; civic?: number; name?: string } = {}): { userId: string; charId: string } {
		const userId = randomUUID();
		this.call('account_bootstrap', userId, {
			birth_year: opts.birthYear ?? 1995,
			consent_version: 'v1',
			consents: { analytics: true, crash_reports: true, personalised_ads: false },
		});
		const name = opts.name ?? `Player ${String.fromCharCode(65 + Math.floor(Math.random() * 26))}${String.fromCharCode(97 + Math.floor(Math.random() * 26))}${userId.replace(/[^a-f]/g, '').slice(0, 6)}`;
		const r = this.call('character_create', userId, { slot: 1, name, server_id: opts.server ?? 'mumbai-1', appearance: { face: 3 } });
		const charId = r.character.id as string;
		this.pg.query('UPDATE characters SET level = $2, street_rep = $3, civic_rep = $4 WHERE id = $1', [charId, opts.level ?? 1, opts.street ?? 0, opts.civic ?? 0]);
		this.pg.query('UPDATE account_profiles SET total_playtime_s = $2 WHERE user_id = $1', [userId, opts.playtimeS ?? 4 * 3600]);
		// Most tests are about the online city, which the prologue opens. `story: true` starts at the first mission.
		if (!opts.story) this.finishStory(userId, ['p5_brass_key', 'a1_2_tin_trunk', 'a1_5_first_page']);
		return { userId, charId };
	}

	/** Marks missions as done without rewards (test setup only). */
	finishStory(userId: string, missions: string[]): void {
		for (const id of missions) this.pg.query("INSERT INTO campaign_progress (user_id, mission_id, status, started_ms, step_ms, completed_ms) VALUES ($1, $2, 'done', $3, $3, $3)", [userId, id, this.now]);
	}

	/** Puts Cash or bank money into a character from the mint (test setup only). */
	fund(charId: string, amount: number, currency: 'cash' | 'bank' = 'cash'): void {
		this.pg.query(
			`SELECT ledger_post_group($1, 'test_fund', '{}'::jsonb, $2::jsonb)`,
			[`fund:${randomUUID()}`, JSON.stringify([
				{ owner_kind: 'system', owner_id: 'mint', currency, delta: -amount },
				{ owner_kind: 'character', owner_id: charId, currency, delta: amount },
			])],
		);
	}

	grantLicence(charId: string, cls: string, kind: 'learner' | 'full' = 'full'): void {
		this.pg.query('INSERT INTO licences (character_id, licence_class, kind, issued_ms) VALUES ($1, $2, $3, $4) ON CONFLICT (character_id, licence_class) DO UPDATE SET kind = EXCLUDED.kind', [charId, cls, kind, this.now]);
	}

	wallet(userId: string, charId: string): { cash: number; bank: number; gold: number } {
		return this.call('wallet_get', userId, { character_id: charId }) as { cash: number; bank: number; gold: number };
	}

	verify(): Record<string, unknown>[] {
		return this.pg.query('SELECT * FROM ledger_verify()').rows;
	}

	async close(): Promise<void> {
		setClock(null);
		setRandom(null);
		await this.pg.close();
	}
}

export const key = (): string => randomUUID();
