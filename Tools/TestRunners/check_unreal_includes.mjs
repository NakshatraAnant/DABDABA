// Static check of the Unreal sources, for machines without Unreal: every project include must exist,
// .generated.h must be the last include of its header, and reflected classes need that include.
import fs from 'node:fs';
import path from 'node:path';

const game = path.resolve(import.meta.dirname, '../../Game');
const files = [];
const walk = (dir) => {
  for (const e of fs.readdirSync(dir, { withFileTypes: true })) {
    if (e.name === 'Intermediate' || e.name === 'Binaries') continue;
    const p = path.join(dir, e.name);
    if (e.isDirectory()) walk(p);
    else if (/\.(h|cpp)$/.test(e.name)) files.push(p);
  }
};
walk(path.join(game, 'Source'));
if (fs.existsSync(path.join(game, 'Plugins'))) walk(path.join(game, 'Plugins'));

const ours = new Set(files.map((f) => f.replaceAll('\\', '/')));
const has = (suffix) => [...ours].some((f) => f.endsWith('/' + suffix));
const projectDirs = new Set(fs.readdirSync(path.join(game, 'Source/Dabdaba'), { withFileTypes: true }).filter((e) => e.isDirectory()).map((e) => e.name));
const texts = new Map(files.map((f) => [f, fs.readFileSync(f, 'utf8')]));
const allCpp = files.filter((f) => f.endsWith('.cpp')).map((f) => texts.get(f)).join('\n');
const problems = [];
for (const file of files) {
  const name = path.relative(game, file).replaceAll('\\', '/');
  const text = texts.get(file);
  const includes = [...text.matchAll(/^\s*#include\s+"([^"]+)"/gm)].map((m) => m[1]);
  for (const inc of includes) {
    if (inc.endsWith('.generated.h') || inc.endsWith('.gen.cpp')) continue;
    const base = path.basename(inc);
    const looksOurs = base.startsWith('Dabdaba') || inc.startsWith('Rules/');
    if (looksOurs && !has(inc)) problems.push(`${name}: missing include "${inc}"`);
    else if (!looksOurs && projectDirs.has(inc.split('/')[0]) && has(base) && !has(inc)) problems.push(`${name}: wrong folder for "${inc}"`);
  }
  if (file.endsWith('.h')) {
    const gen = includes.findIndex((i) => i.endsWith('.generated.h'));
    const reflected = /^\s*(UCLASS|USTRUCT|UENUM|UINTERFACE)\b/m.test(text);
    if (reflected && gen < 0) problems.push(`${name}: reflected types without a .generated.h include`);
    if (gen >= 0 && gen !== includes.length - 1) problems.push(`${name}: .generated.h is not the last include`);
    if (gen >= 0 && path.basename(includes[gen]) !== path.basename(file, '.h') + '.generated.h') problems.push(`${name}: includes another header's .generated.h`);
  }
  // Every declared server RPC needs its _Implementation somewhere.
  if (file.endsWith('.h')) {
    for (const m of text.matchAll(/UFUNCTION\(([^)]*\b(?:Server|Client|NetMulticast)\b[^;]*?)\)\s*(?:virtual\s+)?void\s+(\w+)\s*\(/g)) {
      const cls = [...text.slice(0, m.index).matchAll(/^class\s+(?:\w+_API\s+)?(\w+)/gm)].filter((c) => !/^\s*class\s+\w+\s*;/.test(text.slice(c.index, c.index + 80))).pop()?.[1];
      const found = allCpp.includes(`${cls}::${m[2]}_Implementation`);
      if (!found && !text.includes(`${m[2]}_Implementation`)) problems.push(`${name}: ${cls}::${m[2]} has no _Implementation`);
      if (/WithValidation/.test(m[1]) && !allCpp.includes(`${cls}::${m[2]}_Validate`)) problems.push(`${name}: ${cls}::${m[2]} has no _Validate`);
    }
  }
}
console.log(problems.length ? problems.join('\n') : `Unreal sources OK: ${files.length} files.`);
process.exit(problems.length ? 1 : 0);
