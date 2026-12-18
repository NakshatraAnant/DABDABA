import { test } from 'node:test';
import assert from 'node:assert/strict';
import { flattenRow } from '../flatten.mjs';
import { validate } from '../validate.mjs';
import { loadSources, generate } from '../build.mjs';

test('flattenRow follows the contract', () => {
  const row = flattenRow({ id: 'auto_driver', name: 'Auto', pay_band: [800, 1500], requires: { licence: 'auto', application: false, faction: null },
    task: { meter: { base_fare: 26 } }, tags: [{ a: 1 }] }, 'id');
  assert.equal(row.Name, 'auto_driver');
  assert.equal(row.Id, 'auto_driver');
  assert.equal(row.DisplayName, 'Auto');
  assert.deepEqual(row.PayBand, [800, 1500]);
  assert.equal(row.RequiresLicence, 'auto');
  assert.equal(row.bRequiresApplication, false);
  assert.equal('RequiresFaction' in row, false);
  assert.equal(row.TaskMeterBaseFare, 26);
  assert.equal(row.TagsJson, '[{"a":1}]');
});

test('repository data passes validation', () => {
  const errors = validate(loadSources());
  assert.deepEqual(errors, []);
});

test('generation covers every present table', () => {
  const { ue, ts } = generate(loadSources());
  for (const t of ['Prices', 'Fines', 'Vehicles', 'Jobs', 'Firearms', 'FirLevels', 'Flats', 'GoldPacks', 'HistoryPlaces']) {
    assert.ok(ue[`${t}.json`], `missing ${t}`);
  }
  const fines = JSON.parse(ue['Fines.json']);
  assert.equal(fines.find((f) => f.Name === 'no_helmet').Fine, 1000);
  assert.ok(ts.includes('export const DATA'));
});

test('economy rules become one row, and the data version follows the numbers', () => {
  const sources = loadSources();
  const before = generate(sources);
  const rows = JSON.parse(before.ue['EconomyRules.json']);
  assert.equal(rows.length, 1);
  assert.equal(rows[0].Name, 'default');
  assert.equal(rows[0].NewPlayerProtectionPlaytimeMinutes, 180);
  const version = (g) => /DATA_VERSION = "(\w+)"/.exec(g.ts)[1];
  const changed = structuredClone(sources);
  changed['prices.json'].items[0].price += 1;
  assert.notEqual(version(generate(changed)), version(before));
});

test('an outfit nobody can wear cannot be sold', () => {
  const sources = structuredClone(loadSources());
  sources['appearance.json'].options = sources['appearance.json'].options.filter((o) => o.id !== 'outfit_diya_gold_kurta');
  assert.ok(validate(sources).some((e) => e.includes('outfit_diya_gold_kurta')));
});

test('validation catches broken design rules', () => {
  const sources = loadSources();
  const broken = structuredClone(sources);
  broken['fines.json'].offences.find((f) => f.id === 'no_helmet').fine = 300;
  broken['weapons.json'].firearms[0].damage = 20;
  broken['store.json'].vip[0].xp_bonus_percent = 25;
  broken['properties.json'].flats.pop();
  const errors = validate(broken);
  assert.ok(errors.some((e) => e.includes('no_helmet')));
  assert.ok(errors.some((e) => e.includes('2-3 torso hits')));
  assert.ok(errors.some((e) => e.includes('VIP bonus')));
  assert.ok(errors.some((e) => e.includes('12 buyable flats')));
});
