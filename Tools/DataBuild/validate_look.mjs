// Checks data/tables/look.json (docs/07_Look_bible.md): presets, eras, tier switches, materials, skin and photo-match shots.

export const PRESETS = ['dawn', 'noon', 'golden', 'blue_hour', 'night', 'monsoon', 'haze'];
export const PHOTO_MATCH_SHOTS = 12;
const inside = (v, [min, max]) => typeof v === 'number' && v >= min && v <= max;
const colour = (c) => Array.isArray(c) && c.length === 3 && c.every((v) => inside(v, [0, 1]));

/** Physical limits for one material: dark coal to fresh snow for ordinary surfaces, bright for bare metal. */
export function pbrProblems(pbr, m) {
  const out = [];
  const albedo = m.metallic ? pbr.metal_albedo_srgb : pbr.dielectric_albedo_srgb;
  if (m.metallic !== 0 && m.metallic !== 1) out.push(`metallic must be 0 or 1, not ${m.metallic}`);
  if (!inside(m.albedo_srgb?.[0], albedo) || !inside(m.albedo_srgb?.[1], albedo)) out.push(`albedo ${m.albedo_srgb} is outside ${albedo} (sRGB)`);
  if (!inside(m.roughness?.[0], [pbr.roughness_min, 1]) || !inside(m.roughness?.[1], [pbr.roughness_min, 1])) out.push(`roughness ${m.roughness} is outside ${pbr.roughness_min} to 1`);
  if (m.albedo_srgb?.[0] > m.albedo_srgb?.[1] || m.roughness?.[0] > m.roughness?.[1]) out.push('a range runs backwards');
  return out;
}

export function validateLook(sources) {
  const look = sources['look.json'];
  if (!look) return [];
  const errors = [];
  const fail = (where, why) => errors.push(`look.json ${where}: ${why}`);
  const ids = (rows, what) => {
    const set = new Set();
    for (const r of rows) { if (set.has(r.id)) fail(`${what} ${r.id}`, 'duplicate id'); set.add(r.id); }
    return set;
  };

  if (ids(look.presets, 'preset') && look.presets.map((p) => p.id).join() !== PRESETS.join()) fail('presets', `must be ${PRESETS.join(', ')}, in that order`);
  for (const [what, rows] of [['preset', look.presets], ['era', look.eras]]) {
    for (const r of rows) {
      const at = `${what} ${r.id}`;
      if (!colour(r.sun_tint) || !colour(r.fog_colour)) fail(at, 'sun_tint and fog_colour are three numbers from 0 to 1');
      if (!inside(r.sun_scale, [0, 1.5])) fail(at, 'sun_scale is 0 to 1.5');
      if (!inside(r.fog_density, [0.001, 0.1])) fail(at, 'fog_density is 0.001 to 0.1');
      if (!inside(r.exposure_bias, [-2, 5])) fail(at, 'exposure_bias is -2 to 5');
      // Real streets are not a postcard: no strong colour or contrast push.
      if (!inside(r.saturation, [0.7, 1.1]) || !inside(r.contrast, [0.85, 1.15])) fail(at, 'saturation is 0.7 to 1.1 and contrast 0.85 to 1.15');
      if (!/^\/Game\/World\/Look\/LUT\/(LUT_\w+)\.\1$/.test(r.lut)) fail(at, 'needs its own LUT');
    }
  }
  for (const p of look.presets) if (!inside(p.sample_hour, [0, 24]) || !inside(p.sample_month, [1, 12])) fail(`preset ${p.id}`, 'needs a sample moment for the capture tool');
  for (const p of look.presets) if (!inside(p.bloom, [0, 0.5])) fail(`preset ${p.id}`, 'bloom is 0 to 0.5: keep it subtle');
  if (look.camera.chromatic_aberration !== 0 || look.camera.motion_blur !== 0 || look.camera.vignette > 0.2) fail('camera', 'no chromatic aberration, motion blur or heavy vignette');
  if (!inside(look.camera.field_of_view, [60, 80])) fail('camera', 'field_of_view is a phone camera\'s, 60 to 80 degrees');

  const surfaces = new Set();
  ids(look.materials, 'material');
  for (const m of look.materials) {
    for (const why of pbrProblems(look.pbr, m)) fail(`material ${m.id}`, why);
    if (!inside(m.porosity, [0, 1])) fail(`material ${m.id}`, 'porosity is 0 to 1');
    for (const s of m.surfaces) { if (surfaces.has(s)) fail(`material ${m.id}`, `surface ${s} is listed twice`); surfaces.add(s); }
  }

  const places = new Map((sources['../india_history_places.json'] ?? []).map((p) => [p.id, p]));
  const missions = new Map((sources['history_missions.json']?.missions ?? []).map((m) => [m.id, m]));
  const eras = ids(look.eras, 'era');
  for (const e of look.eras) {
    const at = `era ${e.id}`;
    const mission = missions.get(e.history_mission);
    if (!mission) { fail(at, `unknown history mission ${e.history_mission}`); continue; }
    const place = places.get(mission.place_ids[0]);
    if (place && (Math.abs(place.lat - e.latitude) > 0.01 || Math.abs(place.lon - e.longitude) > 0.01)) fail(at, 'the sun needs the real place of the chapter');
    // The Dandi march starts in March and ends in April, so one month either way is right.
    const apart = Math.abs((mission.weather?.month ?? e.month) - e.month);
    if (Math.min(apart, 12 - apart) > 1) fail(at, `the script plays in month ${mission.weather.month}`);
    if (!inside(e.hour, [0, 24]) || !inside(e.day, [1, 31]) || !inside(e.rain, [0, 1]) || !inside(e.haze, [0, 1])) fail(at, 'hour, day, rain or haze is out of range');
    if (e.palette.length < 3 || e.palette.some((c) => !/^#[0-9A-F]{6}$/.test(c))) fail(at, 'needs a palette of at least three #RRGGBB colours');
    for (const swap of e.material_swaps) if (!surfaces.has(swap.split('=')[1])) fail(at, `unknown surface in ${swap}`);
  }
  for (const a of sources['campaign.json']?.ancestors ?? []) if (!eras.has(a.era_look)) fail(`era ${a.era_look}`, `missing, needed by ancestor ${a.id}`);

  ids(look.features, 'feature');
  for (const f of look.features) for (const tier of ['standard', 'high', 'ultra']) if (typeof f[tier] !== 'number' || f[tier] < 0) fail(`feature ${f.id}`, `needs a number for ${tier}`);

  const tones = (sources['appearance.json']?.options ?? []).filter((o) => o.kind === 'skin_tone').map((o) => o.id);
  if (tones.length && tones.join() !== look.skin.map((s) => s.id).join()) fail('skin', 'needs one row for each skin tone in appearance.json');
  const weight = look.skin.reduce((sum, s) => sum + s.crowd_weight, 0);
  const deep = look.skin.slice(4).reduce((sum, s) => sum + s.crowd_weight, 0);
  if (deep < weight * 0.8) fail('skin', 'at least 80% of the crowd has medium to deep brown skin');

  const vehicles = new Set((sources['vehicles.json']?.vehicles ?? []).map((v) => v.id));
  const dressed = look.vehicle_dress.flatMap((d) => d.vehicles);
  for (const v of dressed) if (vehicles.size && !vehicles.has(v)) fail('vehicle_dress', `unknown vehicle ${v}`);
  for (const v of vehicles) if (dressed.filter((d) => d === v).length !== 1) fail('vehicle_dress', `${v} must be in exactly one row`);

  const zones = new Set((sources['zones.json']?.zones ?? []).map((z) => z.id));
  ids(look.bookmarks, 'bookmark');
  if (look.bookmarks.map((b) => b.number).join() !== Array.from({ length: PHOTO_MATCH_SHOTS }, (_, i) => i + 1).join()) fail('bookmarks', `must be the ${PHOTO_MATCH_SHOTS} photo-match shots, in order`);
  for (const b of look.bookmarks) {
    const at = `bookmark ${b.id}`;
    if (b.preset && !PRESETS.includes(b.preset)) fail(at, `unknown preset ${b.preset}`);
    if (b.zone && zones.size && !zones.has(b.zone)) fail(at, `unknown zone ${b.zone}`);
    if (b.era && !eras.has(b.era)) fail(at, `unknown era ${b.era}`);
    if (!b.map?.startsWith('/Game/Maps/')) fail(at, 'needs a map');
    if (!inside(b.latitude, [8, 37]) || !inside(b.longitude, [68, 98])) fail(at, 'the sun needs a real place');
  }
  return errors;
}
