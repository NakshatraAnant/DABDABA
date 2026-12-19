import { test } from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { generate, loadSources } from '../build.mjs';
import { storyEntries, storyStrings } from '../story_strings.mjs';
import { storyDocs } from '../story_docs.mjs';
import { chapterHash, isApproved, unapprovedChapters, validateCampaign } from '../validate_campaign.mjs';

const sources = loadSources();
const campaign = sources['campaign.json'];
const broken = (edit) => {
  const copy = structuredClone(sources);
  edit(copy['campaign.json'], copy);
  return validateCampaign(copy).join('\n');
};

/** Plays every mission whose requirements are done until nothing new opens. */
function playable(allowed) {
  const done = new Set();
  for (let more = true; more; ) {
    more = false;
    for (const m of campaign.missions) if (!done.has(m.id) && allowed(m) && m.requires.every((r) => done.has(r))) { done.add(m.id); more = true; }
  }
  return done;
}

test('the game and the data agree on keys, the hero share and the story points', () => {
  const root = new URL('../../../Game/', import.meta.url);
  const read = (f) => readFileSync(new URL(f, root), 'utf8');
  const keys = (f) => [...read(f).matchAll(/^"([^"]+)",/gm)].map((m) => m[1]);
  for (const language of ['en', 'hi', 'hi-Latn']) {
    // The game loads both tables into one list (UI/DabdabaText.cpp), so a key may be in only one of them, once.
    const all = ['DabdabaUI', 'DabdabaStory'].flatMap((t) => keys(`Content/Localization/StringTables/${language}/${t}.csv`));
    assert.deepEqual(all.filter((k, i) => all.indexOf(k) !== i), [], language);
  }
  const share = /HeroShare = ([\d.]+)/.exec(read('Source/Dabdaba/Story/DabdabaAncestorLibrary.h'))[1];
  assert.equal(Number(share), campaign.rules.hero_face_share);
  const manual = readFileSync(new URL('../docs/manual/M12_story.md', root), 'utf8');
  for (const m of campaign.missions.filter((x) => x.playable && x.kind === 'present'))
    for (const o of m.objectives) if (o.target.startsWith('story_')) assert.ok(manual.includes(o.target), `the manual steps do not say where to place ${o.target}`);
});

test('the launch content can be played from the first mission to the last', () => {
  const launch = campaign.missions.filter((m) => m.playable);
  assert.deepEqual([...playable((m) => m.playable)].sort(), launch.map((m) => m.id).sort());
  assert.equal(launch.filter((m) => m.act === 'prologue').length, 5);
  assert.equal(launch.filter((m) => m.act === 'act1').length, 6);
  assert.deepEqual(launch.filter((m) => m.kind === 'history').map((m) => m.id), ['ch_kalinga', 'ch_quit_india']);
  assert.equal(playable(() => true).size, 42);
});

test('every Hindi line exists for both voices, and a spoken verb really changes', () => {
  const { lines } = sources['campaign_dialogue.json'];
  const changed = lines.filter((l) => l.hi_m !== l.hi_f);
  assert.ok(changed.length >= 15, `only ${changed.length} lines change`);
  assert.ok(changed.some((l) => l.hi_m.includes('पोता') && l.hi_f.includes('पोती')));
  // A feminine hero never says a masculine first-person verb that has a feminine twin in the script.
  for (const l of lines.filter((x) => x.speaker === 'hero')) assert.ok(!/(आया|सकता|लूँगा|लिखूँगा|गया था|खड़ा हुआ)/.test(l.hi_f), l.id);
});

test('the string tables hold the same keys in every language', () => {
  const tables = storyStrings(sources);
  const keys = (t) => t.trim().split('\n').slice(1).map((l) => /^"([^"]+)"/.exec(l)[1]);
  assert.deepEqual(keys(tables.hi), keys(tables.en));
  assert.deepEqual(keys(tables['hi-Latn']), keys(tables.en));
  assert.equal(new Set(keys(tables.en)).size, storyEntries(sources).length);
  for (const l of sources['campaign_dialogue.json'].lines) assert.ok(tables.hi.includes(`"Line.${l.id}.F"`));
});

test('no history chapter is approved until two people sign the current script', () => {
  assert.deepEqual(unapprovedChapters(sources), ['ch_kalinga', 'ch_quit_india']);
  const hash = chapterHash(sources, 'ch_kalinga');
  const sign = (reviewer, script_hash = hash) => ({ reviewer, role: 'historian', date: '2027-01-10', script_hash });
  const review = { id: 'ch_kalinga', kind: 'chapter', state: 'approved', sign_offs_required: 2, community_reading: 'done', legal_check: 'done', sign_offs: [sign('A'), sign('B')] };
  assert.ok(isApproved(review, hash));
  assert.ok(!isApproved({ ...review, sign_offs: [sign('A'), sign(' a ')] }, hash), 'one person cannot sign twice');
  assert.ok(!isApproved({ ...review, sign_offs: [sign('A'), sign('B', 'old')] }, hash), 'an old signature is void');
  assert.ok(!isApproved({ ...review, legal_check: 'needed' }, hash));
  const edited = structuredClone(sources);
  edited['history_missions.json'].missions.find((m) => m.id === 'flagship_01_kalinga').dialogue[0].en += '!';
  assert.notEqual(chapterHash(edited, 'ch_kalinga'), hash);
  const ts = generate(sources).ts;
  assert.ok(ts.includes('"approved": false') && !ts.includes('"approved": true'));
});

test('validation catches a story that pays money, loops, or arms a witness', () => {
  assert.equal(validateCampaign(sources).length, 0);
  assert.match(broken((c) => { c.missions[0].cash = 500; }), /only cosmetics and reputation/);
  assert.match(broken((c) => { c.missions[0].requires = ['p3_room_of_your_own']; }), /requires itself/);
  assert.match(broken((c) => { c.missions[0].reputation.civic = 50; }), /reputation must be/);
  assert.match(broken((c) => { c.missions.find((m) => m.id === 'a2_1_lawyers_fee').playable = true; c.missions.find((m) => m.id === 'a1_5_first_page').playable = false; }), /waits for/);
  assert.match(broken((c, s) => { s['history_missions.json'].missions.find((m) => m.id === 'flagship_01_kalinga').unarmed_objectives = []; }), /must be unarmed/);
  assert.match(broken((c) => { c.missions.find((m) => m.id === 'ch_quit_india').nonviolent = false; }), /a child is only ever played/);
  assert.match(broken((c, s) => { s['campaign_reviews.json'].reviews[0].state = 'approved'; }), /without enough signatures/);
  assert.match(broken((c, s) => { s['campaign_dialogue.json'].lines[0].hi_f = ''; }), /both Hindi variants/);
  assert.match(broken((c, s) => { s['bahi_pages.json'].pages[2].original = 'abc'; }), /not in tamil/);
});

test('the script documents hold every line of the playable story', () => {
  const docs = storyDocs(sources);
  assert.deepEqual(Object.keys(docs).sort(), ['act_1.md', 'ch_kalinga.md', 'ch_quit_india.md', 'outline.md', 'prologue.md']);
  const all = docs['prologue.md'] + docs['act_1.md'];
  for (const l of sources['campaign_dialogue.json'].lines) assert.ok(all.includes(`| ${l.id} |`), l.id);
  assert.match(docs['ch_kalinga.md'], /Needs historian review/);
});
