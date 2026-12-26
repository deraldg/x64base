// @dottalk.file v1
// subsystem: bindings
// layer: test
// owns: every golden frame against frames.js, and what a damaged frame does
// project: project.x64base.jdbc
// lane: AIF-201
// owner: member.derald
// status: experimental
import assert from 'node:assert/strict';
import { test } from 'node:test';
import { FrameSplitter, LONG, ProtocolError, decode, encode } from '../src/frames.js';
import { goldenFrames } from './golden.js';

const golden = goldenFrames();
const sent = golden.filter((f) => f.fromClient);
const received = golden.filter((f) => !f.fromClient);
const SESSION = 0x101, KEY = 0x0123456789ABCDEFn;
const hello = (options, minor = 0) =>
  encode.hello({ minor, clientName: 'x64base-jdbc', clientVersion: '0.1.0', database: 'cascade', options });

test('client frames match the golden ones, byte for byte', () => {
  // Statement text and numbers are read back out of the golden frame, so this proves the
  // layout: field order, widths, lengths. The fixed calls below prove the values too.
  for (const { name, bytes } of sent) {
    const p = bytes.subarray(5);
    const text = (at) => p.toString('utf8', at + 4, at + 4 + p.readUInt32BE(at));
    const after = (at) => at + 4 + p.readUInt32BE(at);
    let mine;
    if (name.endsWith('preamble')) mine = encode.preamble(1, bytes.readUInt16BE(6));
    else switch (String.fromCharCode(bytes[0])) {
      case 'H': {
        const v = after(4), db = after(v), options = {};
        let at = after(db) + 2;
        for (let n = p.readUInt16BE(at - 2); n > 0; --n) { options[text(at)] = text(after(at)); at = after(after(at)); }
        mine = encode.hello({ major: p.readUInt16BE(0), minor: p.readUInt16BE(2), clientName: text(4), clientVersion: text(v), database: text(db), options });
        break;
      }
      case 'A': mine = encode.auth(text(0), text(after(0))); break;
      case 'Q': mine = encode.query(p.readUInt32BE(0), text(4), p.readUInt32BE(after(4)), p.readUInt32BE(after(4) + 4)); break;
      case 'F': mine = encode.fetch(p.readUInt32BE(0), p.readUInt32BE(4)); break;
      case 'C': mine = encode.close(p.readUInt32BE(0)); break;
      case 'M': mine = encode.meta(p.readUInt32BE(0), p[4], text(5), text(after(5))); break;
      case 'P': mine = encode.ping(p.readUInt32BE(0)); break;
      case 'K': mine = encode.cancel(SESSION, KEY); break;
      case 'T': mine = encode.txn(p[0]); break;
      case 'X': mine = encode.bye(); break;
      default: assert.fail(`no encoder for ${name}`);
    }
    assert.deepEqual(mine, bytes, name);
  }
  const first = (name) => sent.find((f) => f.name === name).bytes;
  assert.deepEqual(encode.preamble(1, 0), first('preamble'));
  assert.deepEqual(hello({ blank_as_null: '0', fetch_size: '500' }), first('HELLO'));
  assert.deepEqual(encode.auth('member.ai.regression', 'tok-example'), first('AUTH'));
  assert.deepEqual(encode.query(1, 'SELECT * FROM T_DEMO', 2), first('QUERY'));
});

test('server frames decode, and survive arriving one byte at a time', () => {
  const stream = Buffer.concat(received.map((f) => f.bytes));
  const splitter = new FrameSplitter(), whole = [];
  for (const byte of stream) whole.push(...splitter.push(Buffer.of(byte)));
  assert.equal(whole.length, received.length);
  let columns;
  whole.forEach((f, i) => {
    assert.equal(f.type.charCodeAt(0), received[i].bytes[0]);
    const m = decode(f.type, f.payload, columns);
    if (f.type === 'd') columns = m.columns;
  });
  assert.deepEqual(new FrameSplitter().push(stream), whole);
});

test('values come out as the file describes them', () => {
  const read = (name, nth = 0, columns) => {
    const { bytes } = received.filter((f) => f.name === name)[nth];
    return decode(String.fromCharCode(bytes[0]), bytes.subarray(5), columns);
  };
  const welcome = read('WELCOME');
  assert.equal(welcome.serverName, 'x64base_sqld');
  assert.equal(welcome.sessionId, SESSION);
  assert.equal(welcome.cancelKey, KEY);
  assert.equal(welcome.params.max_batch_rows, '5000');
  assert.deepEqual(read('AUTH_OK'), { member: 'member.ai.regression', display: 'Regression runner' });
  const { columns } = read('ROW_DESC');
  assert.equal(columns.map((c) => c.x64Type).join(''), 'ICNNBLDTM');
  const when = new Date('2026-12-12T21:30:00Z');
  assert.deepEqual(read('ROWS', 0, columns).rows, [
    [1, 'Ada', 12n, '12.50', 0.25, true, '2026-12-12', when, 'short note'],
    [2, '', null, '-3.00', 1, false, '1970-01-01', new Date(0), ''],
  ]);
  assert.deepEqual(read('ROWS', 1, columns).rows, [[3, 'Grace', 7n, '0.05', 2.5, true, '2026-12-12', when, LONG]]);
  assert.equal(read('AUTH failure').state, '28000');
});

test('a damaged frame is refused, never half read', () => {
  let columns;
  for (const { name, bytes } of received) {
    const type = String.fromCharCode(bytes[0]), payload = bytes.subarray(5);
    if (type === 'd') ({ columns } = decode(type, payload));
    for (let n = 0; n < payload.length; ++n) {
      assert.throws(() => decode(type, payload.subarray(0, n), columns), ProtocolError, `${name} cut at ${n}`);
    }
    assert.throws(() => decode(type, Buffer.concat([payload, Buffer.of(0)]), columns), ProtocolError, `${name} plus a byte`);
  }
  assert.throws(() => decode('?', Buffer.alloc(0)), ProtocolError);
  assert.throws(() => new FrameSplitter().push(Buffer.from('7affffffff', 'hex')), ProtocolError);
  assert.throws(() => decode('a', Buffer.from('00000001ff00000000', 'hex')), ProtocolError);
  assert.throws(() => encode.query(1, 'a\0b'), TypeError);
});
