// @dottalk.file v1
// subsystem: bindings
// layer: source
// owns: XWP frames in JavaScript -- the bytes of every message, and values as JavaScript values
// project: project.x64base.jdbc
// lane: AIF-201
// owner: member.derald
// status: experimental
// @dottalk.contract X64BASE_XWP_V1
//
// Written from docs/contracts/X64BASE_XWP_V1.md (section numbers below are its) and
// checked against its golden frames, X64BASE_XWP_V1_VECTORS.txt, by test/vectors.test.js.
// No sockets here; client.js has those.

export const MAJOR = 1;
export const MINOR = 5;
export const MAX_FRAME = 16777216;

/** META kinds (7.7). Kind 5 is reserved. */
export const MetaKind = Object.freeze({
  Tables: 1, Columns: 2, PrimaryKeys: 3, Indexes: 4, Display: 6, ImportedKeys: 7, UniqueKeys: 8,
});

/** The peer broke the protocol (section 9). The connection is of no more use. */
export class ProtocolError extends Error {
  constructor(message) { super(message); this.name = 'ProtocolError'; this.state = '08P01'; }
}

/** The server answered ERROR (section 8). `state` is the SQLSTATE; grade that, never the text. */
export class ServerError extends Error {
  constructor({ stmtId, state, vendorCode, message, detail }) {
    super(detail ? `${message} (${detail})` : message);
    this.name = 'ServerError';
    Object.assign(this, { stmtId, state, vendorCode, detail });
  }
  /** Section 8, rule 3: the server closes after these, with no READY. */
  get closesConnection() { return /^(08|28)/.test(this.state) || this.state === '57P01'; }
}

// ---- writing ---------------------------------------------------------------

const u8 = (v) => Buffer.of(v);
const u16 = (v) => { const b = Buffer.alloc(2); b.writeUInt16BE(v); return b; };
const u32 = (v) => { const b = Buffer.alloc(4); b.writeUInt32BE(v); return b; };
const u64 = (v) => { const b = Buffer.alloc(8); b.writeBigUInt64BE(BigInt(v)); return b; };

function str(text) {
  const value = String(text);
  if (value.includes('\0')) throw new TypeError('XWP text cannot hold a NUL character');
  if (!value.isWellFormed()) throw new TypeError('XWP text must be valid Unicode');
  const raw = Buffer.from(value, 'utf8');
  return Buffer.concat([u32(raw.length), raw]);
}

const kv = (pairs) => {
  const list = Object.entries(pairs);
  return Buffer.concat([u16(list.length), ...list.flatMap(([k, v]) => [str(k), str(v)])]);
};

function frame(type, ...parts) {
  const length = parts.reduce((n, p) => n + p.length, 4);
  if (length > MAX_FRAME) throw new RangeError(`An XWP message holds at most ${MAX_FRAME} bytes`);
  return Buffer.concat([Buffer.from(type, 'ascii'), u32(length), ...parts]);
}

/** The messages a client sends (section 5, C -> S). */
export const encode = {
  preamble: (major = MAJOR, minor = MINOR) => Buffer.concat([Buffer.from('XWP\0', 'latin1'), u16(major), u16(minor)]),
  hello: ({ major = MAJOR, minor = MINOR, clientName, clientVersion, database, options = {} }) =>
    frame('H', u16(major), u16(minor), str(clientName), str(clientVersion), str(database), kv(options)),
  auth: (member, token) => frame('A', str(member), str(token)),
  query: (stmtId, sql, fetchSize = 0, maxRows = 0) => frame('Q', u32(stmtId), str(sql), u32(fetchSize), u32(maxRows)),
  fetch: (stmtId, count = 0) => frame('F', u32(stmtId), u32(count)),
  close: (stmtId) => frame('C', u32(stmtId)),
  meta: (stmtId, kind, tablePattern = '', columnPattern = '') =>
    frame('M', u32(stmtId), u8(kind), str(tablePattern), str(columnPattern)),
  ping: (nonce) => frame('P', u32(nonce)),
  cancel: (sessionId, cancelKey) => frame('K', u32(sessionId), u64(cancelKey)),
  txn: (op) => frame('T', u8(op)),
  bye: () => frame('X'),
};

// ---- reading ---------------------------------------------------------------

const utf8 = new TextDecoder('utf-8', { fatal: true, ignoreBOM: true });

export function decodeText(bytes) {
  try { return utf8.decode(bytes); } catch { throw new ProtocolError('The server sent text that is not UTF-8'); }
}

class Reader {
  constructor(payload) { this.b = payload; this.at = 0; }
  take(n) {
    if (this.at + n > this.b.length) throw new ProtocolError(`A message from the server is cut short at byte ${this.at}`);
    this.at += n;
    return this.at - n;
  }
  u8() { return this.b.readUInt8(this.take(1)); }
  u16() { return this.b.readUInt16BE(this.take(2)); }
  u32() { return this.b.readUInt32BE(this.take(4)); }
  u64() { return this.b.readBigUInt64BE(this.take(8)); }
  i32() { return this.b.readInt32BE(this.take(4)); }
  i64() { return this.b.readBigInt64BE(this.take(8)); }
  f64() { return this.b.readDoubleBE(this.take(8)); }
  ascii(n) { const at = this.take(n); return this.b.toString('latin1', at, at + n); }
  bytes() { const n = this.u32(), at = this.take(n); return this.b.subarray(at, at + n); }
  str() { return decodeText(this.bytes()); }
  kv() {
    const out = {};
    for (let n = this.u16(); n > 0; --n) { const key = this.str(); out[key] = this.str(); }
    return out;
  }
  end() { if (this.at !== this.b.length) throw new ProtocolError(`A message from the server has ${this.b.length - this.at} bytes too many`); }
}

/** java.sql.Types codes the server uses (10.1). */
export const JdbcType = Object.freeze({
  CHAR: 1, VARCHAR: 12, LONGVARCHAR: -1, LONGVARBINARY: -4, BIGINT: -5, INTEGER: 4,
  DECIMAL: 3, DOUBLE: 8, BOOLEAN: 16, DATE: 91, TIMESTAMP_WITH_TIMEZONE: 2014,
});

/** A cell whose value follows in LONG_CHUNK frames (7.6). client.js puts the value in its place. */
export const LONG = Symbol('LONG');

function instant(ms, what) {
  const d = new Date(ms);
  if (Number.isNaN(d.getTime())) throw new ProtocolError(`The server sent a ${what} out of range`);
  return d;
}

// Section 10.1, and what each becomes here: BIGINT a BigInt (it can pass 2^53), DECIMAL
// its exact text, DATE 'YYYY-MM-DD' (a day, so no time zone can move it), TIMESTAMP a
// Date, binary a Buffer.
function value(r, type) {
  switch (type) {
    case JdbcType.CHAR: case JdbcType.VARCHAR: case JdbcType.LONGVARCHAR: case JdbcType.DECIMAL: return r.str();
    case JdbcType.BIGINT: return r.i64();
    case JdbcType.INTEGER: return r.i32();
    case JdbcType.DOUBLE: return r.f64();
    case JdbcType.BOOLEAN: return r.u8() !== 0;
    case JdbcType.DATE: return instant(r.i32() * 86400000, 'date').toISOString().replace(/T.*/, '');
    case JdbcType.TIMESTAMP_WITH_TIMEZONE: return instant(Number(r.i64()), 'time');
    case JdbcType.LONGVARBINARY: return Buffer.from(r.bytes());
    default: throw new ProtocolError(`The server sent a value of unknown type ${type}`);
  }
}

/** The messages a server sends (section 5, S -> C). ROWS needs the columns of its ROW_DESC. */
const decoders = {
  w: (r) => ({
    major: r.u16(), minor: r.u16(), serverName: r.str(), serverVersion: r.str(),
    sessionId: r.u32(), cancelKey: r.u64(), capabilities: r.u32(), params: r.kv(),
  }),
  a: (r) => ({ member: r.str(), display: r.str() }),
  d: (r) => {
    const stmtId = r.u32(), columns = [];
    for (let n = r.u16(); n > 0; --n) {
      columns.push({
        name: r.str(), table: r.str(), x64Type: r.ascii(1), length: r.u32(), scale: r.u16(),
        nullable: r.u8() !== 0, jdbcType: r.i32(), typeName: r.str(),
      });
    }
    return { stmtId, columns };
  },
  r: (r, columns) => {
    if (!columns) throw new ProtocolError('The server sent rows before saying what their columns are');
    const stmtId = r.u32(), rows = [];
    let long = false;
    for (let n = r.u16(); n > 0; --n) {
      if (long) throw new ProtocolError('The server sent a row after a long value');
      rows.push(columns.map((c) => {
        const tag = r.u8();
        if (tag === 0) return null;
        if (tag === 1) return value(r, c.jdbcType);
        if (tag === 2) { long = true; return LONG; }
        throw new ProtocolError(`The server sent a value with unknown tag ${tag}`);
      }));
    }
    return { stmtId, rows };
  },
  l: (r) => ({ stmtId: r.u32(), column: r.u16(), totalLength: r.u64(), last: r.u8() !== 0, data: r.bytes() }),
  c: (r) => ({ stmtId: r.u32(), rowsSent: r.u64(), more: r.u8() !== 0, commandTag: r.str() }),
  n: (r) => ({ stmtId: r.u32(), state: r.ascii(5), message: r.str(), detail: r.str() }),
  e: (r) => ({ stmtId: r.u32(), state: r.ascii(5), vendorCode: r.i32(), message: r.str(), detail: r.str() }),
  p: (r) => ({ nonce: r.u32() }),
  z: (r) => ({ state: r.ascii(1) }),
};

export function decode(type, payload, columns) {
  if (!Object.hasOwn(decoders, type)) throw new ProtocolError(`The server sent an unknown message '${type}'`);
  const r = new Reader(payload), message = decoders[type](r, columns);
  r.end();
  return message;
}

/** Cuts a byte stream into frames, whatever the sizes of the pieces it arrives in. */
export class FrameSplitter {
  #pieces = [];
  #held = 0;
  /** Adds a piece and returns the frames it completes: [{ type, payload }]. */
  push(piece) {
    this.#pieces.push(piece);
    this.#held += piece.length;
    const out = [];
    while (this.#held >= 5) {
      const head = this.#peek(5);
      const length = head.readUInt32BE(1);
      if (length < 4 || length > MAX_FRAME) throw new ProtocolError(`The server sent a message of impossible length ${length}`);
      if (this.#held < 1 + length) break;
      const whole = this.#peek(1 + length);
      out.push({ type: String.fromCharCode(whole[0]), payload: whole.subarray(5, 1 + length) });
      this.#pieces = [this.#pieces[0].subarray(1 + length), ...this.#pieces.slice(1)];
      this.#held -= 1 + length;
    }
    return out;
  }
  // The first n bytes as one piece. Joins only when they span pieces.
  #peek(n) {
    if (this.#pieces[0].length < n) this.#pieces = [Buffer.concat(this.#pieces)];
    return this.#pieces[0];
  }
}
