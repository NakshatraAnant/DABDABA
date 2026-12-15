import { test } from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { evaluate, BUDGETS } from '../check_budgets.mjs';
import { parseCsv, percentile } from '../csv.mjs';
import { cityServersFor, cloudMonthlyUsd, reservedPlan, estimateStage, STAGES } from '../server_cost.mjs';

const fx = (name) => fs.readFileSync(path.join(path.dirname(fileURLToPath(import.meta.url)), 'fixtures', name), 'utf8');

test('budgets match the Technical design hard limits', () => {
  assert.deepEqual([BUDGETS.tiers.standard.draw_calls, BUDGETS.tiers.high.draw_calls, BUDGETS.tiers.ultra.draw_calls], [200, 400, 700]);
  assert.deepEqual([BUDGETS.tiers.standard.triangles, BUDGETS.tiers.high.triangles, BUDGETS.tiers.ultra.triangles], [400000, 900000, 1800000]);
  assert.deepEqual([BUDGETS.tiers.standard.memory_mb, BUDGETS.tiers.high.memory_mb, BUDGETS.tiers.ultra.memory_mb], [1800, 3000, 4500]);
  for (const tier of Object.values(BUDGETS.tiers)) assert.equal(tier.frame_ms, 33.3);
});

test('csv parser skips the metadata row and percentile is nearest-rank', () => {
  const { rows } = parseCsv(fx('standard_ok.csv'));
  assert.equal(rows.length, 5);
  assert.equal(percentile([1, 2, 3, 4, 5, 6, 7, 8, 9, 10], 95), 10);
  assert.equal(percentile([1, 2, 3, 4], 50), 2);
});

test('a capture within the Standard budget passes', () => {
  const result = evaluate(fx('standard_ok.csv'), 'standard');
  assert.equal(result.passed, true, JSON.stringify(result.results));
});

test('a capture over the Standard budget fails on every metric', () => {
  const result = evaluate(fx('standard_over.csv'), 'standard');
  assert.equal(result.passed, false);
  assert.deepEqual(result.results.map((r) => r.status), ['over', 'over', 'over', 'over', 'over']);
  assert.equal(evaluate(fx('standard_over.csv'), 'high').passed, false, 'frame time is over on every tier');
});

test('a regression above 10% blocks even inside the budget', () => {
  const baseline = 'FrameTime,GameThreadTime,RHI/DrawCalls,RHI/PrimitivesDrawn,PhysicalUsedMB\n20,4,100,200000,1000\n';
  const result = evaluate(fx('standard_ok.csv'), 'standard', baseline);
  assert.equal(result.passed, false);
  assert.ok(result.results.some((r) => r.status === 'regressed'));
});

test('server cost matches the design stages', () => {
  assert.equal(cityServersFor(100), 2);
  assert.equal(cityServersFor(0), 0);
  // Development: 1 server, 4 vCPU, 4 h/day for 30 days at $0.00115/vCPU-minute = $33.12 (design: about $35).
  assert.ok(Math.abs(cloudMonthlyUsd(1, 4) - 33.12) < 0.01);
  const closed = estimateStage(STAGES[1]);
  assert.equal(closed.hosts, 1);
  assert.equal(closed.serversPerHost, 3);
  assert.ok(closed.monthlyUsd >= 280 && closed.monthlyUsd < 300);
  const growth = reservedPlan(1000);
  assert.ok(growth.hosts >= 3 && growth.monthlyUsd > 800 && growth.monthlyUsd < 1500, JSON.stringify(growth));
});
