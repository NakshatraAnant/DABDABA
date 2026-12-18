// Sortable, filterable tables and the live backend status.
for (const table of document.querySelectorAll('table.sortable')) {
  const body = table.tBodies[0];
  const key = (row, i) => row.cells[i].dataset.sort ?? row.cells[i].textContent.trim();
  table.tHead.querySelectorAll('button').forEach((button, i) => {
    button.addEventListener('click', () => {
      const th = button.parentElement;
      const up = th.getAttribute('aria-sort') !== 'ascending';
      table.tHead.querySelectorAll('th').forEach((h) => h.removeAttribute('aria-sort'));
      th.setAttribute('aria-sort', up ? 'ascending' : 'descending');
      const rows = [...body.rows].sort((a, b) => {
        const [x, y] = [key(a, i), key(b, i)];
        // Empty cells stay at the bottom either way.
        if (!x || !y) return !x && !y ? 0 : !x ? 1 : -1;
        const order = !isNaN(x) && !isNaN(y) ? x - y : x.localeCompare(y, 'en', { numeric: true });
        return up ? order : -order;
      });
      body.append(...rows);
    });
  });
}
const filter = document.querySelector('#filter');
filter?.addEventListener('input', () => {
  const words = filter.value.toLowerCase().split(/\s+/).filter(Boolean);
  let shown = 0;
  for (const row of document.querySelectorAll('table.sortable tbody tr')) {
    const text = row.textContent.toLowerCase();
    row.hidden = !words.every((w) => text.includes(w));
    if (!row.hidden) shown++;
  }
  document.querySelector('#filter-count').textContent = words.length ? `${shown} matching rows` : '';
});
const status = document.querySelector('#backend-status');
if (status) {
  fetch('/api/status').then((r) => r.json()).then(({ nakama }) => {
    status.textContent = nakama ? 'Nakama is running on this PC.' : 'Nakama is not running on this PC.';
    status.className = nakama ? 'good' : 'bad';
    document.querySelector('#backend-link').hidden = !nakama;
    document.querySelector('#backend-help').hidden = nakama;
  }).catch(() => { status.textContent = 'The portal server has stopped. Run Scripts/dev_up again.'; });
}
