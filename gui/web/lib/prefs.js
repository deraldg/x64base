// @dottalk.file v1
// subsystem: gui
// layer: source
// owns: what a row of the table of preferences means on a web page
// project: project.x64base.gui
// lane: AIF-120, AIF-201
// owner: member.derald
// status: experimental
//
// The rules of gui/uidef/uidef_prefs.cpp: one table, two windows. The columns are explained
// in dottalkpp/data/apps/README.md, "Preferences". No Next.js and no React here.

import { FORMATS } from './region.js';

/** What the page can set, and the values each one can have; the page has the choices of TEXT_SIZE, THEME, LANGUAGE, REGION and TIME_ZONE itself. */
const KNOWN = { TEXT_SIZE: [], THEME: [], LIGHT: ['light', 'dark'], GRID_LINES: ['on'], ROW_SELECTOR: ['left', 'right', 'both', 'none'], REGION: [], TIME_ZONE: [], LANGUAGE: [],
  DATE_FORMAT: Object.keys(FORMATS) };
const COLUMNS = ['pref_id', 'ordinal', 'caption', 'unset', 'choices', 'piece', 'message'];

/**
 * The lines of the Preferences window, from `SELECT * FROM <table of preferences>`:
 * { rows: [{ id, caption, unset, message, choices: [{ value, text }] }], problems }. unset is
 * the words for "nothing picked", whose value is ''. `pieces` are the optional pieces the
 * app has; a row that belongs to another one is left out, which is no problem.
 */
export function readPrefs({ columns, rows }, pieces = []) {
  const at = Object.fromEntries(columns.map((c, i) => [c.name.toLowerCase(), i]));
  const missing = COLUMNS.filter((n) => !(n in at));
  if (missing.length) return { rows: [], problems: [`The table of preferences has no column ${missing.join(', ')}.`] };
  const text = (row, name) => String(row[at[name]] ?? '').trim();
  const has = new Set(pieces.map((p) => p.toLowerCase()));
  const problems = [], out = [];
  for (const row of [...rows].sort((a, b) => Number(a[at.ordinal] ?? 0) - Number(b[at.ordinal] ?? 0))) {
    const piece = text(row, 'piece').toLowerCase();
    if (piece && !has.has(piece)) continue;
    const id = text(row, 'pref_id').toUpperCase(), caption = text(row, 'caption'), unset = text(row, 'unset');
    const say = (what) => problems.push(`Preference ${id}: ${what}`);
    if (!Object.hasOwn(KNOWN, id)) { say('this app has no such setting, so it is left out.'); continue; }
    if (!caption || !unset) { say('it needs a Caption and an Unset, so it is left out.'); continue; }
    if (out.some((p) => p.id === id)) { say('another row has the same Pref_ID, so it is left out.'); continue; }
    const values = KNOWN[id];
    let choices = [];
    if (values.length) {
      const parts = text(row, 'choices').split(';').map((p) => p.trim()).filter(Boolean);
      choices = parts.map((p) => { const [value, ...words] = p.split('='); return { value: value.trim(), text: words.join('=').trim() }; });
      const wrong = choices.findIndex((c) => !c.text || !values.includes(c.value));
      if (wrong >= 0 || !choices.length) {
        say(`Choices must be value=words, with a semicolon between two, and the values are ${[...values].sort().join(', ')}; not "${parts[wrong] ?? ''}". It is left out.`);
        continue;
      }
    }
    out.push({ id, caption, unset, message: text(row, 'message'), choices });
  }
  return { rows: out, problems };
}
