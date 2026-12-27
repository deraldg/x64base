// The pay counter of the lesson Two Clerks, One Soldier: two clerks, two connections, one SQL server.
//
//   node counter.mjs
//
// Then type lines such as
//   ann SELECT ID, NAME, NEW_PAY FROM SOLDIERS WHERE NUMBER = '100608'
//   ben UPDATE SOLDIERS SET NEW_PAY = 973.00 WHERE ID = 6
//   quit
//
// It starts a server of its own (sqld_test_host) on a free port of this computer, with a login that is good for this
// run only. The server gets a copy of the tables that pay_counter.dts made, so every start is a fresh one. The house
// server, its logins and its tables are not touched. Needs Node.js 20.9 or later, x64base_sqld and sqld_test_host.
// Their folder is found under build*/, or named in X64BASE_SQLD_DIR. PAY_TABLES names another folder of tables.
import { spawn } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import readline from 'node:readline';
import { fileURLToPath } from 'node:url';
import { connect } from '../../../bindings/js/src/index.js';

const ROOT = fileURLToPath(new URL('../../../', import.meta.url));
const TABLES = process.env.PAY_TABLES || path.join(ROOT, 'dottalkpp/data/tmp/pay_history/counter');
const EXE = process.platform === 'win32' ? '.exe' : '';
const SERVER = 'x64base_sqld' + EXE, HOST = 'sqld_test_host' + EXE;

/** The folder that holds both programs; the newest one, if there are several. */
export function serverFolder() {
  if (process.env.X64BASE_SQLD_DIR) return process.env.X64BASE_SQLD_DIR;
  const builds = fs.readdirSync(ROOT).filter((name) => name.startsWith('build')).map((name) => path.join(ROOT, name)).filter((p) => fs.statSync(p).isDirectory());
  const folders = builds.flatMap((b) => [b, ...fs.readdirSync(b).map((name) => path.join(b, name))]);
  const found = folders.filter((f) => [SERVER, HOST].every((exe) => fs.existsSync(path.join(f, exe))));
  return found.sort((a, b) => fs.statSync(path.join(b, SERVER)).mtimeMs - fs.statSync(path.join(a, SERVER)).mtimeMs)[0];
}

/** Starts the server on a copy of the tables. `clerk()` opens one more connection; `close()` ends everything. */
export async function openCounter(tables = TABLES) {
  const folder = serverFolder();
  if (!folder) throw new Error(`no ${SERVER} with ${HOST} under build*/ -- build both, or name their folder in X64BASE_SQLD_DIR`);
  if (!fs.existsSync(path.join(tables, 'SOLDIERS.dbf'))) throw new Error('there are no pay tables yet: run pay_counter.dts in DotTalk++ first');
  const scratch = fs.mkdtempSync(path.join(os.tmpdir(), 'pay_counter_'));
  const host = spawn(path.join(folder, HOST), ['--write', path.join(folder, SERVER), scratch, `pay=${tables}`], { stdio: ['pipe', 'pipe', 'pipe'] });
  let said = '';
  for (const stream of [host.stdout, host.stderr]) stream.on('data', (text) => { said += text; });
  const ended = new Promise((resolve) => { host.on('exit', resolve); host.on('error', (e) => { said += e.message; resolve(); }); });
  let down = false;
  ended.then(() => { down = true; });
  const clerks = [];
  const close = async () => {
    for (const c of clerks) await c.close();
    host.stdin.end();   // the host stops its server when its input ends
    await ended;
    fs.rmSync(scratch, { recursive: true, force: true, maxRetries: 10, retryDelay: 200 });
  };
  const ready = path.join(scratch, 'port');
  for (const start = Date.now(); !fs.existsSync(ready);) {
    if (down || Date.now() - start > 30000) {
      await close();
      throw new Error(`the server did not start: ${said.trim()}`);
    }
    await new Promise((resolve) => { setTimeout(resolve, 50); });
  }
  const clerk = async () => {
    const c = await connect({ port: Number(fs.readFileSync(ready, 'utf8')), database: 'pay', member: 'member.ai.sqldtest',
                              token: fs.readFileSync(path.join(scratch, 'token'), 'utf8'), options: { read_only: '0' } });
    clerks.push(c);
    return c;
  };
  return { clerk, close };
}

/** What the clerk sees for one statement. */
export async function ask(clerk, sql) {
  try {
    const { columns, rows, affected, commandTag } = await clerk.query(sql);
    if (commandTag !== 'SELECT') return `${commandTag}: ${affected} record${affected === 1n ? '' : 's'}`;
    return [columns.map((c) => c.name).join(' | '), ...rows.map((r) => r.map((v) => v ?? '').join(' | ')), `${rows.length} record${rows.length === 1 ? '' : 's'}`].join('\n');
  } catch (e) {
    if (!e.state || !clerk.connected) throw e;   // a refused statement has a state and leaves the connection open
    return `REFUSED ${e.state}: ${e.message}`;
  }
}

async function main() {
  const counter = await openCounter();
  try {
    const clerks = { ann: await counter.clerk(), ben: await counter.clerk() };
    console.log('The counter is open. Start a line with ann or ben, then SQL. Type quit to close.');
    const lines = readline.createInterface({ input: process.stdin, output: process.stdout, prompt: '> ' });
    // when lines come from a file, reading ends before the last answer, and newer Node.js refuses prompt() then
    let open = true;
    lines.once('close', () => { open = false; });
    const prompt = () => { if (open) lines.prompt(); else process.stdout.write('> '); };
    prompt();
    for await (const line of lines) {
      const [, name, sql] = line.match(/^\s*(\w*)\s*(.*?)\s*;?\s*$/);
      if (name.toLowerCase() === 'quit') break;
      const clerk = clerks[name.toLowerCase()];
      if (clerk && sql) console.log(await ask(clerk, sql));
      else if (name || sql) console.log('Start the line with ann or ben, then a statement: ann SELECT * FROM SOLDIERS');
      prompt();
    }
    lines.close();
  } finally {
    await counter.close();
  }
  console.log('The counter is closed.');
}

if (process.argv[1] && fs.realpathSync(process.argv[1]) === fileURLToPath(import.meta.url)) {
  main().catch((e) => { console.error(e.message); process.exitCode = 1; });
}
