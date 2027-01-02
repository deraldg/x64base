// @dottalk.file v1
// subsystem: gui
// layer: source
// owns: which apps this page shows, and where each one is: the first at /, any other under /<its id>
// project: project.x64base.gui
// lane: AIF-215
// owner: member.derald
// status: experimental
//
// One app comes from UIDEF_WEB_TITLE and the names beside it, as the launcher sets them.
// Several come from a JSON file that UIDEF_WEB_APPS names: a list of rows of HOUSE_Apps,
// by column name, each with the Database the SQL server at UIDEF_SERVER has for it
// (App_ID when it is left out), and Show, the address of its moving screens when the web
// server in front of this page has them, and Practice, the folder with its practice copies
// (lib/practice.js). tools/sqld/public_page/bundle.sh writes one.
// No Next.js and no React here: proxy.js and the tests read it too.
import { readFileSync } from 'node:fs';

/** proxy.js says with this which app an address is in; a browser's own is thrown away. */
export const APP_HEADER = 'x-x64base-app';
/** What an address of the page itself starts with, so no app can be called that. */
export const TAKEN = ['api', 'lists', 'practice', 'rows', 'screens', 'show', 'sql', 'tables'];
const ID = '[a-z][a-z0-9_-]*';
/** next.config.mjs: an address that starts with an app, without it. */
export const WITHOUT_APP = [{ source: `/:app((?!(?:${TAKEN.join('|')})(?:/|$))${ID})/:path*`, destination: '/:path*' }];

const app = (row, base, database) => ({
  id: row.App_ID ?? '', base, database, title: row.Title || 'x64base', about: row.About ?? '',
  menu: row.Menu ?? '', screens: row.Screens ?? '', theme: row.Theme ?? '', themes: row.Themes ?? 'HOUSE_Themes', prefs: row.Prefs ?? 'HOUSE_Prefs',
  language: row.Language ?? '', words: row.Words ?? '', region: row.Region ?? '', regions: row.Regions ?? 'HOUSE_Regions', zone: row.Time_Zone ?? '',
  pieces: ['Language', 'Region', 'Time_Zone'].filter((p) => row[p]),
  first: row.First_Action === 'open.screen' ? row.First_Target ?? '' : '',
  show: row.Show ?? '', practice: row.Practice ?? '',
  firstTable: row.First_Action === 'open.table' ? row.First_Target ?? '' : '',
});

/** The apps in the text of that file. A mistake is thrown, because the page can't start with it. */
export function readApps(text) {
  let rows;
  try { rows = JSON.parse(text); } catch { throw new Error('UIDEF_WEB_APPS: the file is not JSON.'); }
  if (!Array.isArray(rows) || !rows.length) throw new Error('UIDEF_WEB_APPS: the file must hold a list of apps.');
  const seen = new Set();
  return rows.map((row, i) => {
    const id = row?.App_ID;
    if (typeof id !== 'string' || !new RegExp(`^${ID}$`).test(id) || TAKEN.includes(id)) throw new Error(`UIDEF_WEB_APPS: "${id}" can't be an app's address.`);
    if (seen.has(id)) throw new Error(`UIDEF_WEB_APPS: ${id} is there twice.`);
    seen.add(id);
    return app(row, i ? `/${id}` : '', row.Database || id);
  });
}

const { env } = process;
/** Every app, the first one first. */
export const APPS = env.UIDEF_WEB_APPS ? readApps(readFileSync(env.UIDEF_WEB_APPS, 'utf8')) : [app({
  Title: env.UIDEF_WEB_TITLE, About: env.UIDEF_WEB_ABOUT, Menu: env.UIDEF_WEB_MENU, Screens: env.UIDEF_WEB_SCREENS,
  Practice: env.UIDEF_WEB_PRACTICE, Theme: env.UIDEF_WEB_THEME, Themes: env.UIDEF_WEB_THEMES ?? '', Prefs: env.UIDEF_WEB_PREFS ?? '', Language: env.UIDEF_WEB_LANGUAGE, Words: env.UIDEF_WEB_WORDS, Region: env.UIDEF_WEB_REGION, Regions: env.UIDEF_WEB_REGIONS ?? '', Time_Zone: env.UIDEF_WEB_TIME_ZONE, First_Action: env.UIDEF_WEB_FIRST_TABLE ? 'open.table' : 'open.screen', First_Target: env.UIDEF_WEB_FIRST_TABLE || env.UIDEF_WEB_FIRST,
}, '', '')];

/** The app among `apps` that an address is in, or null when it names one that is not there. */
export function appAt(pathname, apps = APPS) {
  const [, first = ''] = pathname.split('/', 2);
  return apps.find((a) => a.base === `/${first}`) ?? (new RegExp(`^${ID}$`).test(first) && !TAKEN.includes(first) ? null : apps[0]);
}
