// Checks data/tables/animations.json: every clip has a known source and a well-formed asset, players can only
// start social clips, history fights are army against army, every job, vehicle, weapon, injury and history
// chapter has its animations, and the mocap and Fab counts match data/art_plan.json.

export const SETS = { loc: 'locomotion', proc: 'procedural', veh: 'vehicle', job: 'jobs', soc: 'social', cmb: 'combat', arr: 'arrest', inj: 'injury', hist: 'history', crowd: 'crowd', face: 'face' };
const FOLDERS = { locomotion: 'Locomotion', vehicle: 'Vehicle', jobs: 'Jobs', social: 'Social', combat: 'Combat', arrest: 'Arrest', injury: 'Injury', history: 'History', crowd: 'Crowd', face: 'Face' };
const PREFIX = { database: 'PSD_', montage: 'AM_', sequence: 'A_', blendspace: 'BS_', set: 'AS_', procedural: '' };
const SLOTS = ['FullBody', 'UpperBody', 'Layer', 'Face'];
const SOURCES = ['gasp', 'mocap', 'fab', 'metahuman', 'procedural'];
const PACKS = ['driving', 'combat', 'history'];
const SYSTEMS = ['locomotion', 'traversal', 'weather', 'crowd', 'phone', 'needs', 'story', 'combat', 'clothing', 'face', 'fuel', 'action_wheel', 'trade', 'interaction', 'arrest', 'hospital'];
const REQUESTABLE_SETS = ['social', 'vehicle', 'arrest'];
/** Figures of worship never appear in any clip (CLAUDE.md, sensitive history rules). */
const WORSHIP = /\b(god|goddess|deity|buddha|guru|prophet|idol|temple|mosque|church|gurdwara|shrine)\b/i;

/** How many clips each anim_count key of the art plan stands for. */
export function animationCounts(anims, emotes) {
  const clips = anims?.clips ?? [];
  return {
    mocap_first_and_emotes: clips.filter((c) => c.source === 'mocap' && c.priority === 1).length + (emotes?.length ?? 0),
    mocap_later: clips.filter((c) => c.source === 'mocap' && c.priority > 1).length,
    fab_combat: clips.filter((c) => c.pack === 'combat').length,
    fab_history: clips.filter((c) => c.pack === 'history').length,
  };
}

export function validateAnimations(sources, artPlan) {
  const anims = sources['animations.json'];
  if (!anims) return [];
  const errors = [];
  const fail = (where, why) => errors.push(`animations.json ${where}: ${why}`);
  const clips = anims.clips ?? [];

  const jobs = sources['jobs.json']?.jobs ?? [];
  const vehicleClasses = [...new Set((sources['vehicles.json']?.vehicles ?? []).map((v) => v.class))];
  const weapons = [...(sources['weapons.json']?.melee ?? []), ...(sources['weapons.json']?.firearms ?? [])].map((w) => w.id);
  const injuries = (sources['injuries.json']?.injuries ?? []).map((i) => i.id);
  const history = sources['history_missions.json']?.missions ?? [];
  const campaign = sources['campaign.json']?.missions ?? [];
  const emotes = sources['emotes.json']?.emotes ?? [];
  const known = {
    job: new Set(jobs.map((j) => j.id)),
    vehicle: new Set(vehicleClasses),
    weapon: new Set(weapons),
    injury: new Set(injuries),
    mission: new Set([...history.map((m) => m.id), ...campaign.map((m) => m.id)]),
    system: new Set(SYSTEMS),
  };
  const battles = new Set(history.filter((m) => m.mission_type === 'battle' || (m.sides ?? []).some((s) => s.kind === 'army' && s.playable)).map((m) => m.id));

  const ids = new Set(emotes.map((e) => e.id));
  for (const c of clips) {
    const at = c.id ?? '(no id)';
    if (ids.has(c.id)) fail(at, 'duplicate id (or the same id as an emote)');
    ids.add(c.id);
    const set = SETS[String(c.id).split('_')[0]];
    if (!set || c.set !== set) fail(at, `the id prefix says set ${set}, the row says ${c.set}`);
    if (!(c.kind in PREFIX)) fail(at, `unknown kind ${c.kind}`);
    if (!SLOTS.includes(c.slot)) fail(at, `unknown slot ${c.slot}`);
    if (!SOURCES.includes(c.source)) fail(at, `unknown source ${c.source}`);
    if ((c.source === 'fab') !== PACKS.includes(c.pack)) fail(at, 'Fab clips name their pack (driving, combat, history); no other clip has one');
    if (![1, 2, 3].includes(c.priority)) fail(at, 'priority must be 1, 2 or 3');
    if (!(typeof c.duration_s === 'number' && c.duration_s >= 0 && c.duration_s <= 30)) fail(at, 'duration_s must be 0 to 30');
    if (!c.name) fail(at, 'needs a name');
    if (!Array.isArray(c.used_by) || c.used_by.length === 0) fail(at, 'used_by must name what uses it');

    const procedural = c.kind === 'procedural';
    if (procedural !== (c.source === 'procedural')) fail(at, 'procedural kind and procedural source go together');
    if (procedural && c.asset !== '') fail(at, 'a procedural layer has no asset');
    if (!procedural) {
      const folder = FOLDERS[c.set];
      const want = `/Game/Characters/Animations/${folder}/${PREFIX[c.kind]}`;
      if (!String(c.asset).startsWith(want) || !/^\/Game\/[A-Za-z0-9_/]+$/.test(c.asset)) fail(at, `asset must start with ${want}`);
    }

    if (c.player_can_request && !REQUESTABLE_SETS.includes(c.set)) fail(at, `players can only start ${REQUESTABLE_SETS.join(', ')} clips themselves`);
    if (c.player_can_request && c.violence !== 'none') fail(at, 'a clip players start themselves never fights');
    if (!['none', 'fight', 'army'].includes(c.violence)) fail(at, `unknown violence ${c.violence}`);
    if (c.violence === 'fight' && c.set !== 'combat') fail(at, 'only combat clips are fights');
    if (c.violence === 'army') {
      if (c.set !== 'history') fail(at, 'only history clips are army fighting');
      const missions = c.used_by.filter((u) => u.startsWith('mission:')).map((u) => u.slice(8));
      for (const m of missions) if (!battles.has(m)) fail(at, `${m} is not a battle between armies, so it gets no fighting clip`);
    }
    if (c.set === 'history' && !c.used_by.some((u) => u.startsWith('mission:'))) fail(at, 'a history clip names its chapters');
    if (WORSHIP.test(c.name)) fail(at, 'no clip shows or involves a figure or place of worship');
    if (/\b(civilian|unarmed|riot|massacre)\b/i.test(c.name) && c.violence !== 'none') fail(at, 'violence against civilians is never playable');
    if (/witness/i.test(c.name) && c.violence !== 'none') fail(at, 'witness clips never fight');

    for (const u of c.used_by ?? []) {
      const [kind, ref] = String(u).split(':');
      if (!known[kind]) fail(at, `used_by ${u}: unknown kind ${kind}`);
      else if (!known[kind].has(ref)) fail(at, `used_by ${u}: no such ${kind}`);
    }
  }

  const usedBy = (ref) => clips.filter((c) => (c.used_by ?? []).includes(ref));
  for (const j of jobs) if (usedBy(`job:${j.id}`).length === 0) fail(`job ${j.id}`, 'has no work animation');
  for (const v of vehicleClasses) {
    const set = usedBy(`vehicle:${v}`);
    if (!set.some((c) => /enter|mount/.test(c.id))) fail(`vehicle ${v}`, 'has no getting-in animation');
    if (!set.some((c) => /exit|dismount/.test(c.id))) fail(`vehicle ${v}`, 'has no getting-out animation');
  }
  for (const w of weapons) if (usedBy(`weapon:${w}`).length === 0) fail(`weapon ${w}`, 'has no animation');
  for (const i of injuries) if (usedBy(`injury:${i}`).length === 0) fail(`injury ${i}`, 'has no animation');
  for (const m of history) if (usedBy(`mission:${m.id}`).length === 0) fail(`history ${m.id}`, 'has no animation');

  const s = anims.settings ?? {};
  const rising = ['walk_from', 'jog_from', 'run_from', 'sprint_from'].map((k) => s[k]);
  if (!rising.every((v, i) => typeof v === 'number' && (i === 0 || v > rising[i - 1]))) fail('settings', 'gait speeds must rise from walk to sprint');
  if (!(s.play_rate_min > 0 && s.play_rate_min <= 1 && s.play_rate_max >= 1)) fail('settings', 'play rates must bracket 1');
  if (!(s.look_fade_from_deg < s.look_fade_to_deg && s.look_fade_to_deg <= 180)) fail('settings', 'the look-at fade must run forwards and stop by 180 degrees');
  for (const [k, v] of Object.entries(s)) if (k.startsWith('bone_') && !(typeof v === 'string' && /^[a-z0-9_]+$/.test(v))) fail('settings', `${k} must be a bone name`);

  if (artPlan) {
    const counts = animationCounts(anims, emotes);
    const rows = (artPlan.sections ?? []).flatMap((x) => x.rows ?? []);
    for (const [key, n] of Object.entries(counts)) {
      const row = rows.find((r) => r.anim_count === key);
      if (!row) errors.push(`art_plan: no row has anim_count ${key}`);
      else if (row.n !== n) errors.push(`art_plan: "${row.name}" counts ${row.n}, animations.json has ${n} (${key})`);
    }
  }
  return errors;
}
