import { test } from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { loadSources } from '../build.mjs';
import { animationCounts, validateAnimations } from '../validate_animations.mjs';

const sources = loadSources();
const artPlan = JSON.parse(readFileSync(new URL('../../../data/art_plan.json', import.meta.url), 'utf8'));
const clip = (copy, id) => copy['animations.json'].clips.find((c) => c.id === id);
const broken = (edit, plan = artPlan) => {
  const copy = structuredClone(sources);
  edit(copy, copy['animations.json']);
  return validateAnimations(copy, plan).join('\n');
};

test('the animation catalogue is valid and matches the art plan', () => assert.deepEqual(validateAnimations(sources, artPlan), []));

test('players can only start social clips, and those never fight', () => {
  assert.match(broken((c) => { clip(c, 'job_vendor_chai_pour').player_can_request = true; }), /players can only start/);
  assert.match(broken((c) => { clip(c, 'cmb_fists_jab').player_can_request = true; }), /players can only start|never fights/);
});

test('history fights are army against army, and never at a non-violent chapter', () => {
  assert.match(broken((c) => { clip(c, 'hist_grieve_kneel').violence = 'army'; }), /witness clips never fight/);
  assert.match(broken((c) => { clip(c, 'hist_spear_thrust').used_by.push('mission:flagship_11_dandi'); }), /not a battle between armies/);
  assert.match(broken((c) => { clip(c, 'soc_hug').violence = 'army'; }), /only history clips/);
  assert.match(broken((c) => { clip(c, 'hist_salt_pick').violence = 'fight'; }), /only combat clips/);
  assert.match(broken((c) => { clip(c, 'hist_salt_pick').name = 'Bowing to a deity'; }), /worship/);
  assert.match(broken((c) => { clip(c, 'hist_march_spear').name = 'Attack on civilian houses'; }), /civilians/);
});

test('everything that moves has its animations', () => {
  assert.match(broken((c, a) => { a.clips = a.clips.filter((x) => !x.used_by.includes('job:mechanic')); }), /job mechanic/);
  assert.match(broken((c, a) => { a.clips = a.clips.filter((x) => x.id !== 'veh_auto_exit_driver' && x.id !== 'veh_auto_exit_passenger'); }), /three_wheeler.*getting-out/);
  assert.match(broken((c, a) => { a.clips = a.clips.filter((x) => !x.used_by.includes('weapon:bat')); }), /weapon bat/);
  assert.match(broken((c, a) => { a.clips = a.clips.filter((x) => !x.used_by.includes('mission:flagship_11_dandi')); }), /flagship_11_dandi/);
  assert.match(broken((c) => { clip(c, 'soc_hug').used_by = ['job:astronaut']; }), /no such job/);
});

test('assets and sources are well formed', () => {
  assert.match(broken((c) => { clip(c, 'soc_hug').asset = '/Game/Anims/Hug'; }), /asset must start/);
  assert.match(broken((c) => { clip(c, 'proc_lean').asset = '/Game/Characters/Animations/Locomotion/A_Lean'; }), /no asset/);
  assert.match(broken((c) => { clip(c, 'cmb_bat_swing').pack = ''; }), /pack/);
  assert.match(broken((c) => { clip(c, 'soc_hug').id = 'emote_namaste'; }), /duplicate|prefix/);
  assert.match(broken((c, a) => { a.settings.jog_from = 5; }), /gait speeds/);
  assert.match(broken((c, a) => { a.settings.bone_head = 'Head Bone'; }), /bone name/);
});

test('the art plan pays for exactly the clips in the catalogue', () => {
  const counts = animationCounts(sources['animations.json'], sources['emotes.json'].emotes);
  assert.equal(counts.mocap_first_and_emotes, artPlan.sections.flatMap((s) => s.rows).find((r) => r.anim_count === 'mocap_first_and_emotes').n);
  assert.match(broken((c, a) => { a.clips.push({ ...clip(c, 'soc_handshake'), id: 'soc_wave_goodbye', name: 'Waving goodbye' }); }), /counts 94, animations.json has 95/);
  assert.match(broken((c, a) => { clip(c, 'crowd_kite').priority = 1; }), /mocap_first_and_emotes/);
});

test('the rules header and the catalogue agree on the gait speeds', () => {
  const header = readFileSync(new URL('../../../Game/Source/DabdabaRules/Public/Rules/AnimRules.h', import.meta.url), 'utf8');
  const s = sources['animations.json'].settings;
  for (const [field, key] of [['WalkFrom', 'walk_from'], ['JogFrom', 'jog_from'], ['RunFrom', 'run_from'], ['SprintFrom', 'sprint_from']]) {
    assert.match(header, new RegExp(`double ${field} = ${s[key]}\\.0;`));
  }
});
