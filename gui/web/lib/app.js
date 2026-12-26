// @dottalk.file v1
// subsystem: gui
// layer: source
// owns: what the pages ask for: the app's menu and tables, and one table's rows as text
// project: project.x64base.gui
// lane: AIF-201
// owner: member.derald
// status: experimental
import 'server-only';
import { cache } from 'react';
import { JdbcType, MetaKind } from '../../../bindings/js/src/index.js';
import { CannotRead, read } from './connection.js';
import { menuRows, planMenu } from './menu.js';
import { shownText } from './shown.js';

/** How many rows a page asks for: at first, then with each "Show more". */
export const ROW_STEPS = [200, 1000, 5000];

const at = (columns, name) => columns.findIndex((c) => c.name.toUpperCase() === name);

/** Runs `work`; a reason a person can act on comes back as { error }. */
async function answer(work) {
  try { return await work(); } catch (e) {
    if (e instanceof CannotRead) return { error: e.message };
    throw e;
  }
}

/** The table names, in name order. */
const tableNames = cache(async () => {
  const { columns, rows } = await read((db) => db.meta(MetaKind.Tables));
  const name = at(columns, 'TABLE_NAME');
  return rows.map((r) => r[name]).sort((a, b) => a.localeCompare(b, 'en', { sensitivity: 'base' }));
});

/** The app: its name, its menu and its tables. Read once for each page. */
export const loadApp = cache(async () => {
  const menuTable = process.env.UIDEF_WEB_MENU ?? '';
  const app = {
    title: process.env.UIDEF_WEB_TITLE || 'x64base',
    about: process.env.UIDEF_WEB_ABOUT ?? '',
    menuTable, bar: [], problems: [], tables: [], server: '',
  };
  const found = await answer(async () => {
    const tables = await tableNames();
    const server = await read(async (db) => `${db.welcome.serverName} ${db.welcome.serverVersion}`);
    const real = tables.find((t) => t.toLowerCase() === menuTable.toLowerCase());
    if (!real) return { tables, server, problems: [menuTable ? `The database has no menu table ${menuTable}.` : 'UIDEF_WEB_MENU does not name a menu table.'] };
    try {
      return { tables, server, ...planMenu(menuRows(await read((db) => db.query(`SELECT * FROM ${real}`))), tables) };
    } catch (e) {
      return { tables, server, problems: [e.message] };   // the tables still open without a menu
    }
  });
  return { ...app, ...found };
});

/**
 * One table's first rows, every value as the text to show:
 * { table, columns: [{ name, caption, right, help }], rows: string[][], total, limit }.
 */
export const loadTable = cache((asked, wanted) => answer(async () => {
  // The name goes into SQL only as the server's own list spells it.
  const table = (await tableNames()).find((t) => t.toLowerCase() === asked.toLowerCase());
  if (!table) return { error: `The database has no table ${asked}.` };
  const limit = ROW_STEPS.includes(wanted) ? wanted : ROW_STEPS[0];
  const [data, count, display] = await read((db) => Promise.all([
    db.query(`SELECT * FROM ${table}`, { maxRows: limit }),
    db.query(`SELECT COUNT(*) FROM ${table}`),
    db.meta(MetaKind.Display, table),
  ]));
  const col = Object.fromEntries(['TABLE_NAME', 'COLUMN_NAME', 'CAPTION', 'FORMAT', 'ALIGN', 'HIDDEN', 'HELP'].map((n) => [n, at(display.columns, n)]));
  const hints = new Map(display.rows.filter((r) => r[col.TABLE_NAME] === table).map((r) => [r[col.COLUMN_NAME].toUpperCase(), r]));
  const shown = data.columns.flatMap((c, i) => {
    const hint = hints.get(c.name.toUpperCase());
    const of = (name) => (hint?.[col[name]] ?? '').trim();
    if (of('HIDDEN') === 'YES') return [];
    return [{ i, type: c.x64Type, date: c.jdbcType === JdbcType.DATE, format: of('FORMAT'),
              head: { name: c.name, caption: of('CAPTION') || c.name, right: of('ALIGN').toLowerCase() === 'right', help: of('HELP') } }];
  });
  return {
    table, limit, total: Number(count.rows[0][0]),
    columns: shown.map((c) => c.head),
    rows: data.rows.map((row) => shown.map((c) => shownText(row[c.i], c.type, c.format, c.date))),
  };
}));
