// @dottalk.file v1
// subsystem: bindings
// layer: source
// owns: an XWP connection from Node.js -- connect, log in, SELECT, catalog questions, close
// project: project.x64base.jdbc
// lane: AIF-201
// owner: member.derald
// status: experimental
// @dottalk.contract X64BASE_XWP_V1
//
// The JavaScript twin of include/xwp/xwp_client.hpp: one request at a time, each read up
// to its READY. Calls made while one is running wait their turn, so callers may share a
// client. It asks for a read-only connection; there is no call for transactions yet.
//
//   const db = await connect({ host: '127.0.0.1', port: 8766, database: 'cascade',
//                              member: 'member.ai.cascadeapp', token });
//   const { columns, rows } = await db.query('SELECT * FROM CASCADE_Items', { maxRows: 200 });
//   await db.close();
import net from 'node:net';
import { FrameSplitter, JdbcType, LONG, MAJOR, ProtocolError, ServerError, decode, decodeText, encode } from './frames.js';

const VERSION = '0.1.0';

/**
 * Connects and logs in. Rejects with ServerError (state 28000: login refused, 3D000: no
 * such database), ProtocolError, or the socket's own error.
 * @param {{host?: string, port?: number, database: string, member: string, token: string,
 *          options?: Record<string, string>, clientName?: string, timeoutMs?: number}} to
 */
export async function connect({ host = '127.0.0.1', port = 8766, database, member, token,
                                options = {}, clientName = 'x64base-js', timeoutMs = 60000 }) {
  const client = new Client(host, port, timeoutMs);
  try {
    await client._start({ clientName, clientVersion: VERSION, database, options }, member, token);
  } catch (e) {
    client._drop(e);
    throw e;
  }
  return client;
}

export class Client {
  /** WELCOME: serverName, serverVersion, minor, params (access, max_batch_rows, ...). */
  welcome = null;
  /** AUTH_OK: member, display. */
  account = null;

  #socket; #timeoutMs; #splitter = new FrameSplitter();
  #frames = []; #waiting = null; #failure = null;
  #turn = Promise.resolve();
  #nextStmt = 1;

  constructor(host, port, timeoutMs) {
    this.#timeoutMs = timeoutMs;
    this.#socket = net.connect({ host, port, noDelay: true });
    this.#socket.on('data', (piece) => {
      try { this.#frames.push(...this.#splitter.push(piece)); } catch (e) { this._drop(e); }
      this.#wake();
    });
    this.#socket.on('error', (e) => this._drop(e));
    this.#socket.on('close', () => this._drop(new Error('The server closed the connection')));
  }

  get connected() { return !this.#failure; }

  /**
   * One SELECT. With maxRows, at most that many rows are read and `more` says whether
   * the server had others.
   * @returns {Promise<{columns: object[], rows: any[][], notices: object[], more: boolean, affected: bigint, commandTag: string}>}
   */
  query(sql, { maxRows = 0 } = {}) {
    return this.#inTurn(async () => {
      const id = this.#nextStmt++;
      const result = await this.#ask(encode.query(id, sql, Math.min(maxRows, 5000)));
      while (result.more && (!maxRows || result.rows.length < maxRows)) {
        const next = await this.#ask(encode.fetch(id, maxRows && Math.min(maxRows - result.rows.length, 5000)), result.columns);
        for (const row of next.rows) result.rows.push(row);
        result.notices.push(...next.notices);
        result.more = next.more;
      }
      if (result.more) await this.#ask(encode.close(id));
      return result;
    });
  }

  /** A catalog question (MetaKind). The answer is shaped like a query's. */
  meta(kind, tablePattern = '', columnPattern = '') {
    return this.#inTurn(async () => {
      const id = this.#nextStmt++;
      const result = await this.#ask(encode.meta(id, kind, tablePattern, columnPattern));
      while (result.more) {
        const next = await this.#ask(encode.fetch(id), result.columns);
        for (const row of next.rows) result.rows.push(row);
        result.more = next.more;
      }
      return result;
    });
  }

  /** True when the server still answers. */
  ping() {
    return this.#inTurn(async () => {
      const nonce = Math.floor(Math.random() * 2 ** 32);
      return (await this.#ask(encode.ping(nonce))).nonce === nonce;
    });
  }

  /** Says goodbye after the running call. */
  async close() {
    await this.#inTurn(async () => {
      this.#socket.end(encode.bye());
      this._drop(new Error('This connection was closed'));
    }).catch(() => {});
  }

  /** @private */
  async _start(hello, member, token) {
    this.#send(Buffer.concat([encode.preamble(), encode.hello(hello)]));
    this.welcome = await this.#expect('w');
    if (this.welcome.major !== MAJOR) throw new ProtocolError(`The server speaks XWP ${this.welcome.major}, not ${MAJOR}`);
    this.#send(encode.auth(member, token));
    this.account = await this.#expect('a');
    await this.#expect('z');
  }

  /** @private The first reason wins, and every later call gets it. */
  _drop(why) {
    if (this.#failure) return;
    this.#failure = why;
    if (!this.#socket.writableEnded) this.#socket.destroy();
    this.#wake();
  }

  #inTurn(work) {
    const run = this.#turn.then(async () => {
      try { return await work(); } catch (e) {
        // Only a refused statement leaves the connection in step (section 8, rule 2).
        if (!(e instanceof ServerError) || e.closesConnection) this._drop(e);
        throw e;
      }
    });
    this.#turn = run.catch(() => {});
    return run;
  }

  #send(bytes) {
    if (this.#failure) throw this.#failure;
    this.#socket.write(bytes);
  }

  #wake() { const w = this.#waiting; this.#waiting = null; w?.(); }

  async #frame() {
    // Frames that arrived before the connection ended are still read: an ERROR and the
    // close after it can come together.
    while (!this.#frames.length) {
      if (this.#failure) throw this.#failure;
      await new Promise((resolve, reject) => {
        const timer = setTimeout(() => {
          this.#waiting = null;
          reject(new Error(`The server did not answer within ${this.#timeoutMs / 1000} seconds`));
        }, this.#timeoutMs);
        this.#waiting = () => { clearTimeout(timer); resolve(); };
      });
    }
    return this.#frames.shift();
  }

  async #expect(type) {
    const f = await this.#frame();
    if (f.type === 'e') throw new ServerError(decode('e', f.payload));
    if (f.type !== type) throw new ProtocolError(`The server sent '${f.type}' where '${type}' belongs`);
    return decode(type, f.payload);
  }

  // Sends one request and gathers its answer up to READY (section 6). `columns` are
  // those of the statement a FETCH continues.
  async #ask(request, columns = null) {
    this.#send(request);
    const result = { columns: columns ?? [], rows: [], notices: [], more: false, affected: 0n, commandTag: '' };
    let error = null;
    for (;;) {
      const f = await this.#frame();
      const m = decode(f.type, f.payload, columns);
      switch (f.type) {
        case 'd': columns = result.columns = m.columns; break;
        case 'r':
          for (const row of m.rows) result.rows.push(row);
          if (m.rows.length) await this.#longValues(m.rows.at(-1), columns);
          break;
        case 'n': result.notices.push(m); break;
        case 'c': result.more = m.more; result.affected = m.rowsSent; result.commandTag = m.commandTag; break;
        case 'p': result.nonce = m.nonce; break;
        case 'e':
          error = new ServerError(m);
          if (error.closesConnection) throw error;
          break;
        case 'z':
          if (error) throw error;
          return result;
        default: throw new ProtocolError(`The server sent '${f.type}' in the middle of an answer`);
      }
    }
  }

  async #longValues(row, columns) {
    for (let i = 0; i < row.length; ++i) {
      if (row[i] !== LONG) continue;
      const pieces = [];
      for (;;) {
        const chunk = await this.#expect('l');
        if (chunk.column !== i) throw new ProtocolError(`The server sent a piece of column ${chunk.column} where column ${i} belongs`);
        pieces.push(chunk.data);
        if (chunk.last) break;
      }
      const whole = Buffer.concat(pieces);   // joined first: a piece can end inside a character
      row[i] = columns[i].jdbcType === JdbcType.LONGVARBINARY ? whole : decodeText(whole);
    }
  }
}
