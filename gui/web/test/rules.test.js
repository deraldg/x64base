// @dottalk.file v1
// subsystem: gui
// layer: test
// owns: the page's rules, without a server: pictures, values, the menu and the themes
// project: project.x64base.gui
// lane: AIF-201
// owner: member.derald
// status: experimental
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { test } from 'node:test';
import { caption, menuRows, planMenu } from '../lib/menu.js';
import { LANGUAGES, WORDS } from '../lib/generated_words.js';
import { applyForType } from '../lib/picture.js';
import { findScreen, listOf, readScreens, screenRows, sheetOf } from '../lib/screens.js';
import { readPrefs } from '../lib/prefs.js';
import { browserCode, countLike, readRegions, styleOf } from '../lib/region.js';
import { shownText } from '../lib/shown.js';
import { chosenZone, isZone, zoneNames, zoneTitle } from '../lib/zone.js';
import { asWord, askedBy, literal, rowsOf } from '../lib/sql.js';
import { readTheme } from '../lib/theme.js';
import { chosenLanguage, speaker } from '../lib/words.js';
import { wrongWith } from '../lib/rules.js';

const file = (path) => readFileSync(new URL(path, import.meta.url), 'utf8').split(/\r?\n/).filter(Boolean);

/** A CSV beside Cascade's app, as the answer to a SELECT. */
function csv(path) {
  const text = readFileSync(new URL(`../../../dottalkpp/data/systems/cascade_erp/app/${path}`, import.meta.url), 'utf8').replaceAll('\r\n', '\n');
  const rows = [[]];
  for (const [, quoted, plain, end] of text.matchAll(/(?:"((?:[^"]|"")*)"|([^,\n]*))(,|\n)/g)) {
    rows.at(-1).push(quoted?.replaceAll('""', '"') ?? plain);
    if (end === '\n') rows.push([]);
  }
  rows.pop();
  return { columns: rows.shift().map((name) => ({ name })), rows };
}
const cascade = () => readScreens(screenRows(csv('screens/CASCADE_App_Screens.csv')));

test('pictures answer as include/cli/picture.hpp does', () => {
  const cases = file('./picture_cases.txt');
  assert.ok(cases.length > 600);
  for (const line of cases) {
    const [value, type, picture, want] = line.split('\t');
    assert.equal(`${applyForType(value, type, picture)}|`, want, line);
  }
});

test('dates and numbers are written as in the desktop apps, by the cases both answer', () => {
  const { rows, problems } = readRegions(csv('../../../apps/HOUSE_Regions.csv')), cases = file('./region_cases.txt').filter((line) => !line.startsWith('#'));
  assert.deepEqual(problems, []);
  assert.ok(rows.length >= 60 && cases.length >= 50);
  for (const line of cases) {
    const [app, computer, person, format, type, picture, value, want] = line.split('\t'), date = type === 'D';
    const is = shownText(date ? value.replace(/(....)(..)(..)/, '$1-$2-$3') : value, type, picture, date, styleOf(rows, { app, computer, person, format }));
    assert.equal(`${is}|`.replaceAll('\u00a0', '~'), want, line);
  }
});

test('a date with a time is shown in the time zone, as in the desktop apps, by the cases both answer', () => {
  const cases = file('./zone_cases.txt').filter((line) => !line.startsWith('#'));
  assert.ok(cases.length >= 30);
  for (const line of cases) {
    const [app, computer, person, format, picture, value, want] = line.split('\t');
    const at = new Date(value.replace(/^(....)(..)(..)(?:(..)(..)(..)(\.\d+)?)?$/, (_, y, m, d, h = '00', i = '00', s = '00', f = '') => `${y}-${m}-${d}T${h}:${i}:${s}${f}Z`));
    assert.equal(`${shownText(at, 'T', picture, false, styleOf([], { app: '', format }), chosenZone({ app, computer, person }))}|`, want, line);
  }
  assert.equal(shownText(new Date('2026-12-31T21:45:05Z'), 'T', '', false, undefined, ''), '20261231 21:45:05');   // an app without the piece
});

test('the time zones to pick from', () => {
  const all = zoneNames();
  assert.ok(all.length > 300 && all[0] === 'UTC' && all.includes('America/Los_Angeles') && all.includes('Asia/Kolkata') && !all.includes('Asia/Calcutta') && !all.some((n) => n.startsWith('Etc/')));
  assert.equal(zoneTitle('America/Los_Angeles', Date.UTC(2026, 0, 1)), 'America/Los Angeles (UTC-8)');
  assert.equal(zoneTitle('UTC'), 'UTC');
  assert.deepEqual(['', 'Nowhere/Land', '+05:00', 'UTC', 'Europe/Rome'].map(isZone), [false, false, false, true, true]);
});

test('a wrong region is left out, and a browser says its own', () => {
  const columns = ['Region_ID', 'Ordinal', 'Title', 'Date_Order', 'Date_Mark', 'Decimal_Mark', 'Thousands_Mark'].map((name) => ({ name }));
  const row = (id, order, mark, decimal, thousands) => [id, 1, '', order, mark, decimal, thousands];
  const { rows, problems } = readRegions({ columns, rows: [row('de-DE', 'DMY', '.', ',', '.'), row('DE-de', 'DMY', '.', ',', '.'), row('de', 'DMY', '.', ',', '.'),
    row('de-AT', 'DYM', '.', ',', '.'), row('de-AT', 'DMY', '*', ',', '.'), row('de-AT', 'DMY', '.', ';', '.'), row('de-AT', 'DMY', '.', ',', ',')] });
  assert.deepEqual([rows.map((r) => r.title), problems.length], [['de-DE'], 6]);
  assert.match(readRegions({ columns: columns.slice(1), rows: [] }).problems[0], /no column region_id/);
  assert.deepEqual(['de-AT,de;q=0.9,en;q=0.8', 'fr', '*', '', null].map(browserCode), ['de-AT', 'fr', '', '', '']);
  assert.deepEqual([5, 999, 1000, 1234567].map((n) => countLike(n, { thousands: '.' })), ['5', '999', '1.000', '1.234.567']);
});

test('a picture the engine refuses shows the value', () => {
  for (const p of ['@K 999', '@', '$99', 'Y']) assert.equal(applyForType('5', 'N', p), '5');
});

test('values read as in the desktop app', () => {
  assert.equal(shownText(null, 'N', '999.99'), '');
  assert.equal(shownText('  ', 'C', '@R 999-99'), '');
  assert.equal(shownText('2026-04-06', 'D', '', true), '2026-04-06');
  assert.equal(shownText('2026-04-06', 'D', '@R 9999/99/99', true), '2026/04/06');
  assert.equal(shownText(true, 'L', ''), 'T');
  assert.equal(shownText(0.1 + 0.2, 'B', ''), '0.3');
  assert.equal(shownText(9007199254740993n, 'N', ''), '9007199254740993');
  assert.equal(shownText(new Date('2026-12-12T21:30:05.250Z'), 'T', ''), '20261212 21:30:05');
  assert.equal(shownText(Buffer.from([1]), 'M', ''), '(binary)');
  assert.equal(shownText('2040.000000', 'N', '999,999,999.99'), '      2,040.00');
});

test("Cascade's own menu draws whole, with nothing to fix", () => {
  const { bar, problems } = planMenu(menuRows(csv('menu/CASCADE_App_Menu.csv')), ['CASCADE_Items'], cascade().screens, '', true);
  assert.deepEqual(problems, []);
  assert.deepEqual(bar.map((m) => m.text), ['File', 'Edit', 'View', 'Help']);
  const all = (list) => list.flatMap((i) => (i.under ? all(i.under) : i.separator ? [] : i));
  assert.deepEqual(all(bar).filter((i) => !i.why).map((i) => i.action),
    ['file.open_table', 'edit.copy', 'edit.preferences', ...Array(8).fill('open.screen'), 'view.text_larger', 'view.text_smaller', 'view.text_normal', 'help.menu', 'help.about']);
});

test('the items that change a row are on only with a practice copy', () => {
  const edit = (practice) => {
    const all = (list) => list.flatMap((i) => (i.under ? all(i.under) : [i]));
    return all(planMenu(menuRows(csv('menu/CASCADE_App_Menu.csv')), ['CASCADE_Items'], cascade().screens, practice).bar).filter((i) => /^row\.(edit|add|delete)$/.test(i.action));
  };
  assert.deepEqual(edit('on').map((i) => [i.action, !!i.why]).sort(), [['row.add', false], ['row.delete', false], ['row.edit', false]]);
  for (const other of ['', 'off', 'lost']) assert.ok(edit(other).every((i) => i.why));
  assert.match(edit('off')[0].why, /Try editing/);
});

test('a menu leaves the browser its own keys, and says when there are no screens', () => {
  const { bar } = planMenu(menuRows(csv('menu/CASCADE_App_Menu.csv')), []);
  const go = bar[2].under[0].under[0];
  assert.equal(go.shortcut, '');
  assert.match(go.why, /only in the desktop app/);
  assert.equal(bar[0].under[0].shortcut, 'Ctrl+O');
});

test('a Dot program runs only in the desktop app, and the page says so', () => {
  const at = { shortcut: '', message: '', ordinal: 1 };
  const { bar, problems } = planMenu([{ ...at, id: 1, parent: 0, caption: '&College', action: '', target: '' },
    { ...at, id: 2, parent: 1, caption: '&Honor roll', action: 'dot.run', target: 'students.honor_roll' }], []);
  assert.match(bar[0].under[0].why, /only in the desktop app/);
  assert.deepEqual(problems, []);
});

test("Cascade's own screens are all drawn", () => {
  const doc = cascade();
  assert.equal(doc.error, '');
  assert.deepEqual(doc.problems, []);
  assert.equal(findScreen(doc.screens, 'cu_so').path, 'Sales and receivables / Customers / Sales orders');
  assert.equal(findScreen(doc.screens, 'sales and receivables/customers').id, 'CUSTOMERS');

  // Every list below another follows it, by the field the tables share.
  const lists = [...doc.parts.values()].filter((p) => p.kind === 'grid').map((p) => listOf(doc, p.id));
  assert.equal(lists.filter((l) => l.follows).length, 36);
  for (const l of lists) assert.equal(l.follows?.list, l.id.endsWith('G0') ? undefined : l.id.replace(/G\d+$/, 'G0'), l.id);
  assert.deepEqual(listOf(doc, 'M1T1G1'), { id: 'M1T1G1', caption: 'Sales orders', table: 'CASCADE_Sales_Orders', fields: [], select: '', rows: 50, follows: { list: 'M1T1G0', field: 'Customer_ID' }, selector: '' });
  // A grid says where its row selector is; a wrong word leaves it out, with the reason.
const said = (where) => {
    const { columns, rows } = csv('screens/CASCADE_App_Screens.csv'), at = columns.findIndex((c) => c.name.toUpperCase() === 'PROPS');
    return readScreens(screenRows({ columns, rows: rows.map((r) => (r.includes('M1T1G1') ? r.with(at, `${r[at]}\nRowSelector = ${where}`) : r)) }));
  };
  assert.equal(listOf(said('Right'), 'M1T1G1').selector, 'right');
  assert.match(said('middle').problems.join(), /M1T1G1 is left out: RowSelector middle is not left, right, both or none/);
});

test('a screen opens on the tab that was asked for', () => {
  const doc = cascade();
  const first = sheetOf(doc, 'SALES'), deep = sheetOf(doc, 'SO_ARI');
  assert.equal(first.id, 'CUSTOMERS');
  assert.equal(deep.id, 'SALES_ORDERS');
  assert.equal(deep.path, 'Sales and receivables / Sales orders');
  assert.deepEqual(deep.tabs.map((row) => row.find((t) => t.current).id), ['SALES', 'SALES_ORDERS']);
  assert.deepEqual(deep.open, { M1T2C: 'SO_ARI' });
  assert.ok(deep.body.under[0].list.leads);
  assert.ok(!JSON.stringify(sheetOf(doc, 'REPORTS')).includes('SELECT'), 'the SELECT of a report stays on the server');
  assert.equal(sheetOf(doc, 'NOPE'), undefined);
});

test('a report that reads another view carries its SELECT', () => {
  const doc = cascade(), at = [...doc.parts.values()].find((p) => p.props.view === 'v_Reorder_Alert');
  assert.match(listOf(doc, at.id).select, /^SELECT \* FROM \(SELECT i\.Item_ID.*\) AS v_Available_Stock WHERE Reorder_Point IS NOT NULL/);
});

test('a screen row that is wrong is named, and the rest is drawn', () => {
  const row = (objid, parent, kind, more) => ({ reckind: 'OBJ', objid, parent, ordinal: '1', kind, flow: '', binding: '', props: '', source: '', ...more });
  const doc = readScreens([
    { ...row('DOC', '', ''), reckind: 'DOC', source: 'Alias = a\nTable = A.dbf\nRelation = a -> b' },
    row('F', '', 'form'), row('S', 'F', 'pageset'), row('P', 'S', 'page', { props: 'Caption = "One"' }), row('G', 'P', 'grid', { binding: 'a.*' }),
    // Each of these is one problem:
    row('G2', 'P', 'grid', { binding: 'b.*' }), row('G3', 'P', 'grid', { binding: 'a.*', props: 'View = "none"' }),
    row('G4', 'P', 'grid', { binding: 'a.*', props: 'Filter = "X = 1"' }), row('G5', 'P', 'grid', { binding: 'a.x; DROP' }), row('T', 'P', 'text'),
    row('L', 'S', 'label'), row('X', 'Y', 'page'), row('Y', 'X', 'page'), row('G', 'P', 'label'), row('', 'P', 'label'),
  ]);
  assert.equal(doc.error, '');
  assert.deepEqual(doc.parts.get('P').under, ['G']);
  assert.equal(doc.problems.length, 11);   // and the relation with no ON
  assert.deepEqual(doc.screens, [{ id: 'P', path: 'One' }]);
  assert.match(readScreens([]).error, /no window/);
  assert.match(readScreens([{ ...row('DOC', '', ''), reckind: 'DOC', source: 'View = v AS SELECT * FROM w\nView = w AS SELECT * FROM v' }]).error, /reads itself/);
});

test('a list that follows another reads only its rows, also when it is a view', () => {
  assert.equal(rowsOf('A', '', ''), 'SELECT * FROM A');
  assert.equal(rowsOf('A', '', 'ID = (1)'), 'SELECT * FROM A WHERE ID = (1)');
  assert.equal(rowsOf('A', 'SELECT ID FROM B', ''), 'SELECT ID FROM B');
  assert.equal(rowsOf('A', 'SELECT ID FROM B ORDER BY ID', 'ID = (1)'), 'SELECT * FROM (SELECT ID FROM B ORDER BY ID) v WHERE ID = (1)');
});

test('a value becomes a literal, or is refused', () => {
  assert.equal(literal('N', '-12.50'), '(-12.50)');
  assert.equal(literal('N', '1 OR 1=1'), undefined);
  assert.equal(literal('C', String.raw`O'Brien\ `), String.raw`('O''Brien\\ ')`);
  assert.equal(literal('M', 'x'), undefined);
});

test('a clicked name stays a word of its own', () => {
  assert.equal(asWord('', 'Items', ''), 'Items');
  assert.equal(asWord('ORDER BY c.Customer_Name', 'Items', ''), ' Items');
  assert.equal(asWord('SELECT ', 'SKU', 'FROM Items'), 'SKU ');
  assert.equal(asWord('SELECT SKU,', 'Price', ' FROM Items'), ' Price');
  for (const before of ['c.', 'COUNT(']) assert.equal(asWord(before, 'SKU', ')'), 'SKU');
});

test('a row that is wrong is named, and the rest of the menu works', () => {
  const row = (id, parent, text, more) => ({ id, parent, ordinal: id, caption: text, shortcut: '', action: '', target: '', message: '', ...more });
  const { bar, problems } = planMenu([
    row(1, 0, '&File'), row(2, 1, 'Items', { action: 'open.table', target: 'ITEMS' }),
    row(3, 1, 'Gone', { action: 'open.table', target: 'gone' }), row(4, 1, 'Odd', { action: 'no.such' }), row(5, 1, '', {}),
    row(6, 99, 'Lost'), row(7, 8, 'Ring'), row(8, 7, 'Ring too'), row(9, 0, 'Empty'), row(2, 1, 'Twice'), row(0, 1, 'No id'),
  ], ['Items']);
  assert.deepEqual(bar.map((m) => m.text), ['File']);
  assert.equal(bar[0].under[0].target, 'Items');
  assert.ok(!bar[0].under[0].why && bar[0].under[1].why && bar[0].under[2].why);
  assert.equal(problems.length, 9);
});

test('captions', () => {
  assert.deepEqual(caption('E&xit'), { text: 'Exit', letter: 'X', at: 1 });
  assert.deepEqual(caption('R&&D'), { text: 'R&D', letter: '', at: -1 });
  assert.equal(caption('End&').text, 'End');
});

test('every theme that ships is complete, and its words can be read on its colors', () => {
  const shipped = csv('../../../apps/HOUSE_Themes.csv');
  const light = (hex) => {
    const [r, g, b] = [1, 3, 5].map((i) => parseInt(hex.slice(i, i + 2), 16) / 255).map((c) => (c <= 0.04045 ? c / 12.92 : ((c + 0.055) / 1.055) ** 2.4));
    return 0.2126 * r + 0.7152 * g + 0.0722 * b + 0.05;
  };
  const on = { ink: ['paper', 'head', 'bar', 'band', 'desk'], faint: ['paper', 'bar', 'band', 'desk'], 'on-pick': ['pick'], mark: ['paper', 'head'], 'on-mark': ['mark'] };
  assert.deepEqual(shipped.rows.map((r) => r[0]), ['GREENBAR', 'FOXPRO', 'DBASE', 'CLIPPER']);
  for (const [id] of shipped.rows) {
    const { colors, problems } = readTheme(shipped, id.toLowerCase());
    assert.deepEqual(problems, []);
    assert.equal(Object.keys(colors).length, 26);
    for (const end of ['light', 'dark']) for (const [words, grounds] of Object.entries(on)) for (const ground of grounds) {
      const [a, b] = [light(colors[`--${words}-${end}`]), light(colors[`--${ground}-${end}`])];
      assert.ok(Math.max(a, b) / Math.min(a, b) >= 4.5, `${id} ${end}: ${words} on ${ground}`);   // WCAG 2 AA
    }
  }
});

test('a theme that is wrong is said, and only colors reach the page', () => {
  const { columns, rows } = csv('../../../apps/HOUSE_Themes.csv'), at = (name) => columns.findIndex((c) => c.name === name);
  const row = [...rows[0]];
  row[at('Paper_Light')] = 'red;}body{display:none'; row[at('Stripe_Rows')] = '7';
  const { colors, stripe, problems } = readTheme({ columns, rows: [row] }, 'GREENBAR');
  assert.ok(!('--paper-light' in colors) && colors['--paper-dark'] === '#18211b');
  assert.equal(stripe, 3);
  assert.match(problems.join(' '), /Paper_Light must be a color.*Stripe_Rows must be 0, 1, 2 or 3, not "7"/);
  assert.match(readTheme({ columns, rows }, 'PLAID').problems[0], /There is no theme PLAID\. The themes are: GREENBAR, FOXPRO, DBASE, CLIPPER\./);
});

test('a reader picks a theme, and the app\'s own is used when there is no such one', () => {
  const columns = [{ name: 'Theme_ID' }, { name: 'Title' }], rows = [['GREENBAR', 'Green-bar paper'], ['FOXPRO', 'FoxPro']];
  assert.equal(readTheme({ columns, rows }, 'GREENBAR', 'foxpro').id, 'FOXPRO');
  assert.equal(readTheme({ columns, rows }, 'GREENBAR', 'PLAID').id, 'GREENBAR');
  const { own, all } = readTheme({ columns, rows }, 'greenbar', 'FOXPRO');
  assert.deepEqual([own, all], ['GREENBAR', [{ id: 'GREENBAR', title: 'Green-bar paper' }, { id: 'FOXPRO', title: 'FoxPro' }]]);
  assert.equal(readTheme({ columns, rows }, 'PLAID', '').all.length, 2, 'a wrong name still leaves the choice');
});

test('the preferences that ship are all drawn, in an app whose menu asks for them', () => {
  const { rows, problems } = readPrefs(csv('../../../apps/HOUSE_Prefs.csv'));
  assert.deepEqual(problems, []);
  assert.deepEqual(rows.map((p) => p.id), ['TEXT_SIZE', 'THEME', 'LIGHT', 'GRID_LINES', 'ROW_SELECTOR']);
  assert.deepEqual([rows[2].unset, rows[2].choices], ['System default', [{ value: 'light', text: 'Light' }, { value: 'dark', text: 'Dark' }]]);
  const menu = menuRows(csv('../../student_app/menu/STUDENT_App_Menu.csv'));
  const item = (prefs) => planMenu(menu, [], [], '', prefs).bar[1].under.find((i) => i.action === 'edit.preferences');
  assert.equal(item(true).why, undefined);
  assert.match(item(false).why, /no table of preferences/);
  assert.ok(menuRows(csv('menu/CASCADE_App_Menu.csv')).some((r) => r.action === 'edit.preferences'), 'Cascade asks for them too');
});

test('a preference that is wrong is left out, and the reason says what is right', () => {
  const columns = ['Pref_ID', 'Ordinal', 'Caption', 'Unset', 'Choices', 'Piece', 'Message'].map((name) => ({ name }));
  const row = (id, choices, piece = '', text = 'A line', at = '1') => [id, at, text, 'None', choices, piece, ''];
  const { rows, problems } = readPrefs({ columns, rows: [row('THEME', ''), row('theme', ''), row('FONT', ''), row('constructor', ''), row('LIGHT', 'light=Light; blue=Blue'),
    row('LIGHT', 'dark=Dark', '', 'A line', '0'), row('GRID_LINES', ''), row('ROW_SELECTOR', 'left'), row('TEXT_SIZE', '', '', '')] });
  assert.deepEqual(rows.map((p) => p.id), ['LIGHT', 'THEME']);
  assert.equal(problems.length, 7);
  assert.match(problems.join(' '), /ROW_SELECTOR: Choices must be value=words.*the values are both, left, none, right; not "left"/);
  const zone = { columns, rows: [row('THEME', ''), row('LIGHT', 'dark=Dark', 'Time_Zone')] };
  assert.deepEqual([readPrefs(zone), readPrefs(zone, ['Time_Zone'])].map((t) => [t.rows.length, t.problems.length]), [[1, 0], [2, 0]]);
  const both = readPrefs(csv('../../../apps/HOUSE_Prefs.csv'), ['Region']);
  assert.deepEqual([both.rows.slice(-2).map((r) => [r.id, r.choices.length]), both.problems], [[['REGION', 0], ['DATE_FORMAT', 7]], []]);
  assert.match(readPrefs({ columns: columns.slice(1), rows: [] }).problems[0], /no column pref_id/);
});

test('a query that a link brings', () => {
  assert.equal(askedBy(`#ask=${encodeURIComponent('SELECT 100%\nFROM a')}`), 'SELECT 100%\nFROM a');
  for (const none of ['', '#', '#rows', '#ask=', '#ask=%E0%A4%A']) assert.equal(askedBy(none), '');
});

test('the page speaks the language of the reader, the app or the browser, in this order', () => {
  const codes = Object.keys(LANGUAGES), now = (given) => chosenLanguage(codes, given).now;
  assert.deepEqual(codes, ['en-US', 'es', 'fr', 'de', 'it', 'pt-BR', 'nl']);
  assert.equal(now({ app: 'auto', browser: 'sv-SE,de-AT;q=0.9,en;q=0.8' }), 'de');   // the first one there are words in
  assert.equal(now({ app: 'auto', browser: 'pt-PT' }), 'pt-BR');
  assert.equal(now({ app: 'auto' }), 'en-US');
  assert.equal(now({ app: 'fr', browser: 'de' }), 'fr');
  assert.deepEqual(chosenLanguage(codes, { app: 'fr', person: 'nl' }), { own: 'fr', person: 'nl', now: 'nl' });
  assert.equal(now({ app: 'fr', person: 'xx' }), 'fr');
});

test('a text is looked up by its English, and its values stand where the names were', () => {
  const at = Object.keys(LANGUAGES).indexOf('de'), t = speaker(Object.fromEntries(WORDS.map((row) => [row[0], row[at]])), 'de');
  assert.equal(t('Cancel'), 'Abbrechen');
  assert.equal(t('{n} rows', { n: 3 }), '3 Zeilen');
  assert.equal(t('constructor'), 'constructor');   // a text without a row stays English
  assert.equal(t("'{value}' is not a number.", { value: '{n}' }), "'{n}' ist keine Zahl.");   // a value is not looked at again
  const link = { a: 1 };
  assert.ok(t.parts('The lines of Edit, Preferences are the table {table}.', { table: link }).includes(link));
  assert.equal(wrongWith({ type: 'N', length: 8, required: true }, '', t), 'Ein Wert ist nötig.');
});
