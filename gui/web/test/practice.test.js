// @dottalk.file v1
// subsystem: gui
// layer: test
// owns: practice copies: who has which, the rules of a changed row, and the built page changing one
// project: project.x64base.gui
// lane: AIF-215
// owner: member.derald
// status: experimental
//
// The last test needs what live.test.js needs, and is skipped like it. With DOTTALKPP, the built
// CLI, its copies hold the REQUIRED and DEFAULT rules, and those are tried too.
import assert from 'node:assert/strict';
import { mkdir, mkdtemp, readFile, readdir, rm, writeFile } from 'node:fs/promises';
import http from 'node:http';
import { tmpdir } from 'node:os';
import path from 'node:path';
import { test } from 'node:test';
import { Copies } from '../lib/practice.js';
import { boxesOf, insertOf, plainRefusal, stillHolds, toLiteral, updateOf, wrongWith } from '../lib/rules.js';
import { ask, get, startPage, until } from '../testing/page.js';

const MINUTE = 60_000;

async function folder(t, count) {
  const top = await mkdtemp(path.join(tmpdir(), 'x64base-practice-'));
  t.after(() => rm(top, { recursive: true, force: true }));
  for (const at of ['original', ...Array.from({ length: count }, (_, i) => `${i + 1}/live`)]) {
    await mkdir(path.join(top, at, 'dbf'), { recursive: true });
    await writeFile(path.join(top, at, 'dbf/a'), 'first');
  }
  return top;
}

test('a copy is one visitor\'s, and has its first data when it is given out', async (t) => {
  let at = 0;
  const top = await folder(t, 2), closed = [];
  const copies = new Copies({ folder: top, database: 'x', whileClosed: (d, work) => { closed.push(d); return work(); }, now: () => at });
  const file = path.join(top, '1/live/dbf/a');
  assert.equal(copies.count, 2);
  await writeFile(file, 'left behind');
  const one = await copies.begin('a');
  assert.equal(await readFile(file, 'utf8'), 'first');
  assert.equal(copies.of(one.word).database, 'x_try1');
  assert.deepEqual([copies.of(''), copies.of('guess')], [undefined, undefined]);
  assert.ok(closed.includes('x_try1') && !closed.includes('x_try2'));

  const two = await copies.begin('b');
  assert.equal(copies.of(two.word).database, 'x_try2');
  for (const { word } of [one, two]) assert.equal(copies.spend(copies.of(word), false), '');
  assert.match((await copies.begin('c')).full, /All 2 practice copies are in use\. One is free in 30 minutes/);

  await writeFile(file, 'changed');
  await copies.refresh(copies.of(one.word));
  assert.equal(await readFile(file, 'utf8'), 'first');
  assert.deepEqual(await readdir(path.join(top, '1')), ['live']);

  at += 29 * MINUTE;
  assert.ok(copies.of(one.word), 'still theirs, and used now');
  at += 1 * MINUTE;
  assert.equal(copies.of(two.word), undefined, 'thirty quiet minutes');
  assert.ok((await copies.begin('c')).word);
  await copies.end(copies.of(one.word));
  assert.equal(copies.of(one.word), undefined);
});

test('an unchanged copy goes to the next visitor sooner, and one address can\'t take them all', async (t) => {
  let at = 0;
  const copies = new Copies({ folder: await folder(t, 3), database: 'x', whileClosed: (_, work) => work(), now: () => at, limits: { each: 2, changes: 2, added: 1 } });
  const one = await copies.begin('a');
  copies.spend(copies.of(one.word), false);
  await copies.begin('a');
  assert.match((await copies.begin('a')).full, /Your address/);
  assert.ok((await copies.begin('b')).word);
  assert.ok((await copies.begin('c')).full);
  at += 5 * MINUTE;
  assert.ok((await copies.begin('c')).word);
  const slot = copies.of(one.word);
  assert.ok(slot, 'the changed one stays');
  assert.equal(copies.spend(slot, true), '');
  assert.match(copies.spend(slot, false), /Refresh data/);
  await copies.refresh(slot);
  assert.equal(copies.spend(slot, true), '');
  assert.match(copies.spend(slot, true), /Refresh data/);
});

test('many at once never get the same copy', async (t) => {
  const copies = new Copies({ folder: await folder(t, 4), database: 'x', whileClosed: (_, work) => work() });
  const got = await Promise.all(['a', 'b', 'c', 'd', 'e', 'f'].map((who) => copies.begin(who)));
  assert.equal(new Set(got.filter((g) => g.word).map((g) => copies.of(g.word).database)).size, 4);
  assert.equal(got.filter((g) => g.full).length, 2);
});

test('a change waits for the one before it', async (t) => {
  const copies = new Copies({ folder: await folder(t, 1), database: 'x', whileClosed: (_, work) => work() });
  const slot = copies.of((await copies.begin('a')).word), order = [];
  await Promise.all([
    copies.inTurn(slot, async () => { await new Promise((r) => setTimeout(r, 20)); order.push(1); throw new Error('no'); }).catch(() => {}),
    copies.inTurn(slot, async () => { order.push(2); }),
  ]);
  assert.deepEqual(order, [1, 2]);
});

test('what is typed becomes one literal', () => {
  const sql = (type, typed) => toLiteral(type, typed).sql;
  assert.equal(sql('C', "O'Neil \\ x'; DELETE FROM a --"), "'O''Neil \\\\ x''; DELETE FROM a --'");
  assert.deepEqual([sql('N', ' 12.50 '), sql('N', ''), sql('D', '2026-12-30'), sql('D', ' '), sql('L', 'y')], ['12.50', 'NULL', "DATE '2026-12-30'", 'NULL', 'TRUE']);
  for (const [type, typed] of [['N', '1 OR 1=1'], ['N', '1e9'], ['D', '30/12/2026'], ['L', 'maybe'], ['C', 'a\0b'], ['Q', 'x']]) assert.ok(toLiteral(type, typed).error, typed);
});

test('the form and its statements', () => {
  const hint = (NAME, X64_TYPE, more) => [NAME.toUpperCase(), { NAME, X64_TYPE, CAPTION: '', HIDDEN: '', HELP: '', FIELD_LENGTH: '5', FIELD_DECIMALS: '0', REQUIRED: '', DEFAULT_VALUE: '', ...more }];
  const hints = new Map([hint('Id', 'N'), hint('Code', 'C', { REQUIRED: 'YES', CAPTION: 'Item code' }), hint('Cust', 'N'), hint('State', 'C', { REQUIRED: 'YES', DEFAULT_VALUE: 'NEW' }), hint('Secret', 'C', { HIDDEN: 'YES' })]);
  const boxes = (adding) => boxesOf({ hints, key: 'ID', unique: ['CODE'], links: [{ field: 'CUST', parent: 'Customers' }], adding });
  const add = boxes(true), saved = boxes(false);
  assert.deepEqual(add.map((b) => [b.name, b.required, b.parent, b.locked]), [['Code', true, '', ''], ['Cust', false, 'Customers', ''], ['State', false, '', '']]);
  assert.match(saved[0].locked, /Item code is set when the row is added/);
  assert.equal(wrongWith(add[0], ' '), 'A value is required.');
  assert.match(wrongWith(add[0], 'abcdef'), /At most 5/);
  assert.equal(wrongWith(add[0], 'abc'), '');
  assert.equal(insertOf('T', add, { Code: 'a', Cust: '', State: ' ' }), "INSERT INTO T (Code) VALUES ('a')");
  assert.equal(insertOf('T', add, { Code: '', Cust: '', State: '' }), '');
  assert.equal(updateOf('T', 'Id', '7', saved.slice(1), { Cust: '', State: 'b' }, { Cust: '3', State: '' }), "UPDATE T SET Cust = NULL, State = 'b' WHERE Id = 7 AND Cust = 3 AND (State IS NULL OR EMPTY(State))");
  assert.equal(stillHolds({ name: 'Note', type: 'M' }, 'x'), '');
  assert.equal(plainRefusal('SQLSEL: INSERT refused -- Code: a value is required (Code is required)', add), 'Item code: a value is required');
});

/** A visitor's browser: it keeps the cookie. */
function visitor(port, extra = {}) {
  let cookie = '';
  const headers = () => ({ ...extra, ...(cookie && { cookie }) });
  const post = (at, asked, more = {}) => new Promise((done, fail) => {
    const body = JSON.stringify(asked), home = extra.host ?? `127.0.0.1:${port}`;
    http.request({ host: '127.0.0.1', port, path: at, method: 'POST', headers: { host: home, origin: `http://${home}`, 'content-type': 'application/json', 'content-length': Buffer.byteLength(body), ...headers(), ...more } }, (res) => {
      let text = '';
      const set = res.headers['set-cookie']?.map((c) => c.split(';')[0]).find((c) => c.startsWith('x64base-web.practice='));
      if (set) cookie = set.endsWith('=') ? '' : set;
      res.setEncoding('utf8').on('data', (d) => { text += d; }).on('end', () => done({ status: res.statusCode, set: res.headers['set-cookie']?.[0], ...JSON.parse(text) })).on('error', fail);
    }).on('error', fail).end(body);
  });
  const read = async (at) => (await get(port, at, headers())).body;
  return {
    post, read,
    practice: (todo) => post('/practice', { todo }),
    form: async (table, id = '') => JSON.parse(await read(`/rows?table=${table}&id=${id}`)),
    change: (todo, table, id, values, was) => post('/rows', { todo, table, id, values, was }),
    sql: (sql) => ask(port, sql, { headers: headers() }),
  };
}
const typed = (form) => Object.fromEntries(form.boxes.map((b) => [b.name, b.value]));

test('the built page: two visitors change their own copies', { timeout: 180_000, skip: startPage.skip }, async (t) => {
  const { port, scratch } = await startPage(t, undefined, { copies: 2 });
  const everybody = visitor(port), ann = visitor(port), ben = visitor(port);
  const front = await until('The page', () => everybody.read('/screens/SALES').then((b) => /CUST-ALPHA/.test(b) && b));
  assert.match(front, />Try editing</);
  assert.doesNotMatch(front, />Refresh data</);
  const original = async () => Object.fromEntries(await Promise.all((await readdir(path.join(scratch, 'practice/original/dbf'))).filter((n) => n.endsWith('.dbf')).map(async (n) => [n, (await readFile(path.join(scratch, 'practice/original/dbf', n))).toString('base64')])));
  const before = await original();

  // Without a copy nothing can be changed, and only the page itself can ask.
  assert.match((await everybody.form('CASCADE_Customers', '1')).error, /Try editing/);
  assert.match((await everybody.change('delete', 'CASCADE_Customers', '1')).error, /Try editing/);
  assert.equal((await ann.post('/practice', { todo: 'begin' }, { origin: 'https://example.org' })).status, 403);

  const begun = await ann.practice('begin');
  assert.equal(begun.done, true);
  assert.match(begun.set, /HttpOnly/i);
  await ben.practice('begin');
  assert.match((await visitor(port).practice('begin')).error, /All 2 practice copies are in use/);
  const mine = await ann.read('/screens/SALES');
  assert.match(mine, />Refresh data</);
  assert.match(mine, /CUST-ALPHA/);

  // Change.
  const form = await ann.form('cascade_customers', '1'), was = typed(form);
  const name = form.boxes.find((b) => was[b.name].startsWith('Alpha')).name, odd = "O'Neil \\n & <b>";
  const saved = await ann.change('save', form.table, '1', { ...was, [name]: odd }, was);
  assert.equal(saved.done, 'The row was saved.', JSON.stringify(saved));
  assert.equal(typed(await ann.form(form.table, '1'))[name], odd);
  const count = async (who, where = '') => Number((await who.sql(`SELECT COUNT(*) FROM CASCADE_Customers${where}`)).rows[0][0]);
  assert.equal((await ann.sql(`SELECT ${name} FROM CASCADE_Customers WHERE Customer_ID = 1`)).rows[0][0].trimEnd(), odd);
  for (const other of [ben, everybody]) assert.ok(!(await other.read('/screens/SALES')).includes('Neil'));
  assert.match((await ann.change('save', form.table, '1', { ...was, [name]: 'Later' }, was)).error, /changed in another tab/);
  assert.equal((await ann.change('save', form.table, '1', was, was)).done, 'Nothing was different, so nothing was saved.');
  const wide = form.boxes.find((b) => b.name === name).length + 1;
  assert.match((await ann.change('save', form.table, '1', { ...was, [name]: 'x'.repeat(wide) }, { ...was, [name]: odd })).wrong[name], /At most/);

  // Add, with a number that must exist.
  const order = await ann.form('CASCADE_Sales_Orders'), blank = typed(order), link = order.boxes.find((b) => b.parent);
  assert.equal(link.name, 'Customer_ID');
  const full = Object.fromEntries(order.boxes.map((b) => [b.name, blank[b.name] || (!b.required && !b.parent ? '' : b.type === 'D' ? '2026-12-30' : b.type === 'C' ? 'ZZ-1' : '1')]));
  assert.match((await ann.change('add', order.table, '', { ...full, Customer_ID: '99999' }, {})).wrong.Customer_ID, /99999 is not in CASCADE_Customers/);
  const added = await ann.change('add', order.table, '', full, {});
  assert.equal(added.done, 'The row was added.', JSON.stringify(added));
  assert.match(added.id, /^\d+$/);
  assert.equal((await ann.form(order.table, added.id)).boxes.find((b) => b.name === 'Customer_ID').value, '1');
  assert.ok(JSON.parse(await ann.read(`/lists/M1T1G1?value=1`)).edit.ids.includes(added.id), 'the list below the customer has it');
  if (process.env.DOTTALKPP) {
    const need = order.boxes.find((b) => b.required);
    assert.ok(need, 'the rules are there');
    assert.equal((await ann.change('add', order.table, '', { ...full, [need.name]: '' }, {})).wrong[need.name], 'A value is required.');
  }

  // Delete.
  const all = await count(ann);
  assert.equal((await ann.change('delete', form.table, '1')).done, 'The row was deleted.');
  assert.equal(await count(ann), all - 1);
  assert.equal(await count(ben), all);
  assert.match((await ann.change('delete', form.table, '1')).error, /not there any more/);
  assert.match((await ann.change('delete', form.table, '1 OR 1=1')).error, /not there any more/);

  // What visitors type only reads, and what draws the page is not theirs to change.
  for (const sql of ['DELETE FROM CASCADE_Customers', "INSERT INTO CASCADE_Customers (Customer_ID) VALUES (900)"]) assert.ok((await ann.sql(sql)).error, sql);
  assert.match((await ann.form('CASCADE_App_Menu', '1')).error, /can't be changed here/);
  assert.match((await ann.form('nothere', '1')).error, /no table/);
  assert.equal((await ann.post('/rows', { todo: 'drop', table: 'x' })).status, 400);

  // Refresh: hers only.
  await ben.change('delete', form.table, '2');
  assert.equal((await ann.practice('refresh')).done, true);
  assert.equal(await count(ann), all);
  assert.deepEqual(typed(await ann.form(form.table, '1')), was);
  assert.equal(await count(ben), all - 1);
  assert.equal(await count(everybody), all);

  // Several things at once on one copy, with a refresh among them.
  const rush = await Promise.all([ann.read('/screens/SALES'), ann.practice('refresh'), ann.change('delete', form.table, '3'), ann.sql('SELECT COUNT(*) FROM CASCADE_Items'), ann.practice('refresh'), ann.read('/tables/CASCADE_Items')]);
  assert.match(rush[0], /CUST-ALPHA/);
  assert.match(rush[5], /PDU-100/);
  assert.equal(rush[2].done, 'The row was deleted.');
  await ann.practice('refresh');   // the change may have been the last of them
  assert.equal(await count(ann), all);

  // Ended: the copy goes to somebody else, with nothing of hers in it.
  await ann.change('delete', form.table, '1');
  await ann.practice('end');
  assert.match(await ann.read('/screens/SALES'), />Try editing</);
  const cid = visitor(port);
  assert.equal((await cid.practice('begin')).done, true);
  assert.equal(await count(cid), all);
  assert.deepEqual(await original(), before, 'what copies are made from is as it was');
});
