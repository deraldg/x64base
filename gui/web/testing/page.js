// @dottalk.file v1
// subsystem: gui
// layer: test
// owns: the built page and a scratch SQL server, started for a test and stopped again
// project: project.x64base.gui
// lane: AIF-201, AIF-215
// owner: member.derald
// status: experimental
//
// SQLD_TEST_HOST and X64BASE_SQLD name the two built programs, and `npm run build` comes
// first. The server reads a scratch copy of the Cascade tables on a port of its own; the
// house server, its catalog and port 3020 are not touched.
import { spawn, spawnSync } from 'node:child_process';
import { cp, mkdir, mkdtemp, readFile, rm, writeFile } from 'node:fs/promises';
import http from 'node:http';
import net from 'node:net';
import { tmpdir } from 'node:os';
import path from 'node:path';

const { SQLD_TEST_HOST: host, X64BASE_SQLD: sqld, DOTTALKPP: cli } = process.env;
const web = path.resolve(import.meta.dirname, '..');
const cascade = path.resolve(web, '../../dottalkpp/data/systems/cascade_erp');

export async function until(what, ask) {
  for (let i = 0; i < 150; ++i) {
    const found = await ask().catch(() => null);
    if (found) return found;
    await new Promise((r) => setTimeout(r, 200));
  }
  throw new Error(`${what} did not start within 30 seconds`);
}
const freePort = () => new Promise((done) => {
  const s = net.createServer().listen(0, '127.0.0.1', () => { const { port } = s.address(); s.close(() => done(port)); });
});
export const get = (port, at, headers = {}) => new Promise((done, fail) => {
  http.get({ host: '127.0.0.1', port, path: at, headers }, (res) => {
    let body = '';
    res.setEncoding('utf8').on('data', (d) => { body += d; }).on('end', () => done({ status: res.statusCode, location: res.headers.location, body }));
  }).on('error', fail);
});
/** A query as the SQL page sends it: { status, ...answer }; `signal` is its Stop. */
export const ask = (port, sql, { rows = 200, headers = {}, signal, at = '/sql/run' } = {}) => new Promise((done, fail) => {
  const body = JSON.stringify({ sql, rows }), home = `127.0.0.1:${port}`;
  const sent = { host: home, origin: `http://${home}`, 'content-type': 'application/json', 'content-length': Buffer.byteLength(body), ...headers };
  for (const [name, value] of Object.entries(sent)) if (value === null) delete sent[name];   // null: do not send it
  http.request({ host: '127.0.0.1', port, path: at, method: 'POST', signal, headers: sent }, (res) => {
    let text = '';
    res.setEncoding('utf8').on('data', (d) => { text += d; }).on('end', () => done({ status: res.statusCode, ...(res.headers['content-type']?.includes('json') && JSON.parse(text)) })).on('error', fail);
  }).on('error', fail).end(body);
});
/** SQL as a program sends it to /api/sql: { status, headers, text, ...answer }. A header given as null is not sent. */
export const program = (port, login, asked, { headers = {}, signal } = {}) => new Promise((done, fail) => {
  const body = typeof asked === 'string' ? asked : JSON.stringify(asked);
  const sent = { authorization: login && `Basic ${Buffer.from(login).toString('base64')}`, 'content-type': 'application/json', 'content-length': Buffer.byteLength(body), ...headers };
  for (const [name, value] of Object.entries(sent)) if (!value) delete sent[name];
  http.request({ host: '127.0.0.1', port, path: '/api/sql', method: 'POST', signal, headers: sent }, (res) => {
    let text = '';
    res.setEncoding('utf8').on('data', (d) => { text += d; }).on('end', () => done({ status: res.statusCode, headers: res.headers, text, ...(res.headers['content-type']?.includes('json') && JSON.parse(text)) })).on('error', fail);
  }).on('error', fail).end(body);
});
/** Cascade's practice copies, `count` of them, below `folder`: what the server is told of each. With
 *  DOTTALKPP, the built CLI, the rules a row must pass are in them too. */
async function practiceCopies(folder, tables, count) {
  const root = path.join(folder, 'made'), bundle = path.join(root, 'systems/cascade_erp'), original = path.join(folder, 'original');
  await cp(tables, path.join(bundle, 'dbf'), { recursive: true });
  for (const part of ['meta', 'scripts']) await cp(path.join(cascade, part), path.join(bundle, part), { recursive: true });
  if (cli) {
    await mkdir(path.join(bundle, 'schemas'));
    const rules = path.join(root, 'rules.dts');
    await writeFile(rules, (await readFile(path.join(bundle, 'scripts/cascade_erp_rules.dts'), 'utf8')).replace(/^SET PATH DBF .*$/m, `SET PATH DBF ${bundle}/dbf`));
    spawnSync(cli, ['--script', rules], { cwd: root });
  }
  await cp(bundle, original, { recursive: true });
  await rm(root, { recursive: true });
  const told = [];
  for (let n = 1; n <= count; ++n) {
    await mkdir(path.join(folder, `${n}`));
    await cp(original, path.join(folder, `${n}/live`), { recursive: true });
    told.push(`cascade_try${n}:write=${path.join(folder, `${n}/live/dbf`)}`);
  }
  return told;
}
/** Waits for a program to end, and stops it if it is still there after 20 seconds. */
async function ended(child) {
  if (child.exitCode !== null || child.signalCode !== null) return;
  const late = setTimeout(() => child.kill('SIGKILL'), 20_000);
  await new Promise((done) => child.once('exit', done));
  clearTimeout(late);
}
/** Clean-up in reverse order, every step even when one fails. node:test runs its own `after`
 *  hooks first come, first served, and stops at the first error: the scratch copy would go
 *  before the programs that hold it open. Windows refuses that, and both keep running. */
function cleanUp(t) {
  const steps = [];
  t.after(async () => {
    const errors = [];
    for (const step of steps.reverse()) try { await step(); } catch (e) { errors.push(e); }
    if (errors.length) throw errors[0];
  });
  return (step) => steps.push(step);
}

/**
 * Starts both for test `t`. `more(port, scratch)` is what else the page's environment holds.
 * The server has the databases cascade and chinook, and the page is Cascade's.
 * With `copies`, visitors can change that many practice copies.
 * { port, scratch, stopServer }
 */
export async function startPage(t, more = () => ({}), { copies = 0 } = {}) {
  const later = cleanUp(t);
  const scratch = await mkdtemp(path.join(tmpdir(), 'x64base-web-'));
  later(() => rm(scratch, { recursive: true, force: true, maxRetries: 4, retryDelay: 100 }));   // tried again at every folder level: 20 took hours
  const tables = path.join(scratch, 'dbf');
  await cp(path.join(cascade, 'dbf'), tables, { recursive: true });
  await cp(path.join(cascade, 'app/menu/CASCADE_App_Menu.dbf'), path.join(tables, 'CASCADE_App_Menu.dbf'));
  for (const end of ['dbf', 'dtx']) await cp(path.join(cascade, `app/screens/CASCADE_App_Screens.${end}`), path.join(tables, `CASCADE_App_Screens.${end}`));

  await cp(path.join(cascade, '../../apps/HOUSE_Themes.dbf'), path.join(tables, 'HOUSE_Themes.dbf'));

  const chinook = path.join(scratch, 'chinook');
  await cp(path.join(cascade, '../chinook/dbf'), chinook, { recursive: true });

  const practice = path.join(scratch, 'practice');
  const server = spawn(host, [sqld, path.join(scratch, 'server'), `cascade=${tables}`, `chinook=${chinook}`, ...copies ? await practiceCopies(practice, tables, copies) : []], { stdio: ['pipe', 'inherit', 'inherit'] });
  const stopServer = async () => { server.stdin.end(); await ended(server); };
  later(stopServer);   // it stops its server when its input ends
  const at = await until('The SQL server', () => readFile(path.join(scratch, 'server/port'), 'utf8'));

  const port = await freePort();
  const page = spawn(process.execPath, ['node_modules/next/dist/bin/next', 'start', '-H', '127.0.0.1', '-p', String(port)], {
    cwd: web, stdio: 'inherit',
    env: { ...process.env, NEXT_TELEMETRY_DISABLED: '1', UIDEF_SERVER: `127.0.0.1:${at.trim()}/cascade`, UIDEF_SERVER_MEMBER: 'member.ai.sqldtest',
           UIDEF_SERVER_TOKEN_FILE: path.join(scratch, 'server/token'), UIDEF_WEB_TITLE: 'Cascade', UIDEF_WEB_MENU: 'CASCADE_App_Menu',
           UIDEF_WEB_SCREENS: 'CASCADE_App_Screens', UIDEF_WEB_FIRST: 'SALES',
           UIDEF_WEB_THEMES: 'HOUSE_Themes', UIDEF_WEB_THEME: 'GREENBAR',
           UIDEF_WEB_SQL_MEMBER: 'member.ai.sqldlimited', UIDEF_WEB_SQL_TOKEN_FILE: path.join(scratch, 'server/token.limited'),
           ...copies && { UIDEF_WEB_PRACTICE: practice, UIDEF_WEB_EDIT_MEMBER: 'member.ai.sqldwriter', UIDEF_WEB_EDIT_TOKEN_FILE: path.join(scratch, 'server/token.writer') }, ...await more(port, scratch) },
  });
  later(async () => { page.kill(); await ended(page); });
  return { port, scratch, stopServer };
}
/** Why a test that needs both can't run, or false. */
startPage.skip = !(host && sqld) && 'SQLD_TEST_HOST and X64BASE_SQLD are not set';
