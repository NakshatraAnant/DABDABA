// Minimal CSV reader for Unreal CsvProfiler output (header row, numeric columns, trailing metadata rows).

export function parseCsv(text) {
  const lines = text.split(/\r?\n/).filter((l) => l.trim().length > 0);
  if (lines.length < 2) throw new Error('CSV has no data rows');
  const header = splitLine(lines[0]).map((h) => h.trim());
  const rows = [];
  for (const line of lines.slice(1)) {
    const cells = splitLine(line);
    // Unreal appends a "[HasHeaderRowAtEnd]" or metadata line whose first cell is not numeric.
    if (cells.length !== header.length || Number.isNaN(Number(cells[0]))) continue;
    const row = {};
    header.forEach((h, i) => (row[h] = Number(cells[i])));
    rows.push(row);
  }
  return { header, rows };
}

function splitLine(line) {
  const out = [];
  let cur = '';
  let quoted = false;
  for (const ch of line) {
    if (ch === '"') quoted = !quoted;
    else if (ch === ',' && !quoted) {
      out.push(cur);
      cur = '';
    } else cur += ch;
  }
  out.push(cur);
  return out;
}

export function percentile(values, p) {
  if (!values.length) return NaN;
  const sorted = [...values].sort((a, b) => a - b);
  const rank = Math.min(sorted.length - 1, Math.max(0, Math.ceil((p / 100) * sorted.length) - 1));
  return sorted[rank];
}
