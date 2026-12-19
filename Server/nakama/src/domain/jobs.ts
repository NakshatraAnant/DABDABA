// Job pay rules for the six version-1 jobs (data/tables/jobs.json, D-025, D-026). The dedicated
// server reports measured facts; these pure functions check that the facts are plausible and turn
// them into pay. Rate caps and cooldowns that need history are applied by the srv_job_task RPC.
import { fail } from '../errors';
import { Payload, optBool, optInt, optNumber, reqEnum, reqId, reqInt, reqNumber, reqStringArray } from '../validate';
import {
	C,
	DeliveryTask,
	DutyTask,
	FareTask,
	Job,
	PackageTask,
	RepairTask,
	SaleTask,
	TourTask,
	price,
} from './content';
import { roundHalfUp } from './money';
import { inHourWindow } from './time';

export interface TaskOutcome {
	kind: string;
	/** Pay before the rate cap, in rupees. */
	pay: number;
	/** Tips paid by the NPC customer (minted) and counted for the "double tips" ad reward. */
	tip: number;
	/** Tip paid by a player customer, moved from their wallet. */
	player_tip: number;
	/** Units of stock sold (vendor) or 0. */
	units: number;
	/** Seconds the task took; the shift starts this long before the first task's report. */
	duration_s: number;
	/** Facts as checked and normalised, stored in the task log. */
	facts: { [key: string]: unknown };
	/** Counterparty for player customers (vendor buyer, mechanic customer). */
	counterparty_character_id: string | null;
	/** Police bonus key (kind, ref) when this is a bonus. */
	bonus?: { kind: string; ref: string };
	salary?: boolean;
	/** A guided tour: who came along. Pay for player visitors is added once it is known who counts today. */
	tour?: { place_id: string; visitor_character_ids: string[]; per_visitor: number };
}

export interface TaskContext {
	/** Game hour of day now (0-24), from the server clock, for night surcharges. */
	gameHour: number;
}

const MAX_TASK_SECONDS = 2 * 3600;
const MAX_DISTANCE_M = 60000;

function checkTrip(distanceM: number, durationS: number, minDistanceM: number, maxKmh: number): void {
	if (distanceM < minDistanceM) fail('too_short', `distance ${distanceM} m < ${minDistanceM} m`);
	const kmh = (distanceM / durationS) * 3.6;
	if (kmh > maxKmh) fail('implausible_speed', `${kmh.toFixed(1)} km/h > ${maxKmh}`);
}

/** Auto-rickshaw meter: real Mumbai tariff on metered distance = game distance x multiplier (D-025). */
export function meterFare(t: FareTask, distanceM: number, gameHour: number): number {
	const km = (distanceM / 1000) * t.meter.distance_multiplier;
	let fare = t.meter.base_fare + Math.max(0, km - t.meter.base_km) * t.meter.per_km;
	if (inHourWindow(gameHour, t.meter.night_hours_ist)) fare *= 1 + t.meter.night_surcharge_percent / 100;
	return fare;
}

function fare(job: Job, t: FareTask, task: Payload, ctx: TaskContext): TaskOutcome {
	const distance = reqNumber(task, 'distance_m', 0, MAX_DISTANCE_M);
	const duration = reqNumber(task, 'duration_s', 1, MAX_TASK_SECONDS);
	checkTrip(distance, duration, t.min_distance_m, t.max_plausible_speed_kmh);
	const mode = task['fare_mode'] === undefined ? 'meter' : reqEnum(task, 'fare_mode', ['meter', 'bargain'] as const);
	let amount = meterFare(t, distance, ctx.gameHour);
	let bargain = 0;
	if (mode === 'bargain') {
		bargain = reqNumber(task, 'bargain_percent', t.bargain_range_percent[0], t.bargain_range_percent[1]);
		amount *= 1 + bargain / 100;
	}
	const pay = roundHalfUp(amount);
	const fast = optBool(task, 'fast', false);
	const crashed = optBool(task, 'crashed', false);
	const tipPct = Math.min(t.tip_max_percent, (fast ? t.tip_rules.fast_bonus_percent : 0) + (crashed ? 0 : t.tip_rules.no_crash_bonus_percent));
	const tip = roundHalfUp((pay * tipPct) / 100);
	return {
		kind: 'fare',
		pay,
		tip,
		player_tip: 0,
		units: 0,
		duration_s: duration,
		facts: { distance_m: distance, duration_s: duration, fare_mode: mode, bargain_percent: bargain, fast, crashed, game_hour: ctx.gameHour },
		counterparty_character_id: null,
	};
}

function delivery(job: Job, t: DeliveryTask, task: Payload): TaskOutcome {
	const distance = reqNumber(task, 'distance_m', 0, MAX_DISTANCE_M);
	const duration = reqNumber(task, 'duration_s', 1, MAX_TASK_SECONDS);
	checkTrip(distance, duration, t.min_distance_m, t.max_plausible_speed_kmh);
	const raining = optBool(task, 'raining', false);
	const km = distance / 1000;
	// On time is decided here from the timer rule, not taken from the report.
	const onTime = duration <= t.timer_seconds_per_km * km;
	let amount = t.base_pay + t.per_km * km * t.distance_multiplier;
	amount *= onTime ? 1 + t.on_time_bonus_percent / 100 : 1 - t.late_penalty_percent / 100;
	if (raining) amount *= t.rain_multiplier;
	return {
		kind: 'delivery',
		pay: roundHalfUp(amount),
		tip: 0,
		player_tip: 0,
		units: 0,
		duration_s: duration,
		facts: { distance_m: distance, duration_s: duration, raining, on_time: onTime },
		counterparty_character_id: null,
	};
}

/** Price bounds a vendor may charge per unit, from the item's street price. */
export function saleBounds(t: SaleTask, itemId: string): [number, number] {
	const p = price(itemId);
	const base = p && typeof p.price === 'number' ? p.price : 0;
	return [Math.ceil((base * t.min_price_percent) / 100), Math.floor((base * (100 + t.max_markup_percent)) / 100)];
}

function sale(job: Job, t: SaleTask, task: Payload): TaskOutcome {
	const itemId = reqId(task, 'item_id');
	if (t.sellable.indexOf(itemId) < 0) fail('bad_task', `${itemId} is not sellable`);
	const quantity = reqInt(task, 'quantity', 1, t.max_sales_per_minute);
	const unitPrice = reqInt(task, 'unit_price', 1, 100000);
	const [lo, hi] = saleBounds(t, itemId);
	if (unitPrice < lo || unitPrice > hi) fail('price_out_of_bounds', `${unitPrice} not in [${lo}, ${hi}]`);
	const buyer = reqEnum(task, 'buyer', ['npc', 'player'] as const);
	const buyerId = buyer === 'player' ? reqId(task, 'buyer_character_id') : null;
	return {
		kind: buyer === 'player' ? 'sale_player' : 'sale_npc',
		pay: unitPrice * quantity,
		tip: 0,
		player_tip: 0,
		units: quantity,
		duration_s: 0,
		facts: { item_id: itemId, quantity, unit_price: unitPrice, buyer },
		counterparty_character_id: buyerId,
	};
}

function repair(job: Job, t: RepairTask, task: Payload): TaskOutcome {
	const kind = reqId(task, 'repair_kind');
	const base = t.pay_by_repair[kind];
	if (typeof base !== 'number') fail('bad_task', `unknown repair ${kind}`);
	const score = reqNumber(task, 'minigame_score', 0, 100);
	const customer = reqEnum(task, 'customer', ['npc', 'player'] as const);
	const customerId = customer === 'player' ? reqId(task, 'customer_character_id') : null;
	const playerTip = customer === 'player' ? optInt(task, 'tip', 0, t.player_customer_tip_max) || 0 : 0;
	const pay = roundHalfUp(base * (1 + (t.minigame_score_bonus_percent_max * score) / 10000));
	const duration = optNumber(task, 'duration_s', 0, MAX_TASK_SECONDS) || 0;
	return {
		kind: 'repair',
		pay,
		tip: 0,
		player_tip: playerTip,
		units: 0,
		duration_s: duration,
		facts: { repair_kind: kind, minigame_score: score, customer, tip: playerTip },
		counterparty_character_id: customerId,
	};
}

function duty(job: Job, t: DutyTask, task: Payload): TaskOutcome {
	const kind = reqEnum(task, 'kind', ['salary', 'bonus'] as const);
	if (kind === 'salary') {
		const minS = C.jobs.shift.min_minutes_for_salary * 60;
		const onDuty = reqNumber(task, 'on_duty_s', 0, 24 * 3600);
		if (onDuty < minS) fail('salary_too_soon', `on duty ${onDuty} s < ${minS} s`);
		return {
			kind: 'salary',
			pay: t.salary_per_shift,
			tip: 0,
			player_tip: 0,
			units: 0,
			duration_s: onDuty,
			facts: { on_duty_s: onDuty },
			counterparty_character_id: null,
			salary: true,
		};
	}
	return policeBonus(t, reqId(task, 'bonus_kind'), reqId(task, 'ref'));
}

export function policeBonus(t: DutyTask, bonusKind: string, ref: string): TaskOutcome {
	const amount = t.bonuses[bonusKind];
	if (typeof amount !== 'number') fail('bad_task', `unknown bonus ${bonusKind}`);
	return {
		kind: 'bonus',
		pay: amount,
		tip: 0,
		player_tip: 0,
		units: 0,
		duration_s: 0,
		facts: { bonus_kind: bonusKind, ref },
		counterparty_character_id: null,
		bonus: { kind: bonusKind, ref },
	};
}

function courier(job: Job, t: PackageTask, task: Payload): TaskOutcome {
	const distance = reqNumber(task, 'distance_m', 0, MAX_DISTANCE_M);
	const duration = reqNumber(task, 'duration_s', 1, MAX_TASK_SECONDS);
	checkTrip(distance, duration, t.min_distance_m, t.max_plausible_speed_kmh);
	const fir = optInt(task, 'fir_level', 0, C.wanted.max_fir_level_default) || 0;
	const caught = optBool(task, 'caught', false);
	const km = distance / 1000;
	const amount = caught ? 0 : (t.base_pay + t.per_km * km * t.distance_multiplier) * (1 + (t.heat_bonus_percent_per_fir_level * fir) / 100);
	return {
		kind: caught ? 'package_lost' : 'package',
		pay: roundHalfUp(amount),
		tip: 0,
		player_tip: 0,
		units: 0,
		duration_s: duration,
		facts: { distance_m: distance, duration_s: duration, fir_level: fir, caught },
		counterparty_character_id: null,
	};
}

/** A guided tour of one heritage site (docs/05). The city server counts the stops and who stood there. */
function tour(job: Job, t: TourTask, task: Payload): TaskOutcome {
	const placeId = reqId(task, 'place_id');
	const stops = reqInt(task, 'stops', 1, t.max_stops);
	const duration = reqNumber(task, 'duration_s', 1, MAX_TASK_SECONDS);
	const npcs = reqInt(task, 'npc_visitors', 0, t.max_visitors);
	const players = reqStringArray(task, 'visitor_character_ids', 0, t.max_visitors, 64);
	if (stops < t.min_stops) fail('too_short', `${stops} stops < ${t.min_stops}`);
	if (duration < stops * t.min_stop_seconds) fail('implausible_speed', `${duration} s for ${stops} stops`);
	if (npcs + players.length === 0) fail('no_visitors');
	if (npcs + players.length > t.max_visitors) fail('bad_task', 'group too large');
	return {
		kind: 'tour',
		pay: t.base_pay + t.per_stop * stops + t.per_npc_visitor * npcs,
		tip: 0,
		player_tip: 0,
		units: 0,
		duration_s: duration,
		facts: { place_id: placeId, stops, duration_s: duration, npc_visitors: npcs, player_visitors: players.length },
		counterparty_character_id: null,
		tour: { place_id: placeId, visitor_character_ids: players, per_visitor: t.per_player_visitor },
	};
}

/** Checks a reported task and prices it. Throws DabdabaError for implausible or malformed facts. */
export function evaluateTask(job: Job, task: Payload, ctx: TaskContext): TaskOutcome {
	const t = job.task;
	switch (t.type) {
		case 'fare':
			return fare(job, t as unknown as FareTask, task, ctx);
		case 'delivery':
			return delivery(job, t as unknown as DeliveryTask, task);
		case 'sale':
			return sale(job, t as unknown as SaleTask, task);
		case 'repair':
			return repair(job, t as unknown as RepairTask, task);
		case 'duty':
			return duty(job, t as unknown as DutyTask, task);
		case 'package':
			return courier(job, t as unknown as PackageTask, task);
		case 'tour':
			return tour(job, t as unknown as TourTask, task);
		default:
			return fail('bad_task', `unknown task type ${t.type}`);
	}
}

/**
 * Max pay per minute (D-026): over a shift, total pay may not exceed max_pay_per_minute times the
 * minutes since the shift began (at least one minute). Returns how much of `amount` may be paid.
 */
export function rateCapAllowance(maxPerMinute: number, shiftStartedMs: number, now: number, paidSoFar: number): number {
	const minutes = Math.max(1, (now - shiftStartedMs) / 60000);
	return Math.max(0, Math.floor(maxPerMinute * minutes) - paidSoFar);
}

/** A gap longer than one nominal shift ends the shift; the next task starts a new one. */
export function shiftIdleMs(): number {
	return C.jobs.shift.nominal_minutes * 60000;
}

export function dutyTask(job: Job): DutyTask | null {
	return job.task.type === 'duty' ? (job.task as unknown as DutyTask) : null;
}

export function saleTask(job: Job): SaleTask | null {
	return job.task.type === 'sale' ? (job.task as unknown as SaleTask) : null;
}

