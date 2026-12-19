// Content validation. Every rule here mirrors a rule in the design documents; the message says which.

import { validateZones } from './validate_zones.mjs';
import { validateTraffic } from './validate_traffic.mjs';
import { validateCampaign } from './validate_campaign.mjs';
import { validateLook } from './validate_look.mjs';
import { validateLiveOps } from './validate_liveops.mjs';

const ZONES = ['terminus_square', 'bazaar_lanes', 'chawl_blocks', 'sea_face', 'harbour_docks', 'business_strip'];
const VEHICLE_CLASSES = ['two_wheeler', 'three_wheeler', 'car', 'service'];
const PLAYABILITY = ['Playable mission', 'Witness mission (no player violence)', 'Lore only', 'Visit + lore', 'Exploration mission'];
const SENSITIVITY = ['Low', 'Medium', 'High'];
const ERAS = ['Ancient', 'Medieval', 'Colonial'];
const PRICE_CATEGORIES = ['drink', 'food', 'fuel', 'service', 'document', 'medical', 'hospital', 'gear', 'ammo', 'clothing', 'vendor_stock', 'rent', 'bail'];

export function validate(sources) {
  const errors = [];
  const fail = (where, message) => errors.push(`${where}: ${message}`);
  const has = (name) => sources[name] !== undefined;

  const uniqueIds = (rows, key, where) => {
    const seen = new Set();
    for (const r of rows) {
      const id = r[key];
      if (id === undefined || id === null || id === '') fail(where, `row without ${key}`);
      else if (seen.has(id)) fail(where, `duplicate ${key} '${id}'`);
      seen.add(id);
    }
    return seen;
  };

  const prices = has('prices.json') ? sources['prices.json'].items : [];
  const priceIds = uniqueIds(prices, 'id', 'prices.json');
  for (const p of prices) {
    if (!PRICE_CATEGORIES.includes(p.category)) fail(`prices.json ${p.id}`, `unknown category '${p.category}'`);
    const hasPrice = Number.isInteger(p.price) && p.price > 0;
    const hasUnit = typeof p.price_per_unit === 'number' && p.price_per_unit > 0 && typeof p.unit === 'string';
    if (!hasPrice && !hasUnit) fail(`prices.json ${p.id}`, 'needs an integer price > 0 or price_per_unit + unit (D-007)');
  }

  const vehiclesFile = sources['vehicles.json'];
  const vehicles = vehiclesFile ? vehiclesFile.vehicles : [];
  const licenceIds = vehiclesFile ? uniqueIds(vehiclesFile.licence_classes, 'id', 'vehicles.json licence_classes') : new Set();
  const vehicleIds = uniqueIds(vehicles, 'id', 'vehicles.json');
  if (vehiclesFile) {
    if (vehicles.length !== 10) fail('vehicles.json', `expected 10 vehicle rows (9 player + ambulance, D-021), found ${vehicles.length}`);
    const drivable = vehicles.filter((v) => v.player_drivable).length;
    if (drivable !== 9) fail('vehicles.json', `expected 9 player-drivable vehicles, found ${drivable}`);
    const classes = new Set(vehicles.map((v) => v.class));
    for (const c of VEHICLE_CLASSES) if (!classes.has(c)) fail('vehicles.json', `class '${c}' has no vehicle (4 classes required)`);
    for (const v of vehicles) {
      const where = `vehicles.json ${v.id}`;
      if (!VEHICLE_CLASSES.includes(v.class)) fail(where, `unknown class '${v.class}'`);
      if (!licenceIds.has(v.licence)) fail(where, `unknown licence '${v.licence}'`);
      for (const f of ['insurance_item', 'puc_item', 'service_item']) {
        if (v[f] && !priceIds.has(v[f])) fail(where, `${f} '${v[f]}' is not in prices.json`);
      }
      if (!(v.tank_l > 0 && v.economy_km_per_unit > 0 && v.mass_kg > 0 && v.power_kw > 0)) fail(where, 'tank, economy, mass and power must be > 0');
      if (v.class === 'two_wheeler' && !v.helmet_required) fail(where, 'two-wheelers require helmets (MV Act)');
      if (v.class === 'car' && !v.seatbelt) fail(where, 'cars have seatbelts');
      if (v.price_used > v.price_new) fail(where, 'used price above new price');
    }
  }

  const fines = has('fines.json') ? sources['fines.json'].offences : [];
  uniqueIds(fines, 'id', 'fines.json');
  const designFines = { no_helmet: 1000, no_seatbelt: 1000, red_signal: 500, no_insurance: 2000, no_licence: 5000, phone_driving: 5000, drunk_driving: 10000 };
  for (const f of fines) {
    const where = `fines.json ${f.id}`;
    if (!(Number.isInteger(f.fine) && f.fine > 0)) fail(where, 'fine must be a positive integer');
    if (f.repeat_fine < f.fine) fail(where, 'repeat fine below first fine');
    for (const c of f.applies_to) if (!VEHICLE_CLASSES.includes(c)) fail(where, `unknown vehicle class '${c}'`);
    if (designFines[f.id] !== undefined && designFines[f.id] !== f.fine) fail(where, `design table says ${designFines[f.id]}`);
  }
  const overspeed = fines.find((f) => f.id === 'overspeed');
  if (fines.length && !(overspeed && overspeed.fine >= 1000 && overspeed.repeat_fine <= 2000)) fail('fines.json overspeed', 'design range is 1,000-2,000');
  const drunk = fines.find((f) => f.id === 'drunk_driving');
  if (fines.length && !(drunk && drunk.suspends_licence)) fail('fines.json drunk_driving', 'must suspend the licence');

  const economy = sources['economy.json'];
  if (economy) {
    if (economy.transfers.fee_percent !== 5) fail('economy.json', 'transfer fee is 5% in the design');
    if (economy.currency.starting_cash !== 500) fail('economy.json', 'players start with ₹500');
    if (economy.time.real_seconds_per_game_day !== 14400) fail('economy.json', '1 game day = 4 real hours');
    if (economy.characters.max_per_account !== 3) fail('economy.json', '3 characters per account');
    if (economy.new_player_protection.playtime_minutes !== 180) fail('economy.json', 'new-player protection lasts 3 hours');
  }
  const skills = economy ? economy.progression.skills : [];

  const jobs = has('jobs.json') ? sources['jobs.json'].jobs : [];
  uniqueIds(jobs, 'id', 'jobs.json');
  if (jobs.length && jobs.length !== 7) fail('jobs.json', `version 1 has 6 city jobs and the heritage guide, found ${jobs.length}`);
  for (const j of jobs) {
    const where = `jobs.json ${j.id}`;
    const [min, max] = j.pay_band;
    if (!(min > 0 && max >= min)) fail(where, 'pay band must be [min, max] with 0 < min <= max');
    if (!(j.max_pay_per_minute > 0)) fail(where, 'max_pay_per_minute must be > 0 (Technical design: max pay per minute)');
    if (j.vehicle && !vehicleIds.has(j.vehicle)) fail(where, `vehicle '${j.vehicle}' not in vehicles.json`);
    if (j.requires.licence && !licenceIds.has(j.requires.licence)) fail(where, `licence '${j.requires.licence}' unknown`);
    if (j.requires.permit && !priceIds.has(j.requires.permit)) fail(where, `permit '${j.requires.permit}' not in prices.json`);
    if (skills.length && !skills.includes(j.skill)) fail(where, `skill '${j.skill}' is not one of the six skills`);
    for (const s of j.task.sellable ?? []) if (!priceIds.has(s)) fail(where, `sellable '${s}' not in prices.json`);
    if (j.unlock_level < 1) fail(where, 'unlock level starts at 1');
  }

  const weapons = sources['weapons.json'];
  const firearmIds = weapons ? uniqueIds(weapons.firearms, 'id', 'weapons.json firearms') : new Set();
  if (weapons) {
    uniqueIds(weapons.melee, 'id', 'weapons.json melee');
    if (weapons.firearms.length !== 6) fail('weapons.json', `6 firearms at launch, found ${weapons.firearms.length}`);
    const head = weapons.body_part_multipliers.head;
    const hp = weapons.health_max;
    for (const w of weapons.firearms) {
      const where = `weapons.json ${w.id}`;
      if (w.class === 'handgun') {
        const torsoHits = Math.ceil(hp / w.damage);
        if (torsoHits < 2 || torsoHits > 3) fail(where, `handgun must down in 2-3 torso hits (D-027), takes ${torsoHits}`);
        if (w.damage * head < hp) fail(where, 'handgun must down in 1 head hit');
      }
      if (!(w.magazine > 0 && w.rpm > 0 && w.muzzle_velocity_mps > 0)) fail(where, 'magazine, rpm and velocity must be > 0');
      if (w.ammo_item && w.ammo_price_per_round > 0 && !priceIds.has(w.ammo_item)) fail(where, `ammo '${w.ammo_item}' not in prices.json`);
    }
    const pistols = weapons.firearms.filter((w) => w.class === 'handgun' && w.id.startsWith('pistol')).length;
    const revolvers = weapons.firearms.filter((w) => w.id.startsWith('revolver')).length;
    if (pistols !== 2 || revolvers !== 1) fail('weapons.json', 'launch set is 2 pistols, a revolver, a shotgun, an SMG and the police carbine');
    for (const m of ['fists', 'lathi', 'bat']) if (!weapons.melee.some((x) => x.id === m)) fail('weapons.json', `melee '${m}' missing`);
  }

  const shopsFile = sources['shops.json'];
  if (shopsFile) {
    uniqueIds(shopsFile.shops, 'id', 'shops.json');
    for (const s of shopsFile.shops) {
      const where = `shops.json ${s.id}`;
      if (!ZONES.includes(s.zone)) fail(where, `unknown zone '${s.zone}'`);
      for (const item of s.items) {
        if (!priceIds.has(item) && !firearmIds.has(item) && !vehicleIds.has(item)) fail(where, `item '${item}' not in prices, weapons or vehicles`);
      }
      if (s.robbable) {
        const [lo, hi] = s.till_cash ?? [];
        if (!(lo > 0 && hi >= lo)) fail(where, 'robbable shop needs till_cash [min, max]');
        if (['hospital', 'documents'].includes(s.type) || s.zone === 'terminus_square') fail(where, 'safe-zone shops cannot be robbable');
      }
    }
    for (const h of shopsFile.heists) {
      const where = `shops.json heist ${h.id}`;
      if (h.crew_min !== 3 || h.crew_max !== 6) fail(where, 'heist crews are 3-6');
      if (!h.stages.includes(h.police_alert_stage)) fail(where, 'police alert stage must be one of the stages');
    }
  }

  const wanted = sources['wanted.json'];
  if (wanted) {
    const levels = wanted.levels.map((l) => l.level);
    if (levels.join(',') !== '1,2,3,4,5') fail('wanted.json', 'FIR levels must be 1-5');
    if (wanted.max_fir_level_default !== 4) fail('wanted.json', 'version 1 caps FIR at 4 (D-024)');
    for (const l of wanted.levels) if (l.bail_item && !priceIds.has(l.bail_item)) fail(`wanted.json level ${l.level}`, `bail item '${l.bail_item}' missing`);
    for (const c of wanted.crimes) if (!(c.fir_level >= 1 && c.fir_level <= 5)) fail(`wanted.json ${c.id}`, 'fir_level out of range');
    for (const z of ['spawn_station', 'hospital', 'place_of_worship', 'job_centre', 'player_home_50m']) {
      if (!wanted.safe_zones.includes(z)) fail('wanted.json', `safe zone '${z}' missing (Game design: Safe zones)`);
    }
  }

  const props = sources['properties.json'];
  if (props) {
    uniqueIds(props.flats, 'id', 'properties.json flats');
    uniqueIds(props.rooms, 'id', 'properties.json rooms');
    if (props.flats.length !== 12) fail('properties.json', `version 1 has 12 buyable flats, found ${props.flats.length}`);
    const gates = economy ? economy.gates : { buy_property_level: 20, rent_room_level: 10 };
    for (const f of props.flats) if (f.min_level < gates.buy_property_level) fail(`properties.json ${f.id}`, 'buying property needs level 20');
    for (const r of props.rooms) if (r.min_level < gates.rent_room_level) fail(`properties.json ${r.id}`, 'renting needs level 10');
    for (const id of [props.story_room?.rent_item, props.story_room?.first_rent_item]) if (!priceIds.has(id)) fail('properties.json story_room', `rent item '${id}' missing`);
    if (props.rooms.some((r) => r.id === props.story_room?.id)) fail('properties.json story_room', 'id is also a normal room');
    for (const r of props.rooms) if (!priceIds.has(r.rent_item)) fail(`properties.json ${r.id}`, `rent item '${r.rent_item}' missing`);
  }

  const store = sources['store.json'];
  if (store) {
    const inr = store.gold_packs.map((p) => p.price_inr).join(',');
    if (inr !== '10,49,99,199,499,999,1999') fail('store.json', 'Gold pack prices must be ₹10, 49, 99, 199, 499, 999, 1,999');
    for (const v of store.vip) {
      // D-804: VIP is looks and convenience. Any percentage here would be an advantage for money.
      for (const k of Object.keys(v)) if (/bonus|multiplier/.test(k)) fail(`store.json ${v.sku}`, `VIP bonus '${k}' is not allowed`);
    }
    if (store.season_pass.tiers !== 50 || store.season_pass.price_inr !== 149) fail('store.json', 'season pass is 50 tiers, premium ₹149');
    if (store.starter_pack.price_inr !== 49 || store.starter_pack.min_playtime_minutes < 60) fail('store.json', 'starter pack is ₹49 after the first hour');
    if (store.rewarded_ads.daily_max !== 5 || store.rewarded_ads.banner_ads) fail('store.json', 'max 5 rewarded ads a day, no banners');
    uniqueIds(store.cosmetics, 'id', 'store.json cosmetics');
    for (const c of store.cosmetics) {
      if (c.store && (c.gold < 30 || c.gold > 1500)) fail(`store.json ${c.id}`, 'cosmetic store prices are 30-1,500 Gold');
      if (c.vehicle && !vehicleIds.has(c.vehicle)) fail(`store.json ${c.id}`, `vehicle '${c.vehicle}' unknown`);
    }
    const cosmeticIds = new Set(store.cosmetics.map((c) => c.id));
    for (const c of store.starter_pack.contents.cosmetics) if (!cosmeticIds.has(c)) fail('store.json starter_pack', `cosmetic '${c}' missing`);
  }

  const history = sources['../india_history_places.json'];
  if (history) {
    uniqueIds(history, 'id', 'india_history_places.json');
    if (history.length !== 128) fail('india_history_places.json', `expected 128 entries, found ${history.length}`);
    for (const h of history) {
      const where = `history ${h.id}`;
      if (!/^H\d{3}$/.test(h.id)) fail(where, 'id must be H###');
      if (!PLAYABILITY.includes(h.playability)) fail(where, `unknown playability '${h.playability}'`);
      if (!SENSITIVITY.includes(h.sensitivity)) fail(where, `unknown sensitivity '${h.sensitivity}'`);
      if (!ERAS.includes(h.era)) fail(where, `unknown era '${h.era}'`);
      if (!(h.lat > 6 && h.lat < 37.5 && h.lon > 67 && h.lon < 98)) fail(where, 'coordinates outside India');
    }
  }

  const missionsFile = sources['history_missions.json'];
  if (missionsFile && history) {
    const byId = new Map(history.map((h) => [h.id, h]));
    for (const m of missionsFile.missions) {
      for (const placeId of m.place_ids ?? []) {
        const place = byId.get(placeId);
        if (!place) { fail(`history_missions.json ${m.id}`, `place '${placeId}' not in dataset`); continue; }
        if (place.sensitivity === 'High') fail(`history_missions.json ${m.id}`, `place ${placeId} is High sensitivity: no gameplay beyond its data row (CLAUDE.md hard stop)`);
        const allowed = place.playability.startsWith('Playable') || place.playability.startsWith('Witness') || place.playability.startsWith('Exploration');
        if (!allowed) fail(`history_missions.json ${m.id}`, `place ${placeId} is '${place.playability}', not a mission`);
      }
    }
  }

  const looks = sources['appearance.json']?.options;
  if (looks) {
    uniqueIds(looks, 'id', 'appearance.json');
    // Counts from docs/01_Game_design.md, character creator.
    for (const [kind, count] of Object.entries({ face_preset: 24, skin_tone: 12, body_type: 4, clothing_slot: 8 })) {
      const found = looks.filter((o) => o.kind === kind).length;
      if (found !== count) fail('appearance.json', `the creator has ${count} ${kind}, found ${found}`);
    }
    // Nobody may pay for, or earn, something their character cannot put on.
    const wearable = new Set(looks.filter((o) => o.kind === 'clothing').map((o) => o.id));
    const sold = [
      ...(sources['store.json']?.cosmetics ?? []).filter((c) => c.kind === 'outfit' || c.kind === 'accessory'),
      ...(sources['prices.json']?.items ?? []).filter((i) => i.category === 'clothing'),
      ...(sources['history_missions.json']?.period_cosmetics ?? []),
    ];
    for (const c of sold) if (!wearable.has(c.id)) fail('appearance.json', `'${c.id}' is sold or rewarded but cannot be worn`);
  }
  const maxHealth = sources['injuries.json']?.settings.find((s) => s.id === 'max_health')?.value;
  if (maxHealth !== undefined && sources['weapons.json'] && maxHealth !== sources['weapons.json'].health_max) fail('injuries.json max_health', 'must equal weapons.json health_max');

  errors.push(...validateZones(sources));
  errors.push(...validateTraffic(sources));
  errors.push(...validateLiveOps(sources));
  errors.push(...validateCampaign(sources));
  errors.push(...validateLook(sources));
  return errors;
}
