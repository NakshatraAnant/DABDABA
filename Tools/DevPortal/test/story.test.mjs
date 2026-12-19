import assert from 'node:assert/strict';
import { test } from 'node:test';
import { loadSources } from '../../DataBuild/build.mjs';
import { chapterHash } from '../../DataBuild/validate_campaign.mjs';
import { chapterRows, graph, layout, storyBody } from '../src/story.mjs';

const sources = loadSources();
const campaign = sources['campaign.json'];
const body = (s) => storyBody(s, (f) => `/docs/${f}.html`);

test('every mission is drawn once and explained once', () => {
  const html = body(sources);
  for (const m of campaign.missions) {
    assert.equal(html.split(`href="#${m.id}"`).length, 2, m.id);
    assert.equal(html.split(`id="${m.id}"`).length, 2, m.id);
  }
});

test('a mission stands to the right of everything it needs, and no two overlap', () => {
  for (const act of campaign.acts) {
    const places = layout(campaign.missions.filter((m) => m.act === act.id));
    const column = new Map(places.map((p) => [p.mission.id, p.column]));
    for (const p of places) for (const r of p.mission.requires) if (column.has(r)) assert.ok(column.get(r) < p.column, p.mission.id);
    assert.equal(new Set(places.map((p) => `${p.column},${p.row}`)).size, places.length);
  }
  const act5 = campaign.missions.filter((m) => m.act === 'act5');
  assert.match(graph(campaign.acts.find((a) => a.id === 'act5'), act5, new Map(campaign.missions.map((m) => [m.id, m.title]))), /From earlier acts: .*needs/);
});

test('a chapter shows as approved only with two signatures for the current script', () => {
  const copy = structuredClone(sources);
  const review = copy['campaign_reviews.json'].reviews.find((r) => r.id === 'ch_kalinga');
  const row = () => chapterRows(copy).find((r) => r.mission.id === 'ch_kalinga');
  Object.assign(review, { state: 'approved', community_reading: 'done', legal_check: 'done' });
  review.sign_offs = [{ reviewer: 'A', script_hash: chapterHash(copy, 'ch_kalinga') }, { reviewer: 'B', script_hash: 'old' }];
  assert.deepEqual([row().approved, row().signed, row().old], [false, 1, 1]);
  review.sign_offs[1].script_hash = chapterHash(copy, 'ch_kalinga');
  assert.equal(row().approved, true);
  assert.match(body(copy), /1 playable chapter cannot ship yet/);
});
