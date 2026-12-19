// Checks the story campaign: campaign.json, campaign_dialogue.json, bahi_pages.json and campaign_reviews.json
// (docs/06_Story_campaign.md). The server trusts this graph, so a mistake here would lock players out of the story.
import { createHash } from 'node:crypto';

const OBJECTIVE_KINDS = ['reach', 'speak', 'drive', 'gather', 'interact', 'stealth_avoid', 'witness', 'event', 'choose', 'chase', 'race', 'defend', 'broadcast', 'history'];
/** Events the game server raises from other systems; an objective of kind "event" waits for one of them. */
export const STORY_EVENTS = ['job_task_paid', 'room_rented', 'story_bucket_passed'];
const COSMETIC_KINDS = ['phone_wallpaper', 'title', 'home_decor'];
const DEVANAGARI = /[ऀ-ॿ]/;
/** Unicode blocks each script may use besides spaces and punctuation. */
const SCRIPT_RANGE = {
  brahmi: /^[\u{11000}-\u{1107F}\s]+$/u, tamil: /^[஀-௿\s.,]+$/, devanagari: /^[ऀ-ॿ\s.,]+$/, nastaliq: /^[؀-ۿ\s]+$/,
  modi: /^[\u{11600}-\u{1165F}\s]+$/u, bengali: /^[ঀ-৿\s,.]+$/, kannada: /^[ಀ-೿\s.,]+$/,
};

/** What a reviewer signs: every word and rule of the chapter. Any change to them makes old signatures void. */
export function chapterHash(sources, chapterId) {
  const campaign = sources['campaign.json'];
  const mission = campaign.missions.find((m) => m.id === chapterId);
  const h = sources['history_missions.json'].missions.find((m) => m.id === mission.history_mission);
  const pages = sources['bahi_pages.json'].pages.filter((p) => p.mission === chapterId);
  const signed = { summary: h.summary, sides: h.sides, characters: h.characters, objectives: h.objectives, dialogue: h.dialogue ?? [], outcome: h.historical_outcome, ending: h.ending, quiz: h.quiz, pages };
  return createHash('sha256').update(JSON.stringify(signed)).digest('hex').slice(0, 16);
}

/** True when enough different people signed this exact script and the other checks are done. */
export function isApproved(review, hash) {
  const people = new Set(review.sign_offs.filter((s) => s.script_hash === hash).map((s) => s.reviewer.trim().toLowerCase()));
  return review.state === 'approved' && people.size >= review.sign_offs_required && review.community_reading !== 'needed' && review.legal_check !== 'needed';
}

/** Chapters marked playable that may not ship yet. `build.mjs --release` fails while this list is not empty. */
export function unapprovedChapters(sources) {
  const reviews = new Map(sources['campaign_reviews.json'].reviews.map((r) => [r.id, r]));
  return sources['campaign.json'].missions
    .filter((m) => m.kind === 'history' && m.playable && !isApproved(reviews.get(m.id), chapterHash(sources, m.id)))
    .map((m) => m.id);
}

export function validateCampaign(sources) {
  const campaign = sources['campaign.json'];
  if (!campaign) return [];
  const errors = [];
  const fail = (where, why) => errors.push(`campaign ${where}: ${why}`);
  const index = (rows, what) => {
    const map = new Map();
    for (const r of rows) {
      if (map.has(r.id)) fail(`${what} ${r.id}`, 'duplicate id');
      map.set(r.id, r);
    }
    return map;
  };
  const missions = index(campaign.missions, 'mission');
  const acts = index(campaign.acts, 'act');
  const choices = index(campaign.choices, 'choice');
  const endings = index(campaign.endings, 'ending');
  const cosmetics = index(campaign.cosmetics, 'cosmetic');
  const ancestors = index(campaign.ancestors, 'ancestor');
  const lullabies = index(campaign.lullabies, 'lullaby');
  index(campaign.own_page, 'own_page');
  const pages = index(sources['bahi_pages.json'].pages, 'bahi page');
  const reviews = index(sources['campaign_reviews.json'].reviews, 'review');
  const dialogue = sources['campaign_dialogue.json'];
  const speakers = index(dialogue.speakers, 'speaker');
  index(dialogue.lines, 'line');
  const history = new Map((sources['history_missions.json']?.missions ?? []).map((m) => [m.id, m]));
  const zones = new Set((sources['zones.json']?.zones ?? []).map((z) => z.id));
  const look = sources['appearance.json']?.options ?? [];
  const lookIds = new Set(look.map((o) => o.id));

  const present = campaign.missions.filter((m) => m.kind === 'present');
  const past = campaign.missions.filter((m) => m.kind === 'history');
  if (present.length !== 29 || past.length !== 13) fail('missions', `docs/06 has 29 present-day and 13 past missions, found ${present.length} and ${past.length}`);

  const rewardOk = (where, row) => {
    for (const c of row.cosmetics) if (!cosmetics.has(c)) fail(where, `cosmetic '${c}' is not in the campaign list`);
    const cap = campaign.rules.max_reputation_per_mission;
    for (const v of [row.reputation.civic, row.reputation.street]) if (!Number.isInteger(v) || v < 0 || v > cap) fail(where, `reputation must be 0 to ${cap}`);
    for (const key of Object.keys(row)) if (/cash|gold|bank|item|weapon|vehicle/i.test(key)) fail(where, `'${key}': the story pays only cosmetics and reputation`);
  };
  for (const c of campaign.cosmetics) if (!COSMETIC_KINDS.includes(c.kind)) fail(`cosmetic ${c.id}`, `kind '${c.kind}' is not cosmetic-only`);

  const flags = new Set();
  const objectiveIds = new Set();
  const scenes = new Set(dialogue.lines.map((l) => `${l.mission}/${l.scene}`));
  const usedScenes = new Set();
  campaign.missions.forEach((m, i) => {
    const where = `mission ${m.id}`;
    if (m.number !== i + 1) fail(where, 'number must follow the file order');
    if (!acts.has(m.act)) fail(where, `unknown act '${m.act}'`);
    if (!m.title || !DEVANAGARI.test(m.title_hi ?? '')) fail(where, 'needs an English and a Hindi title');
    for (const r of m.requires) if (!missions.has(r)) fail(where, `requires unknown mission '${r}'`);
    // Nothing a player can play now may wait for something they cannot.
    if (m.playable) for (const r of m.requires) if (!missions.get(r)?.playable) fail(where, `is playable but waits for '${r}', which is not`);
    rewardOk(where, m);
    for (const f of m.flags) flags.add(f);
    if (!m.objectives.length) fail(where, 'needs objectives');
    let optionalOnly = true;
    for (const o of m.objectives) {
      const at = `${where} objective ${o.id}`;
      if (objectiveIds.has(o.id)) fail(at, 'duplicate id');
      objectiveIds.add(o.id);
      if (!OBJECTIVE_KINDS.includes(o.kind)) fail(at, `unknown kind '${o.kind}'`);
      if (!o.title || !DEVANAGARI.test(o.title_hi ?? '')) fail(at, 'needs an English and a Hindi title');
      if (!(Number.isInteger(o.count) && o.count >= 1)) fail(at, 'count must be 1 or more');
      if (o.kind === 'choose' && choices.get(o.target)?.mission !== m.id) fail(at, `choice '${o.target}' does not belong to this mission`);
      if (o.kind === 'event' && !STORY_EVENTS.includes(o.target)) fail(at, `unknown event '${o.target}'`);
      if (o.kind === 'witness' && m.playable && !(o.duration_s > 0)) fail(at, 'a witness objective needs duration_s');
      if (m.nonviolent && ['defend'].includes(o.kind)) fail(at, 'a non-violent mission cannot have it');
      if (o.scene) {
        if (!scenes.has(`${m.id}/${o.scene}`)) fail(at, `scene '${o.scene}' has no lines`);
        usedScenes.add(`${m.id}/${o.scene}`);
      }
      if (o.flag) flags.add(o.flag);
      if (!o.optional) optionalOnly = false;
    }
    if (optionalOnly) fail(where, 'every objective is optional');
    for (const p of m.bahi_pages) if (pages.get(p)?.mission !== m.id) fail(where, `Bahi page '${p}' does not name this mission`);
    if (m.kind === 'present') {
      if (!zones.has(m.zone)) fail(where, `unknown zone '${m.zone}'`);
      if (m.playable ? m.objectives.some((o) => !(o.min_seconds >= 0) && !['reach', 'event'].includes(o.kind)) : !m.beats.length) fail(where, m.playable ? 'playable objectives need min_seconds' : 'an outline needs its beats');
    } else {
      const h = history.get(m.history_mission);
      if (!h) { fail(where, `unknown history mission '${m.history_mission}'`); return; }
      const a = ancestors.get(m.ancestor);
      if (!a || a.history_mission !== m.history_mission) fail(where, `ancestor '${m.ancestor}' does not live this chapter`);
      if (!m.carry_forward) fail(where, 'needs the object or lesson it leaves behind');
      if (!reviews.has(m.id)) fail(where, 'needs a row in campaign_reviews.json');
      if (m.playable) {
        if (h.status !== 'full') fail(where, `is playable but ${h.id} is only an outline`);
        if (h.max_players > campaign.rules.max_coop_players) fail(where, `co-op is up to ${campaign.rules.max_coop_players} players`);
        checkChapter(where, h);
      }
    }
  });

  function checkChapter(where, h) {
    const last = h.objectives.find((o) => o.final);
    if (!h.present_objectives?.includes(last?.id)) fail(where, 'must end at the real site today');
    for (const o of h.objectives) {
      const unarmed = h.unarmed_objectives?.includes(o.id);
      if (['witness'].includes(o.kind) && !unarmed) fail(`${where} ${o.id}`, 'a witness scene must be unarmed');
      if (unarmed && ['defeat', 'defend', 'capture'].includes(o.kind)) fail(`${where} ${o.id}`, 'is unarmed and cannot be a fight');
      if (!h.dialogue.some((d) => d.objective === o.id) && !['stealth_avoid', 'interact'].includes(o.kind)) fail(`${where} ${o.id}`, 'has no lines');
    }
    for (const d of h.dialogue) for (const text of [d.hi, d.hi_f].filter(Boolean)) if (!DEVANAGARI.test(text)) fail(`${where} ${d.id}`, 'the Hindi line must be in Devanagari');
  }

  // The requirement graph must have no loops.
  const state = new Map();
  const visit = (id) => {
    if (state.get(id) === 2) return;
    if (state.get(id) === 1) { fail(`mission ${id}`, 'requires itself through other missions'); return; }
    state.set(id, 1);
    for (const r of missions.get(id)?.requires ?? []) if (missions.has(r)) visit(r);
    state.set(id, 2);
  };
  for (const id of missions.keys()) visit(id);
  if (campaign.missions.filter((m) => m.unlocks.includes('online_city')).map((m) => m.act).join() !== 'prologue') fail('missions', 'exactly one prologue mission opens the online city');

  for (const c of campaign.choices) {
    const m = missions.get(c.mission);
    if (!m?.objectives.some((o) => o.kind === 'choose' && o.target === c.id)) fail(`choice ${c.id}`, 'no objective asks it');
    if (c.options.length < 2 || new Set(c.options.map((o) => o.id)).size !== c.options.length) fail(`choice ${c.id}`, 'needs two or more different options');
  }
  for (const e of endings.values()) {
    if (!choices.get(e.choice)?.options.some((o) => o.id === e.option)) fail(`ending ${e.id}`, 'names an unknown choice');
    for (const f of e.requires_flags) if (!flags.has(f)) fail(`ending ${e.id}`, `flag '${f}' is never set`);
    rewardOk(`ending ${e.id}`, e);
  }
  // Whatever the player chose, some ending fits with no optional flag at all.
  const sure = new Set(campaign.missions.flatMap((m) => m.flags));
  for (const option of choices.get('copper_plate')?.options ?? []) {
    if (!campaign.endings.some((e) => e.option === option.id && e.requires_flags.every((f) => sure.has(f)))) fail(`choice copper_plate/${option.id}`, 'can end with no ending');
  }

  // The scripts.
  for (const s of dialogue.speakers) if (!s.name || !DEVANAGARI.test(s.name_hi)) fail(`speaker ${s.id}`, 'needs a name in both languages');
  for (const l of dialogue.lines) {
    const at = `line ${l.id}`;
    if (!speakers.has(l.speaker)) fail(at, `unknown speaker '${l.speaker}'`);
    if (!missions.has(l.mission)) fail(at, `unknown mission '${l.mission}'`);
    if (!l.en || !DEVANAGARI.test(l.hi_m ?? '') || !DEVANAGARI.test(l.hi_f ?? '')) fail(at, 'needs English and both Hindi variants');
    const slots = (t) => (t.match(/\{\w+\}/g) ?? []).sort().join();
    if (slots(l.en) !== slots(l.hi_m) || slots(l.en) !== slots(l.hi_f)) fail(at, 'the languages use different {placeholders}');
    for (const s of l.en.match(/\{\w+\}/g) ?? []) if (!['{name}', '{full_name}'].includes(s)) fail(at, `unknown placeholder ${s}`);
  }
  for (const s of scenes) if (!usedScenes.has(s)) fail(`scene ${s}`, 'is never played');

  // The ancestors and their music.
  const morphs = (look.find((o) => o.kind === 'face_preset')?.morphs ?? []).map((m) => m.split('=')[0]).sort().join();
  const wearable = new Set(look.filter((o) => o.kind === 'clothing').map((o) => o.id));
  for (const a of campaign.ancestors) {
    const at = `ancestor ${a.id}`;
    if (a.era_morphs.map((m) => m.split('=')[0]).sort().join() !== morphs) fail(at, 'era_morphs must name every face morph once');
    if (a.era_morphs.some((m) => !(Number(m.split('=')[1]) >= 0 && Number(m.split('=')[1]) <= 1))) fail(at, 'era_morphs weights run from 0 to 1');
    if (!lookIds.has(a.hair) || !lookIds.has(a.hair_colour) || (a.facial_hair && !lookIds.has(a.facial_hair))) fail(at, 'unknown hair option');
    if (!(a.era_skin_tone >= 0 && a.era_skin_tone < 12)) fail(at, 'era_skin_tone must be 0 to 11');
    if (!wearable.has(a.outfit) && !a.outfit.startsWith('period_')) fail(at, `outfit '${a.outfit}' cannot be worn`);
    if (lullabies.get(a.lullaby)?.era_look !== a.era_look) fail(at, 'needs a lullaby variant for its era');
    if (!['hero', 'feminine', 'masculine'].includes(a.gender)) fail(at, 'unknown gender');
    if (a.age < 18 && (a.body !== 'child' || !missions.get(past.find((m) => m.ancestor === a.id)?.id)?.nonviolent)) fail(at, 'a child is only ever played in a non-violent chapter, with the child body');
    if (!past.some((m) => m.ancestor === a.id)) fail(at, 'has no chapter');
  }
  if (!lullabies.get('lullaby_present')) fail('lullabies', 'needs the present-day variant');

  // The Bahi.
  const book = sources['bahi_pages.json'];
  const scripts = index(book.scripts, 'script');
  const materials = index(book.materials, 'page material');
  for (const s of book.scripts) if (s.licence !== 'OFL-1.1') fail(`script ${s.id}`, 'fonts must be under the OFL');
  for (const p of book.pages) {
    const at = `bahi page ${p.id}`;
    if (!scripts.has(p.script) || !materials.has(p.material)) fail(at, 'unknown script or material');
    if (!SCRIPT_RANGE[p.script]?.test(p.original)) fail(at, `the original text is not in ${p.script}`);
    if (!p.en || !DEVANAGARI.test(p.hi) || !DEVANAGARI.test(p.hi_f)) fail(at, 'needs translations in English and Hindi');
    if ((p.script === 'nastaliq') !== (p.direction === 'rtl')) fail(at, 'direction does not match the script');
    const owner = missions.get(p.mission);
    if (!owner?.bahi_pages.includes(p.id)) fail(at, `mission '${p.mission}' does not unlock it`);
    else if (p.playable !== owner.playable) fail(at, 'playable must match its mission');
    const a = ancestors.get(p.ancestor);
    if (!a) fail(at, 'unknown ancestor');
    else if (a.year >= 1025 && !p.plate_hidden_in) fail(at, 'the copper plate is in every chapter from 1025 on: say where');
  }
  for (const s of book.scripts) if (!book.pages.some((p) => p.script === s.id)) fail(`script ${s.id}`, 'no page uses it');

  // Reviews can only be marked approved with real, current signatures.
  for (const r of reviews.values()) {
    const at = `review ${r.id}`;
    if (missions.get(r.id)?.kind !== 'history') { fail(at, 'is not a chapter'); continue; }
    if (!['needs_historian_review', 'approved'].includes(r.state)) fail(at, `unknown state '${r.state}'`);
    if (r.sign_offs_required < campaign.rules.historian_reviews_required) fail(at, 'every history script needs two reviewers');
    for (const s of r.sign_offs) if (!s.reviewer || !s.role || !/^\d{4}-\d\d-\d\d$/.test(s.date ?? '') || !s.script_hash) fail(at, 'a signature needs reviewer, role, date and script_hash');
    if (r.state === 'approved' && !isApproved(r, chapterHash(sources, r.id))) fail(at, 'is marked approved without enough signatures for the current script');
  }
  return errors;
}
