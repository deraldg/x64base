// @dottalk.file v1
// subsystem: gui
// layer: source
// owns: what the SQL page asks for: one query as text to show, and the fields of a table
// project: project.x64base.gui
// lane: AIF-215
// owner: member.derald
// status: experimental
//
// The SQL server decides what may run: the connection is read-only and the login holds
// data.sql.read only, so nothing here looks into the text of a query.
import 'server-only';
import { JdbcType, MetaKind, ServerError } from '../../../bindings/js/src/index.js';
import { ROW_STEPS, answer, read, realTable, speech, thisApp } from './app.js';
import { onSql } from './connection.js';
import { nativeText } from './shown.js';

const NUMBERS = new Set([JdbcType.BIGINT, JdbcType.INTEGER, JdbcType.DECIMAL, JdbcType.DOUBLE]);
// What the server says is for a program; these are the same thing for the person who asked.
const PLAINLY = {
  57014: 'This query ran longer than this login may. Add a WHERE or a join condition.',
  '08P01': 'The SQL server and this page do not understand each other. Restart both.',
};

/**
 * Runs one query. { columns, rows, total, limit, ms }, where a NULL stays null and total
 * is null when there are more rows; or { error, state }. Columns carry field names, not
 * captions, because a query has to use them.
 */
export const runQuery = (sql, wanted, signal) => answer(async () => onSql((await thisApp()).database, async (db) => {
  const t = await speech();
  const limit = ROW_STEPS.includes(wanted) ? wanted : ROW_STEPS[0];
  const start = performance.now();
  try {
    const { columns, rows, more } = await db.query(sql, { maxRows: limit, signal });
    return {
      columns: columns.map((c) => ({ name: c.name, caption: c.name, right: NUMBERS.has(c.jdbcType), help: '' })),
      rows: rows.map((row) => row.map((v) => (v === null ? null : nativeText(v)))),
      total: more ? null : rows.length, limit, ms: Math.round(performance.now() - start),
    };
  } catch (e) {
    if (e instanceof ServerError) {
      const unknown = e.state === '42S02' && /'([^']+)'/.exec(e.message);   // "SQLSEL: table 'X' is not open."
      if (unknown) return { error: t('The database has no table {table}. Click a name in the list to put it in the query.', { table: unknown[1] }), state: e.state };
      return { error: PLAINLY[e.state] ? t(PLAINLY[e.state]) : e.message.trim(), state: e.state };
    }
    if (!db.connected) return { error: t('The SQL server ended the connection during this query. It may have needed too much time. Try a smaller one.') };
    throw e;
  }
}));

/** The fields of a table: { fields: [{ name, type }] }, type as 'N(8,2)'; or { error }. */
export const fieldsOf = (asked) => answer(async () => {
  const table = await realTable(asked);
  if (!table) return { error: (await speech())('The database has no table {table}.', { table: asked }) };
  const { columns, rows } = await read((db) => db.meta(MetaKind.Display, table));
  const at = (name) => columns.findIndex((c) => c.name === name);
  const [of, name, type, length, decimals] = ['TABLE_NAME', 'COLUMN_NAME', 'X64_TYPE', 'FIELD_LENGTH', 'FIELD_DECIMALS'].map(at);
  return {
    fields: rows.filter((r) => r[of] === table).map((r) => {
      const t = r[type].trim(), size = 'CNF'.includes(t) ? `(${r[length]}${Number(r[decimals]) ? `,${r[decimals]}` : ''})` : '';
      return { name: r[name], type: t + size };
    }),
  };
});
