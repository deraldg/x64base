/**
 * SANDBOX. The website matrix page was over 100 screens tall. Its long tables and its dated
 * records are folded: the heading and a one-line summary stay, a click opens the rest.
 * No word, heading or anchor is changed, and the browser's own find-in-page opens a fold.
 */
const LONG_TABLE = 20; // rows
// The button says Show while closed and Hide while open (app/globals.css).
const SHOW = '<span class="when-closed">Show</span><span class="when-open">Hide</span>';

export function foldLong(html: string): string {
  // 1. A dated record (a section whose heading starts with a date): fold its body.
  const parts = html.split(/(?=<h2\b)/);
  const folded = parts.map((part) => {
    const m = part.match(/^<h2\b[^>]*>([\s\S]*?)<\/h2>/);
    if (!m) return part;
    const title = m[1].replace(/<[^>]+>/g, "").trim();
    if (!/^\d{4}-\d{2}-\d{2}\b/.test(title)) return part;
    const body = part.slice(m[0].length);
    if (!body.trim()) return part;
    return `${m[0]}<details class="fold"><summary>${SHOW} this dated record</summary>${body}</details>`;
  }).join("");
  // 2. A long table anywhere else: fold it, saying how long it is.
  return folded.replace(/<table>[\s\S]*?<\/table>/g, (table, offset: number, all: string) => {
    const rows = (table.match(/<tr\b/g) ?? []).length - 1;
    if (rows <= LONG_TABLE) return table;
    // Already inside a dated record's fold: leave it.
    const before = all.slice(0, offset);
    if (before.lastIndexOf('<details class="fold">') > before.lastIndexOf("</details>")) return table;
    return `<details class="fold"><summary>${SHOW} this table (${rows} rows)</summary>${table}</details>`;
  });
}
