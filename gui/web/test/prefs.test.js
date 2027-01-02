// @dottalk.file v1
// subsystem: gui
// layer: test
// owns: the built page's Preferences window: an app has it when its menu asks for it
// project: project.x64base.gui
// lane: AIF-120, AIF-201
// owner: member.derald
// status: experimental
//
// Runs when test/live.test.js does; testing/page.js says when. The page is the student
// app's menu over the scratch copy of the Cascade tables.
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { cp, mkdir, writeFile } from 'node:fs/promises';
import path from 'node:path';
import { test } from 'node:test';
import { get, startPage, until } from '../testing/page.js';

const data = path.resolve(import.meta.dirname, '../../../dottalkpp/data');

test('the lines of the Preferences window are rows, and a menu asks for them', { timeout: 120_000, skip: startPage.skip }, async (t) => {
  const { port } = await startPage(t, async (_port, scratch) => {
    await cp(path.join(data, 'systems/student_app/menu/STUDENT_App_Menu.dbf'), path.join(scratch, 'dbf/STUDENT_App_Menu.dbf'));
    await cp(path.join(data, 'apps/HOUSE_Prefs.dbf'), path.join(scratch, 'dbf/HOUSE_Prefs.dbf'));
    return { UIDEF_WEB_MENU: 'STUDENT_App_Menu', UIDEF_WEB_PREFS: 'HOUSE_Prefs' };
  });
  const { status, body } = await until('The web page', () => get(port, '/tables'));
  assert.equal(status, 200);
  // What the browser draws the window from is in the page.
  for (const word of ['edit.preferences', 'Text size', 'Same as the app', 'As the screen says']) assert.ok(body.includes(word), word);
  assert.ok(!body.includes('no table of preferences'));
});

test('an app with a region writes dates and numbers as the browser, or the reader, says', { timeout: 120_000, skip: startPage.skip }, async (t) => {
  const { port } = await startPage(t, async (_port, scratch) => {
    await cp(path.join(data, 'systems/student_app/menu/STUDENT_App_Menu.dbf'), path.join(scratch, 'dbf/STUDENT_App_Menu.dbf'));
    for (const name of ['HOUSE_Prefs', 'HOUSE_Regions']) await cp(path.join(data, `apps/${name}.dbf`), path.join(scratch, `dbf/${name}.dbf`));
    for (const name of ['STUDENTS.dbf', 'STUDENTS.dtx']) await cp(path.join(data, 'dbf/x64', name), path.join(scratch, 'dbf', name));
    return { UIDEF_WEB_MENU: 'STUDENT_App_Menu', UIDEF_WEB_PREFS: 'HOUSE_Prefs', UIDEF_WEB_REGION: 'auto', UIDEF_WEB_REGIONS: 'HOUSE_Regions' };
  });
  await until('The web page', () => get(port, '/tables'));
  const cells = async (headers) => {
    const { status, body } = await get(port, '/tables/STUDENTS', headers);
    assert.equal(status, 200);
    const found = [...body.matchAll(/<td[^>]*role="gridcell"[^>]*>([^<]*)</g)].map((m) => m[1]);
    return [found.find((c) => /^\d+[-./]\d+[-./]\d+$/.test(c))?.replace(/\d/g, '9'), found.find((c) => /^\d[.,]\d\d$/.test(c))?.replace(/\d/g, '9')];
  };
  const german = { 'accept-language': 'de-DE,de;q=0.9,en;q=0.8' };
  assert.deepEqual(await cells({}), ['9999-99-99', '9.99']);   // a browser that says nothing: as without a region
  assert.deepEqual(await cells({ 'accept-language': 'en-US' }), ['99/99/9999', '9.99']);
  assert.deepEqual(await cells(german), ['99.99.9999', '9,99']);
  assert.deepEqual(await cells({ ...german, cookie: 'x64base-web.region=sv-SE' }), ['9999-99-99', '9,99']);
  assert.deepEqual(await cells({ ...german, cookie: 'x64base-web.date-format=USA' }), ['99-99-9999', '9,99']);
  const { body } = await get(port, '/tables', german);
  for (const word of ['Date format', 'Germany (German)', 'British, French']) assert.ok(body.includes(word), word);
});

// The stamps are on both sides of the hour that Los Angeles skips (2026-03-08) and the one it repeats (2026-11-01).
test('an app with a time zone shows a moment as the browser, or the reader, says', { timeout: 120_000, skip: startPage.skip || (!process.env.DOTTALKPP && 'DOTTALKPP, the built CLI, makes the table') }, async (t) => {
  const { port } = await startPage(t, async (_port, scratch) => {
    await cp(path.join(data, 'systems/student_app/menu/STUDENT_App_Menu.dbf'), path.join(scratch, 'dbf/STUDENT_App_Menu.dbf'));
    await cp(path.join(data, 'apps/HOUSE_Prefs.dbf'), path.join(scratch, 'dbf/HOUSE_Prefs.dbf'));
    await writeFile(path.join(scratch, 'moments.dts'), [`SET PATH DBF ${path.join(scratch, 'dbf')}`, 'CREATE X64 MOMENTS (ID N(4), STAMP T)', 'SET MODE SQL',
      `INSERT INTO MOMENTS (ID, STAMP) VALUES ${['20260308095959', '20260308100000', '20261101085959', '20261101090000'].map((at, i) => `(${i + 1}, '${at}')`).join(', ')}`, ''].join('\n'));
    spawnSync(process.env.DOTTALKPP, ['--script', path.join(scratch, 'moments.dts')], { cwd: scratch });
    return { UIDEF_WEB_MENU: 'STUDENT_App_Menu', UIDEF_WEB_PREFS: 'HOUSE_Prefs', UIDEF_WEB_TIME_ZONE: 'auto' };
  });
  await until('The web page', () => get(port, '/tables'));
  const stamps = async (cookie) => {
    const { status, body } = await get(port, '/tables/MOMENTS', cookie ? { cookie } : {});
    assert.equal(status, 200);
    return [...body.matchAll(/<td[^>]*role="gridcell"[^>]*>([^<]*UTC[^<]*)</g)].map((m) => m[1]);
  };
  const west = 'x64base-web.browser-zone=America%2FLos_Angeles';
  assert.deepEqual(await stamps(), ['2026-03-08 09:59:59 UTC', '2026-03-08 10:00:00 UTC', '2026-11-01 08:59:59 UTC', '2026-11-01 09:00:00 UTC']);   // before the browser has said it
  assert.deepEqual(await stamps(west), ['2026-03-08 01:59:59 UTC-8', '2026-03-08 03:00:00 UTC-7', '2026-11-01 01:59:59 UTC-7', '2026-11-01 01:00:00 UTC-8']);
  assert.equal((await stamps(`${west}; x64base-web.time-zone=Asia%2FKolkata`))[0], '2026-03-08 15:29:59 UTC+5:30');
  assert.equal((await stamps(`${west}; x64base-web.time-zone=Nowhere`))[0], '2026-03-08 01:59:59 UTC-8');
  assert.ok((await get(port, '/tables', { cookie: west })).body.includes('Time zone'));
});

test('an app with a language speaks the browser\'s, or the reader\'s', { timeout: 120_000, skip: startPage.skip }, async (t) => {
  const { port } = await startPage(t, async (_port, scratch) => {
    await cp(path.join(data, 'systems/student_app/menu/STUDENT_App_Menu.dbf'), path.join(scratch, 'dbf/STUDENT_App_Menu.dbf'));
    await cp(path.join(data, 'apps/HOUSE_Prefs.dbf'), path.join(scratch, 'dbf/HOUSE_Prefs.dbf'));
    await cp(path.join(data, 'systems/student_app/words/STUDENT_App_Words.dbf'), path.join(scratch, 'dbf/STUDENT_App_Words.dbf'));
    if (process.env.DOTTALKPP) {   // the built CLI: then the table has its captions, as in the app's own copy
      for (const name of ['STUDENTS.dbf', 'STUDENTS.dtx']) await cp(path.join(data, 'dbf/x64', name), path.join(scratch, 'dbf', name));
      await mkdir(path.join(scratch, 'schemas'), { recursive: true });
      await writeFile(path.join(scratch, 'captions.dts'), `DDL DISPLAY FROM ${path.join(data, 'systems/student_app/display/STUDENTS.display.json')} TO ${path.join(scratch, 'dbf/STUDENTS.dbf')}\n`);
      spawnSync(process.env.DOTTALKPP, ['--script', path.join(scratch, 'captions.dts')], { cwd: scratch });
    }
    return { UIDEF_WEB_TITLE: 'My Community College', UIDEF_WEB_MENU: 'STUDENT_App_Menu', UIDEF_WEB_PREFS: 'HOUSE_Prefs', UIDEF_WEB_LANGUAGE: 'auto', UIDEF_WEB_WORDS: 'STUDENT_App_Words' };
  });
  await until('The web page', () => get(port, '/tables'));
  const page = async (headers) => (await get(port, '/tables', headers)).body;
  const english = await page({});
  assert.ok(english.includes('<html lang="en-US"') && english.includes('Find a table') && !english.includes('Abbrechen'));
  const german = await page({ 'accept-language': 'de-DE,de;q=0.9,en;q=0.8' });
  for (const word of ['<html lang="de"', 'Tabelle suchen', 'Abbrechen', 'Português (Brasil)']) assert.ok(german.includes(word), word);
  // The app's own words, from the table its row names: its title, menu, captions and help.
  for (const word of ['Mein Community College', 'Hauptfächer', 'Alle, die hier studieren']) assert.ok(german.includes(word) && !english.includes(word), word);
  assert.ok(english.includes('My Community College') && !german.includes('My Community College'));
  if (process.env.DOTTALKPP) {
    const list = (await get(port, '/tables/STUDENTS', { 'accept-language': 'de-DE' })).body;
    for (const word of ['Nachname', 'Geburtsdatum', 'Von 0.00 bis 4.00']) assert.ok(list.includes(word), word);
    assert.ok((await get(port, '/tables/STUDENTS')).body.includes('Last name'));
  }
  assert.ok((await page({ 'accept-language': 'de-DE', cookie: 'x64base-web.language=fr' })).includes('Chercher une table'));
  assert.ok((await get(port, '/tables/NOPE', { cookie: 'x64base-web.language=es' })).body.includes('La base de datos no tiene la tabla NOPE.'));
});

test('the tabs of a designed screen are in the reader\'s language, and its address is not', { timeout: 120_000, skip: startPage.skip }, async (t) => {
  const { port } = await startPage(t, async (_port, scratch) => {
    const app = path.join(data, 'systems/chinook');
    for (const name of ['menu/CHINOOK_App_Menu.dbf', 'screens/CHINOOK_App_Screens.dbf', 'screens/CHINOOK_App_Screens.dtx', 'words/CHINOOK_App_Words.dbf']) await cp(path.join(app, 'app', name), path.join(scratch, 'dbf', path.basename(name)));
    for (const name of ['Artist', 'Album', 'Track']) await cp(path.join(app, `dbf/${name}.dbf`), path.join(scratch, `dbf/${name}.dbf`));
    return { UIDEF_WEB_TITLE: 'Chinook Music Store', UIDEF_WEB_MENU: 'CHINOOK_App_Menu', UIDEF_WEB_SCREENS: 'CHINOOK_App_Screens', UIDEF_WEB_FIRST: 'MUSIC', UIDEF_WEB_LANGUAGE: 'auto', UIDEF_WEB_WORDS: 'CHINOOK_App_Words' };
  });
  await until('The web page', () => get(port, '/tables'));
  const english = (await get(port, '/screens/MUSIC')).body, german = (await get(port, '/screens/MUSIC', { 'accept-language': 'de-DE' })).body;
  for (const word of ['Musikgeschäft Chinook', '>Wiedergabelisten<', '>Mitarbeiter<']) assert.ok(german.includes(word) && !english.includes(word), word);
  for (const page of [english, german]) assert.ok(page.includes('href="/screens/PLAYLISTS"') && page.includes('Aerosmith'));
  assert.ok(english.includes('>Playlists<') && !german.includes('>Playlists<'));
});
