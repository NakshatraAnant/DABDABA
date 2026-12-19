// A fake Nakama runtime for integration tests: SQL goes to real PostgreSQL (PGlite) with the real
// migrations; the other nk calls the module uses are recorded or simulated.
import { randomUUID } from 'node:crypto';
import { SyncPg } from './syncPg';

export interface Notification {
	userId: string;
	subject: string;
	content: Record<string, unknown>;
	code: number;
}

export interface FakeNk extends nkruntime.Nakama {
	pg: SyncPg;
	notifications: Notification[];
	banned: Set<string>;
	/** Accepted friends by user id. */
	friends: Map<string, string[]>;
	deletedAccounts: string[];
	httpHandler: (url: string, method: string, body?: string) => nkruntime.HttpResponse;
	httpCalls: { url: string; method: string; body?: string }[];
	/** Tokens Google would refuse. */
	invalidTokens: Set<string>;
}

export function fakeNk(pg: SyncPg): FakeNk {
	const nk: FakeNk = {
		pg,
		notifications: [],
		banned: new Set(),
		friends: new Map(),
		deletedAccounts: [],
		httpCalls: [],
		invalidTokens: new Set(),
		httpHandler: () => ({ code: 500, headers: {}, body: '{}' }),
		sqlQuery(query: string, params: unknown[] = []) {
			return pg.query(query, params).rows;
		},
		sqlExec(query: string, params: unknown[] = []) {
			const r = params.length === 0 ? pg.exec(query) : pg.query(query, params);
			return { rowsAffected: r.affected };
		},
		httpRequest(url, method, _headers, body) {
			nk.httpCalls.push({ url, method, body });
			return nk.httpHandler(url, method, body);
		},
		friendsList: (userId) => ({ friends: (nk.friends.get(userId) || []).map((id) => ({ user: { userId: id }, state: 0 })) }),
		uuidv4: () => randomUUID(),
		jwtGenerate: (algorithm, _key, claims) => `${algorithm}.${Buffer.from(JSON.stringify(claims)).toString('base64url')}.signed`,
		notificationSend(userId, subject, content, code) {
			nk.notifications.push({ userId, subject, content, code });
		},
		purchaseValidateGoogle(userId, receipt) {
			const r = JSON.parse(receipt) as { productId: string; purchaseToken: string };
			if (nk.invalidTokens.has(r.purchaseToken)) throw new Error('google: purchase token invalid');
			return {
				validatedPurchases: [
					{ userId, productId: r.productId, transactionId: `GPA.${r.purchaseToken}`, store: 'GOOGLE_PLAY_STORE', refundTime: 0, seenBefore: false },
				],
			};
		},
		accountGetId(userId: string) {
			return { user: { userId, username: userId.slice(0, 8) } };
		},
		accountDeleteId(userId: string) {
			nk.deletedAccounts.push(userId);
		},
		usersBanId(ids: string[]) {
			ids.forEach((i) => nk.banned.add(i));
		},
		usersUnbanId(ids: string[]) {
			ids.forEach((i) => nk.banned.delete(i));
		},
	};
	return nk;
}

export const silentLogger: nkruntime.Logger = {
	info() {},
	/** DABDABA_TEST_LOG=1 prints rejected calls with their detail, for debugging a failing test. */
	warn(...args: unknown[]) {
		if (process.env.DABDABA_TEST_LOG) console.log(...args);
	},
	error() {},
	debug() {},
};
