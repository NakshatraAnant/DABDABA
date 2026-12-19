import assert from 'node:assert/strict';
import fs from 'node:fs';
import { test } from 'node:test';
import { loadSources } from '../build.mjs';
import { PEOPLE, SPOTTED_MAX, answerError, photoMatchProblems, shotResult, validateScores } from '../photo_match.mjs';
import { checklistErrors, checklistItems } from '../release_checklist.mjs';

const shots = loadSources()['look.json'].bookmarks;
const A = 'a'.repeat(12);
const B = 'b'.repeat(12);
const five = (shot, tier, spotted, capture = A) => Array.from({ length: PEOPLE }, (_, i) => ({ shot, tier, person: i + 1, answer: i < spotted ? 'game' : 'unsure', capture, photo: B, date: '2027-01-01' }));
const everyShot = (spotted) => shots.flatMap((s) => ['high', 'ultra'].flatMap((t) => five(s.id, t, spotted)));

test('a shot passes when at most two of five people pick out the game', () => {
  const state = (answers, now) => shotResult(answers, 'docks_dawn', 'high', now).state;
  assert.equal(state([]), 'untested');
  assert.equal(state(five('docks_dawn', 'high', 0).slice(1)), 'testing');
  assert.equal(state(five('docks_dawn', 'high', SPOTTED_MAX)), 'pass');
  assert.equal(state(five('docks_dawn', 'high', SPOTTED_MAX + 1)), 'fail');
  assert.equal(state(five('docks_dawn', 'ultra', 0)), 'untested');
});

test('a new picture needs a new test, and old answers never mix with new ones', () => {
  const old = five('docks_dawn', 'high', 0);
  assert.equal(shotResult(old, 'docks_dawn', 'high', { capture: B }).state, 'changed');
  assert.equal(shotResult([...old, ...five('docks_dawn', 'high', 5, B)], 'docks_dawn', 'high').state, 'fail');
  assert.equal(shotResult([...old, five('docks_dawn', 'high', 0, B)[0]], 'docks_dawn', 'high').state, 'testing');
});

test('the gate needs all 12 shots on High and on Ultra', () => {
  assert.equal(photoMatchProblems(shots, []).length, 24);
  assert.deepEqual(photoMatchProblems(shots, everyShot(2)), []);
  assert.deepEqual(photoMatchProblems(shots, everyShot(2).filter((a) => a.shot !== 'docks_dawn' || a.tier !== 'ultra')), ['Ultra: Docks at dawn (not tested)']);
});

test('only clean answers are stored, without names', () => {
  const [good] = five('docks_dawn', 'high', 0);
  assert.equal(answerError(good, shots), null);
  for (const bad of [{ shot: 'x' }, { tier: 'standard' }, { person: 6 }, { person: '1' }, { answer: 'yes' }, { capture: undefined }, { name: 'Someone' }]) assert.ok(answerError({ ...good, ...bad }, shots), JSON.stringify(bad));
  assert.equal(validateScores([good, { ...good, answer: 'game' }], shots).length, 1);
});

test('the release checklist cannot claim more than is true', () => {
  const text = fs.readFileSync(new URL('../../../RELEASE_CHECKLIST.md', import.meta.url), 'utf8');
  const tick = (name) => text.replace(`- [ ] **${name}`, `- [x] **${name}`);
  const none = { photoMatch: [], history: [] };
  const open = { photoMatch: photoMatchProblems(shots, []), history: ['ch_kalinga'] };
  assert.ok(checklistItems(text).length >= 10);
  assert.deepEqual(checklistErrors(text, open), []);
  assert.match(checklistErrors(tick('Photo match'), open).join(), /"Photo match" is ticked/);
  assert.deepEqual(checklistErrors(tick('Photo match'), none), []);
  assert.match(checklistErrors(tick('History chapters'), open).join(), /ch_kalinga/);
  assert.match(checklistErrors(tick('Ready to release'), none).join(), /these are open: Unreal build/);
  assert.deepEqual(checklistErrors(text.replaceAll('- [ ]', '- [x]'), none), []);
  assert.match(checklistErrors(text.replace(/^- .*\*\*Photo match.*$/m, ''), none).join(), /is missing/);
});
