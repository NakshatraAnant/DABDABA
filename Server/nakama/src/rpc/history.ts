// History ("Itihaas") flashbacks: allocating a session server (Edgegap deploy API, or a fixed local
// server), tickets the session server checks for each joining player, and rewards that are only
// badges, guide knowledge and period cosmetics, never Cash, Gold or weapons (docs/05).
import { Call, clientRpc, serverRpc, isBanned } from '../handler';
import { Db, bool, json, num, one, str } from '../db';
import { fail } from '../errors';
import { Payload, optBool, reqId, reqInt, reqNumber, reqObject, reqString, reqStringArray, reqUuid } from '../validate';
import { Action, runIdempotent } from '../ledger';
import { getProfile } from '../repo';
import { MAX_PARTY, knowledgeFor, resolveMission } from '../domain/history';
import { toHex, sha256 } from '../domain/crypto';
import { chapterFor, isOpen } from '../domain/campaign';
import { completeChapter, heroLook, loadStory } from './campaign';
import { utf8Bytes } from '../domain/crypto';

/** Tickets are valid long enough to load the mission and reconnect after a drop. */
export const TICKET_TTL_MS = 60 * 60 * 1000;
export const NOTIFY_HISTORY_SESSION = 110;
/** Each session is a paid server, so one leader may start this many an hour, and one a minute (unique index). */
export const MAX_SESSIONS_PER_HOUR = 5;

interface Allocation {
	provider: 'edgegap' | 'local';
	ref: string | null;
	host: string;
	port: number;
	status: 'starting' | 'ready' | 'failed';
}

function newTicket(call: Call): string {
	return toHex(sha256(utf8Bytes(`${call.nk.uuidv4()}:${call.nk.uuidv4()}:${call.now}`)));
}

function edgegapBase(env: { [k: string]: string }): string {
	return (env['EDGEGAP_API_URL'] || 'https://api.edgegap.com').replace(/\/+$/, '');
}

function edgegapHeaders(env: { [k: string]: string }): { [k: string]: string } {
	return { authorization: `token ${env['EDGEGAP_API_TOKEN']}`, 'content-type': 'application/json' };
}

/** Reads host and port out of an Edgegap status response when the deployment is ready. */
export function parseEdgegapStatus(body: string, portName: string): { ready: boolean; failed: boolean; host: string; port: number } {
	let s: { current_status?: string; fqdn?: string; public_ip?: string; ports?: { [k: string]: { external?: number } }; error?: boolean };
	try {
		s = JSON.parse(body);
	} catch (_e) {
		return { ready: false, failed: false, host: '', port: 0 };
	}
	const status = String(s.current_status || '');
	const failed = status.indexOf('ERROR') >= 0 || s.error === true;
	if (status.indexOf('READY') < 0) return { ready: false, failed, host: '', port: 0 };
	const ports = s.ports || {};
	const entry = ports[portName] || ports[Object.keys(ports)[0]];
	return { ready: !!entry && !!entry.external, failed: false, host: s.fqdn || s.public_ip || '', port: entry && entry.external ? entry.external : 0 };
}

function pollEdgegap(call: Call, requestId: string, attempts: number): { ready: boolean; failed: boolean; host: string; port: number } {
	const portName = call.env['EDGEGAP_PORT_NAME'] || 'gameport';
	let last = { ready: false, failed: false, host: '', port: 0 };
	for (let i = 0; i < attempts; i++) {
		const res = call.nk.httpRequest(`${edgegapBase(call.env)}/v1/status/${encodeURIComponent(requestId)}`, 'get', edgegapHeaders(call.env), undefined, 5000);
		if (res.code >= 200 && res.code < 300) {
			last = parseEdgegapStatus(res.body, portName);
			if (last.ready || last.failed) return last;
		}
	}
	return last;
}

function allocate(call: Call, sessionId: string, missionId: string): Allocation {
	const local = call.env['DABDABA_HISTORY_LOCAL_SERVER'];
	if (local) {
		const i = local.lastIndexOf(':');
		const port = i > 0 ? parseInt(local.slice(i + 1), 10) : NaN;
		if (i <= 0 || !isFinite(port)) fail('session_unavailable', 'DABDABA_HISTORY_LOCAL_SERVER must be host:port');
		return { provider: 'local', ref: null, host: local.slice(0, i), port, status: 'ready' };
	}
	if (!call.env['EDGEGAP_API_TOKEN'] || !call.env['EDGEGAP_APP_NAME'] || !call.env['EDGEGAP_APP_VERSION']) {
		fail('session_unavailable', 'Edgegap is not configured');
	}
	const body = {
		app_name: call.env['EDGEGAP_APP_NAME'],
		version_name: call.env['EDGEGAP_APP_VERSION'],
		ip_list: call.ctx.clientIp ? [call.ctx.clientIp] : [],
		env_vars: [
			{ key: 'DABDABA_SESSION_KIND', value: 'history', is_hidden: false },
			{ key: 'DABDABA_HISTORY_SESSION_ID', value: sessionId, is_hidden: false },
			{ key: 'DABDABA_HISTORY_MISSION_ID', value: missionId, is_hidden: false },
		],
	};
	const res = call.nk.httpRequest(`${edgegapBase(call.env)}/v1/deploy`, 'post', edgegapHeaders(call.env), JSON.stringify(body), 10000);
	if (res.code < 200 || res.code >= 300) {
		call.log.error('edgegap_deploy_failed', { status: res.code, body: res.body.slice(0, 300) });
		fail('session_unavailable', `edgegap ${res.code}`);
	}
	let requestId = '';
	try {
		requestId = String((JSON.parse(res.body) as { request_id?: string }).request_id || '');
	} catch (_e) {
		requestId = '';
	}
	if (!requestId) fail('session_unavailable', 'edgegap returned no request id');
	const attempts = parseInt(call.env['EDGEGAP_STATUS_POLLS'] || '5', 10);
	const st = pollEdgegap(call, requestId, isFinite(attempts) ? Math.max(0, Math.min(20, attempts)) : 5);
	return { provider: 'edgegap', ref: requestId, host: st.host, port: st.port, status: st.failed ? 'failed' : st.ready ? 'ready' : 'starting' };
}

function startSession(call: Call, req: Payload): { [k: string]: unknown } {
	const missionId = reqId(req, 'mission_id');
	const mission = resolveMission(missionId);
	if (!mission) return fail('mission_not_found');
	if (!mission.startable) return fail('mission_not_found', 'mission is an outline, not yet playable');
	const chapter = chapterFor(mission.id);
	if (chapter) {
		// No history script reaches players before two historians have signed it (docs/05). Test builds switch this off.
		if (chapter.approved !== true && call.env['DABDABA_ALLOW_UNREVIEWED_STORY'] !== 'on') fail('mission_in_review');
		// The leader must have reached this page of the Bahi. Friends may come along at any point of their own story.
		if (!isOpen(chapter, loadStory(call.db, call.userId))) fail('story_locked');
	}
	const others = req['party_user_ids'] === undefined ? [] : reqStringArray(req, 'party_user_ids', 0, MAX_PARTY, 36);
	const party = [call.userId];
	for (const id of others) {
		const u = reqUuid({ id }, 'id');
		if (party.indexOf(u) < 0) party.push(u);
	}
	if (party.length > mission.max_players) fail('party_too_large', `at most ${mission.max_players}`);
	for (const u of party.slice(1)) {
		if (!getProfile(call.db, u)) fail('user_not_found', u);
		if (isBanned(call.db, u, call.now)) fail('banned', u);
		// A block works both ways and is not revealed to the person who was blocked.
		if (one(call.db, 'SELECT 1 AS b FROM blocks WHERE (user_id = $1 AND target_user_id = $2) OR (user_id = $2 AND target_user_id = $1) LIMIT 1', [u, call.userId])) {
			fail('user_not_found', u);
		}
	}
	const ret = reqObject(req, 'return');
	const back = {
		server_id: reqId(ret, 'server_id'),
		x: reqNumber(ret, 'x', -1e9, 1e9),
		y: reqNumber(ret, 'y', -1e9, 1e9),
		z: reqNumber(ret, 'z', -1e9, 1e9),
		yaw: reqNumber(ret, 'yaw', -360, 360),
	};
	const sessionId = call.nk.uuidv4();
	const recent = num(one(call.db, 'SELECT count(*)::int AS n FROM history_sessions WHERE leader_user_id = $1 AND created_ms > $2', [call.userId, call.now - 3600000]), 'n');
	if (recent >= MAX_SESSIONS_PER_HOUR) fail('cooldown', `${MAX_SESSIONS_PER_HOUR} sessions an hour`);
	// The row is written before the server is requested, so parallel calls cannot each start one.
	call.db.exec(
		`INSERT INTO history_sessions (id, mission_id, leader_user_id, party, return_to, provider, status, created_ms)
		 VALUES ($1, $2, $3, $4::jsonb, $5::jsonb, $6, 'starting', $7)`,
		[sessionId, mission.id, call.userId, JSON.stringify(party), JSON.stringify(back), call.env['DABDABA_HISTORY_LOCAL_SERVER'] ? 'local' : 'edgegap', call.now],
	);
	let alloc: Allocation;
	try {
		alloc = allocate(call, sessionId, mission.id);
	} catch (err) {
		call.db.exec("UPDATE history_sessions SET status = 'failed' WHERE id = $1", [sessionId]);
		throw err;
	}
	call.db.exec('UPDATE history_sessions SET provider_ref = $2, host = $3, port = $4, status = $5 WHERE id = $1', [sessionId, alloc.ref, alloc.host, alloc.port, alloc.status]);
	if (alloc.status === 'failed') fail('session_unavailable', 'deployment failed');
	const tickets: { [user: string]: string } = {};
	for (const u of party) {
		tickets[u] = newTicket(call);
		call.db.exec('INSERT INTO history_tickets (ticket, session_id, user_id, created_ms, expires_ms) VALUES ($1, $2, $3, $4, $5)', [
			tickets[u],
			sessionId,
			u,
			call.now,
			call.now + TICKET_TTL_MS,
		]);
	}
	for (const u of party.slice(1)) {
		try {
			call.nk.notificationSend(
				u,
				'Flashback invite',
				{ session_id: sessionId, mission_id: mission.id, host: alloc.host, port: alloc.port, ticket: tickets[u], status: alloc.status, leader_user_id: call.userId },
				NOTIFY_HISTORY_SESSION,
				call.userId,
				true,
			);
		} catch (_e) {
			call.log.warn('history_invite_failed', { target: u });
		}
	}
	call.log.info('history_session_started', { session: sessionId, mission: mission.id, provider: alloc.provider, party: party.length, status: alloc.status });
	return { session_id: sessionId, host: alloc.host, port: alloc.port, ticket: tickets[call.userId], status: alloc.status };
}

function sessionRow(db: Db, id: string): { [k: string]: unknown } | null {
	return one(db, 'SELECT id, mission_id, party::text AS party, return_to::text AS return_to, provider, provider_ref, host, port, status FROM history_sessions WHERE id = $1', [id]);
}

function sessionStatus(call: Call, req: Payload): { [k: string]: unknown } {
	const id = reqUuid(req, 'session_id');
	const s = sessionRow(call.db, id);
	if (!s) return fail('session_not_found');
	const party = json<string[]>(s, 'party', []);
	if (party.indexOf(call.userId) < 0) fail('not_in_session');
	let status = str(s, 'status');
	let host = str(s, 'host');
	let port = num(s, 'port');
	if (status === 'starting' && str(s, 'provider') === 'edgegap' && str(s, 'provider_ref')) {
		const st = pollEdgegap(call, str(s, 'provider_ref'), 1);
		if (st.ready || st.failed) {
			status = st.failed ? 'failed' : 'ready';
			host = st.host;
			port = st.port;
			call.db.exec('UPDATE history_sessions SET status = $2, host = $3, port = $4 WHERE id = $1', [id, status, host, port]);
		}
	}
	const t = one(call.db, 'SELECT ticket FROM history_tickets WHERE session_id = $1 AND user_id = $2', [id, call.userId]);
	return { session_id: id, status, host, port, ticket: str(t, 'ticket') };
}

function sessionTicket(call: Call, req: Payload): { [k: string]: unknown } {
	const ticket = reqString(req, 'ticket', 128);
	const t = one(call.db, 'SELECT session_id, user_id, expires_ms FROM history_tickets WHERE ticket = $1', [ticket]);
	if (!t || num(t, 'expires_ms') <= call.now) return fail('ticket_invalid');
	const s = sessionRow(call.db, str(t, 'session_id'));
	if (!s) return fail('session_not_found');
	if (isBanned(call.db, str(t, 'user_id'), call.now)) fail('banned');
	call.db.exec('UPDATE history_tickets SET used_ms = coalesce(used_ms, $2) WHERE ticket = $1', [ticket, call.now]);
	return { user_id: str(t, 'user_id'), mission_id: str(s, 'mission_id'), session_id: str(s, 'id'), return: json(s, 'return_to', {}), ...heroLook(call.db, str(t, 'user_id')) };
}

function complete(call: Call, req: Payload): { [k: string]: unknown } {
	const userId = reqUuid(req, 'user_id');
	const missionId = reqId(req, 'mission_id');
	const score = reqInt(req, 'score', 0, 100);
	const checkpoints = reqInt(req, 'checkpoint_count', 0, 1000);
	const sessionId = reqUuid(req, 'session_id');
	const quizPassed = optBool(req, 'quiz_passed', false);
	const s = sessionRow(call.db, sessionId);
	if (!s) return fail('session_not_found');
	if (str(s, 'mission_id') !== missionId) fail('mission_not_found', 'mission does not match the session');
	if (json<string[]>(s, 'party', []).indexOf(userId) < 0) fail('not_in_session');
	const mission = resolveMission(missionId);
	if (!mission) return fail('mission_not_found');
	const knowledge = knowledgeFor(score);
	runIdempotent(
		call.db,
		call.now,
		`history:${sessionId}:${userId}`,
		() => {
			// No money entries: history never pays Cash, Gold or items of the roleplay economy.
			const actions: Action[] = [
				{
					sql: `INSERT INTO history_completions (user_id, mission_id, best_score, checkpoint_count, session_id, completed_ms)
						VALUES ($1->>'user_id', $1->>'mission_id', ($1->>'score')::int, ($1->>'checkpoints')::int, $1->>'session_id', ($1->>'now')::bigint)
						ON CONFLICT (user_id, mission_id) DO UPDATE SET best_score = greatest(history_completions.best_score, EXCLUDED.best_score),
							checkpoint_count = greatest(history_completions.checkpoint_count, EXCLUDED.checkpoint_count), completed_ms = EXCLUDED.completed_ms`,
					args: { user_id: userId, mission_id: mission.id, score, checkpoints, session_id: sessionId, now: call.now },
				},
				{
					sql: `INSERT INTO history_badges (user_id, badge_id, mission_id, created_ms) VALUES ($1->>'user_id', $1->>'badge', $1->>'mission_id', ($1->>'now')::bigint)
						ON CONFLICT (user_id, badge_id) DO NOTHING`,
					args: { user_id: userId, badge: mission.badge, mission_id: mission.id, now: call.now },
				},
			];
			for (const placeId of mission.place_ids) {
				actions.push({
					sql: `INSERT INTO guide_licences (user_id, place_id, knowledge, licensed, updated_ms)
						VALUES ($1->>'user_id', $1->>'place_id', ($1->>'knowledge')::int, ($1->>'licensed')::boolean, ($1->>'now')::bigint)
						ON CONFLICT (user_id, place_id) DO UPDATE SET knowledge = guide_licences.knowledge + EXCLUDED.knowledge,
							licensed = guide_licences.licensed OR EXCLUDED.licensed, updated_ms = EXCLUDED.updated_ms`,
					args: { user_id: userId, place_id: placeId, knowledge, licensed: quizPassed, now: call.now },
				});
			}
			for (const cid of mission.cosmetics) {
				actions.push({
					sql: `INSERT INTO cosmetics_owned (user_id, cosmetic_id, source, created_ms) VALUES ($1->>'user_id', $1->>'cosmetic_id', 'history', ($1->>'now')::bigint)
						ON CONFLICT (user_id, cosmetic_id) DO NOTHING`,
					args: { user_id: userId, cosmetic_id: cid, now: call.now },
				});
			}
			return { reason: 'history_complete', ref: { user_id: userId, mission_id: mission.id, session_id: sessionId, score }, actions };
		},
		() => ({}),
	);
	const chapter = chapterFor(mission.id);
	const story = chapter ? completeChapter(call, userId, chapter) : false;
	const guides = mission.place_ids.map((placeId) => {
		const g = one(call.db, 'SELECT knowledge, licensed FROM guide_licences WHERE user_id = $1 AND place_id = $2', [userId, placeId]);
		return { place_id: placeId, knowledge: num(g, 'knowledge'), licensed: bool(g, 'licensed') };
	});
	return {
		mission_id: mission.id,
		badge: mission.badge,
		cosmetics: mission.cosmetics,
		guides,
		story_advanced: story,
	};
}

function progress(call: Call): { [k: string]: unknown } {
	return {
		badges: call.db.query('SELECT badge_id, mission_id, created_ms FROM history_badges WHERE user_id = $1 ORDER BY created_ms', [call.userId]).map((r) => ({
			badge_id: str(r, 'badge_id'),
			mission_id: str(r, 'mission_id'),
			earned_ms: num(r, 'created_ms'),
		})),
		completed_missions: call.db.query('SELECT mission_id, best_score, completed_ms FROM history_completions WHERE user_id = $1 ORDER BY completed_ms', [call.userId]).map((r) => ({
			mission_id: str(r, 'mission_id'),
			best_score: num(r, 'best_score'),
			completed_ms: num(r, 'completed_ms'),
		})),
		guide_licences: call.db.query('SELECT place_id, knowledge, licensed FROM guide_licences WHERE user_id = $1 ORDER BY place_id', [call.userId]).map((r) => ({
			place_id: str(r, 'place_id'),
			knowledge: num(r, 'knowledge'),
			licensed: bool(r, 'licensed'),
		})),
	};
}

export function rpcHistoryStartSession(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return clientRpc('history_start_session', ctx, logger, nk, payload, startSession);
}
export function rpcHistorySessionStatus(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return clientRpc('history_session_status', ctx, logger, nk, payload, sessionStatus);
}
export function rpcHistoryProgress(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return clientRpc('history_progress', ctx, logger, nk, payload, progress);
}
export function rpcSrvHistorySessionTicket(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return serverRpc('srv_history_session_ticket', ctx, logger, nk, payload, sessionTicket);
}
export function rpcSrvHistoryComplete(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return serverRpc('srv_history_complete', ctx, logger, nk, payload, complete);
}
