// Safety: reports (with the 60 s clip attached by the game server), block lists, the moderation
// queue and actions (warn, mute, kick, temp ban, perm ban, strikes with escalation, shadow-mute),
// events for dedicated servers to enforce kicks and mutes, and the chat filter hook.
import { Call, clientRpc, serverRpc, isBanned } from '../handler';
import { Db, json, num, nkDb, one, str } from '../db';
import { fail } from '../errors';
import { Payload, optId, optInt, optString, reqEnum, reqString, reqStringArray, reqUuid } from '../validate';
import { getProfile, membership } from '../repo';
import { MOD_ACTIONS, ModAction, DEFAULT_MUTE_S, DEFAULT_TEMP_BAN_S, MAX_DURATION_S, addsStrike, strikePenalty } from '../domain/moderation';
import { filterChat } from '../domain/textfilter';
import { istDay } from '../domain/time';
import { makeLog } from '../log';
import { nowMs } from '../clock';
import { isOnlineOpen } from './campaign';

export const REPORT_REASONS = ['harassment', 'hate_speech', 'cheating', 'random_killing', 'vehicle_ramming', 'griefing', 'impersonation', 'real_money_trading', 'underage', 'inappropriate_name', 'other'] as const;
/** Reports one player may file per IST day, so the queue cannot be flooded. */
export const MAX_REPORTS_PER_DAY = 20;

/** Nakama's channel types. */
const CHANNEL_ROOM = 1;
const CHANNEL_DIRECT = 2;

/** Notification codes the client understands (positive codes are ours; Nakama reserves negatives). */
export const NOTIFY = { WARN: 101, MUTE: 102, KICK: 103, BAN: 104 } as const;

function userExists(db: Db, userId: string): boolean {
	return getProfile(db, userId) !== null || one(db, 'SELECT 1 AS c FROM characters WHERE user_id = $1 LIMIT 1', [userId]) !== null;
}

function report(call: Call, req: Payload): { [k: string]: unknown } {
	const target = reqUuid(req, 'target_user_id');
	if (target === call.userId) fail('self_target');
	if (!userExists(call.db, target)) fail('user_not_found');
	const reason = reqEnum(req, 'reason', REPORT_REASONS);
	const details = optString(req, 'details', 1000) || '';
	const clipId = optId(req, 'clip_id');
	const excerpt = optString(req, 'chat_excerpt', 4000) || '';
	const dayStart = Date.parse(`${istDay(call.now)}T00:00:00+05:30`);
	const today = num(one(call.db, 'SELECT count(*)::int AS n FROM reports WHERE reporter_user_id = $1 AND created_ms >= $2', [call.userId, dayStart]), 'n');
	if (today >= MAX_REPORTS_PER_DAY) fail('daily_cap');
	const id = call.nk.uuidv4();
	call.db.exec(
		`INSERT INTO reports (id, reporter_user_id, target_user_id, reason, details, clip_id, chat_excerpt, status, created_ms)
		 VALUES ($1, $2, $3, $4, $5, $6, $7, 'open', $8)`,
		[id, call.userId, target, reason, details, clipId, excerpt, call.now],
	);
	call.log.info('report_filed', { report: id, target, reason });
	return { report_id: id };
}

function block(call: Call, req: Payload): { [k: string]: unknown } {
	const target = reqUuid(req, 'target_user_id');
	if (target === call.userId) fail('self_target');
	call.db.exec('INSERT INTO blocks (user_id, target_user_id, created_ms) VALUES ($1, $2, $3) ON CONFLICT DO NOTHING', [call.userId, target, call.now]);
	return {};
}

function unblock(call: Call, req: Payload): { [k: string]: unknown } {
	call.db.exec('DELETE FROM blocks WHERE user_id = $1 AND target_user_id = $2', [call.userId, reqUuid(req, 'target_user_id')]);
	return {};
}

function blockList(call: Call): { [k: string]: unknown } {
	return { blocked: call.db.query('SELECT target_user_id FROM blocks WHERE user_id = $1 ORDER BY created_ms', [call.userId]).map((r) => str(r, 'target_user_id')) };
}

function moderatorRole(db: Db, userId: string): string | null {
	const r = one(db, 'SELECT role FROM moderators WHERE user_id = $1', [userId]);
	return r ? str(r, 'role') : null;
}

function requireModerator(call: Call): string {
	return moderatorRole(call.db, call.userId) || fail('not_moderator');
}

function queue(call: Call, req: Payload): { [k: string]: unknown } {
	requireModerator(call);
	const status = req['status'] === undefined ? 'open' : reqEnum(req, 'status', ['open', 'actioned', 'dismissed'] as const);
	const limit = optInt(req, 'limit', 1, 200) || 50;
	const rows = call.db.query(
		`SELECT r.id, r.reporter_user_id, r.target_user_id, r.reason, r.details, r.clip_id, r.clip_uri, r.chat_excerpt, r.chat_log::text AS chat_log,
			r.status, r.created_ms, coalesce(p.strikes, 0) AS strikes, coalesce(i.verdict, '') AS integrity,
			(SELECT count(*)::int FROM reports x WHERE x.target_user_id = r.target_user_id) AS reports_against
		 FROM reports r LEFT JOIN account_profiles p ON p.user_id = r.target_user_id
			LEFT JOIN integrity_checks i ON i.user_id = r.target_user_id
		 WHERE r.status = $1 ORDER BY r.created_ms LIMIT $2`,
		[status, limit],
	);
	return {
		reports: rows.map((r) => ({
			id: str(r, 'id'),
			reporter_user_id: str(r, 'reporter_user_id'),
			target_user_id: str(r, 'target_user_id'),
			reason: str(r, 'reason'),
			details: str(r, 'details'),
			clip_id: str(r, 'clip_id') || null,
			clip_uri: str(r, 'clip_uri') || null,
			chat_excerpt: str(r, 'chat_excerpt'),
			chat_log: json(r, 'chat_log', null),
			status: str(r, 'status'),
			created_ms: num(r, 'created_ms'),
			target_strikes: num(r, 'strikes'),
			target_app_suspicious: str(r, 'integrity') === 'suspicious',
			reports_against_target: num(r, 'reports_against'),
		})),
	};
}

function notify(nk: nkruntime.Nakama, userId: string, code: number, subject: string, content: { [k: string]: unknown }): void {
	try {
		nk.notificationSend(userId, subject, content, code, null, true);
	} catch (_e) {
		// Notifications are best-effort; the moderation event and the record are what enforce the action.
	}
}

function queueEvent(db: Db, userId: string, kind: string, payload: { [k: string]: unknown }, now: number): void {
	db.exec('INSERT INTO moderation_events (user_id, kind, payload, created_ms) VALUES ($1, $2, $3::jsonb, $4)', [userId, kind, JSON.stringify(payload), now]);
}

export interface ApplyResult {
	action: ModAction | 'mute' | 'temp_ban' | 'perm_ban' | 'warn';
	strikes: number;
	duration_s: number | null;
	until_ms: number | null;
}

/** Applies one moderation action; `strike` resolves to the next rung of the ladder. */
export function applyModeration(
	db: Db,
	nk: nkruntime.Nakama,
	moderator: string,
	target: string,
	action: ModAction,
	reason: string,
	durationS: number | null,
	reportId: string | null,
	now: number,
): ApplyResult {
	const p = getProfile(db, target);
	let strikes = p ? p.strikes : 0;
	if (addsStrike(action)) strikes += 1;
	let effective: ModAction = action;
	let duration = durationS;
	if (action === 'strike') {
		const pen = strikePenalty(strikes);
		effective = pen.action;
		duration = pen.duration_s;
	}
	let until: number | null = null;
	switch (effective) {
		case 'warn':
			notify(nk, target, NOTIFY.WARN, 'Warning from moderators', { reason });
			break;
		case 'mute':
			until = now + (duration || DEFAULT_MUTE_S) * 1000;
			db.exec('UPDATE account_profiles SET chat_muted_until_ms = $2 WHERE user_id = $1', [target, until]);
			notify(nk, target, NOTIFY.MUTE, 'You are muted', { until_ms: until, reason });
			break;
		case 'unmute':
			db.exec('UPDATE account_profiles SET chat_muted_until_ms = 0 WHERE user_id = $1', [target]);
			break;
		case 'kick':
			queueEvent(db, target, 'kick', { reason }, now);
			notify(nk, target, NOTIFY.KICK, 'Removed from the server', { reason });
			break;
		case 'temp_ban':
		case 'perm_ban':
			until = effective === 'temp_ban' ? now + (duration || DEFAULT_TEMP_BAN_S) * 1000 : null;
			db.exec(
				`INSERT INTO bans (user_id, until_ms, reason, created_ms) VALUES ($1, $2, $3, $4)
				 ON CONFLICT (user_id) DO UPDATE SET until_ms = EXCLUDED.until_ms, reason = EXCLUDED.reason, created_ms = EXCLUDED.created_ms`,
				[target, until, reason, now],
			);
			queueEvent(db, target, 'kick', { reason, banned_until_ms: until }, now);
			notify(nk, target, NOTIFY.BAN, 'Account banned', { until_ms: until, reason });
			// A permanent ban also blocks sign-in at Nakama's own authentication layer.
			if (effective === 'perm_ban') nk.usersBanId([target]);
			break;
		case 'unban':
			db.exec('DELETE FROM bans WHERE user_id = $1', [target]);
			nk.usersUnbanId([target]);
			break;
		case 'shadow_mute':
		case 'unshadow_mute':
			db.exec('UPDATE account_profiles SET shadow_muted = $2 WHERE user_id = $1', [target, effective === 'shadow_mute']);
			break;
		case 'dismiss':
			break;
		default:
			return fail('action_unknown');
	}
	if (strikes !== (p ? p.strikes : 0)) db.exec('UPDATE account_profiles SET strikes = $2 WHERE user_id = $1', [target, strikes]);
	db.exec(
		`INSERT INTO moderation_actions (id, target_user_id, moderator, action, reason, report_id, duration_s, strikes_after, created_ms)
		 VALUES ($1, $2, $3, $4, $5, $6, $7, $8, $9)`,
		[nk.uuidv4(), target, moderator, action === 'strike' ? `strike:${effective}` : action, reason, reportId, duration, strikes, now],
	);
	if (reportId) {
		db.exec('UPDATE reports SET status = $2, resolved_ms = $3, resolved_by = $4 WHERE id = $1', [reportId, action === 'dismiss' ? 'dismissed' : 'actioned', now, moderator]);
	}
	return { action: effective, strikes, duration_s: duration, until_ms: until };
}

function modAction(call: Call, req: Payload): { [k: string]: unknown } {
	const role = requireModerator(call);
	const action = reqEnum(req, 'action', MOD_ACTIONS);
	const reason = reqString(req, 'reason', 500);
	const reportId = optId(req, 'report_id');
	let target = req['target_user_id'] === undefined && reportId ? '' : reqUuid(req, 'target_user_id');
	if (reportId) {
		const r = one(call.db, 'SELECT target_user_id FROM reports WHERE id = $1', [reportId]);
		if (!r) return fail('report_not_found');
		if (!target) target = str(r, 'target_user_id');
	}
	if (target === call.userId) fail('self_target');
	const minutes = optInt(req, 'duration_minutes', 1, MAX_DURATION_S / 60);
	// Only admins act on other moderators.
	if (moderatorRole(call.db, target) && role !== 'admin') fail('not_moderator');
	const res = applyModeration(call.db, call.nk, call.userId, target, action, reason, minutes ? minutes * 60 : null, reportId, call.now);
	call.log.info('mod_action', { target, action, effective: res.action, strikes: res.strikes });
	return { action: { target_user_id: target, requested: action, applied: res.action, strikes: res.strikes, duration_s: res.duration_s, until_ms: res.until_ms } };
}

function reportClip(call: Call, req: Payload): { [k: string]: unknown } {
	const reportId = reqString(req, 'report_id', 64);
	const clip = reqString(req, 'clip_uri', 1000);
	const chatLog = req['chat_log'];
	if (chatLog !== undefined && !Array.isArray(chatLog)) fail('bad_payload', 'chat_log');
	const text = JSON.stringify(chatLog || []);
	if (text.length > 64 * 1024) fail('bad_payload', 'chat_log too large');
	const n = call.db.exec('UPDATE reports SET clip_uri = $2, chat_log = $3::jsonb WHERE id = $1', [reportId, clip, text]);
	if (n === 0) fail('report_not_found');
	return { attached: true };
}

const KICK_VALID_MS = 2 * 60 * 1000;

/** Every city server asks about the players it has, so an order always reaches the right server. */
function moderationPoll(call: Call, req: Payload): { [k: string]: unknown } {
	const users = JSON.stringify(reqStringArray(req, 'user_ids', 1, 200, 64));
	// An older kick was meant for a visit that is over.
	const events = call.db.query(
		`UPDATE moderation_events SET delivered_ms = $2 WHERE delivered_ms IS NULL AND kind = 'kick' AND created_ms > $3
			AND user_id IN (SELECT jsonb_array_elements_text($1::jsonb)) RETURNING user_id, payload::text AS payload`,
		[users, call.now, call.now - KICK_VALID_MS],
	);
	// Leaders change ranks from their phones, straight in this database; this is how the city server hears of it.
	const characters = req['character_ids'] === undefined ? [] : reqStringArray(req, 'character_ids', 0, 200, 64);
	const factions = characters.length
		? call.db.query('SELECT c.id, m.faction_id, m.rank FROM characters c LEFT JOIN faction_members m ON m.character_id = c.id WHERE c.id IN (SELECT jsonb_array_elements_text($1::jsonb))', [JSON.stringify(characters)])
		: [];
	const states = call.db.query(
		`SELECT p.user_id, p.verified_adult AND NOT p.age_blocked AS voice, p.age_blocked, p.chat_muted_until_ms > $2 AS muted, p.shadow_muted, b.user_id IS NOT NULL AS banned, coalesce(b.reason, '') AS ban_reason
			FROM account_profiles p LEFT JOIN bans b ON b.user_id = p.user_id AND (b.until_ms IS NULL OR b.until_ms > $2)
			WHERE p.user_id IN (SELECT jsonb_array_elements_text($1::jsonb))`,
		[users, call.now],
	);
	return {
		factions: factions.map((r) => ({ character_id: str(r, 'id'), faction_id: r['faction_id'] ? str(r, 'faction_id') : null, rank: r['rank'] ? num(r, 'rank') : 0 })),
		players: states.map((r) => {
			const kick = events.find((e) => str(e, 'user_id') === str(r, 'user_id'));
			const banned = r['banned'] === true;
			const closed = r['age_blocked'] === true;
			const reason = closed ? 'below_minimum_age' : banned ? str(r, 'ban_reason') : kick ? String((json(kick, 'payload', {}) as { reason?: string }).reason || '') : '';
			return { user_id: str(r, 'user_id'), muted: r['muted'] === true, shadow_muted: r['shadow_muted'] === true, voice_eligible: r['voice'] === true, banned, kick: banned || closed || !!kick, reason };
		}),
	};
}

function modGrant(call: Call, req: Payload): { [k: string]: unknown } {
	const target = reqUuid(req, 'user_id');
	const role = reqEnum(req, 'role', ['moderator', 'admin', 'none'] as const);
	if (role === 'none') call.db.exec('DELETE FROM moderators WHERE user_id = $1', [target]);
	else call.db.exec('INSERT INTO moderators (user_id, role, created_ms) VALUES ($1, $2, $3) ON CONFLICT (user_id) DO UPDATE SET role = EXCLUDED.role', [target, role, call.now]);
	call.log.info('moderator_role', { target, role });
	return { user_id: target, role };
}

/**
 * Chat filter (ChannelMessageSend before-hook): banned or muted players cannot post, slurs are
 * dropped, profanity passes with `profanity: true` and a masked copy so readers who filter
 * profanity see the masked text (docs/01: slurs blocked, profanity optional).
 */
export function beforeChannelMessageSend(
	ctx: nkruntime.Context,
	logger: nkruntime.Logger,
	nk: nkruntime.Nakama,
	envelope: nkruntime.EnvelopeChannelMessageSend,
): nkruntime.EnvelopeChannelMessageSend | void {
	const log = makeLog(logger, { hook: 'channel_message_send', user: ctx.userId || null });
	const db = nkDb(nk);
	const now = nowMs();
	const userId = ctx.userId || '';
	if (!userId) return;
	if (isBanned(db, userId, now)) {
		log.warn('chat_rejected', { reason: 'banned' });
		return;
	}
	const p = getProfile(db, userId);
	if (p && p.chat_muted_until_ms > now) {
		log.info('chat_rejected', { reason: 'muted' });
		return;
	}
	let content: { [k: string]: unknown };
	try {
		content = JSON.parse(envelope.channelMessageSend.content || '{}');
	} catch (_e) {
		log.warn('chat_rejected', { reason: 'bad_content' });
		return;
	}
	const text = typeof content['message'] === 'string' ? (content['message'] as string) : typeof content['text'] === 'string' ? (content['text'] as string) : '';
	if (text.length > 500) {
		log.info('chat_rejected', { reason: 'too_long' });
		return;
	}
	const verdict = filterChat(text);
	if (verdict.blocked) {
		log.warn('chat_rejected', { reason: verdict.reason });
		return;
	}
	content['profanity'] = verdict.profanity;
	if (verdict.profanity) content['masked'] = verdict.masked;
	envelope.channelMessageSend.content = JSON.stringify(content);
	return envelope;
}

/** The same shortening the game applies to each part of a room name (DabdabaRules ChatChannels.cpp). */
function channelPart(part: string): string {
	return part.toLowerCase().replace(/[^a-z0-9_-]/g, '').slice(0, 24);
}

const RADIO_ITEM = 'gear_radio';

/**
 * Who may enter a chat room. City, zone and Chirp rooms need a character in that city; public radio also needs a radio;
 * faction radio needs a member. Knowing a room's name is never enough.
 */
export function mayJoinRoom(db: Db, userId: string, room: string): boolean {
	const parts = room.split('.');
	const characters = db.query('SELECT id, server_id FROM characters WHERE user_id = $1', [userId]);
	if (parts[0] === 'fr') return /^fr\.[0-9a-f]{16}$/.test(room) && characters.some((c) => membership(db, str(c, 'id')) !== null);
	const here = characters.filter((c) => channelPart(str(c, 'server_id')) === parts[1]);
	if (here.length === 0) return false;
	if (parts[0] === 'city' || parts[0] === 'chirp') return parts.length === 2;
	if (parts[0] === 'zone') return parts.length === 3 && parts[2] !== '';
	if (parts[0] !== 'radio' || parts.length !== 3 || !/^\d{1,5}$/.test(parts[2] as string)) return false;
	return here.some((c) => one(db, 'SELECT 1 AS c FROM inventory WHERE character_id = $1 AND item_id = $2 AND quantity > 0', [str(c, 'id'), RADIO_ITEM]) !== null);
}

/** Room join check (ChannelJoin before-hook). Returning nothing refuses the join. Nakama checks group membership itself. */
export function beforeChannelJoin(
	ctx: nkruntime.Context,
	logger: nkruntime.Logger,
	nk: nkruntime.Nakama,
	envelope: nkruntime.EnvelopeChannelJoin,
): nkruntime.EnvelopeChannelJoin | void {
	const db = nkDb(nk);
	const userId = ctx.userId || '';
	const join = envelope.channelJoin;
	if (!userId || isBanned(db, userId, nowMs())) return;
	let allowed = true;
	if (join.type === CHANNEL_ROOM) allowed = isOnlineOpen(db, userId) && mayJoinRoom(db, userId, join.target);
	else if (join.type === CHANNEL_DIRECT) {
		allowed = one(db, 'SELECT 1 AS c FROM blocks WHERE (user_id = $1 AND target_user_id = $2) OR (user_id = $2 AND target_user_id = $1)', [userId, join.target]) === null;
	}
	if (allowed) return envelope;
	makeLog(logger, { hook: 'channel_join', user: userId }).warn('join_rejected', { type: join.type });
}

export function rpcReportPlayer(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return clientRpc('report_player', ctx, logger, nk, payload, report);
}
export function rpcBlockPlayer(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return clientRpc('block_player', ctx, logger, nk, payload, block);
}
export function rpcUnblockPlayer(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return clientRpc('unblock_player', ctx, logger, nk, payload, unblock);
}
export function rpcBlockList(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return clientRpc('block_list', ctx, logger, nk, payload, blockList);
}
export function rpcModQueue(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return clientRpc('mod_queue', ctx, logger, nk, payload, queue);
}
export function rpcModAction(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return clientRpc('mod_action', ctx, logger, nk, payload, modAction);
}
export function rpcSrvReportClip(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return serverRpc('srv_report_clip', ctx, logger, nk, payload, reportClip);
}
export function rpcSrvModerationPoll(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return serverRpc('srv_moderation_poll', ctx, logger, nk, payload, moderationPoll);
}
export function rpcSrvModGrant(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return serverRpc('srv_mod_grant', ctx, logger, nk, payload, modGrant);
}
