// @dottalk.file v1
// subsystem: gui
// layer: test
// owns: the built page against a real SQL server, both started here and stopped again
// project: project.x64base.gui
// lane: AIF-201
// owner: member.derald
// status: experimental
//
// Skipped unless SQLD_TEST_HOST and X64BASE_SQLD name the two built programs, and it
// needs `npm run build` first. The server reads a scratch copy of the Cascade tables on
// a port of its own; the house server, its catalog and port 3020 are not touched.
import assert from 'node:assert/strict';
import { spawn } from 'node:child_process';
import { cp, mkdtemp, readFile, rm } from 'node:fs/promises';
import http from 'node:http';
import net from 'node:net';
import { tmpdir } from 'node:os';
import path from 'node:path';
import { test } from 'node:test';

const { SQLD_TEST_HOST: host, X64BASE_SQLD: sqld } = process.env;
const web = path.resolve(import.meta.dirname, '..');
const cascade = path.resolve(web, '../../dottalkpp/data/systems/cascade_erp');

async function until(what, ask) {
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
const get = (port, at, headers = {}) => new Promise((done, fail) => {
  http.get({ host: '127.0.0.1', port, path: at, headers }, (res) => {
    let body = '';
    res.setEncoding('utf8').on('data', (d) => { body += d; }).on('end', () => done({ status: res.statusCode, location: res.headers.location, body }));
  }).on('error', fail);
});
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

test('the page shows the menu, every designed screen and every Cascade table', { timeout: 300_000, skip: !(host && sqld) && 'SQLD_TEST_HOST and X64BASE_SQLD are not set' }, async (t) => {
  const later = cleanUp(t);
  const scratch = await mkdtemp(path.join(tmpdir(), 'x64base-web-'));
  later(() => rm(scratch, { recursive: true, force: true, maxRetries: 4, retryDelay: 100 }));   // tried again at every folder level: 20 took hours
  const tables = path.join(scratch, 'dbf');
  await cp(path.join(cascade, 'dbf'), tables, { recursive: true });
  await cp(path.join(cascade, 'app/menu/CASCADE_App_Menu.dbf'), path.join(tables, 'CASCADE_App_Menu.dbf'));
  for (const end of ['dbf', 'dtx']) await cp(path.join(cascade, `app/screens/CASCADE_App_Screens.${end}`), path.join(tables, `CASCADE_App_Screens.${end}`));

  const server = spawn(host, [sqld, path.join(scratch, 'server'), `cascade=${tables}`], { stdio: ['pipe', 'inherit', 'inherit'] });
  later(async () => { server.stdin.end(); await ended(server); });   // it stops its server when its input ends
  const at = await until('The SQL server', () => readFile(path.join(scratch, 'server/port'), 'utf8'));

  const port = await freePort();
  const page = spawn(process.execPath, ['node_modules/next/dist/bin/next', 'start', '-H', '127.0.0.1', '-p', String(port)], {
    cwd: web, stdio: 'inherit',
    env: { ...process.env, NEXT_TELEMETRY_DISABLED: '1', UIDEF_SERVER: `127.0.0.1:${at.trim()}/cascade`, UIDEF_SERVER_MEMBER: 'member.ai.sqldtest',
           UIDEF_SERVER_TOKEN_FILE: path.join(scratch, 'server/token'), UIDEF_WEB_TITLE: 'Cascade', UIDEF_WEB_MENU: 'CASCADE_App_Menu',
           UIDEF_WEB_SCREENS: 'CASCADE_App_Screens', UIDEF_WEB_FIRST: 'SALES' },
  });
  later(async () => { page.kill(); await ended(page); });
  const home = await until('The web page', () => get(port, '/tables'));

  assert.equal(home.status, 200);
  for (const name of ['File', 'Edit', 'View', 'Help']) assert.match(home.body, new RegExp(`aria-label="Menu".*<u>${name[0]}</u>${name.slice(1)}`, 's'));
  const token = (await readFile(path.join(scratch, 'server/token'), 'utf8')).trim();
  assert.ok(token && !home.body.includes(token), 'the token stays out of the page');

  const listed = [...new Set([...home.body.matchAll(/href="\/tables\/([^"]+)"/g)].map((m) => m[1]))];
  assert.equal(listed.length, 45);
  for (const table of listed) {
    const { status, body } = await get(port, `/tables/${table}`);
    assert.equal(status, 200, table);
    assert.match(body, /role="grid"/, table);
    assert.ok(!body.includes(token), table);
  }
  const items = (await get(port, '/tables/cascade_items')).body;
  assert.match(items, /PDU-100/);
  assert.match((await get(port, '/tables/nothere')).body, /The database has no table nothere\./);

  // The page starts where the app does, and every tab of its screens draws a list.
  assert.equal((await get(port, '/')).location, '/screens/CUSTOMERS');
  const customers = (await get(port, '/screens/SALES')).body;
  assert.match(customers, /CUST-ALPHA/);
  assert.match(customers, /SO-260001/, 'the orders of the first customer are below');
  const opened = new Set();
  const open = async (id) => {
    if (opened.has(id)) return;
    opened.add(id);
    const { status, body } = await get(port, `/screens/${id}`);
    assert.equal(status, 200, id);
    assert.match(body, /role="grid"/, id);
    assert.ok(!body.includes('role="alert"') && !body.includes(token), id);
    for (const [, next] of body.matchAll(/href="\/screens\/([^"]+)"/g)) await open(next);
  };
  await open('CUSTOMERS');
  assert.equal(opened.size, 33);   // 8 screens, 16 lists and 9 reports
  const list = async (asked) => JSON.parse((await get(port, `/lists/${asked}`)).body);
  assert.deepEqual((await list('M1T1G1?value=3')).keys, { SO_ID: ['3'] });
  assert.equal((await list('M1T1G1?value=99999')).total, 0);
  assert.equal((await list('M1T1G1?value=')).total, 0);
  assert.match((await list(`M1T1G1?value=${encodeURIComponent('3 OR 1=1')}`)).error, /can't be read by Customer_ID/);
  assert.match((await list('NOPE')).error, /There is no list NOPE/);
  assert.match((await get(port, '/screens/NOPE')).body, /There is no screen NOPE\./);
  assert.equal((await get(port, '/lists/M1T1G0', { host: 'example.com' })).status, 403);
  assert.equal((await get(port, '/', { host: 'example.com' })).status, 403);
});
