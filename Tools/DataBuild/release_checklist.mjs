// RELEASE_CHECKLIST.md may not say more than is true: an item with a machine check cannot be ticked before the check
// passes, and the last item cannot be ticked before all others.
export const GATES = { 'Photo match': 'photoMatch', 'History chapters': 'history' };
export const FINAL = 'Ready to release';

export const checklistItems = (text) => [...text.matchAll(/^- \[([ xX])\] \*\*(.+?):?\*\*/gm)].map((m) => ({ done: m[1] !== ' ', name: m[2] }));

/** problems: { photoMatch: [...], history: [...] }, each a list of what is still missing. */
export function checklistErrors(text, problems) {
  const items = checklistItems(text);
  const errors = [];
  for (const [name, gate] of Object.entries(GATES)) {
    const item = items.find((i) => i.name === name);
    if (!item) errors.push(`RELEASE_CHECKLIST.md: the item "${name}" is missing`);
    else if (item.done && problems[gate].length) errors.push(`RELEASE_CHECKLIST.md: "${name}" is ticked, but:\n      ${problems[gate].join('\n      ')}`);
  }
  const last = items.at(-1);
  const open = items.slice(0, -1).filter((i) => !i.done).map((i) => i.name);
  if (last?.name !== FINAL) errors.push(`RELEASE_CHECKLIST.md: the last item must be "${FINAL}"`);
  else if (last.done && open.length) errors.push(`RELEASE_CHECKLIST.md: "${FINAL}" is ticked, but these are open: ${open.join(', ')}`);
  return errors;
}
