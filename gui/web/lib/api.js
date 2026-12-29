// @dottalk.file v1
// subsystem: gui
// layer: source
// owns: SQL for programs: who asks, what was asked, and the answer as JSON
// project: project.x64base.gui
// lane: AIF-215
// owner: member.derald
// status: experimental
//
// A program logs in as itself, so the SQL server holds it to its own permissions and
// member_limits. Each question gets a connection of its own: a revoked token or a changed
// limit counts from the next one, and nobody waits for somebody else's query.
import { createHash } from 'node:crypto';
import { JdbcType } from '../../../bindings/js/src/index.js';

/** `atOnce` of the SQL server's 16 connections, `each` for one member. */
export const API = { rows: 1000, mostRows: 10_000, queryBytes: 100_000, answerBytes: 32 * 1024 * 1024, atOnce: 4, each: 2 };

/** The member and token in an Authorization header (Basic, RFC 7617), or null. */
export function loginOf(header) {
  const [, coded] = /^Basic +([A-Za-z0-9+/]+=*) *$/i.exec(header ?? '') ?? [];
  const [, member, token] = /^([^:]+):(.+)$/.exec(Buffer.from(coded ?? '', 'base64').toString('utf8')) ?? [];
  return token && !/[\0-\x1f]/.test(member + token) ? { member, token } : null;
}

/** What was asked, { sql, maxRows, asText }, or a sentence saying what is wrong with it. */
export function readAsked(asked) {
  if (!asked || typeof asked !== 'object' || Array.isArray(asked)) return 'Send a JSON object, for example {"sql": "SELECT ..."}.';
  const { sql, maxRows = API.rows, numbers = 'number', ...others } = asked;
  const [unknown] = Object.keys(others);
  if (unknown !== undefined) return `"${unknown}" is not known here. Use "sql", "maxRows" and "numbers".`;
  if (typeof sql !== 'string' || !sql.trim()) return '"sql" must hold a query.';
  if (!Number.isInteger(maxRows) || maxRows < 1 || maxRows > API.mostRows) return `"maxRows" must be a whole number from 1 to ${API.mostRows}.`;
  if (numbers !== 'number' && numbers !== 'text') return '"numbers" must be "number" or "text".';
  return { sql, maxRows, asText: numbers === 'text' };
}

/** One value as JSON. A BIGINT and a DECIMAL (exact text, a JSON number as it stands) keep every digit. */
function cell(v, { jdbcType }, asText) {
  if (v === null) return 'null';
  if (jdbcType === JdbcType.BIGINT || jdbcType === JdbcType.DECIMAL) return asText ? `"${v}"` : `${v}`;
  if (v instanceof Uint8Array) return `"${Buffer.from(v).toString('base64')}"`;
  return JSON.stringify(v);   // a Date becomes its UTC time
}

/** The body of an answer, from what Client.query() gave. */
export function answerText({ columns, rows, more }, asText, ms) {
  const heads = columns.map((c) => ({ name: c.name, type: c.typeName, length: c.length, decimals: c.scale }));
  const lines = rows.map((row) => `[${row.map((v, i) => cell(v, columns[i], asText)).join(',')}]`);
  return `{"columns":${JSON.stringify(heads)},"rows":[${lines.join(',')}],"more":${more},"ms":${ms}}`;
}

/**
 * Refused logins. After five from one address in a minute the SQL server turns that whole
 * address away, and here that is this computer: the web page and the desktop app too. So
 * a login that was refused is refused here for a minute, and after three no other new one
 * is tried until the oldest is a minute past.
 */
export class Refusals {
  #now; #at = new Map();   // digest of a login -> when it was refused
  constructor(now = () => performance.now()) { this.#now = now; }
  #key({ member, token }) { return createHash('sha256').update(`${member}\0${token}`).digest('hex'); }
  /** 'refused', the seconds to wait, or 0: go ahead. */
  check(login) {
    const now = this.#now();
    for (const [key, at] of this.#at) if (now - at >= 60_000) this.#at.delete(key);
    if (this.#at.has(this.#key(login))) return 'refused';
    return this.#at.size < 3 ? 0 : Math.ceil((60_000 - (now - Math.min(...this.#at.values()))) / 1000);
  }
  add(login) { this.#at.set(this.#key(login), this.#now()); }
}
