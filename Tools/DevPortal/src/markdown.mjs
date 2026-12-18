// A small Markdown renderer for this repository's own documents: headings, lists, task lists, tables,
// quotes, code and links. Raw HTML in a document is shown as text.
export const escapeHtml = (s) => String(s).replace(/&(?!#?\w+;)/g, '&amp;').replace(/</g, '&lt;').replace(/>/g, '&gt;').replace(/"/g, '&quot;');
export const slug = (s) => s.toLowerCase().replace(/[`*_]/g, '').replace(/[^\p{L}\p{N}]+/gu, '-').replace(/^-|-$/g, '');

/** resolveLink(href) returns the address to use, or null to show the text without a link. */
export function inline(text, resolveLink = (h) => h) {
  const held = [];
  const hold = (html) => `\u0000${held.push(html) - 1}\u0000`;
  let s = text.replace(/(`+)(.+?)\1/g, (_, _ticks, code) => hold(`<code>${escapeHtml(code.trim())}</code>`));
  s = s.replace(/\\([\\`*_{}[\]()#+.!|<>~-])/g, (_, c) => hold(escapeHtml(c)));
  s = escapeHtml(s);
  s = s.replace(/!?\[([^\]]*)\]\(([^)\s]+)(?:\s+&quot;[^)]*&quot;)?\)/g, (_, label, href) => {
    const to = /^(javascript|data):/i.test(href) ? null : resolveLink(href);
    return to === null ? label : `${hold(`<a href="${to}">`)}${label}</a>`;
  });
  s = s.replace(/(^|[\s(])(https?:\/\/[^\s<)]+[^\s<).,;:])/g, (_, before, url) => `${before}${hold(`<a href="${url}">${url}</a>`)}`);
  s = s.replace(/\*\*(.+?)\*\*/g, '<strong>$1</strong>').replace(/(^|[^\w*])\*([^*\s](?:[^*]*[^*\s])?)\*(?!\w)/g, '$1<em>$2</em>');
  s = s.replace(/(^|[^\w])_([^_\s](?:[^_]*[^_\s])?)_(?!\w)/g, '$1<em>$2</em>').replace(/~~(.+?)~~/g, '<del>$1</del>');
  while (/\u0000\d+\u0000/.test(s)) s = s.replace(/\u0000(\d+)\u0000/g, (_, i) => held[i]);
  return s;
}

const ITEM = /^(\s*)([-*+]|\d+[.)])\s+(.*)$/;
const cells = (line) => line.trim().replace(/^\||\|$/g, '').split(/(?<!\\)\|/).map((c) => c.trim().replace(/\\\|/g, '|'));

export function renderMarkdown(source, resolveLink) {
  const lines = source.replace(/\r\n/g, '\n').replace(/<!--[\s\S]*?-->/g, '').split('\n');
  const used = new Map();
  const headings = [];
  const text = (s) => inline(s, resolveLink);

  function blocks(input) {
    const out = [];
    let i = 0;
    while (i < input.length) {
      const line = input[i];
      if (!line.trim()) { i++; continue; }
      const fence = line.match(/^\s*(```+|~~~+)/);
      if (fence) {
        const body = [];
        for (i++; i < input.length && !input[i].trim().startsWith(fence[1]); i++) body.push(input[i]);
        i++;
        out.push(`<pre><code>${escapeHtml(body.join('\n'))}</code></pre>`);
        continue;
      }
      const heading = line.match(/^(#{1,6})\s+(.*?)\s*#*$/);
      if (heading) {
        const base = slug(heading[2]) || 'section';
        const seen = used.get(base) ?? 0;
        used.set(base, seen + 1);
        const id = seen ? `${base}-${seen}` : base;
        const level = heading[1].length;
        const html = text(heading[2]);
        headings.push({ level, id, html });
        out.push(`<h${level} id="${id}">${html}</h${level}>`);
        i++;
        continue;
      }
      if (/^\s*([-*_])(\s*\1){2,}\s*$/.test(line)) { out.push('<hr>'); i++; continue; }
      if (/^\s*>/.test(line)) {
        const body = [];
        while (i < input.length && /^\s*>/.test(input[i])) body.push(input[i++].replace(/^\s*>\s?/, ''));
        out.push(`<blockquote>${blocks(body)}</blockquote>`);
        continue;
      }
      if (line.includes('|') && /^\s*\|?\s*:?-+:?\s*(\|\s*:?-+:?\s*)*\|?\s*$/.test(input[i + 1] ?? '') && input[i + 1].includes('|')) {
        const head = cells(line);
        const rows = [];
        for (i += 2; i < input.length && input[i].trim() && input[i].includes('|'); i++) rows.push(cells(input[i]));
        const row = (r) => `<tr>${head.map((_, c) => `<td>${text(r[c] ?? '')}</td>`).join('')}</tr>`;
        out.push(`<div class="scroll"><table><thead><tr>${head.map((h) => `<th>${text(h)}</th>`).join('')}</tr></thead><tbody>${rows.map(row).join('')}</tbody></table></div>`);
        continue;
      }
      const first = line.match(ITEM);
      if (first) {
        const indent = first[1].length;
        const ordered = /\d/.test(first[2]);
        const items = [];
        while (i < input.length) {
          const m = input[i].match(ITEM);
          if (!m || m[1].length !== indent || /\d/.test(m[2]) !== ordered) break;
          const body = [m[3]];
          for (i++; i < input.length; i++) {
            const next = input[i];
            if (!next.trim()) {
              // A blank line stays in the item only when the text after it is indented.
              if (/^\s+\S/.test(input[i + 1] ?? '') && input[i + 1].search(/\S/) > indent) { body.push(''); continue; }
              break;
            }
            const nested = next.search(/\S/) > indent;
            if (!nested && (ITEM.test(next) || /^(#|```|>|\|)/.test(next.trim()))) break;
            body.push(nested ? next.replace(new RegExp(`^\\s{1,${indent + m[2].length + 1}}`), '') : next);
          }
          while (i < input.length && !input[i].trim() && ITEM.test(input[i + 1] ?? '')) i++;
          const task = body[0].match(/^\[([ xX])\]\s+(.*)$/);
          if (task) body[0] = task[2];
          const html = blocks(body).replace(/^<p>([\s\S]*?)<\/p>/, '$1');
          items.push(task ? `<li class="task">${task[1] === ' ' ? '☐' : '☑'} ${html}</li>` : `<li>${html}</li>`);
        }
        const start = ordered ? parseInt(first[2], 10) : 1;
        out.push(ordered ? `<ol${start !== 1 ? ` start="${start}"` : ''}>${items.join('')}</ol>` : `<ul>${items.join('')}</ul>`);
        continue;
      }
      const para = [line.trim()];
      for (i++; i < input.length && input[i].trim() && !ITEM.test(input[i]) && !/^\s*(#{1,6}\s|```|>|\|)/.test(input[i]); i++) para.push(input[i].trim());
      out.push(`<p>${text(para.join(' '))}</p>`);
    }
    return out.join('\n');
  }
  return { html: blocks(lines), headings };
}
