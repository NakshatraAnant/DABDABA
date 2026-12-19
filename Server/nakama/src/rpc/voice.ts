// Proximity voice rooms. Only the city server asks, and only for players whose 18+ status this backend has
// verified (D-807). Bans and mutes are read here at that moment, never taken from the caller.
import { Call, clientRpc, isBanned, serverRpc } from '../handler';
import { fail } from '../errors';
import { Payload, reqId, reqUuid } from '../validate';
import { requireProfile } from '../repo';
import { requireOnlineCity } from './campaign';
import { VoiceProvider, voiceProvider } from '../domain/voice';

function provider(call: Call): VoiceProvider {
	const p = voiceProvider(call.env, (url, method, headers, body) => call.nk.httpRequest(url, method, headers, body, 5000));
	return p || fail('voice_unavailable', 'not configured');
}

function join(call: Call, req: Payload): { [k: string]: unknown } {
	const userId = reqUuid(req, 'user_id');
	const room = reqId(req, 'server_id');
	const p = requireProfile(call.db, userId);
	if (isBanned(call.db, userId, call.now)) fail('banned');
	if (!p.verified_adult || p.age_blocked) fail('not_verified_adult');
	requireOnlineCity(call.db, userId);
	// A moderator's mute covers speech as well as text.
	if (p.chat_muted_until_ms > call.now) fail('voice_muted');
	const answer = provider(call).admit(userId, room, p.shadow_muted);
	if (answer.status === 'unavailable') return fail('voice_unavailable', answer.detail);
	if (answer.status === 'no_account') return { status: 'no_account' };
	return { status: 'ready', room, participant_id: answer.access.participant_id, credentials: answer.access.credentials };
}

function leave(call: Call, req: Payload): { [k: string]: unknown } {
	const userId = reqUuid(req, 'user_id');
	return { removed: provider(call).remove(userId, reqId(req, 'server_id')) };
}

/**
 * Epic calls this with the player's own session token to learn who they are (OpenID "UserInfo" endpoint).
 * It returns the random account id and nothing else, and only for players who may use voice.
 */
function identity(call: Call): { [k: string]: unknown } {
	if (!requireProfile(call.db, call.userId).verified_adult) fail('not_verified_adult');
	return { sub: call.userId };
}

export function rpcSrvVoiceJoin(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return serverRpc('srv_voice_join', ctx, logger, nk, payload, join);
}
export function rpcSrvVoiceLeave(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return serverRpc('srv_voice_leave', ctx, logger, nk, payload, leave);
}
export function rpcVoiceIdentity(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return clientRpc('voice_identity', ctx, logger, nk, payload, identity);
}
