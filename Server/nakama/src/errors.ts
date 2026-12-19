// Stable error reasons (docs/dev/CONTRACTS.md section 4). Clients and the dedicated server switch on
// the reason string, so a reason is never renamed once shipped; add new ones instead.

// gRPC status codes, which Nakama maps to HTTP statuses. Declared here because `nkruntime.Codes`
// is a type-only enum and does not exist at run time.
export const Code = {
	INVALID_ARGUMENT: 3,
	NOT_FOUND: 5,
	ALREADY_EXISTS: 6,
	PERMISSION_DENIED: 7,
	RESOURCE_EXHAUSTED: 8,
	FAILED_PRECONDITION: 9,
	ABORTED: 10,
	INTERNAL: 13,
	UNAVAILABLE: 14,
	UNAUTHENTICATED: 16,
} as const;

export type CodeValue = (typeof Code)[keyof typeof Code];

export const Reasons = {
	// transport and auth
	session_required: Code.UNAUTHENTICATED,
	server_only: Code.PERMISSION_DENIED,
	bad_payload: Code.INVALID_ARGUMENT,
	bad_idempotency_key: Code.INVALID_ARGUMENT,
	invalid_token: Code.UNAUTHENTICATED,
	banned: Code.PERMISSION_DENIED,
	not_moderator: Code.PERMISSION_DENIED,
	internal: Code.INTERNAL,
	// accounts and safety
	profile_missing: Code.FAILED_PRECONDITION,
	below_minimum_age: Code.FAILED_PRECONDITION,
	ads_disabled: Code.FAILED_PRECONDITION,
	not_verified_adult: Code.PERMISSION_DENIED,
	voice_muted: Code.PERMISSION_DENIED,
	voice_unavailable: Code.UNAVAILABLE,
	guide_licence_required: Code.PERMISSION_DENIED,
	no_visitors: Code.FAILED_PRECONDITION,
	birth_year_locked: Code.FAILED_PRECONDITION,
	consent_required: Code.FAILED_PRECONDITION,
	playtime_limit_reached: Code.RESOURCE_EXHAUSTED,
	deletion_pending: Code.FAILED_PRECONDITION,
	confirm_required: Code.INVALID_ARGUMENT,
	// characters and names
	character_not_found: Code.NOT_FOUND,
	character_limit: Code.FAILED_PRECONDITION,
	slot_taken: Code.ALREADY_EXISTS,
	server_taken: Code.ALREADY_EXISTS,
	name_taken: Code.ALREADY_EXISTS,
	name_length: Code.INVALID_ARGUMENT,
	name_characters: Code.INVALID_ARGUMENT,
	name_blocked: Code.INVALID_ARGUMENT,
	name_public_figure: Code.INVALID_ARGUMENT,
	name_impersonation: Code.INVALID_ARGUMENT,
	permanent_death_required: Code.INVALID_ARGUMENT,
	user_not_found: Code.NOT_FOUND,
	// money
	insufficient_funds: Code.FAILED_PRECONDITION,
	insufficient_items: Code.FAILED_PRECONDITION,
	garage_full: Code.FAILED_PRECONDITION,
	nonce_expired: Code.FAILED_PRECONDITION,
	bad_amount: Code.INVALID_ARGUMENT,
	price_changed: Code.ABORTED,
	level_too_low: Code.FAILED_PRECONDITION,
	daily_cap: Code.RESOURCE_EXHAUSTED,
	self_transfer: Code.INVALID_ARGUMENT,
	new_player_protected: Code.FAILED_PRECONDITION,
	gold_not_convertible: Code.INVALID_ARGUMENT,
	conflict: Code.ABORTED,
	ledger_append_only: Code.INTERNAL,
	ledger_unbalanced: Code.INTERNAL,
	// shops and items
	shop_not_found: Code.NOT_FOUND,
	item_not_found: Code.NOT_FOUND,
	item_not_in_shop: Code.INVALID_ARGUMENT,
	not_sold_here: Code.INVALID_ARGUMENT,
	weapon_licence_required: Code.FAILED_PRECONDITION,
	not_licensable: Code.FAILED_PRECONDITION,
	vehicle_required: Code.INVALID_ARGUMENT,
	vehicle_not_found: Code.NOT_FOUND,
	wrong_document_for_vehicle: Code.INVALID_ARGUMENT,
	police_check_failed: Code.FAILED_PRECONDITION,
	unpaid_challans: Code.FAILED_PRECONDITION,
	renewal_not_needed: Code.FAILED_PRECONDITION,
	not_chargeable: Code.INVALID_ARGUMENT,
	// property
	flat_not_found: Code.NOT_FOUND,
	flat_owned: Code.ALREADY_EXISTS,
	already_own_flat: Code.ALREADY_EXISTS,
	room_not_found: Code.NOT_FOUND,
	room_taken: Code.ALREADY_EXISTS,
	already_renting: Code.ALREADY_EXISTS,
	not_tenant: Code.FAILED_PRECONDITION,
	not_owner: Code.FAILED_PRECONDITION,
	nothing_due: Code.FAILED_PRECONDITION,
	// law
	challan_not_found: Code.NOT_FOUND,
	offence_not_found: Code.NOT_FOUND,
	offence_not_applicable: Code.INVALID_ARGUMENT,
	licence_not_held: Code.FAILED_PRECONDITION,
	licence_suspended: Code.FAILED_PRECONDITION,
	fee_not_paid: Code.FAILED_PRECONDITION,
	crime_not_found: Code.INVALID_ARGUMENT,
	record_not_found: Code.NOT_FOUND,
	no_bail: Code.FAILED_PRECONDITION,
	not_police: Code.PERMISSION_DENIED,
	// jobs
	job_not_found: Code.NOT_FOUND,
	job_locked: Code.FAILED_PRECONDITION,
	cooldown: Code.RESOURCE_EXHAUSTED,
	implausible_speed: Code.INVALID_ARGUMENT,
	too_short: Code.INVALID_ARGUMENT,
	overlapping_task: Code.INVALID_ARGUMENT,
	bad_task: Code.INVALID_ARGUMENT,
	price_out_of_bounds: Code.INVALID_ARGUMENT,
	sales_rate: Code.RESOURCE_EXHAUSTED,
	rate_cap: Code.RESOURCE_EXHAUSTED,
	bonus_claimed: Code.ALREADY_EXISTS,
	salary_too_soon: Code.FAILED_PRECONDITION,
	// robbery and heists
	not_robbable: Code.FAILED_PRECONDITION,
	heist_not_found: Code.NOT_FOUND,
	crew_size: Code.INVALID_ARGUMENT,
	stage_incomplete: Code.FAILED_PRECONDITION,
	// factions
	faction_not_found: Code.NOT_FOUND,
	faction_full: Code.RESOURCE_EXHAUSTED,
	already_in_faction: Code.ALREADY_EXISTS,
	application_pending: Code.ALREADY_EXISTS,
	application_not_found: Code.NOT_FOUND,
	rank_too_low: Code.PERMISSION_DENIED,
	not_member: Code.FAILED_PRECONDITION,
	requirements_not_met: Code.FAILED_PRECONDITION,
	// store
	sku_unknown: Code.INVALID_ARGUMENT,
	purchase_invalid: Code.INVALID_ARGUMENT,
	purchase_refunded: Code.FAILED_PRECONDITION,
	purchase_other_user: Code.PERMISSION_DENIED,
	already_owned: Code.ALREADY_EXISTS,
	not_in_rotation: Code.FAILED_PRECONDITION,
	cosmetic_not_found: Code.NOT_FOUND,
	not_eligible: Code.FAILED_PRECONDITION,
	tier_locked: Code.FAILED_PRECONDITION,
	already_claimed: Code.ALREADY_EXISTS,
	pass_not_owned: Code.FAILED_PRECONDITION,
	vip_inactive: Code.FAILED_PRECONDITION,
	ad_daily_limit: Code.RESOURCE_EXHAUSTED,
	ad_impression_used: Code.ALREADY_EXISTS,
	reward_unknown: Code.INVALID_ARGUMENT,
	nothing_to_double: Code.FAILED_PRECONDITION,
	not_in_jail: Code.FAILED_PRECONDITION,
	// social and moderation
	report_not_found: Code.NOT_FOUND,
	self_target: Code.INVALID_ARGUMENT,
	action_unknown: Code.INVALID_ARGUMENT,
	// history
	mission_not_found: Code.NOT_FOUND,
	mission_not_playable: Code.FAILED_PRECONDITION,
	mission_in_review: Code.FAILED_PRECONDITION,
	// story campaign
	online_locked: Code.FAILED_PRECONDITION,
	story_locked: Code.FAILED_PRECONDITION,
	story_out_of_order: Code.FAILED_PRECONDITION,
	story_too_fast: Code.FAILED_PRECONDITION,
	not_story_hero: Code.FAILED_PRECONDITION,
	objective_not_found: Code.NOT_FOUND,
	choice_not_found: Code.NOT_FOUND,
	choice_made: Code.FAILED_PRECONDITION,
	party_too_large: Code.INVALID_ARGUMENT,
	session_not_found: Code.NOT_FOUND,
	not_in_session: Code.PERMISSION_DENIED,
	ticket_invalid: Code.PERMISSION_DENIED,
	session_unavailable: Code.UNAVAILABLE,
	already_completed: Code.ALREADY_EXISTS,
} as const;

export type Reason = keyof typeof Reasons;

export class DabdabaError extends Error {
	readonly reason: Reason;
	readonly code: CodeValue;
	readonly detail?: string;

	constructor(reason: Reason, detail?: string) {
		super(reason);
		this.reason = reason;
		this.code = Reasons[reason];
		this.detail = detail;
	}
}

export function fail(reason: Reason, detail?: string): never {
	throw new DabdabaError(reason, detail);
}

export function isReason(value: string): value is Reason {
	return Object.prototype.hasOwnProperty.call(Reasons, value);
}

// SQL functions raise `DABDABA:<reason>`; this turns a database error back into a DabdabaError.
// Unique-index violations are mapped by constraint name so a race lost to another request reads
// the same as the check that would have caught it.
const CONSTRAINT_REASONS: { [constraint: string]: Reason } = {
	characters_server_name_uq: 'name_taken',
	characters_user_slot_uq: 'slot_taken',
	characters_user_server_uq: 'server_taken',
	property_ownership_pkey: 'flat_owned',
	property_ownership_owner_uq: 'already_own_flat',
	tenancies_room_uq: 'room_taken',
	tenancies_character_uq: 'already_renting',
	faction_members_pkey: 'already_in_faction',
	faction_applications_pending_uq: 'application_pending',
	purchases_token_uq: 'already_owned',
	purchases_transaction_uq: 'already_owned',
	ad_claims_impression_uq: 'ad_impression_used',
	police_bonus_claims_pkey: 'bonus_claimed',
	pass_claims_pkey: 'already_claimed',
	vip_daily_claims_pkey: 'already_claimed',
	cosmetics_owned_pkey: 'already_owned',
	starter_packs_pkey: 'already_owned',
	challans_evidence_uq: 'conflict',
	history_sessions_minute_uq: 'cooldown',
	history_completions_pkey: 'already_completed',
};

export function fromDbError(err: unknown): DabdabaError | null {
	const msg = err instanceof Error ? err.message : String(err);
	const m = /DABDABA:([a-z_]+)/.exec(msg);
	if (m && isReason(m[1])) return new DabdabaError(m[1], msg);
	if (msg.indexOf('duplicate key') >= 0 || msg.indexOf('unique constraint') >= 0 || msg.indexOf('23505') >= 0) {
		for (const name of Object.keys(CONSTRAINT_REASONS)) {
			if (msg.indexOf(name) >= 0) return new DabdabaError(CONSTRAINT_REASONS[name], msg);
		}
		return new DabdabaError('conflict', msg);
	}
	if (msg.indexOf('wallet_balances_non_negative') >= 0) return new DabdabaError('insufficient_funds', msg);
	if (msg.indexOf('inventory_non_negative') >= 0) return new DabdabaError('insufficient_items', msg);
	return null;
}
