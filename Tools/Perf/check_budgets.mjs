#!/usr/bin/env node
// Checks an Unreal CSV profiler capture against the tier budgets (docs/02_Technical_design.md "Hard limits per tier").
// Usage: node check_budgets.mjs --tier standard --csv capture.csv [--baseline previous.csv]
// Exit code 1 when a budget is exceeded or a metric regressed by more than regression_block_percent (the weekly rule:
// "a drop of more than 10% on any tier blocks the next feature until it's fixed").

import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { parseCsv, percentile } from './csv.mjs';

const here = path.dirname(fileURLToPath(import.meta.url));
export const BUDGETS = JSON.parse(fs.readFileSync(path.join(here, 'budgets.json'), 'utf8'));

// Column names written by the CsvProfiler in UE5 (FrameTime, GameThreadTime, RHI draw calls, primitives, memory).
const COLUMNS = {
  frame_ms: ['FrameTime'],
  game_and_net_ms: ['GameThreadTime'],
  draw_calls: ['RHI/DrawCalls', 'DrawCalls'],
  triangles: ['RHI/PrimitivesDrawn', 'PrimitivesDrawn'],
  memory_mb: ['PhysicalUsedMB', 'TotalPhysicalUsedMB', 'Memory/PhysicalUsedMB'],
};

function column(rows, header, metric) {
  for (const name of COLUMNS[metric]) {
    if (!header.includes(name)) continue;
    return rows.map((r) => r[name]);
  }
  return null;
}

export function evaluate(csvText, tierName, baselineText = null, budgets = BUDGETS) {
  const tier = budgets.tiers[tierName];
  if (!tier) throw new Error(`unknown tier '${tierName}' (standard, high, ultra)`);
  const { header, rows } = parseCsv(csvText);
  const results = [];
  const base = baselineText ? parseCsv(baselineText) : null;
  for (const metric of ['frame_ms', 'game_and_net_ms', 'draw_calls', 'triangles', 'memory_mb']) {
    const values = column(rows, header, metric);
    if (!values) {
      results.push({ metric, status: 'missing', detail: `none of ${COLUMNS[metric].join(', ')} in capture` });
      continue;
    }
    const measured = metric === 'memory_mb' ? Math.max(...values) : percentile(values, budgets.percentile);
    const limit = tier[metric];
    let status = measured <= limit ? 'ok' : 'over';
    let detail = `${metric}: ${round(measured)} (limit ${limit})`;
    if (base) {
      const baseValues = column(base.rows, base.header, metric);
      if (baseValues) {
        const previous = metric === 'memory_mb' ? Math.max(...baseValues) : percentile(baseValues, budgets.percentile);
        const change = previous > 0 ? ((measured - previous) / previous) * 100 : 0;
        detail += `, ${change >= 0 ? '+' : ''}${round(change)}% vs baseline`;
        if (change > budgets.regression_block_percent) status = status === 'over' ? 'over' : 'regressed';
      }
    }
    results.push({ metric, status, measured, limit, detail });
  }
  const passed = results.every((r) => r.status === 'ok' || r.status === 'missing') && results.some((r) => r.status === 'ok');
  return { passed, results };
}

const round = (v) => Math.round(v * 10) / 10;

function main() {
  const args = process.argv.slice(2);
  const get = (flag) => {
    const i = args.indexOf(flag);
    return i >= 0 ? args[i + 1] : undefined;
  };
  const tier = get('--tier');
  const csv = get('--csv');
  if (!tier || !csv) {
    console.error('Usage: node check_budgets.mjs --tier standard|high|ultra --csv capture.csv [--baseline previous.csv]');
    process.exit(2);
  }
  const baseline = get('--baseline');
  const { passed, results } = evaluate(fs.readFileSync(csv, 'utf8'), tier, baseline ? fs.readFileSync(baseline, 'utf8') : null);
  for (const r of results) console.log(`${r.status.padEnd(9)} ${r.detail}`);
  console.log(passed ? `PASS (${tier})` : `FAIL (${tier})`);
  process.exit(passed ? 0 : 1);
}

if (process.argv[1] && path.resolve(process.argv[1]) === fileURLToPath(import.meta.url)) main();
