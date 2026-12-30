// @dottalk.file v1
// subsystem: gui
// layer: test
// owns: the public page: its address, who counts as one visitor, and what one may ask for
// project: project.x64base.gui
// lane: AIF-215
// owner: member.derald
// status: experimental
//
// The rules run anywhere. The last test needs what live.test.js needs, and is skipped like it.
import assert from 'node:assert/strict';
import { test } from 'node:test';
import { LIMITS, PUBLIC, Pace, Room, readPublic, visitorOf } from '../lib/public.js';
import { ask, get, program, startPage, until } from '../testing/page.js';

test('without an address nothing is limited', () => {
  assert.equal(PUBLIC, null);
  assert.equal(readPublic(''), null);
  assert.equal(LIMITS.queriesPerMinute, Infinity);
  assert.equal(new Pace(Infinity).take('a'), 0);
  assert.equal(typeof new Room(Infinity, Infinity).enter('a'), 'function');
});

test('an address is https and a name, nothing more', () => {
  assert.deepEqual(readPublic('https://Try.Example.org/'), { origin: 'https://try.example.org', host: 'try.example.org' });
  assert.equal(readPublic('http://127.0.0.1:3021').host, '127.0.0.1:3021');
  for (const wrong of ['try.example.org', 'http://try.example.org', 'https://try.example.org/sql', 'https://a@try.example.org', 'ftp://try.example.org']) {
    assert.throws(() => readPublic(wrong), /UIDEF_WEB_PUBLIC/, wrong);
    assert.throws(() => readPublic(wrong, 'UIDEF_WEB_HOME'), /UIDEF_WEB_HOME/, wrong);
  }
});

test('a visitor is the address the web server in front wrote', () => {
  assert.equal(visitorOf('9.9.9.9, 1.2.3.4'), '1.2.3.4');
  assert.equal(visitorOf('::ffff:1.2.3.4'), '1.2.3.4');
  assert.equal(visitorOf(null), 'unknown');
  const one = visitorOf('2001:db8:0:12::1');
  assert.equal(one, '2001:db8:0:12::/64');
  assert.equal(visitorOf('2001:0db8:0000:0012:ffff:1:2:3'), one);
  assert.notEqual(visitorOf('2001:db8:0:13::1'), one);
  assert.equal(visitorOf('::1'), '0:0:0:0::/64');
});

test('a pace: so many at once, then one at a time as minutes pass', () => {
  let at = 0;
  const pace = new Pace(60, { most: 2, now: () => at });
  for (let i = 0; i < 60; ++i) assert.equal(pace.take('a'), 0);
  assert.equal(pace.take('a'), 1);
  assert.equal(pace.take('b'), 0, 'another visitor is not held up');
  assert.equal(pace.take('c'), 60, 'no room to remember a third');
  at += 1000;
  assert.equal(pace.take('a'), 0);
  assert.equal(pace.take('a'), 1);
  at += 60_000;
  assert.equal(pace.take('c'), 0, 'those who were quiet are forgotten');
});

test('a room: two each, and so many in all', () => {
  const room = new Room(3, 2), leave = room.enter('a');
  assert.equal(typeof room.enter('a'), 'function');
  assert.match(room.enter('a'), /from your address/);
  assert.equal(typeof room.enter('b'), 'function');
  assert.match(room.enter('b'), /Many people/);
  leave();
  leave();
  assert.equal(typeof room.enter('b'), 'function', 'one place came free');
  assert.match(room.enter('c'), /Many people/, 'and only one');
});

test('the built page as a public one', { timeout: 120_000, skip: startPage.skip }, async (t) => {
  const { port, stopServer } = await startPage(t, () => ({ UIDEF_WEB_PUBLIC: 'https://try.example.org' }));
  const at = (who, headers) => ({ host: 'try.example.org', 'x-forwarded-for': who, ...headers });
  const query = (sql, who, headers) => ask(port, sql, { headers: at(who, { origin: 'https://try.example.org', ...headers }) });

  await until('The page', () => get(port, '/sql', at('1.1.1.1')).then((r) => r.status === 200));
  for (const host of [`127.0.0.1:${port}`, 'localhost', 'example.org']) assert.equal((await get(port, '/sql', { host })).status, 403, host);
  assert.equal((await query('SELECT COUNT(*) FROM CASCADE_Items', '1.1.1.1')).rows[0][0], '18');
  for (const origin of ['http://try.example.org', 'https://example.org', `http://127.0.0.1:${port}`]) assert.equal((await query('SELECT 1', '1.1.1.1', { origin })).status, 403, origin);
  assert.equal((await query('x'.repeat(4001), '1.1.1.1')).status, 413);
  assert.equal((await query('SELECT 1', '1.1.1.1', { 'content-length': null, 'transfer-encoding': 'chunked' })).status, 413, 'a body of unknown length');

  assert.equal((await program(port, 'member.ai.x:y', { sql: 'SELECT 1' }, { headers: at('1.1.1.1') })).status, 404, 'no address for programs');

  // 5,000 rows is not a step here, and what goes wrong names no file, port or login.
  const levels = (n) => Array.from({ length: n }, (_, i) => `CASCADE_Stock_Levels t${i}`).join(', ');
  const many = await ask(port, `SELECT t0.Stock_ID FROM ${levels(3)}`, { rows: 5000, headers: at('1.1.1.1', { origin: 'https://try.example.org' }) });
  assert.equal(many.rows.length, 200);

  // Work inside one row: the engine's clock is read between rows, and the SQL server ends
  // the connection. The page says so, and the next visitor is served meanwhile.
  const heavy = `SELECT ${Array.from({ length: 90 }, (_, i) => `SHA256(REPLICATE('x',20000000)) c${i}`).join(',')} FROM CASCADE_Items`;
  const long = query(heavy, '2.2.2.2'), again = query(heavy, '2.2.2.2');
  await new Promise((r) => setTimeout(r, 500));
  assert.equal((await query('SELECT 1', '2.2.2.2')).status, 429, 'two at once from one address');
  const began = performance.now();
  assert.equal((await query('SELECT COUNT(*) FROM CASCADE_Items', '3.3.3.3')).rows[0][0], '18');
  assert.ok(performance.now() - began < 1500, 'another visitor does not wait');
  for (const end of [await long, await again]) assert.match(end.error, /longer than this login may|too much time/);
  assert.equal((await query('SELECT COUNT(*) FROM CASCADE_Items', '2.2.2.2')).rows[0][0], '18');

  const all = await Promise.all(Array.from({ length: 70 }, () => query('', '4.4.4.4')));
  assert.ok(all.every((a) => a.status === 400), 'an empty query costs nothing');
  // Asked until one is refused: a slow computer earns more while it asks, so the count alone proves nothing.
  const allowed = async (pace, together, status) => {
    const start = performance.now();
    for (let sent = 0; sent < 10 * pace; sent += together) {
      const wave = await Promise.all(Array.from({ length: together }, status));
      const no = wave.filter((s) => s === 429).length;
      if (!no) continue;
      const yes = sent + together - no, earned = ((performance.now() - start) / 60_000) * pace;
      assert.ok(yes >= pace && yes <= pace + earned + 1, `${pace} a minute: ${yes} answered, ${earned.toFixed(1)} earned meanwhile`);
      return;
    }
    assert.fail(`${pace} a minute: nothing was refused`);
  };
  await allowed(60, 1, async () => (await query('SELECT COUNT(*) FROM CASCADE_Items', '4.4.4.4')).status);
  await allowed(600, 20, async () => (await get(port, '/sql/run', at('5.5.5.5'))).status);
  assert.equal((await get(port, '/tables', at('6.6.6.6'))).status, 200);

  await stopServer();
  const down = (await get(port, '/tables', at('7.7.7.7'))).body;
  assert.match(down, /The database is not answering right now/);
  assert.ok(!/127\.0\.0\.1:|member\.ai|start_sqld/.test(down), 'the reason stays in the log');
});
