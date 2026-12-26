// @dottalk.file v1
// subsystem: bindings
// layer: test
// owns: client.js against a scripted server that replays the golden conversations
// project: project.x64base.jdbc
// lane: AIF-201
// owner: member.derald
// status: experimental
import assert from 'node:assert/strict';
import net from 'node:net';
import { test } from 'node:test';
import { MetaKind, ProtocolError, ServerError, connect } from '../src/index.js';
import { encode } from '../src/frames.js';
import { goldenFrames } from './golden.js';

const golden = goldenFrames();
const from = (section, ...picks) => {
  const list = golden.filter((f) => f.section === section && !f.fromClient);
  return Buffer.concat((picks.length ? picks.map((i) => list[i]) : list).map((f) => f.bytes));
};
const LOGIN = [from(1, 0), from(1, 1, 2)];              // WELCOME; AUTH_OK, READY
const FIRST = from(2, 0, 1, 2, 3), SECOND = from(2, 4, 5, 6, 7, 8);
const READY = from(1, 2);

/** Answers the nth message with the nth reply, then, with `hangUp`, closes. Keeps what it was sent. */
async function scripted(t, replies, { hangUp = false } = {}) {
  const got = [], sockets = [];
  const server = net.createServer((socket) => {
    let held = Buffer.alloc(0), preamble = false, next = 0;
    sockets.push(socket);
    socket.on('error', () => {});
    socket.on('data', (piece) => {
      held = Buffer.concat([held, piece]);
      if (!preamble && held.length >= 8) { preamble = true; held = held.subarray(8); }
      while (preamble && held.length >= 5 && held.length >= 1 + held.readUInt32BE(1)) {
        const size = 1 + held.readUInt32BE(1);
        got.push(Buffer.from(held.subarray(0, size)));
        held = held.subarray(size);
        if (next < replies.length) socket.write(replies[next++]);
        if (next === replies.length && hangUp) socket.end();
      }
    });
  });
  await new Promise((up) => server.listen(0, '127.0.0.1', up));
  t.after(() => { server.close(); sockets.forEach((s) => s.destroy()); });
  const to = { port: server.address().port, database: 'cascade', member: 'member.ai.regression', token: 'tok-example', timeoutMs: 2000 };
  return { to, got };
}

test('logs in, reads every batch and joins a long value', async (t) => {
  const { to, got } = await scripted(t, [...LOGIN, FIRST, SECOND]);
  const db = await connect(to);
  assert.equal(db.account.member, 'member.ai.regression');
  const { rows, more, columns } = await db.query('SELECT * FROM T_DEMO');
  assert.equal(columns.length, 9);
  assert.deepEqual(rows.map((r) => r[1]), ['Ada', '', 'Grace']);
  assert.equal(rows[2][8], 'x64base memo text that is long enough to travel in two chunks.');
  assert.equal(more, false);
  await db.close();
  assert.equal(got.map((b) => String.fromCharCode(b[0])).slice(0, 4).join(''), 'HAQF');
});

test('maxRows stops early and closes the statement on the server', async (t) => {
  const { to, got } = await scripted(t, [...LOGIN, FIRST, READY]);
  const db = await connect(to);
  const { rows, more } = await db.query('SELECT * FROM T_DEMO', { maxRows: 2 });
  assert.equal(rows.length, 2);
  assert.equal(more, true);
  assert.deepEqual(got.slice(2), [encode.query(1, 'SELECT * FROM T_DEMO', 2), encode.close(1)]);
  await db.close();
});

test('a refused statement leaves the connection usable, and calls take turns', async (t) => {
  const refused = from(5, 0, 1);
  const { to } = await scripted(t, [...LOGIN, refused, FIRST, SECOND]);
  const db = await connect(to);
  const [bad, good] = await Promise.allSettled([db.query('SELECT nonsense'), db.query('SELECT * FROM T_DEMO')]);
  assert.ok(bad.reason instanceof ServerError);
  assert.equal(bad.reason.state, '25006');
  assert.equal(good.value.rows.length, 3);
  assert.ok(db.connected);
  await db.close();
  assert.equal(db.connected, false);
  await assert.rejects(db.query('SELECT 1'), /was closed/);
});

test('a refused login says so, even when the server closes at once', async (t) => {
  const { to } = await scripted(t, [LOGIN[0], from(6, 0)], { hangUp: true });
  await assert.rejects(connect(to), (e) => e instanceof ServerError && e.state === '28000');
});

test('a server that goes away or falls silent ends the wait', async (t) => {
  const gone = await scripted(t, [...LOGIN, FIRST.subarray(0, 100)], { hangUp: true });
  const a = await connect(gone.to);
  await assert.rejects(a.query('SELECT * FROM T_DEMO'), /closed the connection/);
  assert.equal(a.connected, false);
  const silent = await scripted(t, LOGIN);
  const b = await connect({ ...silent.to, timeoutMs: 100 });
  await assert.rejects(b.meta(MetaKind.Tables), /did not answer within/);
  await assert.rejects(b.ping(), /did not answer within/);
});

test('something that is not an XWP server is refused', async (t) => {
  const { to } = await scripted(t, [Buffer.from('HTTP/1.1 400 Bad Request\r\n\r\n')]);
  await assert.rejects(connect(to), ProtocolError);
});
