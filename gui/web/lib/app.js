// @dottalk.file v1
// subsystem: gui
// layer: source
// owns: what the pages ask for: the app's menu, screens and tables, and the rows of one list as text
// project: project.x64base.gui
// lane: AIF-201
// owner: member.derald
// status: experimental
import 'server-only';
import { cookies, headers } from 'next/headers';
import { cache } from 'react';
import { JdbcType, MetaKind } from '../../../bindings/js/src/index.js';
import { APPS, APP_HEADER } from './apps.js';
import { CannotRead, databaseOf, hasEditLogin, hasSqlLogin, read as readFrom, whileClosed } from './connection.js';
import { KEPT } from './kept.js';
import { menuRows, planMenu } from './menu.js';
import { Copies, PRACTICE_COOKIE } from './practice.js';
import { readPrefs } from './prefs.js';
import { HOME, LIMITS, PUBLIC } from './public.js';
import { DATE_COOKIE, REGION_COOKIE, browserCode, chosenRegion, ownRegion, readRegions, styleOf } from './region.js';
import { listOf, readScreens, screenRows, sheetOf } from './screens.js';
import { nativeText, shownText } from './shown.js';
import { CLOCK_COOKIE, ZONE_COOKIE, chosenZone, isZone } from './zone.js';
import { literal, rowsOf } from './sql.js';
import { THEME_COOKIE, plainTheme, readTheme } from './theme.js';
import { LANGUAGES, WORDS } from './generated_words.js';
import { ENGLISH, LANGUAGE_COOKIE, chosenLanguage, plain, speaker } from './words.js';

/** How many rows a page asks for: at first, then with each "Show more". */
export const ROW_STEPS = LIMITS.rowSteps;

// An app's practice copies, by its database. On globalThis, because Next.js loads this module more than once.
const copies = (globalThis.x64baseCopies ??= new Map(hasEditLogin()
  ? APPS.filter((a) => a.practice).map((a) => [a.id, new Copies({ folder: a.practice, database: databaseOf(a.database), whileClosed })]) : []));

/** The row of the app this request is for (lib/apps.js); proxy.js says which. */
const ownApp = cache(async () => {
  const id = APPS.length === 1 ? '' : (await headers()).get(APP_HEADER);
  return APPS.find((a) => a.id === id) ?? APPS[0];
});
/** The app this request is for. `copies` is there when it has practice copies. A visitor who
 *  has one gets it as `slot`, and its database. */
export const thisApp = cache(async () => {
  const app = await ownApp(), mine = copies.get(app.id);
  if (!mine) return app;
  const word = (await cookies()).get(PRACTICE_COOKIE)?.value ?? '', slot = mine.of(word);
  if (!slot) return { ...app, copies: mine, lost: !!word };
  await slot.turn;   // a refresh first
  return { ...app, copies: mine, slot, word, database: slot.database };
});
/** Runs `ask(client)` on that app's database. */
export const read = async (ask) => readFrom((await thisApp()).database, ask);
/** One of the app's own SELECTs, kept when the tables do not change (lib/kept.js). */
const select = async (sql, maxRows = 0) => {
  const { database, slot } = await thisApp(), run = () => readFrom(database, (db) => db.query(sql, { maxRows }));
  return KEPT && !slot ? KEPT.ask(JSON.stringify([database, maxRows, sql]), run) : run();
};

/** The reader's language, for an app that has one, else English: { own, person, now }, codes of
 *  LANGUAGES. It asks ownApp(), not thisApp(), which waits for a visitor's copy: a change or a
 *  query may ask for a word while it holds one. */
const language = cache(async () => {
  const { language: app } = await ownApp();
  if (!app) return { own: ENGLISH, person: '', now: ENGLISH };
  return chosenLanguage(Object.keys(LANGUAGES), { app, browser: (await headers()).get('accept-language') ?? '', person: (await cookies()).get(LANGUAGE_COOKIE)?.value });
});
/** The words of a language, { english: text }; null for English. */
const wordsIn = (code) => {
  const at = Object.keys(LANGUAGES).indexOf(code);
  return at > 0 ? Object.fromEntries(WORDS.map((row) => [row[0], row[at]])) : null;
};
const SPEAKERS = new Map();
/** t() of lib/words.js, in the reader's language. */
export const speech = cache(async () => {
  const { now } = await language();
  if (!SPEAKERS.has(now)) SPEAKERS.set(now, speaker(wordsIn(now), now));
  return SPEAKERS.get(now);
});

/** own(english): the app's own word for it (its title, menu, captions and help) in the reader's language, from the
 *  table its row names in Words; dottalkpp/data/apps/README.md, "Language". English when there is no row, or no table. */
const ownSpeech = cache(async () => {
  const { words: table, language: app } = await thisApp(), { now } = await language();
  const real = app && now !== ENGLISH && table && await realTable(table);
  if (!real) return plain;
  const { columns, rows } = await select(`SELECT * FROM ${real} WHERE LANGUAGE = '${now}'`);   // now is one of LANGUAGES
  const english = at(columns, 'ENGLISH'), text = at(columns, 'TRANSLATION');
  return english < 0 || text < 0 ? plain : speaker(Object.fromEntries(rows.map((r) => [String(r[english]).trim(), String(r[text]).trim()])), now);
});

const at = (columns, name) => columns.findIndex((c) => c.name.toUpperCase() === name);

/** Runs `work`; a reason a person can act on comes back as { error }. A stranger can't, and
 *  the reason names files and logins, so a public page keeps it for its own log. */
export async function answer(work) {
  try { return await work(); } catch (e) {
    if (!(e instanceof CannotRead)) throw e;
    if (!PUBLIC) return { error: e.message };
    console.error(e.message);
    return { error: (await speech())('The database is not answering right now. Try again in a minute.') };
  }
}

/** The table names, in name order. */
const tableNames = cache(async () => {
  const { columns, rows } = await read((db) => db.meta(MetaKind.Tables));
  const name = at(columns, 'TABLE_NAME');
  return rows.map((r) => r[name]).sort((a, b) => a.localeCompare(b, 'en', { sensitivity: 'base' }));
});

/** A table's name as the server spells it, or undefined. Only that spelling goes into SQL. */
export const realTable = async (asked) => (await tableNames()).find((t) => t.toLowerCase() === asked.toLowerCase());

/** The designed screens (lib/screens.js), or a document with no screens when the app has no table of them. */
const loadScreens = cache(async () => {
  const { screens: asked } = await thisApp();
  const none = (error) => ({ ...readScreens([]), error });
  if (!asked) return none((await speech())('This app has no designed screens.'));
  const real = await realTable(asked);
  if (!real) return none(`The database has no table ${asked}, so there are no designed screens.`);
  try {
    const doc = readScreens(screenRows(await select(`SELECT * FROM ${real}`))), own = await ownSpeech();
    // doc.screens keeps the English captions: a menu row can name a screen by them.
    for (const { props } of doc.parts.values()) if (props.caption) props.caption = own(props.caption);
    return doc;
  } catch (e) {
    return none(`The screens in ${real} can't be used: ${e.message}`);
  }
});

/** The theme the reader picked, or else the one the app's row names (lib/theme.js), or the page's own colors. */
const loadTheme = async () => {
  const { theme: asked, themes: table } = await thisApp();
  if (!asked || !table) return plainTheme();
  const real = await realTable(table);
  if (!real) return plainTheme(`The database has no table ${table}, so the page uses its own colors.`);
  return readTheme(await select(`SELECT * FROM ${real}`), asked, (await cookies()).get(THEME_COOKIE)?.value);
};

/** The lines of the Preferences window (lib/prefs.js); none when the database has no table of them. */
const loadPrefs = async () => {
  const { prefs: table, pieces } = await thisApp(), real = table && await realTable(table);
  return real ? readPrefs(await select(`SELECT * FROM ${real}`), pieces) : { rows: [], problems: [] };
};

/** How this reader's region writes dates and numbers (lib/region.js), for an app that has a region, else null:
 *  { style, id, own, person, format, rows, problems }. own is the region the app's row gives; person and format are the reader's picks. */
const loadRegion = cache(async () => {
  const { region: app, regions: table } = await thisApp();
  if (!app) return null;
  const real = table && await realTable(table), jar = await cookies();
  const { rows, problems } = real ? readRegions(await select(`SELECT * FROM ${real}`)) : { rows: [], problems: [`The database has no table ${table}, so dates and numbers look as they do without a region.`] };
  const wishes = { app, computer: browserCode((await headers()).get('accept-language')), person: jar.get(REGION_COOKIE)?.value ?? '', format: jar.get(DATE_COOKIE)?.value ?? '' };
  return { rows, problems, style: styleOf(rows, wishes), id: chosenRegion(rows, wishes)?.id ?? '', own: ownRegion(rows, wishes) ?? null, person: wishes.person, format: wishes.format };
});

/** The time zone this reader sees a moment in (lib/zone.js), for an app that has one, else null: { id, own, auto, computer, person }.
 *  own is the zone without the reader's pick; computer is what the browser said, once it has (Shell.jsx). */
const loadZone = cache(async () => {
  const { zone: app } = await thisApp();
  if (!app) return null;
  const jar = await cookies(), computer = jar.get(CLOCK_COOKIE)?.value ?? '', person = jar.get(ZONE_COOKIE)?.value ?? '';
  return { id: chosenZone({ app, computer, person }), own: chosenZone({ app, computer }), auto: app === 'auto', computer, person: isZone(person) ? person : '' };
});

/** The app: its name, its menu, its screens, its theme and its tables. Read once for each page. */
export const loadApp = cache(async () => {
  const mine = await thisApp(), { menu: menuTable, screens: screenTable } = mine;
  const app = {
    title: mine.title, about: mine.about, base: mine.base, show: mine.show, firstTable: '',
    apps: APPS.length > 1 ? APPS.map((a) => ({ title: a.title, base: a.base, show: a.show })) : [],
    language: { ...await language(), all: mine.language ? LANGUAGES : null }, words: wordsIn((await language()).now),
    menuTable, bar: [], problems: [], screenTable, screenProblems: [], first: '', tables: [], server: '', sql: hasSqlLogin(), public: !!PUBLIC, home: HOME,
    practice: mine.slot ? 'on' : mine.lost ? 'lost' : mine.copies ? 'off' : '',
    themeTable: mine.themes, theme: plainTheme(), prefs: [], prefsTable: mine.prefs,
    region: null, regionTable: mine.regions,
  };
  const found = await answer(async () => {
    const tables = await tableNames(), own = await ownSpeech();
    if (mine.firstTable) app.firstTable = await realTable(mine.firstTable) ?? '';
    const server = await read(async (db) => `${db.welcome.serverName} ${db.welcome.serverVersion}`);
    const doc = await loadScreens();
    const known = {
      tables, server, title: own(mine.title), about: own(mine.about), theme: await loadTheme(), region: await loadRegion(), zone: await loadZone(), first: doc.screens[0] ? sheetOf(doc, mine.first || doc.screens[0].id)?.id ?? '' : '',
      screenProblems: screenTable ? [doc.error, ...doc.problems].filter(Boolean) : [],
    };
    const real = await realTable(menuTable);
    if (!real) return { ...known, problems: [menuTable ? `The database has no menu table ${menuTable}.` : 'This app names no menu table.'] };
    try {
      const rows = menuRows(await select(`SELECT * FROM ${real}`)).map((r) => ({ ...r, caption: own(r.caption), message: own(r.message) }));
      // An app has the Preferences window when its menu asks for it.
      const prefs = rows.some((r) => r.action === 'edit.preferences') ? await loadPrefs() : { rows: [], problems: [] };
      const { bar, problems } = planMenu(rows, tables, doc.screens, app.practice, prefs.rows.length > 0, await speech());
      return { ...known, bar, problems: [...problems, ...prefs.problems], prefs: prefs.rows };
    } catch (e) {
      return { ...known, problems: [e.message] };   // the tables still open without a menu
    }
  });
  return { ...app, ...found };
});

/** A table's display hints and rules, by field name in capitals: { X64_TYPE, CAPTION, FORMAT, ALIGN, HIDDEN, HELP, ... }. */
export const hintsOf = cache(async (table) => {
  const { columns, rows } = await read((db) => db.meta(MetaKind.Display, table)), own = await ownSpeech();
  const col = ['X64_TYPE', 'CAPTION', 'FORMAT', 'ALIGN', 'HIDDEN', 'HELP', 'FIELD_LENGTH', 'FIELD_DECIMALS', 'REQUIRED', 'DEFAULT_VALUE'].map((n) => [n, at(columns, n)]);
  const name = at(columns, 'COLUMN_NAME'), of = at(columns, 'TABLE_NAME');
  return new Map(rows.filter((r) => r[of] === table).map((r) => [r[name].toUpperCase(), Object.fromEntries([['NAME', r[name]], ...col.map(([n, i]) => [n, n === 'CAPTION' || n === 'HELP' ? own(String(r[i] ?? '').trim()) : String(r[i] ?? '').trim()])])]));
});
/** The one field a table's rows are named by, or '' when it declares none. */
export const keyOf = cache(async (table) => {
  const { columns, rows } = await read((db) => db.meta(MetaKind.PrimaryKeys, table));
  const of = at(columns, 'TABLE_NAME'), mine = rows.filter((r) => r[of] === table);
  return mine.length === 1 ? mine[0][at(columns, 'COLUMN_NAME')] : '';
});
/** Can a visitor change this table's rows? Only on a practice copy, and not what draws the page itself. */
export const editable = cache(async (table) => {
  const app = await thisApp();
  return !!app.slot && ![app.menu, app.screens, app.themes, app.prefs, app.regions, app.words].some((t) => t.toLowerCase() === table.toLowerCase()) && !!(await keyOf(table));
});

/**
 * The first `limit` rows of a table, every value as the text to show:
 * { columns: [{ name, caption, right, help }], rows: string[][], total, limit, keys }.
 * total is null when only "more than these" is known. `fields` limits the columns; a
 * `where` is SQL; a `view` is a view's SELECT, run instead of the table, which then only
 * describes the columns; `where` then picks among its rows. keys has, for each name in `keep`, that field of every row as
 * x64base holds it. edit is there when the rows can be changed: { table, ids }, each row's key.
 */
async function readRows({ table, limit, fields = [], where = '', view = '', keep = [] }) {
  const style = (await loadRegion())?.style, zone = (await loadZone())?.id;
  const hints = await hintsOf(table), key = !view && await editable(table) ? await keyOf(table) : '';
  const data = await select(rowsOf(table, view, where), limit);
  const total = data.rows.length < limit ? data.rows.length
    : view ? (data.more ? null : data.rows.length)
    : Number((await select(`SELECT COUNT(*) FROM ${table}${where && ` WHERE ${where}`}`)).rows[0][0]);
  const wanted = fields.length ? fields.map((f) => at(data.columns, f.toUpperCase())).filter((i) => i >= 0) : data.columns.map((_, i) => i);
  const shown = wanted.flatMap((i) => {
    const c = data.columns[i], hint = hints.get(c.name.toUpperCase());
    if (hint?.HIDDEN === 'YES') return [];
    return [{ i, type: c.x64Type, date: c.jdbcType === JdbcType.DATE, format: hint?.FORMAT ?? '',
              head: { name: c.name, caption: hint?.CAPTION || c.name, right: hint?.ALIGN.toLowerCase() === 'right', help: hint?.HELP ?? '' } }];
  });
  const kept = keep.map((name) => [name, at(data.columns, name.toUpperCase())]).filter(([, i]) => i >= 0);
  const named = key ? at(data.columns, key.toUpperCase()) : -1;
  return {
    limit, total,
    edit: named < 0 ? null : { table, ids: data.rows.map((row) => nativeText(row[named]).trim()) },
    columns: shown.map((c) => c.head),
    rows: data.rows.map((row) => shown.map((c) => shownText(row[c.i], c.type, c.format, c.date, style, zone))),
    keys: Object.fromEntries(kept.map(([name, i]) => [name, data.rows.map((row) => nativeText(row[i]).trim())])),
  };
}

const rowStep = (wanted, first) => (wanted === first || ROW_STEPS.includes(wanted) ? wanted : first);

/** One table's first rows, for its own page: readRows()'s answer with `table`, or { error }. */
export const loadTable = cache((asked, wanted) => answer(async () => {
  const table = await realTable(asked);
  if (!table) return { error: (await speech())('The database has no table {table}.', { table: asked }) };
  return { table, ...await readRows({ table, limit: rowStep(wanted, ROW_STEPS[0]) }) };
}));

/**
 * The rows of one list on a designed screen: readRows()'s answer, or { error }. `value`
 * is what the row selected in the list it follows has in the field they share.
 */
export const loadList = cache((id, value, wanted) => answer(async () => {
  const doc = await loadScreens(), list = listOf(doc, id);
  if (!list) return { error: doc.error || (await speech())('There is no list {list} on the designed screens.', { list: id }) };
  const table = await realTable(list.table);
  if (!table) return { error: (await speech())('The database has no table {table}.', { table: list.table }) };
  const limit = rowStep(wanted, list.rows);
  let where = '';
  if (list.follows) {
    if (!value) return { limit, total: 0, columns: [], rows: [], keys: {} };   // nothing is selected, or its field is blank
    const { field } = list.follows, type = (await hintsOf(table)).get(field.toUpperCase())?.X64_TYPE;
    const equal = type && literal(type, value);
    if (!equal) return { error: (await speech())("{table} can't be read by {field} = {value}.", { table, field, value }) };
    where = `${field} = ${equal}`;
  }
  const keep = [...new Set(doc.relations.filter((r) => doc.tables.get(r.parent) === list.table).map((r) => r.on))];
  return readRows({ table, limit, fields: list.fields, where, view: list.select, keep });
}));

/**
 * A designed screen ready to draw: sheetOf()'s answer with `lists`, the first rows of
 * every list that shows at the start, by list id, each { value, data }. { error } when
 * there is no such screen.
 */
export const loadSheet = cache((asked) => answer(async () => {
  const doc = await loadScreens(), sheet = sheetOf(doc, asked);
  if (!sheet) return { error: doc.error || (await speech())('There is no screen {screen}.', { screen: asked }) };
  const lists = {};
  const fill = async (part) => {
    if (part.kind === 'pageset') return fill(part.under.find((p) => p.id === sheet.open[part.id]));
    if (part.kind === 'grid') {
      const above = part.list.follows;
      const value = above ? lists[above.list]?.data.keys?.[above.field]?.[0] ?? '' : '';   // the first row starts selected
      lists[part.id] = { value, data: await loadList(part.id, value) };
    }
    for (const p of part.under) await fill(p);
  };
  await fill(sheet.body);
  return { ...sheet, lists };
}));
