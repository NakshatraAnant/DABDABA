// Builds the DabdabaStory string table: every subtitle, speaker, story title and Bahi page, in English and Hindi.
// Lines with two Hindi forms use the keys <key>.M and <key>.F, for a hero with a masculine or a feminine voice.
// Hinglish players read the English subtitles while the voices speak Hindi, so that table repeats the English text.

const csv = (text) => `"${String(text).replaceAll('"', '""')}"`;

/** [key, English, Hindi masculine, Hindi feminine or undefined] */
export function storyEntries(sources) {
  const campaign = sources['campaign.json'];
  if (!campaign) return [];
  const out = [];
  const both = (key, en, hi) => out.push([key, en, hi]);
  const voiced = (key, en, m, f) => {
    out.push([`${key}.M`, en, m]);
    out.push([`${key}.F`, en, f ?? m]);
  };
  both('Story.Vow', campaign.rules.vow_en, campaign.rules.vow_hi);
  for (const a of campaign.acts) both(`Act.${a.id}`, a.title, a.title_hi);
  for (const m of campaign.missions) {
    both(`Mission.${m.id}`, m.title, m.title_hi);
    for (const o of m.objectives) both(`Objective.${o.id}`, o.title, o.title_hi);
  }
  for (const c of campaign.choices) {
    both(`Choice.${c.id}`, c.prompt, c.prompt_hi);
    for (const o of c.options) both(`Choice.${c.id}.${o.id}`, o.title, o.title_hi);
  }
  for (const e of campaign.endings) both(`Ending.${e.id}`, e.title, e.title_hi);
  for (const a of campaign.ancestors) both(`Ancestor.${a.id}`, a.name, a.name_hi);
  for (const p of campaign.own_page) voiced(`OwnPage.${p.id}`, p.en, p.hi_m, p.hi_f);
  const dialogue = sources['campaign_dialogue.json'];
  for (const s of dialogue.speakers) both(`Speaker.${s.id}`, s.name, s.name_hi);
  for (const l of dialogue.lines) voiced(`Line.${l.id}`, l.en, l.hi_m, l.hi_f);
  for (const m of campaign.missions.filter((x) => x.kind === 'history' && x.playable)) {
    const h = sources['history_missions.json'].missions.find((x) => x.id === m.history_mission);
    for (const d of h.dialogue) voiced(`History.${h.id}.${d.id}`, d.en, d.hi, d.hi_f);
  }
  for (const p of sources['bahi_pages.json'].pages) voiced(`Bahi.${p.id}`, p.en, p.hi, p.hi_f);
  return out;
}

export function storyStrings(sources) {
  const entries = storyEntries(sources);
  if (!entries.length) return {};
  const table = (column) => 'Key,SourceString\n' + entries.map((e) => `${csv(e[0])},${csv(e[column])}`).join('\n') + '\n';
  return { en: table(1), hi: table(2), 'hi-Latn': table(1) };
}
