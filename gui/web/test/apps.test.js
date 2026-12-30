// @dottalk.file v1
// subsystem: gui
// layer: test
// owns: several apps on one page: which one an address is in, and that each reads its own database
// project: project.x64base.gui
// lane: AIF-215
// owner: member.derald
// status: experimental
import assert from 'node:assert/strict';
import { writeFile } from 'node:fs/promises';
import path from 'node:path';
import { test } from 'node:test';
import { APPS, WITHOUT_APP, appAt, readApps } from '../lib/apps.js';
import { ask, get, startPage, until } from '../testing/page.js';

const LIST = [
  { App_ID: 'cascade', Title: 'Cascade', Menu: 'CASCADE_App_Menu', Screens: 'CASCADE_App_Screens', First_Action: 'open.screen', First_Target: 'SALES', Theme: 'GREENBAR' },
  { App_ID: 'chinook', Title: 'Chinook', About: 'Data by Luis Rocha', First_Action: 'open.table', First_Target: 'Artist', Show: '/show/chinook/screens/' },
];

test('one app when no list is named', () => {
  assert.equal(APPS.length, 1);
  assert.equal(APPS[0].base, '');
  assert.equal(appAt('/tables/X'), APPS[0]);
  assert.equal(appAt('/chinook/tables'), null);
});

test('which app an address is in', () => {
  const apps = readApps(JSON.stringify(LIST));
  const at = (p) => appAt(p, apps)?.id ?? null;
  assert.deepEqual(apps.map((a) => a.base), ['', '/chinook']);
  assert.deepEqual(['/', '/sql', '/tables/chinook', '/_next/static/x.js', '/favicon.ico'].map(at), Array(5).fill('cascade'));
  assert.deepEqual(['/chinook', '/chinook/', '/chinook/sql/run'].map(at), Array(3).fill('chinook'));
  assert.deepEqual(['/chinookx', '/nosuch/sql', '/cascade'].map(at), [null, null, null]);
  assert.equal(readApps('[{"App_ID":"a","Database":"b"}]')[0].database, 'b');
});

test('a list that cannot be used is refused', () => {
  for (const wrong of ['', '{}', '[]', '[{}]', '[null]', '[{"App_ID":"sql"}]', '[{"App_ID":"show"}]', '[{"App_ID":"A/b"}]', '[{"App_ID":"a"},{"App_ID":"a"}]']) assert.throws(() => readApps(wrong), /UIDEF_WEB_APPS/, wrong);
});

test('taking the app off an address leaves the page\'s own alone', () => {
  const [, only] = /^\/:app\((.*)\)\/:path\*$/.exec(WITHOUT_APP[0].source), app = new RegExp(`^/(${only})(?:/|$)`);
  for (const own of ['/sql', '/sql/run', '/tables/x', '/api/sql', '/_next/static/x.js', '/']) assert.doesNotMatch(own, app);
  for (const other of ['/chinook', '/chinook/sql', '/sqlite/tables']) assert.match(other, app);
});

test('the built page with two apps', { timeout: 120_000, skip: startPage.skip }, async (t) => {
  const { port } = await startPage(t, async (_, scratch) => {
    const file = path.join(scratch, 'apps.json');
    await writeFile(file, JSON.stringify(LIST));
    return { UIDEF_WEB_APPS: file };
  });
  const send = (sql, at) => ask(port, sql, { at });

  assert.equal((await until('The page', () => get(port, '/'))).location, '/screens/CUSTOMERS');
  assert.equal((await get(port, '/chinook')).location, '/chinook/tables/Artist');
  const artists = await get(port, '/chinook/tables/Artist');
  assert.match(artists.body, /Aerosmith/);
  assert.match(artists.body, /Data by Luis Rocha/);
  assert.match(artists.body, /href="\/chinook\/sql"/);
  assert.match(artists.body, /<a href="\/show\/chinook\/screens\/"/);
  const front = (await get(port, '/screens/CUSTOMERS')).body;
  assert.doesNotMatch(front, /<a href="\/show\//);
  assert.match(front, /<option value="\/show\/chinook\/screens\/"/);
  assert.doesNotMatch(artists.body, /Alpha Robotics/);
  assert.match((await get(port, '/chinook/tables')).body, /href="\/chinook\/tables\/Track"/);

  assert.deepEqual((await send('SELECT COUNT(*) FROM Artist', '/chinook/sql/run')).rows, [['275']]);
  assert.equal((await send('SELECT COUNT(*) FROM Artist', '/sql/run')).state, '42S02');
  assert.equal((await send('SELECT COUNT(*) FROM CASCADE_Items', '/chinook/sql/run')).state, '42S02');
  assert.deepEqual((await send('SELECT COUNT(*) FROM CASCADE_Items', '/sql/run')).rows, [['18']]);
  assert.equal(JSON.parse((await get(port, '/chinook/sql/fields/Artist')).body).fields.length, 2);

  // Only the address says which app: a browser can't.
  assert.match((await get(port, '/tables', { 'x-x64base-app': 'chinook' })).body, /CASCADE_Items/);
  assert.equal((await get(port, '/nosuch/tables')).status, 404);
  assert.equal((await get(port, '/chinook', { host: 'evil.example' })).status, 403);
});
