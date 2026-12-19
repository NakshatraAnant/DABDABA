import assert from 'node:assert/strict';
import { test } from 'node:test';
import { check, loadLook, materialProblems, meshProblems } from '../check_materials.mjs';

const look = loadLook();
const plaster = { asset: '/Game/A', master: 'plaster', albedo_srgb: [90, 200], roughness: [0.7, 0.9], metallic_share: 0, metallic_mixed_share: 0 };
const wall = { asset: '/Game/SM_Wall', texel_density: { standard: 256, high: 512, ultra: 1024 } };

test('a real plaster wall passes', () => assert.deepEqual(check(look, { materials: [plaster], meshes: [wall] }), []));

test('impossible and unlikely values are told apart', () => {
  assert.match(materialProblems(look, { ...plaster, albedo_srgb: [4, 200] })[0], /not physical/);
  assert.match(materialProblems(look, { ...plaster, albedo_srgb: [35, 200] })[0], /unusual for plaster/);
  assert.match(materialProblems(look, { ...plaster, roughness: [0, 0.9] })[0], /not physical/);
  assert.match(materialProblems(look, { ...plaster, roughness: [0.2, 0.9] })[0], /unusual/);
});

test('metal is all or nothing', () => {
  assert.match(materialProblems(look, { ...plaster, metallic_mixed_share: 0.3 })[0], /half metal/);
  assert.match(materialProblems(look, { ...plaster, metallic_share: 0.9 })[0], /is metal/);
  assert.deepEqual(materialProblems(look, { ...plaster, master: 'metal', albedo_srgb: [160, 240], roughness: [0.3, 0.6], metallic_share: 0.8 }), []);
});

test('stray materials and wrong texel density are flagged', () => {
  assert.match(materialProblems(look, { ...plaster, master: '' })[0], /no master material/);
  assert.match(meshProblems(look, { texel_density: { standard: 256, high: 100, ultra: 4000 } }).join(), /high: 100.*ultra: 4000/);
  assert.match(meshProblems(look, { texel_density: { standard: 256, high: 512 } })[0], /no ultra/);
});
