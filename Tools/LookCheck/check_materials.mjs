#!/usr/bin/env node
// Flags materials and meshes that cannot look real: albedo, roughness or metallic values outside physical ranges, and
// texel density outside the standard. The limits are in data/tables/look.json.
// In the editor, Tools > Dabdaba > Export look data writes the file this reads (Game/Content/Python/dabdaba_look_export.py).
// Usage: node Tools/LookCheck/check_materials.mjs [export.json]

import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const ROOT = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../..');
export const EXPORT = path.join(ROOT, 'Game/Content/World/Look/Export/look_export.json');
export const loadLook = () => JSON.parse(fs.readFileSync(path.join(ROOT, 'data/tables/look.json'), 'utf8'));

const within = ([low, high], [min, max]) => low >= min && high <= max;

/** Problems of one exported material. Ranges are the 5th and 95th percentile, so a few odd pixels do no harm. */
export function materialProblems(look, m) {
  const master = look.materials.find((r) => r.id === m.master);
  if (!master) return [`uses ${m.master || 'no master material'}: every surface must use one of the masters in look.json`];
  const out = [];
  const albedo = master.metallic ? look.pbr.metal_albedo_srgb : look.pbr.dielectric_albedo_srgb;
  if (!within(m.albedo_srgb, albedo)) out.push(`albedo ${m.albedo_srgb.join('-')} is not physical (${albedo.join('-')})`);
  else if (!within(m.albedo_srgb, master.albedo_srgb)) out.push(`albedo ${m.albedo_srgb.join('-')} is unusual for ${master.id} (${master.albedo_srgb.join('-')})`);
  if (!within(m.roughness, [look.pbr.roughness_min, 1])) out.push(`roughness ${m.roughness.join('-')} is not physical`);
  else if (!within(m.roughness, master.roughness)) out.push(`roughness ${m.roughness.join('-')} is unusual for ${master.id} (${master.roughness.join('-')})`);
  // Rust and dirt on metal are not metal, so only half-metal values are wrong.
  if (m.metallic_mixed_share > look.pbr.metallic_mixed_max) out.push(`${Math.round(m.metallic_mixed_share * 100)}% of the surface is half metal: metallic is 0 or 1`);
  if (!master.metallic && m.metallic_share > look.pbr.metallic_mixed_max) out.push(`is metal, but ${master.id} is not`);
  return out;
}

/** Texel density (pixels a metre) must stay within half of the tier's standard, either way. */
export function meshProblems(look, mesh) {
  const { texel_density_px_per_m: standard, texel_density_tolerance: tolerance } = look.pbr;
  return Object.entries(standard).flatMap(([tier, px]) => {
    const has = mesh.texel_density[tier];
    if (typeof has !== 'number') return [`has no ${tier} version`];
    return has < px * (1 - tolerance) || has > px / (1 - tolerance) ? [`${tier}: ${Math.round(has)} pixels a metre, the standard is ${px}`] : [];
  });
}

export function check(look, data) {
  return [
    ...data.materials.flatMap((m) => materialProblems(look, m).map((why) => `${m.asset}: ${why}`)),
    ...data.meshes.flatMap((m) => meshProblems(look, m).map((why) => `${m.asset}: ${why}`)),
  ];
}

if (process.argv[1] && path.resolve(process.argv[1]) === fileURLToPath(import.meta.url)) {
  const file = process.argv[2] ?? EXPORT;
  if (!fs.existsSync(file)) {
    if (process.argv[2]) { console.error(`${file} does not exist`); process.exit(1); }
    console.log('Look check: no material export yet, so no art was checked.');
  } else {
    const data = JSON.parse(fs.readFileSync(file, 'utf8'));
    const problems = check(loadLook(), data);
    for (const p of problems) console.error(`  - ${p}`);
    console.log(`Look check: ${data.materials.length} materials, ${data.meshes.length} meshes, ${problems.length} problems.`);
    process.exitCode = problems.length ? 1 : 0;
  }
}
