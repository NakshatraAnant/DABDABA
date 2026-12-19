// Voice rooms behind one interface, so the provider can change without touching the rules. The Epic
// Online Services implementation follows Epic's Connect and Voice web API pages (D-809). The secret stays
// here; a phone only ever receives its own room token.

export interface VoiceAccess {
	participant_id: string;
	/** Handed to the voice plugin as it is. */
	credentials: string;
}

export type VoiceAnswer = { status: 'ready'; access: VoiceAccess } | { status: 'no_account' } | { status: 'unavailable'; detail: string };

export interface VoiceProvider {
	name: string;
	/** Room access for one player. silenced: they join, but nobody hears them. */
	admit(userId: string, room: string, silenced: boolean): VoiceAnswer;
	/** Ends the player's access at once; their token stops working too. */
	remove(userId: string, room: string): boolean;
}

type Http = (url: string, method: 'get' | 'post' | 'delete', headers: { [k: string]: string }, body?: string) => { code: number; body: string };

const EOS_API = 'https://api.epicgames.dev';

export function base64(s: string): string {
	const A = 'ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/';
	let out = '';
	for (let i = 0; i < s.length; i += 3) {
		const a = s.charCodeAt(i);
		const b = i + 1 < s.length ? s.charCodeAt(i + 1) : 0;
		const c = i + 2 < s.length ? s.charCodeAt(i + 2) : 0;
		out += A[a >> 2] + A[((a & 3) << 4) | (b >> 4)] + (i + 1 < s.length ? A[((b & 15) << 2) | (c >> 6)] : '=') + (i + 2 < s.length ? A[c & 63] : '=');
	}
	return out;
}

function parse(body: string): { [k: string]: any } {
	try {
		return JSON.parse(body) || {};
	} catch (_e) {
		return {};
	}
}

export function eosProvider(env: { [k: string]: string }, http: Http): VoiceProvider {
	const deployment = env['EOS_DEPLOYMENT_ID'];
	const token = (): string | null => {
		const res = http(
			`${EOS_API}/auth/v1/oauth/token`,
			'post',
			{ 'Content-Type': 'application/x-www-form-urlencoded', Authorization: `Basic ${base64(`${env['EOS_CLIENT_ID']}:${env['EOS_CLIENT_SECRET']}`)}` },
			`grant_type=client_credentials&deployment_id=${encodeURIComponent(deployment)}`,
		);
		const t = res.code === 200 ? parse(res.body).access_token : null;
		return typeof t === 'string' ? t : null;
	};
	/** The player's Epic product user id. Epic holds it, keyed by our random account id; we neither store nor trust a copy. */
	const productUser = (bearer: string, userId: string): string | null | undefined => {
		const res = http(`${EOS_API}/user/v1/accounts?accountId=${encodeURIComponent(userId)}&identityProviderId=openid`, 'get', { Authorization: `Bearer ${bearer}` });
		if (res.code !== 200) return undefined;
		const id = (parse(res.body).ids || {})[userId];
		return typeof id === 'string' && /^[0-9a-f]{32}$/i.test(id) ? id : null;
	};
	const roomUrl = (room: string) => `${EOS_API}/rtc/v1/${encodeURIComponent(deployment)}/room/${encodeURIComponent(room)}`;
	return {
		name: 'eos',
		admit(userId, room, silenced) {
			const bearer = token();
			if (!bearer) return { status: 'unavailable', detail: 'auth' };
			const puid = productUser(bearer, userId);
			if (puid === undefined) return { status: 'unavailable', detail: 'accounts' };
			if (puid === null) return { status: 'no_account' };
			const res = http(roomUrl(room), 'post', { 'Content-Type': 'application/json', Authorization: `Bearer ${bearer}` }, JSON.stringify({ participants: [{ puid, hardMuted: silenced }] }));
			const reply = parse(res.body);
			const mine = (Array.isArray(reply.participants) ? reply.participants : []).filter((p: { puid?: string }) => p && p.puid === puid)[0];
			if (res.code !== 200 || !mine || !mine.token || !reply.clientBaseUrl) return { status: 'unavailable', detail: `room ${res.code}` };
			return { status: 'ready', access: { participant_id: puid, credentials: JSON.stringify({ client_base_url: reply.clientBaseUrl, participant_token: mine.token }) } };
		},
		remove(userId, room) {
			const bearer = token();
			const puid = bearer ? productUser(bearer, userId) : null;
			if (!bearer || !puid) return false;
			const res = http(`${roomUrl(room)}/participants/${puid}`, 'delete', { Authorization: `Bearer ${bearer}`, 'Content-Type': 'application/json' });
			return res.code === 204 || res.code === 200;
		},
	};
}

/** Null when no voice service is configured: voice then stays off and text chat works as before. */
export function voiceProvider(env: { [k: string]: string }, http: Http): VoiceProvider | null {
	return env['EOS_DEPLOYMENT_ID'] && env['EOS_CLIENT_ID'] && env['EOS_CLIENT_SECRET'] ? eosProvider(env, http) : null;
}
