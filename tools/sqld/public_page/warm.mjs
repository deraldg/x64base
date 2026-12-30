// @dottalk.file v1
// subsystem: sqld
// layer: launcher
// owns: opens every screen of the public page once after a start, so that no visitor waits for a slow report
// project: project.x64base.gui
// lane: AIF-215
// owner: member.derald
// status: experimental
// entry: node warm.mjs <apps.json> <http://127.0.0.1:port> <the page's public address>
// invoked_by: x64base-warm.service
//
// One screen at a time, so visitors come in between. The page keeps what was slow
// (gui/web/lib/kept.js, UIDEF_WEB_KEEP).
import { readFileSync } from 'node:fs';
import http from 'node:http';

const [apps, page, address] = process.argv.slice(2);
const host = new URL(address).host;
const get = (path) => new Promise((done, fail) => {
  http.get(page + path, { headers: { host, 'x-forwarded-for': '127.0.0.1' }, timeout: 30_000 }, (res) => {
    let body = '';
    res.setEncoding('utf8').on('data', (d) => { body += d; }).on('end', () => done({ status: res.statusCode, body, to: res.headers.location })).on('error', fail);
  }).on('timeout', function () { this.destroy(new Error('no answer in 30 seconds')); }).on('error', fail);
});
const wait = (ms) => new Promise((go) => setTimeout(go, ms));

for (let i = 0; i < 60 && !(await get('/sql').catch(() => null)); ++i) await wait(1000);
const start = performance.now();
let opened = 0, slowest = ['', 0], failed = 0;
for (const [i, app] of JSON.parse(readFileSync(apps, 'utf8')).entries()) {
  const base = i ? `/${app.App_ID.trim().toLowerCase()}` : '', seen = new Set(), next = [base || '/'];
  for (let path; (path = next.shift());) {
    const began = performance.now();
    const { status, body, to } = await get(path).catch((e) => ({ status: e.message, body: '' }));
    const took = performance.now() - began;
    if (status !== 200 && !to) { ++failed; console.log(`${path}: ${status}`); }
    else if (/The database is not answering right now/.test(body)) { ++failed; console.log(`${path}: the database did not answer`); }
    ++opened;
    if (took > slowest[1]) slowest = [path, took];
    const found = [to ?? '', ...(body.match(new RegExp(`(?<![\\w/])${base}/screens/\\w+`, 'g')) ?? [])];
    for (const p of found) if (p.startsWith(`${base}/screens/`) && !seen.has(p)) { seen.add(p); next.push(p); }
    await wait(120);   // under the 600 requests a minute one address may send
  }
}
console.log(`${opened} pages opened in ${Math.round((performance.now() - start) / 1000)} s, ${failed} failed; the slowest ${slowest[0]} took ${(slowest[1] / 1000).toFixed(1)} s`);
