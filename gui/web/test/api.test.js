// @dottalk.file v1
// subsystem: gui
// layer: test
// owns: SQL for programs, /api/sql: its rules, and its answers from a real SQL server
// project: project.x64base.gui
// lane: AIF-215
// owner: member.derald
// status: experimental
//
// The rules run anywhere. The last test needs what live.test.js needs, and is skipped like it.
import assert from 'node:assert/strict';
import { readFile } from 'node:fs/promises';
import path from 'node:path';
import { test } from 'node:test';
import { JdbcType } from '../../../bindings/js/src/index.js';
import { Refusals, answerText, loginOf, readAsked } from '../lib/api.js';
import { get, program, startPage, until } from '../testing/page.js';

const basic = (text) => `Basic ${Buffer.from(text).toString('base64')}`;

test('a login is a member and a token, in Basic authentication', () => {
  assert.deepEqual(loginOf(basic('member.ai.demo:to:ken')), { member: 'member.ai.demo', token: 'to:ken' });
  for (const wrong of [null, '', 'Basic', 'Basic !', 'Bearer abc', basic('member.ai.demo'), basic('member.ai.demo:'), basic(':token'), basic('a:b\nc')]) assert.equal(loginOf(wrong), null, wrong);
});

test('a question is read strictly', () => {
  assert.deepEqual(readAsked({ sql: 'SELECT 1' }), { sql: 'SELECT 1', maxRows: 1000, asText: false });
  assert.deepEqual(readAsked({ sql: 'SELECT 1', maxRows: 5, numbers: 'text' }), { sql: 'SELECT 1', maxRows: 5, asText: true });
  for (const [wrong, why] of [[null, /JSON object/], [[], /JSON object/], [{}, /"sql"/], [{ sql: ' ' }, /"sql"/], [{ sql: 'x', max_rows: 5 }, /"max_rows" is not known/],
                              [{ sql: 'x', maxRows: 0 }, /"maxRows"/], [{ sql: 'x', maxRows: 10_001 }, /"maxRows"/], [{ sql: 'x', maxRows: '5' }, /"maxRows"/], [{ sql: 'x', numbers: 1 }, /"numbers"/]]) {
    assert.match(readAsked(wrong), why);
  }
});

test('every value keeps what it was', () => {
  const values = [
    [JdbcType.BIGINT, 9007199254740993n, '9007199254740993'], [JdbcType.DECIMAL, '-1234567890123456.7890', '-1234567890123456.7890'],
    [JdbcType.INTEGER, 7, '7'], [JdbcType.DOUBLE, 0.1, '0.1'], [JdbcType.BOOLEAN, false, 'false'], [JdbcType.CHAR, 'a "b"\n', '"a \\"b\\"\\n"'],
    [JdbcType.DATE, '2026-12-29', '"2026-12-29"'], [JdbcType.TIMESTAMP_WITH_TIMEZONE, new Date(0), '"1970-01-01T00:00:00.000Z"'],
    [JdbcType.LONGVARBINARY, Buffer.from([0, 255]), '"AP8="'], [JdbcType.CHAR, null, 'null'],
  ];
  const columns = values.map(([jdbcType], i) => ({ name: `c${i}`, typeName: 'T', length: 1, scale: 0, jdbcType }));
  const answer = { columns, rows: [values.map(([, v]) => v)], more: true };
  const text = answerText(answer, false, 3);
  assert.ok(text.includes(`"rows":[[${values.map(([, , out]) => out).join(',')}]],"more":true,"ms":3}`), text);
  assert.deepEqual(JSON.parse(text).columns[0], { name: 'c0', type: 'T', length: 1, decimals: 0 });
  assert.deepEqual(JSON.parse(answerText(answer, true, 3)).rows[0].slice(0, 3), ['9007199254740993', '-1234567890123456.7890', 7]);
  assert.deepEqual(JSON.parse(answerText({ columns, rows: [], more: false }, false, 0)).rows, []);
});

test('refused logins stop before the SQL server turns this computer away', () => {
  let at = 0;
  const refusals = new Refusals(() => at), login = (token) => ({ member: 'm', token });
  refusals.add(login('a'));
  assert.equal(refusals.check(login('a')), 'refused');
  assert.equal(refusals.check(login('b')), 0);
  at = 20_000;
  refusals.add(login('b'));
  refusals.add(login('c'));
  assert.equal(refusals.check(login('d')), 40);
  at = 60_000;
  assert.equal(refusals.check(login('d')), 0);
  assert.equal(refusals.check(login('a')), 0);
  assert.equal(refusals.check(login('b')), 'refused');
});

test('a program asks the real SQL server and gets JSON', { timeout: 300_000, skip: startPage.skip }, async (t) => {
  const { port, scratch } = await startPage(t);
  await until('The web page', () => get(port, '/tables'));
  const token = async (file) => (await readFile(path.join(scratch, 'server', file), 'utf8')).trim();
  const limited = `member.ai.sqldlimited:${await token('token.limited')}`, writer = `member.ai.sqldtest:${await token('token')}`;
  const run = (sql, more) => program(port, limited, { sql, ...more });

  const found = await run("SELECT * FROM CASCADE_Items WHERE SKU = 'PDU-100'");
  assert.equal(found.status, 200, found.text);
  assert.equal(found.headers['cache-control'], 'no-store');
  assert.equal(found.more, false);
  const row = Object.fromEntries(found.columns.map((c, i) => [c.name, found.rows[0][i]]));
  assert.equal(row.SKU, 'PDU-100');
  assert.equal(typeof row.Item_ID, 'number');
  const asText = await run("SELECT Item_ID FROM CASCADE_Items WHERE SKU = 'PDU-100'", { numbers: 'text' });
  assert.equal(asText.rows[0][0], String(row.Item_ID));
  assert.deepEqual((await run('SELECT COUNT(*) FROM CASCADE_Items')).rows, [[18]]);
  const dated = await run('SELECT Order_Date FROM CASCADE_Sales_Orders');
  assert.match(dated.rows?.[0]?.[0] ?? dated.text, /^\d{4}-\d\d-\d\d$/);

  // A long list in parts: each part starts after the last key of the one before.
  const keys = [];
  for (let last = 0, more = true; more;) {
    const part = await run(`SELECT Item_ID FROM CASCADE_Items WHERE Item_ID > ${last} ORDER BY Item_ID`, { maxRows: 7 });
    keys.push(...part.rows.map(([key]) => key));
    last = keys.at(-1);
    more = part.more;
  }
  assert.equal(new Set(keys).size, 18);
  assert.equal(keys.length, 18);

  const levels = (n) => Array.from({ length: n }, (_, i) => `CASCADE_Stock_Levels t${i}`).join(', ');
  const many = await run(`SELECT t0.Stock_ID FROM ${levels(3)}`, { maxRows: 10_000 });
  assert.deepEqual([many.rows?.length, many.more], [10_000, true], many.error);

  // Nobody writes here, whatever the login may do; the rest is refused with its SQLSTATE.
  const wrote = await program(port, writer, { sql: "UPDATE CASCADE_Items SET SKU = 'x'" });
  assert.deepEqual([wrote.status, wrote.state], [400, '25006']);
  const unknown = await run('SELECT SKU FROM ITEMS');
  assert.deepEqual([unknown.status, unknown.state], [400, '42S02']);
  const slow = `SELECT COUNT(*) FROM ${levels(5)} WHERE t0.Stock_ID + t4.Stock_ID < 0`;
  assert.equal((await run(slow)).state, '57014');
  assert.equal((await run(`SELECT * FROM ${levels(6)}`)).state, '53200');

  // Two at once for one member; giving up frees the place.
  const stop = new AbortController();
  const gone = [1, 2].map(() => assert.rejects(program(port, limited, { sql: slow }, { signal: stop.signal }), { name: 'AbortError' }));
  await new Promise((r) => setTimeout(r, 300));
  assert.equal((await run('SELECT COUNT(*) FROM CASCADE_Items')).status, 429);
  assert.equal((await program(port, writer, { sql: 'SELECT COUNT(*) FROM CASCADE_Items' })).status, 200, 'another member is not held up');
  stop.abort();
  await Promise.all(gone);
  await until('A free place', async () => (await run('SELECT COUNT(*) FROM CASCADE_Items')).status === 200);

  // Who may ask, and how.
  const good = { sql: 'SELECT COUNT(*) FROM CASCADE_Items' };
  for (const [headers, status] of [[{ origin: `http://127.0.0.1:${port}` }, 403], [{ 'sec-fetch-site': 'cross-site' }, 403], [{ host: 'example.com' }, 403],
                                   [{ 'content-type': 'text/plain' }, 415], [{ 'content-length': null, 'transfer-encoding': 'chunked' }, 413]]) {
    assert.equal((await program(port, limited, good, { headers })).status, status, JSON.stringify(headers));
  }
  assert.equal((await get(port, '/api/sql')).status, 405);
  assert.equal((await program(port, limited, '{')).status, 400);
  const nobody = await program(port, null, good);
  assert.equal(nobody.status, 401);
  assert.match(nobody.headers['www-authenticate'], /^Basic /);

  // Wrong tokens, many and at once: this computer is not turned away.
  const tries = await Promise.all(Array.from({ length: 4 }, (_, i) => program(port, `member.ai.${i % 2 ? 'sqldlimited' : 'sqldtest'}:wrong${i}`, good)));
  assert.deepEqual(tries.map((r) => r.status).sort(), [401, 401, 401, 429]);
  assert.equal((await program(port, 'member.ai.sqldtest:wrong0', good)).status, 401);
  assert.match((await get(port, '/tables/cascade_items')).body, /PDU-100/);
  for (const secret of [limited, writer]) assert.ok(!found.text.includes(secret.split(':')[1]));
});
