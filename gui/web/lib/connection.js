// @dottalk.file v1
// subsystem: gui
// layer: host
// owns: the one connection to x64base_sqld this web server keeps, and who it logs in as
// project: project.x64base.gui
// lane: AIF-201
// owner: member.derald
// status: experimental
//
// Settings, the same names the wx apps use (gui/uidef/uidef_data_server.cpp):
//   UIDEF_SERVER             host:port/database
//   UIDEF_SERVER_MEMBER      who logs in; data.sql.read is enough
//   UIDEF_SERVER_TOKEN_FILE  the file holding that member's token
// The token stays in this process: it is read here, sent to the SQL server, and is
// in no answer, log line or error this module makes.
//
// One connection for every reader: the SQL server gives each connection a process and
// allows 16. Requests take turns on it. It is dropped after five quiet minutes and
// made again when somebody asks.
import 'server-only';
import { readFile } from 'node:fs/promises';
import { ServerError, connect } from '../../../bindings/js/src/index.js';

const QUIET_MS = 5 * 60 * 1000;
// On globalThis, because `next dev` loads this module again after every edit.
const held = (globalThis.x64baseWeb ??= { opening: null, quiet: null });

/** A sentence for the person at the browser. Everything else is a defect and is thrown as it is. */
export class CannotRead extends Error {}

async function open() {
  const [, host, port, database] = /^([^:/]+):(\d+)\/(.+)$/.exec(process.env.UIDEF_SERVER ?? '') ?? [];
  if (!database) throw new CannotRead('UIDEF_SERVER must be set to host:port/database, for example 127.0.0.1:8766/cascade.');
  const member = process.env.UIDEF_SERVER_MEMBER, file = process.env.UIDEF_SERVER_TOKEN_FILE;
  if (!member || !file) throw new CannotRead('UIDEF_SERVER_MEMBER and UIDEF_SERVER_TOKEN_FILE must both be set.');
  let token;
  try { token = (await readFile(file, 'utf8')).split('\n', 1)[0].trim(); } catch { token = ''; }
  if (!token) throw new CannotRead(`The token file for ${member} is missing or empty: ${file}`);
  try {
    return await connect({
      host, port: Number(port), database, member, token, clientName: 'x64base-web',
      options: { read_only: '1', blank_as_null: '1', application_name: 'x64base-web' },
    });
  } catch (e) {
    if (e.code === 'ECONNREFUSED') throw new CannotRead(`The SQL server is not running at ${host}:${port}. Start it with start_sqld.ps1, then reload this page.`);
    if (e instanceof ServerError) throw new CannotRead(`The SQL server at ${host}:${port} refused ${member} for the database ${database}: ${e.message}`);
    throw new CannotRead(`No connection to the SQL server at ${host}:${port}: ${e.message}`);
  }
}

async function connection() {
  clearTimeout(held.quiet);
  held.quiet = setTimeout(() => { held.opening?.then((c) => c.close(), () => {}); held.opening = null; }, QUIET_MS);
  held.quiet.unref();
  const mine = (held.opening ??= open());
  try {
    const client = await mine;
    if (client.connected) return client;
  } catch (e) {
    if (held.opening === mine) held.opening = null;   // the next request tries again
    throw e;
  }
  if (held.opening === mine) held.opening = open();
  return connection();
}

/** Runs `ask(client)`. Everything asked is a read, so a connection lost on the way is made again once. */
export async function read(ask) {
  const client = await connection();
  try {
    return await ask(client);
  } catch (e) {
    if (e instanceof ServerError && !e.closesConnection) throw new CannotRead(`The SQL server answered: ${e.message}`);
    if (client.connected) throw e;
  }
  return ask(await connection());
}
