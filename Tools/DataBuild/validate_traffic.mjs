// Traffic, vehicle physics, climate and RTO table validation (WS-E).
// Hook into validate.mjs: errors.push(...validateTraffic(sources));
// Speed limits are owned by fines.json (D-115); traffic.json must repeat them exactly.
import { LAUNCH_ZONES } from './validate_zones.mjs';

const LICENCES = ['mcwog', 'mcwg', 'auto', 'lmv'];

export function validateTraffic(sources) {
  const errors = [];
  const fail = (where, message) => errors.push(`${where}: ${message}`);
  const prices = sources['prices.json'] ? new Set(sources['prices.json'].items.map((i) => i.id)) : null;
  const vehicles = sources['vehicles.json']?.vehicles ?? null;
  if (sources['traffic.json']) checkTraffic(sources['traffic.json'], sources['fines.json']?.speed_limits_kmh, vehicles, sources['store.json']?.rewarded_ads?.rewards, fail);
  if (sources['rto_questions.json']) checkRto(sources['rto_questions.json'], prices, fail);
  return errors;
}

function rows(file, name, key, fail) {
  const list = file[key];
  if (!Array.isArray(list) || list.length === 0) {
    fail(`${name} ${key}`, 'missing or empty');
    return [];
  }
  const seen = new Set();
  for (const row of list) {
    if (typeof row.id !== 'string' || !row.id) fail(`${name} ${key}`, 'a row has no id');
    else if (seen.has(row.id)) fail(`${name} ${key}`, `duplicate id '${row.id}'`);
    seen.add(row.id);
  }
  return list;
}

const between = (value, min, max) => typeof value === 'number' && value >= min && value <= max;

function checkTraffic(file, limits, vehicles, rewards, fail) {
  const name = 'traffic.json';
  const settings = rows(file, name, 'settings', fail)[0];
  const surfaces = new Set(rows(file, name, 'surfaces', fail).map((s) => s.id));
  const zones = rows(file, name, 'zone_traffic', fail);

  if (settings && limits) {
    for (const [own, legal] of [['default_city_speed_kmh', 'default_city'], ['highway_speed_kmh', 'highway'], ['speed_tolerance_kmh', 'tolerance_kmh']]) {
      if (settings[own] !== limits[legal]) fail(`${name} settings`, `${own} is ${settings[own]} but fines.json ${legal} is ${limits[legal]}`);
    }
  }
  const topup = rewards?.find((r) => r.id === 'fuel_topup');
  if (settings && topup && settings.ad_fuel_topup_units !== topup.litres) fail(`${name} settings`, `ad_fuel_topup_units must equal store.json fuel_topup litres (${topup.litres})`);
  for (const id of LAUNCH_ZONES) if (!zones.some((z) => z.id === id)) fail(`${name} zone_traffic`, `zone '${id}' missing`);
  for (const z of zones) {
    const where = `${name} zone ${z.id}`;
    if (!LAUNCH_ZONES.includes(z.id)) fail(where, 'not a launch zone');
    const legal = limits ? limits[z.id] ?? limits.default_city : undefined;
    if (legal !== undefined && z.speed_limit_kmh !== legal) fail(where, `speed_limit_kmh is ${z.speed_limit_kmh} but fines.json enforces ${legal}`);
    if (!surfaces.has(z.surface)) fail(where, `unknown surface '${z.surface}'`);
  }
  for (const plan of rows(file, name, 'signal_plans', fail)) {
    const where = `${name} signal plan ${plan.id}`;
    if (!Array.isArray(plan.green_s) || plan.green_s.length === 0 || plan.green_s.some((g) => !(g >= 5))) fail(where, 'every phase needs at least 5 s of green');
    if (!(plan.amber_s >= 3)) fail(where, 'amber must be at least 3 s');
    if (plan.id.endsWith('_rush')) {
      const base = file.signal_plans.find((p) => p.id === plan.id.slice(0, -5));
      if (!base) fail(where, 'rush plan without a normal plan');
      else if (base.green_s.length !== plan.green_s.length) fail(where, 'must have the same phases as the normal plan');
    }
  }
  const hours = rows(file, name, 'hourly_density', fail).map((h) => h.hour).sort((a, b) => a - b);
  if (hours.length !== 24 || hours.some((h, i) => h !== i)) fail(`${name} hourly_density`, 'needs hours 0 to 23 once each');
  for (const s of file.surfaces ?? []) {
    if (!between(s.dry_mu, 0.1, 1.2) || !between(s.wet_mu, 0.05, s.dry_mu)) fail(`${name} surface ${s.id}`, 'needs dry_mu up to 1.2 and wet_mu no higher than dry_mu');
  }
  const climate = rows(file, name, 'climate', fail);
  const months = climate.map((c) => c.month).sort((a, b) => a - b);
  if (months.length !== 12 || months.some((m, i) => m !== i + 1)) fail(`${name} climate`, 'needs months 1 to 12 once each');
  for (const c of climate) {
    if (!between(c.rain_chance, 0, 1) || !between(c.thunder_chance, 0, 1) || !(c.temp_min_c < c.temp_max_c)) fail(`${name} climate ${c.id}`, 'bad chance or temperature range');
  }
  const physics = rows(file, name, 'vehicle_physics', fail);
  const breakdowns = new Set(rows(file, name, 'breakdowns', fail).map((b) => b.id));
  const mix = rows(file, name, 'npc_vehicle_mix', fail);
  if (vehicles) {
    const byId = new Map(vehicles.map((v) => [v.id, v]));
    for (const v of vehicles) {
      if (!physics.some((p) => p.id === v.id)) fail(`${name} vehicle_physics`, `vehicle '${v.id}' has no physics row`);
      if (!breakdowns.has(v.class)) fail(`${name} breakdowns`, `vehicle class '${v.class}' has no row`);
    }
    for (const p of physics) if (!byId.has(p.id)) fail(`${name} vehicle_physics`, `unknown vehicle '${p.id}'`);
    for (const m of mix) {
      const vehicle = byId.get(m.id);
      if (!vehicle) fail(`${name} npc_vehicle_mix`, `unknown vehicle '${m.id}'`);
      else if (m.two_wheeler !== undefined && m.two_wheeler !== (vehicle.class === 'two_wheeler')) fail(`${name} npc_vehicle_mix ${m.id}`, 'two_wheeler disagrees with vehicles.json');
      if (!(m.weight > 0)) fail(`${name} npc_vehicle_mix ${m.id}`, 'weight must be above zero');
    }
  }
}

function checkRto(file, prices, fail) {
  const name = 'rto_questions.json';
  const questions = rows(file, name, 'questions', fail);
  for (const quiz of rows(file, name, 'quiz', fail)) {
    if (quiz.questions_per_test > questions.length) fail(`${name} quiz ${quiz.id}`, `asks ${quiz.questions_per_test} questions, the bank has ${questions.length}`);
    if (!between(quiz.pass_correct, 1, quiz.questions_per_test)) fail(`${name} quiz ${quiz.id}`, 'pass_correct is out of range');
    if (prices && !prices.has(quiz.fee_item)) fail(`${name} quiz ${quiz.id}`, `unknown item '${quiz.fee_item}'`);
  }
  for (const q of questions) {
    const where = `${name} ${q.id}`;
    for (const lang of ['en', 'hi']) {
      const options = q[`options_${lang}`];
      if (!q[`text_${lang}`]) fail(where, `no text_${lang}`);
      if (!Array.isArray(options) || options.length !== 4 || new Set(options).size !== 4) fail(where, `options_${lang} needs four different answers`);
    }
    if (!Number.isInteger(q.correct) || !between(q.correct, 0, 3)) fail(where, 'correct must be 0 to 3');
  }
  const courses = rows(file, name, 'courses', fail);
  for (const licence of LICENCES) if (!courses.some((c) => c.licence === licence)) fail(`${name} courses`, `no driving test for '${licence}'`);
  for (const c of courses) {
    for (const item of [c.fee_item, c.issue_item]) if (prices && !prices.has(item)) fail(`${name} ${c.id}`, `unknown item '${item}'`);
  }
}
