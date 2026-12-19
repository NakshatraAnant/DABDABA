// Typed views over the generated content (src/generated/data.ts, built from data/tables by
// Tools/DataBuild). Every price, fine, pay rate and limit the backend uses is read through here;
// nothing economic is written in code (CONTRACTS section 2). `validateContent` runs at InitModule
// and in the tests so a table change that drops a field the backend needs fails loudly.
import { DATA, HISTORY_PLACES } from '../generated/data';

export interface PriceItem {
	id: string;
	name: string;
	category: string;
	price?: number;
	price_per_unit?: number;
	unit?: string;
	valid_game_days?: number;
	requires?: string;
	units?: number;
	yields?: { item: string; units: number };
}

export interface Shop {
	id: string;
	name: string;
	zone: string;
	type: string;
	items: string[];
	price_modifier_percent: number;
	robbable: boolean;
	till_cash?: [number, number];
	fir_level?: number;
	requires?: string;
	vehicle_price?: 'price_used' | 'price_new';
}

export interface Heist {
	id: string;
	name: string;
	crew_min: number;
	crew_max: number;
	stages: string[];
	police_alert_stage: string;
	loot_cash: [number, number];
	cooldown_game_days: number;
	server_wide_cooldown: boolean;
	fir_level: number;
	min_police_online: number;
	min_crew_level: number;
}

export interface Offence {
	id: string;
	name: string;
	fine: number;
	serious: boolean;
	applies_to: string[];
	repeat_fine: number;
	court_on_repeat: boolean;
	suspends_licence?: boolean;
}

export interface Vehicle {
	id: string;
	name: string;
	class: string;
	licence: string;
	price_new: number;
	price_used: number;
	insurance_item: string | null;
	puc_item: string | null;
	player_drivable: boolean;
	faction_only: string | null;
}

export interface JobRequires {
	licence: string | null;
	street_rep_min: number | null;
	application: boolean;
	permit?: string;
	faction?: string | null;
	civic_rep_min?: number;
	guide_licence?: boolean;
}

export interface Job {
	id: string;
	name: string;
	unlock_level: number;
	requires: JobRequires;
	pay_band: [number, number];
	max_pay_per_minute: number;
	task_cooldown_s: number;
	task: { type: string; [key: string]: unknown };
	xp_per_task: number;
}

export interface FareTask {
	type: 'fare';
	meter: {
		base_fare: number;
		base_km: number;
		per_km: number;
		distance_multiplier: number;
		night_surcharge_percent: number;
		night_hours_ist: [number, number];
	};
	bargain_range_percent: [number, number];
	tip_max_percent: number;
	tip_rules: { fast_bonus_percent: number; no_crash_bonus_percent: number };
	max_plausible_speed_kmh: number;
	min_distance_m: number;
}

export interface DeliveryTask {
	type: 'delivery';
	base_pay: number;
	per_km: number;
	distance_multiplier: number;
	on_time_bonus_percent: number;
	late_penalty_percent: number;
	rain_multiplier: number;
	timer_seconds_per_km: number;
	max_plausible_speed_kmh: number;
	min_distance_m: number;
}

export interface SaleTask {
	type: 'sale';
	sellable: string[];
	max_markup_percent: number;
	min_price_percent: number;
	max_sales_per_minute: number;
}

export interface RepairTask {
	type: 'repair';
	pay_by_repair: { [kind: string]: number };
	minigame_score_bonus_percent_max: number;
	player_customer_tip_max: number;
}

export interface DutyTask {
	type: 'duty';
	salary_per_shift: number;
	bonuses: { [kind: string]: number };
	max_bonus_per_shift: number;
}

export interface PackageTask {
	type: 'package';
	base_pay: number;
	per_km: number;
	distance_multiplier: number;
	heat_bonus_percent_per_fir_level: number;
	fir_on_caught: number;
	max_plausible_speed_kmh: number;
	min_distance_m: number;
}

export interface TourTask {
	type: 'tour';
	base_pay: number;
	per_stop: number;
	per_npc_visitor: number;
	per_player_visitor: number;
	max_visitors: number;
	min_stops: number;
	max_stops: number;
	min_stop_seconds: number;
}

export interface Firearm {
	id: string;
	name: string;
	class: string;
	price: number;
	civilian_licensable: boolean;
	police_issue: boolean;
	ammo_item: string;
}

export interface FirLevel {
	level: number;
	bail_item: string | null;
	jail_minutes: number;
}

export interface Crime {
	id: string;
	fir_level: number;
	street_rep: number;
	civic_rep: number;
	flags_moderation_review_if_no_rp_context?: boolean;
}

export interface Flat {
	id: string;
	zone: string;
	name: string;
	price: number;
	min_level: number;
	garage_slots: number;
	storage_slots: number;
}

export interface Room {
	id: string;
	zone: string;
	name: string;
	rent_item: string;
	min_level: number;
	storage_slots: number;
}

export interface Cosmetic {
	id: string;
	kind: string;
	name: string;
	gold: number;
	store: boolean;
	collection?: string;
	vehicle?: string;
}

export interface GoldPack {
	sku: string;
	price_inr: number;
	gold: number;
	first_purchase_double: boolean;
}

export interface VipTier {
	sku: string;
	price_inr: number;
	days: number;
	daily_gold: number;
	cash_bonus_percent: number;
	badge: string;
	extra_garage_slots: number;
	queue_priority: number;
}

export interface PassReward {
	tier: number;
	track: 'free' | 'premium';
	gold?: number;
	cosmetic?: string;
}

export interface SeasonPass {
	sku: string;
	price_inr: number;
	tiers: number;
	xp_per_tier: number;
	season_weeks: number;
	gold_back_total_premium: number;
	gold_back_total_free: number;
	rewards?: PassReward[];
}

export interface StarterPack {
	sku: string;
	price_inr: number;
	once_per_account: boolean;
	min_playtime_minutes: number;
	contents: { gold: number; cosmetics: string[] };
}

export interface AdReward {
	id: string;
	description: string;
	max_value_cash?: number;
	max_per_sentence?: number;
	litres?: number;
}

export interface HistoryMission {
	id: string;
	name: string;
	status: string;
	place_ids: string[];
	max_players: number;
	rewards: { kind: string; id: string; name: string }[];
}

export interface CampaignObjective {
	id: string;
	kind: string;
	target: string;
	count: number;
	optional?: boolean;
	checkpoint?: boolean;
	min_seconds?: number;
	/** Story flag set when this objective is finished. */
	flag?: string;
}

export interface CampaignReputation {
	civic: number;
	street: number;
}

export interface CampaignMission {
	id: string;
	kind: 'present' | 'history';
	act: string;
	playable: boolean;
	requires: string[];
	objectives: CampaignObjective[];
	unlocks: string[];
	flags: string[];
	cosmetics: string[];
	reputation: CampaignReputation;
	bahi_pages: string[];
	history_mission?: string;
	/** History chapters: two historians signed the current script, and the other checks are done. */
	approved?: boolean;
	/** The mission that ends the story. */
	ending?: boolean;
}

export interface CampaignEnding {
	id: string;
	choice: string;
	option: string;
	requires_flags: string[];
	cosmetics: string[];
	reputation: CampaignReputation;
}

export interface HistoryPlace {
	id: string;
	name: string;
	playability: string;
	sensitivity: string;
	era: string;
}

interface Shape {
	prices: { items: PriceItem[] };
	shops: { shops: Shop[]; heists: Heist[]; robbery_cooldown_game_days?: number };
	fines: { due_game_days: number; offences: Offence[] };
	vehicles: { vehicles: Vehicle[]; licence_classes: { id: string; name: string }[] };
	jobs: { shift: { nominal_minutes: number; min_minutes_for_salary: number }; jobs: Job[] };
	weapons: { firearms: Firearm[] };
	wanted: { max_fir_level_default: number; levels: FirLevel[]; crimes: Crime[]; random_killing: { street_rep_penalty: number; auto_flag_moderation: boolean } };
	properties: { story_room: Room & { first_rent_item: string }; rooms: Room[]; flats: Flat[] };
	store: {
		gold_packs: GoldPack[];
		season_pass: SeasonPass;
		vip: VipTier[];
		starter_pack: StarterPack;
		rewarded_ads: { daily_max: number; rewards: AdReward[] };
		cosmetics: Cosmetic[];
		rotation: { weekday: string; hour_ist: number; featured_count: number };
	};
	economy: {
		currency: { starting_cash: number; starting_bank: number; starting_gold: number };
		time: { real_seconds_per_game_day: number; game_week_days: number };
		transfers: { fee_percent: number; min_level_both_parties: number; daily_cap_cash: number; min_amount: number };
		gates: { weapon_licence_level: number; rent_room_level: number; buy_property_level: number; own_business_level: number; trade_level: number };
		new_player_protection: { playtime_minutes: number; tag: string };
		progression: { max_level: number; reputation_min: number; reputation_max: number };
		characters: { max_per_account: number; name_min_length: number; name_max_length: number };
		property: { base_garage_slots: number; room_rent_period_game_days: number; property_tax_percent_per_game_week: number };
		licence: { serious_offences_for_suspension: number; suspension_game_days: number };
	};
	campaign: {
		rules: { max_coop_players: number; prologue_job: string };
		missions: CampaignMission[];
		choices: { id: string; mission: string; permanent: boolean; options: { id: string }[] }[];
		endings: CampaignEnding[];
	};
	history_missions: { period_cosmetics: { id: string; name: string; slot: string; era: string }[]; missions: HistoryMission[] };
}

export const C = DATA as unknown as Shape;
export const PLACES = HISTORY_PLACES as unknown as HistoryPlace[];

function index<T>(rows: T[], key: (r: T) => string): { [id: string]: T } {
	const out: { [id: string]: T } = {};
	for (const r of rows) out[key(r)] = r;
	return out;
}

const pricesById = index(C.prices.items, (r) => r.id);
const shopsById = index(C.shops.shops, (r) => r.id);
const heistsById = index(C.shops.heists, (r) => r.id);
const offencesById = index(C.fines.offences, (r) => r.id);
const vehiclesById = index(C.vehicles.vehicles, (r) => r.id);
const jobsById = index(C.jobs.jobs, (r) => r.id);
const firearmsById = index(C.weapons.firearms, (r) => r.id);
const crimesById = index(C.wanted.crimes, (r) => r.id);
const flatsById = index(C.properties.flats, (r) => r.id);
const roomsById = index(C.properties.rooms, (r) => r.id);
const cosmeticsById = index(C.store.cosmetics, (r) => r.id);
const placesById = index(PLACES, (r) => r.id);

export const price = (id: string): PriceItem | undefined => pricesById[id];
export const shop = (id: string): Shop | undefined => shopsById[id];
export const heist = (id: string): Heist | undefined => heistsById[id];
export const offence = (id: string): Offence | undefined => offencesById[id];
export const vehicle = (id: string): Vehicle | undefined => vehiclesById[id];
export const job = (id: string): Job | undefined => jobsById[id];
export const firearm = (id: string): Firearm | undefined => firearmsById[id];
export const crime = (id: string): Crime | undefined => crimesById[id];
export const flat = (id: string): Flat | undefined => flatsById[id];
/** Shanta Tai's room in the prologue. Every hero has their own copy, saved as "<room id>:<character id>", so it is never taken. */
export const isStoryRoom = (id: string): boolean => id.split(':')[0] === C.properties.story_room.id;
export const room = (id: string): Room | undefined => (isStoryRoom(id) ? C.properties.story_room : roomsById[id]);
export const cosmetic = (id: string): Cosmetic | undefined => cosmeticsById[id];
export const place = (id: string): HistoryPlace | undefined => placesById[id];
export const firLevel = (level: number): FirLevel | undefined => C.wanted.levels.find((l) => l.level === level);
export const goldPack = (sku: string): GoldPack | undefined => C.store.gold_packs.find((p) => p.sku === sku);
export const vipTier = (sku: string): VipTier | undefined => C.store.vip.find((v) => v.sku === sku);
export const adReward = (id: string): AdReward | undefined => C.store.rewarded_ads.rewards.find((r) => r.id === id);

export function historyMissions(): HistoryMission[] {
	const t = C.history_missions;
	return t && Array.isArray(t.missions) ? t.missions : [];
}

/** Robbery till cooldown per shop; shops.json may set `robbery_cooldown_game_days` (default 1 game day). */
export function shopRobberyCooldownGameDays(): number {
	const v = C.shops.robbery_cooldown_game_days;
	return typeof v === 'number' && v > 0 ? v : 1;
}

function need(cond: boolean, what: string, problems: string[]): void {
	if (!cond) problems.push(what);
}

const isNum = (v: unknown): boolean => typeof v === 'number' && isFinite(v as number);

/** Returns the list of problems; empty means the content has everything the backend reads. */
export function validateContent(): string[] {
	const p: string[] = [];
	for (const it of C.prices.items) need(isNum(it.price) || isNum(it.price_per_unit), `price ${it.id}`, p);
	for (const s of C.shops.shops) {
		for (const item of s.items) need(!!price(item) || !!vehicle(item) || !!firearm(item), `shop ${s.id} item ${item}`, p);
		if (s.robbable) need(Array.isArray(s.till_cash) && s.till_cash.length === 2, `shop ${s.id} till_cash`, p);
	}
	for (const j of C.jobs.jobs) {
		need(isNum(j.max_pay_per_minute) && isNum(j.task_cooldown_s), `job ${j.id} caps`, p);
		need(['fare', 'delivery', 'sale', 'repair', 'duty', 'package', 'tour'].indexOf(j.task.type) >= 0, `job ${j.id} task type`, p);
	}
	for (const o of C.fines.offences) need(isNum(o.fine) && isNum(o.repeat_fine), `offence ${o.id}`, p);
	for (const l of C.wanted.levels) if (l.bail_item) need(!!price(l.bail_item), `bail ${l.level}`, p);
	need(!!price(C.properties.story_room.first_rent_item), 'story room rent', p);
	for (const r of C.properties.rooms.concat([C.properties.story_room])) need(!!price(r.rent_item), `room ${r.id} rent`, p);
	for (const c of C.store.starter_pack.contents.cosmetics) need(!!cosmetic(c), `starter cosmetic ${c}`, p);
	const e = C.economy;
	need(isNum(e.transfers.fee_percent) && isNum(e.transfers.daily_cap_cash), 'economy.transfers', p);
	need(isNum(e.time.real_seconds_per_game_day), 'economy.time', p);
	need(isNum(e.new_player_protection.playtime_minutes), 'economy.new_player_protection', p);
	return p;
}
