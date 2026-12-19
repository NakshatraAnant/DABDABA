// Jobs: unlock gates and srv_job_task, where Nakama prices a reported task from jobs.json and caps
// it (max pay per minute over the shift, plausible speed, minimum distance, cooldowns, no
// overlapping tasks, vendor sales rate, police bonus cap per shift) before crediting it (D-026).
import { Call, clientRpc, serverRpc } from '../handler';
import { num, one, str } from '../db';
import { fail } from '../errors';
import { Payload, reqId, reqIdempotencyKey, reqObject } from '../validate';
import { Action, Entry, ItemEntry, charEntry, mintCash, runIdempotent, scopedKey } from '../ledger';
import { Character, documentValid, hasLicence, licenceState, membership, requireCharacter, requireOwnCharacter } from '../repo';
import { C, Job, job as jobById } from '../domain/content';
import { TaskOutcome, dutyTask, evaluateTask, policeBonus, rateCapAllowance, saleTask, shiftIdleMs } from '../domain/jobs';
import { gameHour, istDay } from '../domain/time';
import { currentSeason, passXpAction } from '../season';
import { isOnlineOpen } from './campaign';
import { walletAfter } from './wallet';

/** Seconds of clock skew tolerated between the dedicated server's task timing and Nakama's. */
const OVERLAP_TOLERANCE_MS = 2000;

/** Why a job is locked for a character, or null when it is open (docs/01 job table, jobs.json requires). */
export function jobGate(call: Call, c: Character, j: Job): string | null {
	if (c.level < j.unlock_level) return `level_${j.unlock_level}`;
	const r = j.requires;
	// Pinto lends his auto for the prologue's fares, long before anyone can have passed the RTO test.
	const lent = j.id === C.campaign.rules.prologue_job && !isOnlineOpen(call.db, c.user_id);
	if (r.licence && !lent) {
		const lic = licenceState(call.db, c.id, call.now);
		if (lic.status === 'suspended') return 'licence_suspended';
		// Paid driving work needs a full licence of the right class; a learner may not carry fares.
		if (!hasLicence(lic, r.licence, false)) return `licence_${r.licence}`;
	}
	if (r.permit && !documentValid(call.db, c.id, r.permit, call.now)) return 'permit';
	if (r.faction) {
		const m = membership(call.db, c.id);
		if (!m || m.faction_id !== r.faction) return 'faction';
	}
	if (r.guide_licence && !one(call.db, 'SELECT 1 AS g FROM guide_licences WHERE user_id = $1 AND licensed LIMIT 1', [c.user_id])) return 'guide_licence';
	if (typeof r.street_rep_min === 'number' && c.street_rep < r.street_rep_min) return 'street_rep';
	if (typeof r.civic_rep_min === 'number' && c.civic_rep < r.civic_rep_min) return 'civic_rep';
	return null;
}

function jobList(call: Call, req: Payload): { [k: string]: unknown } {
	const c = requireOwnCharacter(call.db, call.userId, reqId(req, 'character_id'));
	return {
		jobs: C.jobs.jobs.map((j) => {
			const reason = jobGate(call, c, j);
			return { id: j.id, name: j.name, unlocked: reason === null, reason: reason || undefined, pay_band: j.pay_band, unlock_level: j.unlock_level };
		}),
	};
}

interface Shift {
	id: string;
	job_id: string;
	started_ms: number;
	last_task_ms: number;
	paid_total: number;
	tips_total: number;
	bonus_total: number;
	salary_paid_ms: number;
	isNew: boolean;
}

function activeShift(call: Call, c: Character, j: Job, taskStartMs: number): Shift {
	const r = one(
		call.db,
		'SELECT id, job_id, started_ms, last_task_ms, paid_total, tips_total, bonus_total, salary_paid_ms FROM job_shifts WHERE character_id = $1 ORDER BY last_task_ms DESC LIMIT 1',
		[c.id],
	);
	// Police duty is one shift from clocking in to the salary, however quiet it was in between. Counting from
	// the first bonus instead would cap the pay of an officer whose first arrest comes late in the shift.
	const onDuty = dutyTask(j) !== null;
	const since = onDuty ? num(one(call.db, 'SELECT duty_since_ms FROM faction_members WHERE character_id = $1', [c.id]), 'duty_since_ms') : 0;
	const startMs = onDuty ? Math.max(since > 0 ? Math.min(since, taskStartMs) : taskStartMs, lastSalaryMs(call, c.id)) : taskStartMs;
	const salaryDone = r !== null && num(r, 'salary_paid_ms') > 0;
	const sameShift = r !== null && (call.now - num(r, 'last_task_ms') <= shiftIdleMs() || (onDuty && num(r, 'last_task_ms') >= startMs));
	if (r && str(r, 'job_id') === j.id && !salaryDone && sameShift) {
		return {
			id: str(r, 'id'),
			job_id: j.id,
			started_ms: num(r, 'started_ms'),
			last_task_ms: num(r, 'last_task_ms'),
			paid_total: num(r, 'paid_total'),
			tips_total: num(r, 'tips_total'),
			bonus_total: num(r, 'bonus_total'),
			salary_paid_ms: num(r, 'salary_paid_ms'),
			isNew: false,
		};
	}
	// A shift starts when its first task started; switching jobs, a long break or a paid salary starts a new one.
	return { id: call.nk.uuidv4(), job_id: j.id, started_ms: startMs, last_task_ms: 0, paid_total: 0, tips_total: 0, bonus_total: 0, salary_paid_ms: 0, isNew: true };
}

function lastSalaryMs(call: Call, characterId: string): number {
	return num(one(call.db, "SELECT max(created_ms) AS t FROM job_tasks WHERE character_id = $1 AND kind = 'salary'", [characterId]), 't');
}

/**
 * Guides need the licence for this very place. Each visiting player counts once per guide, place and day;
 * the guide's own account never counts. Returns the extra pay.
 */
function tourVisitors(call: Call, c: Character, t: { place_id: string; visitor_character_ids: string[]; per_visitor: number }, actions: Action[]): number {
	if (!one(call.db, 'SELECT 1 AS g FROM guide_licences WHERE user_id = $1 AND place_id = $2 AND licensed', [c.user_id, t.place_id])) fail('guide_licence_required');
	const day = istDay(call.now);
	const visitors = call.db.query(
		`SELECT DISTINCT v.user_id FROM characters v WHERE v.id IN (SELECT jsonb_array_elements_text($1::jsonb)) AND v.server_id = $2 AND v.user_id <> $3 AND v.deleted_ms IS NULL
		 AND NOT EXISTS (SELECT 1 FROM guide_visits g WHERE g.guide_user_id = $3 AND g.visitor_user_id = v.user_id AND g.place_id = $4 AND g.day = $5)`,
		[JSON.stringify(t.visitor_character_ids), c.server_id, c.user_id, t.place_id, day],
	);
	for (const v of visitors) {
		actions.push({
			sql: `INSERT INTO guide_visits (guide_user_id, visitor_user_id, place_id, day, created_ms) VALUES ($1->>'guide', $1->>'visitor', $1->>'place', $1->>'day', ($1->>'now')::bigint)`,
			args: { guide: c.user_id, visitor: str(v, 'user_id'), place: t.place_id, day, now: call.now },
			conflict: 'conflict',
		});
	}
	return visitors.length * t.per_visitor;
}

export function runTask(call: Call, c: Character, j: Job, o: TaskOutcome, key: string): { [k: string]: unknown } {
	return runIdempotent(
		call.db,
		call.now,
		key,
		() => {
			const gate = jobGate(call, c, j);
			if (gate) fail('job_locked', gate);
			const taskStart = call.now - Math.round(o.duration_s * 1000);
			const shift = activeShift(call, c, j, taskStart);
			const timed = !o.salary && !o.bonus;
			if (!shift.isNew) {
				if (timed && call.now - shift.last_task_ms < j.task_cooldown_s * 1000) fail('cooldown', `${j.task_cooldown_s} s between tasks`);
				if (timed && taskStart < shift.last_task_ms - OVERLAP_TOLERANCE_MS) fail('overlapping_task');
			}
			if (o.salary) {
				const last = lastSalaryMs(call, c.id);
				if (last > 0 && call.now - last < o.duration_s * 1000 - OVERLAP_TOLERANCE_MS) fail('salary_too_soon', 'on-duty time overlaps the last salary');
			}
			const items: ItemEntry[] = [];
			const actions: Action[] = [];
			let entries: Entry[] = [];

			const sale = saleTask(j);
			if (sale) {
				const sold = num(
					one(call.db, "SELECT coalesce(sum(units), 0)::int AS n FROM job_tasks WHERE character_id = $1 AND job_id = $2 AND created_ms > $3", [
						c.id,
						j.id,
						call.now - 60000,
					]),
					'n',
				);
				if (sold + o.units > sale.max_sales_per_minute) fail('sales_rate', `${sale.max_sales_per_minute} per minute`);
				const itemId = String(o.facts['item_id']);
				items.push({ character_id: c.id, item_id: itemId, delta: -o.units });
				if (o.counterparty_character_id) items.push({ character_id: o.counterparty_character_id, item_id: itemId, delta: o.units });
			}

			let pay = o.pay + (o.tour ? tourVisitors(call, c, o.tour, actions) : 0);
			const asked = pay;
			let tip = o.tip;
			let capped = false;
			let bonusTotal = shift.bonus_total;
			if (o.bonus) {
				const d = dutyTask(j)!;
				const room = Math.max(0, d.max_bonus_per_shift - shift.bonus_total);
				if (pay > room) {
					pay = room;
					capped = true;
				}
				bonusTotal += pay;
				actions.push({
					sql: `INSERT INTO police_bonus_claims (kind, ref, character_id, shift_id, amount, created_ms)
						VALUES ($1->>'kind', $1->>'ref', $1->>'character_id', $1->>'shift_id', ($1->>'amount')::bigint, ($1->>'now')::bigint)`,
					args: { kind: o.bonus.kind, ref: o.bonus.ref, character_id: c.id, shift_id: shift.id, amount: pay, now: call.now },
					conflict: 'bonus_claimed',
				});
			}

			// Player-to-player sales and repairs move the customer's money; everything else is minted
			// and therefore under the job's pay-per-minute cap.
			const minted = !o.counterparty_character_id;
			let mintedTotal = 0;
			if (minted) {
				const allowance = rateCapAllowance(j.max_pay_per_minute, shift.started_ms, call.now, shift.paid_total);
				if (pay > allowance) {
					pay = allowance;
					tip = 0;
					capped = true;
				} else if (pay + tip > allowance) {
					tip = allowance - pay;
					capped = true;
				}
				mintedTotal = pay + tip;
				entries = entries.concat(mintCash(c.id, pay + tip));
			} else {
				const customer = requireCharacter(call.db, o.counterparty_character_id!);
				if (customer.id === c.id) fail('self_transfer');
				if (customer.server_id !== c.server_id) fail('character_not_found', 'customer on another server');
				if (j.task.type === 'sale') {
					entries.push(charEntry(customer.id, 'cash', -pay), charEntry(c.id, 'cash', pay));
				} else {
					// A player's car repair: the job pays the mechanic (under the cap); the customer pays the tip.
					const allowance = rateCapAllowance(j.max_pay_per_minute, shift.started_ms, call.now, shift.paid_total);
					if (pay > allowance) {
						pay = allowance;
						capped = true;
					}
					mintedTotal = pay;
					entries = entries.concat(mintCash(c.id, pay));
					if (o.player_tip > 0) entries.push(charEntry(customer.id, 'cash', -o.player_tip), charEntry(c.id, 'cash', o.player_tip));
				}
			}

			const shiftArgs = {
				id: shift.id,
				character_id: c.id,
				job_id: j.id,
				started: shift.started_ms,
				now: call.now,
				paid: shift.paid_total + mintedTotal,
				tips: shift.tips_total + tip,
				bonus: bonusTotal,
				old_paid: shift.paid_total,
				old_last: shift.last_task_ms,
				salary: o.salary ? call.now : shift.salary_paid_ms,
			};
			if (shift.isNew) {
				actions.unshift({
					sql: `INSERT INTO job_shifts (id, character_id, job_id, started_ms, last_task_ms, paid_total, tips_total, bonus_total, task_count, salary_paid_ms)
						VALUES ($1->>'id', $1->>'character_id', $1->>'job_id', ($1->>'started')::bigint, ($1->>'now')::bigint, ($1->>'paid')::bigint,
							($1->>'tips')::bigint, ($1->>'bonus')::bigint, 1, ($1->>'salary')::bigint)`,
					args: shiftArgs,
				});
			} else {
				// Guarded on the values read above: a concurrent task for the same shift makes this one retry.
				actions.unshift({
					sql: `UPDATE job_shifts SET last_task_ms = ($1->>'now')::bigint, paid_total = ($1->>'paid')::bigint, tips_total = ($1->>'tips')::bigint,
							bonus_total = ($1->>'bonus')::bigint, task_count = task_count + 1, salary_paid_ms = ($1->>'salary')::bigint
						WHERE id = $1->>'id' AND paid_total = ($1->>'old_paid')::bigint AND last_task_ms = ($1->>'old_last')::bigint`,
					args: shiftArgs,
					min_rows: 1,
					reason: 'conflict',
				});
			}
			actions.push({
				sql: `INSERT INTO job_tasks (shift_id, character_id, job_id, kind, facts, pay, tip, units, capped, started_ms, created_ms)
					VALUES ($1->>'shift_id', $1->>'character_id', $1->>'job_id', $1->>'kind', $1->'facts', ($1->>'pay')::bigint, ($1->>'tip')::bigint,
						($1->>'units')::int, ($1->>'capped')::boolean, ($1->>'started')::bigint, ($1->>'now')::bigint)`,
				args: { shift_id: shift.id, character_id: c.id, job_id: j.id, kind: o.kind, facts: o.facts, pay, tip, units: o.units, capped, started: taskStart, now: call.now },
			});
			if (j.xp_per_task > 0) actions.push(passXpAction(c.user_id, currentSeason(call.env, call.now).season, j.xp_per_task));
			return {
				reason: `job:${j.id}`,
				ref: { character_id: c.id, job_id: j.id, shift_id: shift.id, kind: o.kind },
				actions,
				entries,
				items,
				result: {
					job_id: j.id,
					kind: o.kind,
					pay,
					tip,
					player_tip: o.counterparty_character_id && j.task.type !== 'sale' ? o.player_tip : 0,
					requested: asked + o.tip,
					capped,
					xp: j.xp_per_task,
					facts: o.facts,
					shift: { id: shift.id, started_ms: shift.started_ms, paid_total: shift.paid_total + mintedTotal },
				},
			};
		},
		(r) => ({ ...r.result, wallet: walletAfter(call, c, r) }),
	);
}

function jobTask(call: Call, req: Payload): { [k: string]: unknown } {
	const c = requireCharacter(call.db, reqId(req, 'character_id'));
	const j = jobById(reqId(req, 'job_id'));
	if (!j) return fail('job_not_found');
	const key = scopedKey('srv', 'srv_job_task', reqIdempotencyKey(req));
	const task = reqObject(req, 'task');
	// Repeats skip evaluation so a retried task returns its first answer even if a rule now fails.
	const prior = one(call.db, 'SELECT response::text AS r FROM ledger_groups WHERE idempotency_key = $1 AND response IS NOT NULL', [key]);
	if (prior) return JSON.parse(str(prior, 'r'));
	const o = evaluateTask(j, task, { gameHour: gameHour(call.now) });
	return runTask(call, c, j, o, key);
}

function policeBonusRpc(call: Call, req: Payload): { [k: string]: unknown } {
	const c = requireCharacter(call.db, reqId(req, 'character_id'));
	const j = C.jobs.jobs.find((x) => x.task.type === 'duty');
	if (!j) return fail('job_not_found');
	const m = membership(call.db, c.id);
	if (!m || m.faction_id !== 'police') fail('not_police');
	const key = scopedKey('srv', 'srv_police_bonus', reqIdempotencyKey(req));
	const o = policeBonus(dutyTask(j)!, reqId(req, 'kind'), reqId(req, 'ref'));
	return runTask(call, c, j, o, key);
}

export function rpcJobList(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return clientRpc('job_list', ctx, logger, nk, payload, jobList);
}
export function rpcSrvJobTask(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return serverRpc('srv_job_task', ctx, logger, nk, payload, jobTask);
}
export function rpcSrvPoliceBonus(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return serverRpc('srv_police_bonus', ctx, logger, nk, payload, policeBonusRpc);
}

