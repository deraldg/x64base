// @dottalk.file v1
// subsystem: gui
// layer: source
// owns: what a row of the table of themes means on a web page
// project: project.x64base.gui
// lane: AIF-201, AIF-215
// owner: member.derald
// status: experimental
//
// The columns are explained in dottalkpp/data/apps/README.md, "Themes". No Next.js and no
// React here. A color that is missing or wrong is said, and the page's own is used for it:
// app/page.css names a color of its own for every part.

/** Column names without _Light and _Dark, and the name page.css has for each. */
const PARTS = {
  Paper: 'paper', Header: 'head', Stripe: 'bar', Tab: 'band', Selected: 'pick', Selected_Text: 'on-pick', Background: 'desk',
  Text: 'ink', Soft_Text: 'faint', Border: 'line', Grid_Line: 'rule', Button: 'mark', Button_Text: 'on-mark',
};
const PLAIN = { id: '', title: '', stripe: 3, colors: {}, problems: [] };

/** What the page looks like with no table of themes, or none that can be used: `why`, when it is worth saying. */
export const plainTheme = (why = '') => ({ ...PLAIN, problems: why ? [why] : [] });

/**
 * The theme named `asked`, from `SELECT * FROM <table of themes>`:
 * { id, title, stripe, colors, problems }. colors is { '--paper-light': '#ffffff', ... };
 * stripe is how many rows wide a stripe is, 0 for none.
 */
export function readTheme({ columns, rows }, asked) {
  const at = new Map(columns.map((c, i) => [c.name.toLowerCase(), i]));
  const text = (row, name) => String(row[at.get(name.toLowerCase())] ?? '').trim();
  if (!at.has('theme_id')) return plainTheme('The table of themes has no column Theme_ID.');
  const row = rows.find((r) => text(r, 'Theme_ID').toLowerCase() === asked.toLowerCase());
  if (!row) return plainTheme(`There is no theme ${asked}. The themes are: ${rows.map((r) => text(r, 'Theme_ID')).join(', ')}.`);

  const id = text(row, 'Theme_ID'), colors = {}, problems = [];
  for (const [part, name] of Object.entries(PARTS)) for (const end of ['Light', 'Dark']) {
    const value = text(row, `${part}_${end}`);
    // Only this form reaches the page's style, so a row can't put anything else there.
    if (/^#[0-9a-f]{6}$/i.test(value)) colors[`--${name}-${end.toLowerCase()}`] = value;
    else problems.push(`Theme ${id}: ${part}_${end} must be a color such as #1d5c3a, not "${value}".`);
  }
  let stripe = Number(text(row, 'Stripe_Rows') || NaN);
  if (![0, 1, 2, 3].includes(stripe)) {
    problems.push(`Theme ${id}: Stripe_Rows must be 0, 1, 2 or 3, not "${text(row, 'Stripe_Rows')}".`);
    stripe = PLAIN.stripe;
  }
  return { id, title: text(row, 'Title') || id, stripe, colors, problems };
}
