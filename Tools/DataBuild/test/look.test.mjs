import { test } from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { loadSources } from '../build.mjs';
import { PRESETS, validateLook } from '../validate_look.mjs';

const sources = loadSources();
const look = sources['look.json'];
const read = (f) => readFileSync(new URL(`../../../${f}`, import.meta.url), 'utf8');
const broken = (edit) => {
  const copy = structuredClone(sources);
  edit(copy['look.json']);
  return validateLook(copy).join('\n');
};

test('the look table is valid', () => assert.deepEqual(validateLook(sources), []));

test('values that would look fake are refused', () => {
  assert.match(broken((l) => { l.camera.chromatic_aberration = 0.3; }), /chromatic/);
  assert.match(broken((l) => { l.presets[0].saturation = 1.4; }), /saturation/);
  assert.match(broken((l) => { l.materials[0].albedo_srgb = [2, 255]; }), /albedo/);
  assert.match(broken((l) => { l.skin.forEach((s, i) => { s.crowd_weight = i < 4 ? 50 : 1; }); }), /medium to deep brown/);
  assert.match(broken((l) => { l.eras[0].latitude = 0; }), /real place/);
  assert.match(broken((l) => { l.bookmarks.pop(); }), /12 photo-match shots/);
});

test('the presets are in the order the C++ rules use', () => {
  const body = /enum class ELookPreset[^{]*\{([^}]*)\}/.exec(read('Game/Source/DabdabaRules/Public/Rules/LookRules.h'))[1];
  const names = body.split(',').map((s) => s.trim()).filter((s) => s && s !== 'Count').map((s) => s.replace(/([a-z])([A-Z])/g, '$1_$2').toLowerCase());
  assert.deepEqual(names, PRESETS);
});

test('every switch the engine owns has the same value in the device profiles', () => {
  const ini = read('Game/Config/DefaultDeviceProfiles.ini');
  for (const platform of ['Android', 'Windows']) {
    for (const tier of ['Standard', 'High', 'Ultra']) {
      const section = ini.split(`[${platform}_${tier} DeviceProfile]`)[1].split(/^\[/m)[0];
      for (const f of look.features.filter((x) => x.cvar)) {
        const set = [...section.matchAll(new RegExp(`^\\+CVars=${f.cvar.replaceAll('.', '\\.')}=(\\S+)`, 'gm'))].map((m) => Number(m[1]));
        assert.deepEqual(set, [f[tier.toLowerCase()]], `${platform}_${tier} ${f.cvar}`);
      }
      assert.match(section, new RegExp(`TEXTUREGROUP_World,MinLODSize=1,MaxLODSize=${look.pbr.texture_cap_px[tier.toLowerCase()]},`));
    }
  }
});
