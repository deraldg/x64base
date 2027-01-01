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
import { cp } from 'node:fs/promises';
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
