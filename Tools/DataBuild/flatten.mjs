// Turns nested source rows into flat Unreal DataTable rows (docs/dev/CONTRACTS.md, "Generated row format").

const toPascal = (snake) =>
  snake
    .split(/[_\s]+/)
    .filter(Boolean)
    .map((part) => part.charAt(0).toUpperCase() + part.slice(1))
    .join('');

const isPrimitive = (v) => v === null || ['string', 'number', 'boolean'].includes(typeof v);

/** Flattens one row. `key` names the source field used as the Unreal row name. */
export function flattenRow(row, key) {
  const out = { Name: String(row[key]) };
  const walk = (value, prefix) => {
    for (const [field, v] of Object.entries(value)) {
      if (field.startsWith('$')) continue;
      const path = prefix ? `${prefix}_${field}` : field;
      if (v === null || v === undefined) continue;
      if (Array.isArray(v)) {
        if (v.every(isPrimitive)) {
          out[toPascal(path)] = v.filter((x) => x !== null);
        } else {
          out[`${toPascal(path)}Json`] = JSON.stringify(v);
        }
      } else if (typeof v === 'object') {
        walk(v, path);
      } else if (typeof v === 'boolean') {
        out[`b${toPascal(path)}`] = v;
      } else if (!prefix && field === 'name') {
        out.DisplayName = v;
      } else {
        out[toPascal(path)] = v;
      }
    }
  };
  walk(row, '');
  return out;
}

export { toPascal };
