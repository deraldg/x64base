// @dottalk.file v1
// subsystem: gui
// layer: test
// owns: the page's rules, without a server: pictures, values and the menu
// project: project.x64base.gui
// lane: AIF-201
// owner: member.derald
// status: experimental
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { test } from 'node:test';
import { caption, menuRows, planMenu } from '../lib/menu.js';
import { applyForType } from '../lib/picture.js';
import { findScreen, listOf, readScreens, screenRows, sheetOf } from '../lib/screens.js';
import { shownText } from '../lib/shown.js';
import { asWord, literal } from '../lib/sql.js';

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
  const { bar, problems } = planMenu(menuRows(csv('menu/CASCADE_App_Menu.csv')), ['CASCADE_Items'], cascade().screens);
  assert.deepEqual(problems, []);
  assert.deepEqual(bar.map((m) => m.text), ['File', 'Edit', 'View', 'Help']);
  const all = (list) => list.flatMap((i) => (i.under ? all(i.under) : i.separator ? [] : i));
  assert.deepEqual(all(bar).filter((i) => !i.why).map((i) => i.action),
    ['file.open_table', 'edit.copy', ...Array(8).fill('open.screen'), 'view.text_larger', 'view.text_smaller', 'view.text_normal', 'help.menu', 'help.about']);
});

test('a menu leaves the browser its own keys, and says when there are no screens', () => {
  const { bar } = planMenu(menuRows(csv('menu/CASCADE_App_Menu.csv')), []);
  const go = bar[2].under[0].under[0];
  assert.equal(go.shortcut, '');
  assert.match(go.why, /only in the desktop app/);
  assert.equal(bar[0].under[0].shortcut, 'Ctrl+O');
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
  assert.deepEqual(listOf(doc, 'M1T1G1'), { id: 'M1T1G1', caption: 'Sales orders', table: 'CASCADE_Sales_Orders', fields: [], select: '', rows: 50, follows: { list: 'M1T1G0', field: 'Customer_ID' } });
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
