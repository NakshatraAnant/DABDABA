// Checks emotes.json, events.json and device_tiers.json: the tables behind the emote wheel, the event
// calendar and the automatic graphics tier.
export function validateLiveOps(sources) {
  const errors = [];
  const fail = (where, why) => errors.push(`${where}: ${why}`);
  const unique = (file, rows) => {
    const seen = new Set();
    for (const row of rows) {
      if (seen.has(row.id)) fail(`${file} ${row.id}`, 'duplicate id');
      seen.add(row.id);
    }
  };

  const emotes = sources['emotes.json'];
  if (emotes) {
    unique('emotes.json', emotes.emotes);
    if (emotes.emotes.length !== 40) fail('emotes.json', `needs 40 emotes, has ${emotes.emotes.length}`);
    const store = new Set((sources['store.json']?.cosmetics ?? []).map((c) => c.id));
    for (const e of emotes.emotes) {
      if (!(e.duration_s > 0)) fail(`emotes.json ${e.id}`, 'duration_s must be above 0');
      if (!e.default_owned && !store.has(e.cosmetic)) fail(`emotes.json ${e.id}`, 'is neither free nor sold in store.json');
    }
  }

  const events = sources['events.json'];
  if (events) {
    unique('events.json', events.events);
    for (const e of events.events) {
      if (e.kind === 'season') {
        const [from, to] = [Date.parse(e.start_date), Date.parse(e.end_date)];
        if (!(from < to)) fail(`events.json ${e.id}`, 'needs a start_date before its end_date');
        continue;
      }
      const hour = e.start_hour_ist;
      if (!Number.isInteger(hour) || hour < 0 || hour > 23) fail(`events.json ${e.id}`, 'start_hour_ist must be 0 to 23');
      if (e.weekday !== undefined && !(Number.isInteger(e.weekday) && e.weekday >= 0 && e.weekday <= 6)) fail(`events.json ${e.id}`, 'weekday must be 0 to 6');
      if (!(e.duration_minutes >= 0)) fail(`events.json ${e.id}`, 'duration_minutes must not be negative');
    }
  }

  const tiers = sources['device_tiers.json']?.tiers;
  if (tiers) {
    unique('device_tiers.json', tiers);
    if (tiers.map((t) => t.id).join() !== 'standard,high,ultra') fail('device_tiers.json', 'tiers must be standard, high, ultra in that order');
    for (let i = 1; i < tiers.length; i++) {
      for (const key of ['min_ram_gb', 'render_height', 'max_npcs', 'max_cars']) {
        if (tiers[i][key] < tiers[i - 1][key]) fail(`device_tiers.json ${tiers[i].id}`, `${key} is below the tier beneath it`);
      }
    }
  }
  return errors;
}
