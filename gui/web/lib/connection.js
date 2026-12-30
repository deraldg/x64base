// @dottalk.file v1
// subsystem: gui
// layer: host
// owns: the connections to x64base_sqld this web server keeps, two for each app's database, and who each logs in as
// project: project.x64base.gui
// lane: AIF-201
// owner: member.derald
// status: experimental
//
// Settings, the same names the wx apps use (gui/uidef/uidef_data_server.cpp):
//   UIDEF_SERVER             host:port/database; with several apps (lib/apps.js) each
//                            names its own database, on the same server
//   UIDEF_SERVER_MEMBER      who logs in; data.sql.read is enough
//   UIDEF_SERVER_TOKEN_FILE  the file holding that member's token
// The SQL page (/sql, AIF-215) has a login of its own on the same database, so the server
// can hold it to its own limits (sqld.json member_limits):
//   UIDEF_WEB_SQL_MEMBER      who logs in; give it data.sql.read only
//   UIDEF_WEB_SQL_TOKEN_FILE  the file holding that member's token
// A program that asks /api/sql (lib/api.js) sends its own login, and gets a connection of
// its own from openAs().
// A token stays in this process: it is read here, sent to the SQL server, and is
// in no answer, log line or error this module makes.
//
// For each database one connection for every reader, and one for the SQL page (up to three
// when it is public), where a slow query would hold up the screens: the SQL server gives
// each connection a process and allows 16. A public page runs three queries at once,
// whatever their databases: the next ones wait, so the server's memory is enough.
// Requests take turns on it. It is dropped after five quiet minutes and made again when
// somebody asks.
import 'server-only';
import { readFile } from 'node:fs/promises';
import { ServerError, connect } from '../../../bindings/js/src/index.js';
import { LIMITS } from './public.js';

const QUIET_MS = 5 * 60 * 1000;
// On globalThis, because `next dev` loads this module again after every edit.
const kept = (globalThis.x64baseWeb ??= { of: new Map(), running: 0, waiting: [] });
/** What is kept for one database: { database, app, sql: [] }. */
function keptFor(database) {
  if (!kept.of.has(database)) kept.of.set(database, { app: { database, opening: null, quiet: null }, sql: Array.from({ length: LIMITS.sqlConnections }, () => ({ database, opening: null, quiet: null, using: 0 })) });
  return kept.of.get(database);
}
const LOGIN = {
  app: ['UIDEF_SERVER_MEMBER', 'UIDEF_SERVER_TOKEN_FILE'],
  sql: ['UIDEF_WEB_SQL_MEMBER', 'UIDEF_WEB_SQL_TOKEN_FILE'],
};

/** Does the SQL page have its login? */
export const hasSqlLogin = () => LOGIN.sql.every((name) => process.env[name]);

/** A sentence for the person at the browser. Everything else is a defect and is thrown as it is. */
export class CannotRead extends Error {}

/** Where the SQL server is and which database, the one asked for or its own: { host, port, database }. */
function server(asked) {
  const [, host, port, named] = /^([^:/]+):(\d+)\/(.+)$/.exec(process.env.UIDEF_SERVER ?? '') ?? [];
  if (!named) throw new CannotRead('UIDEF_SERVER must be set to host:port/database, for example 127.0.0.1:8766/cascade.');
  return { host, port: Number(port), database: asked || named };
}

/** A read-only connection to `database` for this member. The server's refusal or the socket's error is thrown as it is. */
export const openAs = (database, member, token, name, more = {}) => connect({
  ...server(database), member, token, clientName: 'x64base-web',
  options: { read_only: '1', blank_as_null: '1', application_name: name }, ...more,
});

async function open(who, wanted) {
  const { host, port, database } = server(wanted);
  const [member, file] = LOGIN[who].map((name) => process.env[name]);
  if (!member || !file) throw new CannotRead(`${LOGIN[who].join(' and ')} must both be set.`);
  let token;
  try { token = (await readFile(file, 'utf8')).split('\n', 1)[0].trim(); } catch { token = ''; }
  if (!token) throw new CannotRead(`The token file for ${member} is missing or empty: ${file}`);
  try {
    return await openAs(database, member, token, who === 'sql' ? 'x64base-web-sql' : 'x64base-web');
  } catch (e) {
    if (e.code === 'ECONNREFUSED') throw new CannotRead(`The SQL server is not running at ${host}:${port}. Start it with start_sqld.ps1, then reload this page.`);
    if (e instanceof ServerError) throw new CannotRead(`The SQL server at ${host}:${port} refused ${member} for the database ${database}: ${e.message}`);
    throw new CannotRead(`No connection to the SQL server at ${host}:${port}: ${e.message}`);
  }
}

async function connection(who, held) {
  clearTimeout(held.quiet);
  held.quiet = setTimeout(() => { held.opening?.then((c) => c.close(), () => {}); held.opening = null; }, QUIET_MS);
  held.quiet.unref();
  const mine = (held.opening ??= open(who, held.database));
  try {
    const client = await mine;
    if (client.connected) return client;
  } catch (e) {
    if (held.opening === mine) held.opening = null;   // the next request tries again
    throw e;
  }
  if (held.opening === mine) held.opening = open(who, held.database);
  return connection(who, held);
}

/** Runs `ask(client)` on a database ('' is UIDEF_SERVER's). Everything asked is a read, so a connection lost on the way is made again once. */
export async function read(database, ask) {
  const { app } = keptFor(database), client = await connection('app', app);
  try {
    return await ask(client);
  } catch (e) {
    if (e instanceof ServerError && !e.closesConnection) throw new CannotRead(`The SQL server answered: ${e.message}`);
    if (client.connected) throw e;
  }
  return ask(await connection('app', app));
}

/** Waits until fewer than LIMITS.sqlRunning queries run. Every one must end with done(). */
async function turn() {
  if (kept.running >= LIMITS.sqlRunning) await new Promise((go) => kept.waiting.push(go));   // done() hands its place over
  else ++kept.running;
}
function done() {
  const next = kept.waiting.shift();
  if (next) next(); else --kept.running;
}

/** Runs `ask(client)` on the SQL page's least busy connection to a database. A query lost
 *  on the way is not sent again: it may be why. */
export async function onSql(database, ask) {
  const held = keptFor(database).sql.reduce((a, b) => (b.using < a.using ? b : a));
  ++held.using;
  await turn();
  try { return await ask(await connection('sql', held)); } finally { done(); --held.using; }
}
