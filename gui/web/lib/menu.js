// @dottalk.file v1
// subsystem: gui
// layer: source
// owns: what the rows of a menu table mean on a web page
// project: project.x64base.gui
// lane: AIF-201
// owner: member.derald
// status: experimental
//
// The rules of gui/uidef/uidef_menu_rules.cpp, which has the authority and explains the
// columns: one table, two renderers. No Next.js and no React here.

import { findScreen } from './screens.js';
import { plain, word } from './words.js';

const ACTIONS = new Set([
  'file.open_table', 'file.exit', 'edit.cut', 'edit.copy', 'edit.paste', 'edit.select_all', 'edit.preferences',
  'row.edit', 'row.add', 'row.delete', 'row.commit', 'row.rollback',
  'view.text_larger', 'view.text_smaller', 'view.text_normal',
  'open.screen', 'open.table', 'help.about', 'help.menu', 'dot.run',
]);
const READ_ONLY = word('This web page shows data and does not change it.');
const NO_SCREENS = word('The database has no table of designed screens, so this one is only in the desktop app.');
const NO_PREFS = word('The database has no table of preferences that this page can use.');
const BROWSER = word("Use the browser's own Edit menu.");
const TRY_IT = word('Press Try editing first. You then get a copy of the data that is only yours.');
const AT_ONCE = word('On this page a change is saved at once, so nothing waits here.');
const NOT_HERE = {
  'row.edit': READ_ONLY, 'row.add': READ_ONLY, 'row.delete': READ_ONLY, 'row.commit': READ_ONLY, 'row.rollback': READ_ONLY,
  'edit.cut': BROWSER, 'edit.paste': BROWSER, 'edit.select_all': BROWSER,
  'file.exit': word('Close the browser tab to leave.'),
  'dot.run': word('This runs a program on your own computer, so it is only in the desktop app.'),
};

/** Why an action is gray. `practice` is '' on a page that has no practice copies, 'on' for a visitor who has one. */
function notHere(action, practice) {
  if (!practice || !action.startsWith('row.')) return NOT_HERE[action];
  if (practice !== 'on') return TRY_IT;
  return action === 'row.commit' || action === 'row.rollback' ? AT_ONCE : undefined;
}

// Ctrl+1 to Ctrl+9 pick a browser tab, and Ctrl+N, T and W open and close them. The page
// may not have them, so the menu does not promise them.
const BROWSER_KEY = /^Ctrl\+[1-9NTW]$/i;

/** '&File' -> { text: 'File', letter: 'F', at: 0 }; '&&' is an ampersand. */
export function caption(raw) {
  let text = '', letter = '', at = -1;
  for (let i = 0; i < raw.length; ++i) {
    if (raw[i] === '&') {
      if (++i === raw.length) break;
      if (raw[i] !== '&' && at < 0) { letter = raw[i].toUpperCase(); at = text.length; }
    }
    text += raw[i];
  }
  return { text, letter, at };
}

const named = (r) => `Row ${r.id}${r.caption ? ` (${caption(r.caption).text})` : ''}`;

/** The rows of `SELECT * FROM <menu table>` as records with the names used here. */
export function menuRows({ columns, rows }) {
  const at = Object.fromEntries(columns.map((c, i) => [c.name.toLowerCase(), i]));
  const missing = ['menu_id', 'parent_id', 'ordinal', 'caption', 'shortcut', 'action', 'target', 'message'].filter((n) => !(n in at));
  if (missing.length) throw new Error(`The menu table has no column ${missing.join(', ')}.`);
  const text = (row, name) => String(row[at[name]] ?? '').trim();
  return rows.map((row) => ({
    id: Number(row[at.menu_id] ?? 0), parent: Number(row[at.parent_id] ?? 0), ordinal: Number(row[at.ordinal] ?? 0),
    caption: text(row, 'caption'), shortcut: text(row, 'shortcut'), action: text(row, 'action').toLowerCase(),
    target: text(row, 'target'), message: text(row, 'message'),
  }));
}

/**
 * The menu to draw: { bar: Item[], problems: string[] }. An Item is
 * { id, text, letter, at, message } and has `under` (a menu), or `separator`, or
 * `action`, `target`, `shortcut` and, when it is gray, `why`.
 * @param {string[]} tables  the tables a target may name
 * @param {{ id: string, path: string }[]} screens  the designed screens a target may name
 * @param {string} practice  whether rows can be changed; notHere() has the values
 * @param {boolean} prefs  whether there are lines for the Preferences window (lib/prefs.js)
 * @param {(english: string, values?: object) => string} t  the reader's words (lib/words.js), for why an item is gray
 */
export function planMenu(rows, tables, screens = [], practice = '', prefs = false, t = plain) {
  const problems = [], byId = new Map(), under = new Map(), placed = new Set();
  const say = (r, what) => problems.push(`${named(r)}: ${what}`);
  for (const r of rows) {
    if (!r.id) say(r, 'it has no Menu_ID, so it is left out.');
    else if (byId.has(r.id)) say(r, 'another row has the same Menu_ID, so it is left out.');
    else byId.set(r.id, r);
  }
  const ordered = [...byId.values()].sort((a, b) => a.ordinal - b.ordinal || a.id - b.id);
  for (const r of ordered) under.set(r.parent, [...(under.get(r.parent) ?? []), r]);

  const known = new Map(tables.map((t) => [t.toLowerCase(), t]));
  const item = (r) => {
    if (r.caption === '-') return { id: r.id, separator: true };
    const it = { id: r.id, ...caption(r.caption), message: r.message, shortcut: BROWSER_KEY.test(r.shortcut) ? '' : r.shortcut, action: r.action, target: r.target };
    if (!r.action) it.why = t('It has no action, and no row is under it.');
    else if (!ACTIONS.has(r.action)) it.why = t('This app has no action named {action}.', { action: r.action });
    else if (r.action === 'open.table') {
      it.target = known.get(r.target.toLowerCase());
      if (!it.target) it.why = t('The database has no table {table}.', { table: r.target });
    } else if (r.action === 'open.screen' && screens.length) {
      it.target = findScreen(screens, r.target)?.id;
      if (!it.target) it.why = t('There is no screen {screen}.', { screen: r.target });
    }
    else if (r.action === 'edit.preferences' && !prefs) it.why = t(NO_PREFS);
    if (it.why) say(r, it.why);
    else if (r.action === 'open.screen' && !screens.length) it.why = t(NO_SCREENS);
    else if (notHere(r.action, practice)) it.why = t(notHere(r.action, practice));   // right in the table, not possible here
    return it;
  };
  const menu = (r) => {
    if (r.action) say(r, 'it has rows under it, so its action is not used.');
    return { id: r.id, ...caption(r.caption), message: r.message, under: fill(r.id) };
  };
  const fill = (parent) => under.get(parent).flatMap((r) => {
    placed.add(r.id);
    if (!r.caption) { say(r, 'it has no caption, so it is left out.'); return []; }
    return [under.has(r.id) ? menu(r) : item(r)];
  });
  const bar = (under.get(0) ?? []).flatMap((r) => {
    placed.add(r.id);
    if (!r.caption || r.caption === '-') { say(r, 'a menu on the bar needs a caption, so it is left out.'); return []; }
    if (!under.has(r.id)) { say(r, 'a menu on the bar needs rows under it, so it is left out.'); return []; }
    return [menu(r)];
  });
  for (const r of ordered) {
    if (placed.has(r.id)) continue;
    say(r, byId.has(r.parent) ? `the row it is under (${r.parent}) is not on the menu, so it is left out.`
                              : `there is no row ${r.parent} for it to be under, so it is left out.`);
  }
  return { bar, problems };
}
