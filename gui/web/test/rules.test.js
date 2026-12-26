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
import { shownText } from '../lib/shown.js';

const file = (path) => readFileSync(new URL(path, import.meta.url), 'utf8').split(/\r?\n/).filter(Boolean);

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
  const [head, ...lines] = file('../../../dottalkpp/data/systems/cascade_erp/app/menu/CASCADE_App_Menu.csv');
  const cells = (line) => [...line.matchAll(/(?:^|,)(?:"([^"]*)"|([^,]*))/g)].map((m) => m[1] ?? m[2]);
  const rows = menuRows({ columns: cells(head).map((name) => ({ name })), rows: lines.map(cells) });
  const { bar, problems } = planMenu(rows, ['CASCADE_Items']);
  assert.deepEqual(problems, []);
  assert.deepEqual(bar.map((m) => m.text), ['File', 'Edit', 'View', 'Help']);
  const all = (list) => list.flatMap((i) => (i.under ? all(i.under) : i.separator ? [] : i));
  assert.deepEqual(all(bar).filter((i) => !i.why).map((i) => i.action),
    ['file.open_table', 'edit.copy', 'view.text_larger', 'view.text_smaller', 'view.text_normal', 'help.menu', 'help.about']);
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
