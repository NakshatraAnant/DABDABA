import assert from 'node:assert/strict';
import fs from 'node:fs';
import { test } from 'node:test';
import { artPlanErrors, cost, renderArtPlan, rowsOf, totals, usedAssetPaths } from '../art_plan.mjs';
import { ROOT, loadSources } from '../build.mjs';

const read = (f) => JSON.parse(fs.readFileSync(new URL(`../../../${f}`, import.meta.url), 'utf8'));
const plan = read('data/art_plan.json');
const limits = read('Tools/Perf/budgets.json').assets;
const sources = loadSources();
const numberOf = (text) => rowsOf(plan).filter((r) => text.test(r.name)).reduce((s, r) => s + r.n, 0);

test('every asset path the game uses is in the plan', () => {
  const refs = rowsOf(plan).flatMap((r) => r.refs);
  const used = usedAssetPaths(ROOT);
  assert.ok(used.length > 150);
  assert.deepEqual(used.filter((p) => !refs.some((r) => p.startsWith(r))), []);
  assert.deepEqual(refs.filter((r) => !used.some((p) => p.startsWith(r)) && r !== '/Game/World/Look/Surfaces'), [], 'the plan names paths the game does not use');
});

test('the counts match the data', () => {
  const look = sources['look.json'];
  assert.equal(numberOf(/surfaces/i), look.materials.reduce((s, m) => s + m.surfaces.length, 0));
  assert.equal(numberOf(/^(Autorickshaw|Commuter|Cruiser|Hatchback|Police jeep|Ambulance|Sedan)/), sources['vehicles.json'].vehicles.length);
  assert.equal(numberOf(/^Period clothing$|^Store outfits|^Everyday wear/), sources['appearance.json'].options.filter((o) => o.kind === 'clothing' && !/cos_period_(maurya|1942)/.test(o.id)).length);
  assert.equal(numberOf(/^Colour tables/), look.presets.length + look.eras.length);
  assert.equal(numberOf(/lullaby/i), sources['campaign.json'].lullabies.length);
});

test('the sums are right and mistakes are found', () => {
  const t = totals(plan);
  assert.equal(t.first + t.second + t.later, rowsOf(plan).reduce((s, r) => s + cost(r), 0));
  assert.deepEqual(artPlanErrors(plan, limits), []);
  assert.ok(renderArtPlan(plan, limits).includes('Launch total'));
  const broken = structuredClone(plan);
  broken.sections[0].rows[0].src = 'magic';
  broken.budget_rupees = 100;
  assert.equal(artPlanErrors(broken, limits).length, 2);
});
