// @dottalk.file v1
// subsystem: benchmarks
// layer: tool
// owns: timing the SQL server from the outside, read-only, the same way before and after a change
// project: project.x64base.runtime
// lane: AIF-207
// owner: member.derald
// status: candidate
// invoked_by: tools/recipes/run_recipe.py (RCP.SQLD.CASCADE.JS), manual
//
// node tools/recipes/sqld_timing.mjs <host:port/database> <member> <token file> [rounds] [--json]
//
// The database is Cascade ERP. Each job runs 5 times to warm up, then <rounds> times
// (50 if not given); the median is the number to quote. On Windows run it in an ordinary
// window: a hidden scheduled job runs about half as fast. The token is read from its
// file and never belongs on a command line.
import { readFileSync } from 'node:fs';
import { cpus, platform, release } from 'node:os';
import { connect, MetaKind } from '../../bindings/js/src/index.js';

const args = process.argv.slice(2).filter((a) => a !== '--json');
const [where, member, tokenFile, rounds = '50'] = args;
const place = /^(.+):(\d+)\/(.+)$/.exec(where ?? '');
if (!place || !tokenFile || !(Number(rounds) >= 1)) {
  console.error('usage: node sqld_timing.mjs <host:port/database> <member> <token file> [rounds] [--json]');
  process.exit(2);
}
const token = readFileSync(tokenFile, 'utf8').split('\n', 1)[0].trim();
const started = performance.now();
const db = await connect({ host: place[1], port: Number(place[2]), database: place[3], member, token });
const login = performance.now() - started;

const order = (await db.query('SELECT SO_ID FROM CASCADE_Sales_Orders', { maxRows: 1 })).rows[0][0];
const rows = async (sql, maxRows) => (await db.query(sql, { maxRows })).rows.length;
const jobs = {
  one_row: () => rows('SELECT * FROM CASCADE_Customers', 1),
  count: () => rows('SELECT COUNT(*) FROM CASCADE_Items', 1),
  table_list: async () => (await db.meta(MetaKind.Tables)).rows.length,
  order_lines: () => rows('SELECT * FROM CASCADE_SO_Lines', 200),
  // What a click on an order asks in the Cascade app: its lines, shipments, invoices, work orders.
  order_click: async () => {
    let n = 0;
    for (const t of ['SO_Lines', 'Shipments', 'AR_Invoices', 'Work_Orders'])
      n += await rows(`SELECT * FROM CASCADE_${t} WHERE SO_ID = ${order}`, 200);
    return n;
  },
};

const items = [];
for (const [name, job] of Object.entries(jobs)) {
  let answered = 0;
  for (let i = 0; i < 5; i++) answered = await job();
  const ms = [];
  for (let i = 0; i < Number(rounds); i++) {
    const t = performance.now();
    await job();
    ms.push(performance.now() - t);
  }
  ms.sort((a, b) => a - b);
  items.push({ name, rows: answered, median: ms[ms.length >> 1], min: ms[0], p90: ms[Math.floor(ms.length * 0.9)], max: ms.at(-1) });
}
await db.close();

const info = { when: new Date().toISOString(), os: `${platform()} ${release()}`, cores: cpus().length, node: process.version, rounds: Number(rounds), login };
if (process.argv.includes('--json')) console.log(JSON.stringify({ ...info, items }, null, 1));
else {
  console.log(`${info.when} ${info.os}, ${info.cores} cores, node ${info.node}, ${rounds} rounds, login ${login.toFixed(1)} ms`);
  console.log('job | rows | median ms | min | p90 | max');
  for (const i of items) console.log([i.name, i.rows, ...[i.median, i.min, i.p90, i.max].map((v) => v.toFixed(1))].join(' | '));
}
