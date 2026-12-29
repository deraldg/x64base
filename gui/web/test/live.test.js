// @dottalk.file v1
// subsystem: gui
// layer: test
// owns: the built page against a real SQL server, both started here and stopped again
// project: project.x64base.gui
// lane: AIF-201, AIF-215
// owner: member.derald
// status: experimental
//
// Skipped unless SQLD_TEST_HOST and X64BASE_SQLD name the two built programs, and it
// needs `npm run build` first. The server reads a scratch copy of the Cascade tables on
// a port of its own; the house server, its catalog and port 3020 are not touched.
import assert from 'node:assert/strict';
import { readFile } from 'node:fs/promises';
import path from 'node:path';
import { test } from 'node:test';
import { ask, get, startPage, until } from '../testing/page.js';

test('the page shows the menu, every designed screen and every Cascade table, and answers SQL', { timeout: 300_000, skip: startPage.skip }, async (t) => {
  const { port, scratch } = await startPage(t);
  const home = await until('The web page', () => get(port, '/tables'));

  assert.equal(home.status, 200);
  for (const name of ['File', 'Edit', 'View', 'Help']) assert.match(home.body, new RegExp(`aria-label="Menu".*<u>${name[0]}</u>${name.slice(1)}`, 's'));
  const token = (await readFile(path.join(scratch, 'server/token'), 'utf8')).trim();
  assert.ok(token && !home.body.includes(token), 'the token stays out of the page');

  const listed = [...new Set([...home.body.matchAll(/href="\/tables\/([^"]+)"/g)].map((m) => m[1]))];
  assert.equal(listed.length, 46);
  for (const table of listed) {
    const { status, body } = await get(port, `/tables/${table}`);
    assert.equal(status, 200, table);
    assert.match(body, /role="grid"/, table);
    assert.ok(!body.includes(token), table);
  }
  const items = (await get(port, '/tables/cascade_items')).body;
  assert.match(items, /PDU-100/);
  assert.match((await get(port, '/tables/nothere')).body, /The database has no table nothere\./);

  // The page starts where the app does, and every tab of its screens draws a list.
  assert.equal((await get(port, '/')).location, '/screens/CUSTOMERS');
  const customers = (await get(port, '/screens/SALES')).body;
  assert.match(customers, /CUST-ALPHA/);
  assert.match(customers, /SO-260001/, 'the orders of the first customer are below');
  const opened = new Set();
  const open = async (id) => {
    if (opened.has(id)) return;
    opened.add(id);
    const { status, body } = await get(port, `/screens/${id}`);
    assert.equal(status, 200, id);
    assert.match(body, /role="grid"/, id);
    assert.ok(!body.includes('role="alert"') && !body.includes(token), id);
    for (const [, next] of body.matchAll(/href="\/screens\/([^"]+)"/g)) await open(next);
  };
  await open('CUSTOMERS');
  assert.equal(opened.size, 33);   // 8 screens, 16 lists and 9 reports
  const list = async (asked) => JSON.parse((await get(port, `/lists/${asked}`)).body);
  assert.deepEqual((await list('M1T1G1?value=3')).keys, { SO_ID: ['3'] });
  assert.equal((await list('M1T1G1?value=99999')).total, 0);
  assert.equal((await list('M1T1G1?value=')).total, 0);
  assert.match((await list(`M1T1G1?value=${encodeURIComponent('3 OR 1=1')}`)).error, /can't be read by Customer_ID/);
  assert.match((await list('NOPE')).error, /There is no list NOPE/);
  assert.match((await get(port, '/screens/NOPE')).body, /There is no screen NOPE\./);
  assert.equal((await get(port, '/lists/M1T1G0', { host: 'example.com' })).status, 403);
  assert.equal((await get(port, '/', { host: 'example.com' })).status, 403);

  // The SQL page. Its login is held to 2 seconds and 128 MB.
  const limited = (await readFile(path.join(scratch, 'server/token.limited'), 'utf8')).trim();
  const box = (await get(port, '/sql')).body;
  assert.match(box, /<textarea/);
  assert.ok(limited && !box.includes(limited) && !box.includes(token), 'neither token is in the page');
  assert.match(home.body, /href="\/sql"/);
  assert.match(home.body, /<html[^>]* style="--paper-light:#ffffff;[^"]*--on-mark-dark:#[0-9a-f]{6}"[^>]* data-stripe="3"/, 'the colors are the theme\'s');
  assert.match((await get(port, '/tables', { cookie: 'x64base-web.theme=FOXPRO' })).body, /<html[^>]* data-stripe="1"/, 'or those of the theme the reader picked');
  assert.match((await get(port, '/tables', { cookie: 'x64base-web.theme=%3Cb%3E' })).body, /<html[^>]* data-stripe="3"/);

  const found = await ask(port, "SELECT Item_ID, SKU FROM CASCADE_Items WHERE SKU = 'PDU-100'");
  assert.deepEqual(found.columns.map((c) => [c.name, c.right]), [['Item_ID', true], ['SKU', false]]);
  assert.equal(found.rows.length, 1);
  assert.equal(found.rows[0][1].trimEnd(), 'PDU-100');
  assert.equal(found.total, 1);
  const { fields } = JSON.parse((await get(port, '/sql/fields/cascade_items')).body);
  assert.deepEqual(fields.slice(0, 2), [{ name: 'Item_ID', type: 'N(20)' }, { name: 'SKU', type: 'C(14)' }]);
  assert.match(JSON.parse((await get(port, '/sql/fields/nothere')).body).error, /no table nothere/);

  const levels = (n) => Array.from({ length: n }, (_, i) => `CASCADE_Stock_Levels t${i}`).join(', ');
  for (const [asked, shown] of [[200, 200], [1000, 1000], [7, 200], ['all', 200]]) {
    const some = await ask(port, `SELECT t0.Stock_ID, t1.Stock_ID FROM ${levels(3)}`, { rows: asked });
    assert.deepEqual([some.rows?.length, some.total, some.columns?.length], [shown, null, 2], some.error);
  }

  assert.equal((await ask(port, "UPDATE CASCADE_Items SET SKU = 'x'")).state, '25006');
  assert.equal((await ask(port, 'DROP TABLE CASCADE_Items')).rows, undefined);
  assert.ok((await ask(port, 'SELECT Nothing FROM CASCADE_Items')).error);
  assert.match((await ask(port, 'SELECT SKU FROM ITEMS')).error, /^The database has no table ITEMS\./);
  assert.equal((await ask(port, '  ')).status, 400);
  assert.equal((await ask(port, 'x'.repeat(100_001))).status, 413);
  for (const headers of [{ origin: 'http://example.com' }, { origin: 'null' }, { origin: '' }, { host: 'example.com', origin: 'http://example.com' }]) {
    assert.equal((await ask(port, 'SELECT SKU FROM CASCADE_Items', { headers })).status, 403, JSON.stringify(headers));
  }
  assert.equal((await get(port, '/sql/run')).status, 405);

  const count = 'SELECT COUNT(*) FROM CASCADE_Items', slow = `SELECT COUNT(*) FROM ${levels(5)} WHERE t0.Stock_ID + t4.Stock_ID < 0`;   // 14 million combinations, a few at a time
  const works = async (after) => assert.deepEqual((await ask(port, count)).rows, [['18']], after);
  const late = await ask(port, slow);
  assert.equal(late.state, '57014', late.error);
  assert.match(late.error, /longer than this login may/);
  await works('after the time limit');
  const big = await ask(port, `SELECT * FROM ${levels(6)}`);
  assert.equal(big.state, '53200', big.error);
  assert.match(big.error, /128 MB/);
  await works('after the memory limit');
  const stop = new AbortController(), began = performance.now();
  const stopped = assert.rejects(ask(port, slow, { signal: stop.signal }), { name: 'AbortError' });
  setTimeout(() => stop.abort(), 300);
  await stopped;
  await works('after Stop');
  assert.ok(performance.now() - began < 1800, 'Stop ended it before the 2-second limit did');
  assert.match((await get(port, '/tables/cascade_items')).body, /PDU-100/);
});
