// Zone table validation (WS-B). Hooked into validate.mjs: errors.push(...validateZones(sources));
// Rules: docs/03_World_and_story.md ("Launch city and its districts") and DECISIONS.md D-028.

import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

export const LAUNCH_ZONES = ['terminus_square', 'bazaar_lanes', 'chawl_blocks', 'sea_face', 'harbour_docks', 'business_strip'];
const DESIGN_TURF = { terminus_square: 0, bazaar_lanes: 3, chawl_blocks: 3, sea_face: 1, harbour_docks: 3, business_strip: 2 };
const LAUNCH_TURF_TOTAL = 6;
const here = path.dirname(fileURLToPath(import.meta.url));
const REGION_FILE = path.resolve(here, '..', 'MapPipeline', 'config', 'regions', 'mumbai_slice.json');

export function validateZones(sources, regionConfig = loadRegion()) {
  const file = sources['zones.json'];
  if (!file) return [];
  const errors = [];
  const fail = (where, message) => errors.push(`${where}: ${message}`);
  const zones = Array.isArray(file.zones) ? file.zones : [];
  const turf = Array.isArray(file.turf_blocks) ? file.turf_blocks : [];

  // The fine table decides what counts as speeding, so lanes must carry the same limit.
  const limits = sources['fines.json']?.speed_limits_kmh;

  const ids = new Set();
  for (const z of zones) {
    const where = `zones.json ${z.id}`;
    if (ids.has(z.id)) fail(where, 'duplicate zone id');
    ids.add(z.id);
    if (!LAUNCH_ZONES.includes(z.id)) fail(where, 'not one of the six launch zones');
    if (typeof z.name !== 'string' || !z.name) fail(where, 'needs a display name');
    if (typeof z.safe !== 'boolean') fail(where, 'safe must be true or false');
    if (!(Number.isInteger(z.speed_limit_kmh) && z.speed_limit_kmh >= 10 && z.speed_limit_kmh <= 80)) fail(where, 'speed_limit_kmh must be an integer 10-80');
    const legal = limits ? limits[z.id] ?? limits.default_city : undefined;
    if (legal !== undefined && z.speed_limit_kmh !== legal) fail(where, `speed_limit_kmh is ${z.speed_limit_kmh} but fines.json enforces ${legal}`);
    if (typeof z.ambient_profile !== 'string' || !z.ambient_profile) fail(where, 'needs an ambient_profile');
    if (DESIGN_TURF[z.id] !== undefined && z.turf_blocks_full !== DESIGN_TURF[z.id]) fail(where, `design gives ${DESIGN_TURF[z.id]} turf blocks for the full zone`);
    if (!(Number.isInteger(z.turf_blocks_launch) && z.turf_blocks_launch >= 0 && z.turf_blocks_launch <= z.turf_blocks_full)) fail(where, 'turf_blocks_launch must be 0..turf_blocks_full');
    if (z.safe && z.turf_blocks_launch > 0) fail(where, 'a safe zone cannot hold turf');
    const listed = turf.filter((t) => t.zone === z.id).map((t) => t.id);
    if (listed.length !== z.turf_blocks_launch) fail(where, `turf_blocks_launch is ${z.turf_blocks_launch} but ${listed.length} turf blocks name this zone`);
    if (JSON.stringify([...(z.turf_block_ids ?? [])].sort()) !== JSON.stringify([...listed].sort())) fail(where, 'turf_block_ids must list exactly the turf blocks in this zone');
  }
  for (const id of LAUNCH_ZONES) if (!ids.has(id)) fail('zones.json', `zone '${id}' missing`);
  if (!zones.find((z) => z.id === 'terminus_square')?.safe) fail('zones.json terminus_square', 'Terminus Square is the spawn safe zone');

  const turfIds = new Set();
  for (const t of turf) {
    if (turfIds.has(t.id)) fail(`zones.json turf ${t.id}`, 'duplicate turf id');
    turfIds.add(t.id);
    if (!ids.has(t.zone)) fail(`zones.json turf ${t.id}`, `unknown zone '${t.zone}'`);
  }
  if (turf.length !== LAUNCH_TURF_TOTAL) fail('zones.json', `the launch slice has ${LAUNCH_TURF_TOTAL} turf blocks (D-028), found ${turf.length}`);

  if (regionConfig) {
    const regionZones = new Set((regionConfig.zones ?? []).map((z) => z.id));
    for (const id of ids) if (!regionZones.has(id)) fail(`zones.json ${id}`, 'no polygon in Tools/MapPipeline/config/regions/mumbai_slice.json');
    const regionTurf = new Map((regionConfig.turf_blocks ?? []).map((t) => [t.id, t.zone]));
    for (const t of turf) {
      if (!regionTurf.has(t.id)) fail(`zones.json turf ${t.id}`, 'no polygon in the map pipeline region config');
      else if (regionTurf.get(t.id) !== t.zone) fail(`zones.json turf ${t.id}`, `map pipeline puts it in '${regionTurf.get(t.id)}'`);
    }
    if (regionTurf.size !== turf.length) fail('zones.json', 'turf blocks differ from the map pipeline region config');
  }
  return errors;
}

function loadRegion() {
  try {
    return JSON.parse(fs.readFileSync(REGION_FILE, 'utf8'));
  } catch {
    return null;
  }
}
