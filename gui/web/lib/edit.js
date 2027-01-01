// @dottalk.file v1
// subsystem: gui
// layer: source
// owns: the form of one row of a practice copy, and saving, adding or deleting that row
// project: project.x64base.gui
// lane: AIF-215
// owner: member.derald
// status: experimental
//
// A visitor sends values, never SQL: which table, which key and which fields are looked up
// here (lib/rules.js makes the statements). Each statement names one row by its primary key.
// It is saved at once, because an open transaction would hold the row for nobody.
import 'server-only';
import { MetaKind, ServerError } from '../../../bindings/js/src/index.js';
import { answer, editable, hintsOf, keyOf, read, realTable, speech, thisApp } from './app.js';
import { change } from './connection.js';
import { boxesOf, insertOf, plainRefusal, toLiteral, updateOf, wrongWith } from './rules.js';
import { nativeText } from './shown.js';

const gone = (t) => ({ error: t('Your practice copy has been put away. Press Try editing to get a new one.'), gone: true });
const textOf = (v) => nativeText(v).trimEnd();

/** The fields of unique keys and the links to other tables, for boxesOf(). */
async function rulesOf(table) {
  const list = async (kind) => {
    const { columns, rows } = await read((db) => db.meta(kind, table));
    return rows.map((r) => Object.fromEntries(columns.map((c, i) => [c.name, r[i]])));
  };
  const unique = (await list(MetaKind.UniqueKeys)).filter((r) => r.TABLE_NAME === table).map((r) => r.COLUMN_NAME.toUpperCase());
  const pairs = (await list(MetaKind.ImportedKeys)).filter((r) => r.FKTABLE_NAME.toUpperCase() === table.toUpperCase()), links = [];
  // A link of two fields has a second row, KEY_SEQ 2; those are not checked.
  for (const r of pairs) {
    if (Number(r.KEY_SEQ) === 1) links.push({ field: r.FKCOLUMN_NAME.toUpperCase(), parent: r.PKTABLE_NAME, parentField: r.PKCOLUMN_NAME });
    else if (Number(r.KEY_SEQ) === 2) links.pop();
  }
  return { unique, links };
}

/** What the form and the statements need to know: { table, key, links, boxes }, or { error }. */
async function shapeOf(asked, adding) {
  const t = await speech();
  if (!(await thisApp()).slot) return gone(t);
  const table = await realTable(asked);
  if (!table) return { error: t('The database has no table {table}.', { table: asked }) };
  if (!await editable(table)) return { error: t("The rows of {table} can't be changed here.", { table }) };
  const key = await keyOf(table), { unique, links } = await rulesOf(table);
  return { table, key, links, boxes: boxesOf({ hints: await hintsOf(table), key, unique, links, adding, t }) };
}

const noRow = (t) => ({ error: t('This row is not there any more.'), changed: true });

/** The form for the row `id`, or for a new row when it is '': { table, id, boxes }, each box with its `value`; or { error }. */
export const formOf = (asked, id) => answer(async () => {
  const { error, gone: away, table, key, boxes } = await shapeOf(asked, !id), t = await speech();
  if (error) return { error, gone: away };
  if (!id) return { table, id, boxes: boxes.map((b) => ({ ...b, value: b.standard })) };
  if (!/^\d+$/.test(id)) return noRow(t);
  const { columns, rows } = await read((db) => db.query(`SELECT * FROM ${table} WHERE ${key} = ${id}`, { maxRows: 1 }));
  if (!rows.length) return noRow(t);
  const now = new Map(columns.map((c, i) => [c.name.toUpperCase(), textOf(rows[0][i])]));
  return { table, id, boxes: boxes.map((b) => ({ ...b, value: now.get(b.name.toUpperCase()) ?? '' })) };
});

/** The boxes with a wrong value, as { name: why }. A link's number must be in the table it points to; blank means none. */
async function mistakes(shape, boxes, values) {
  const wrong = {}, t = await speech();
  for (const box of boxes) {
    const typed = values[box.name], why = wrongWith(box, typed, t);
    if (why) { wrong[box.name] = why; continue; }
    const link = typed.trim() && shape.links.find((l) => l.field === box.name.toUpperCase());
    if (!link) continue;
    const parent = await realTable(link.parent), field = parent && (await hintsOf(parent)).get(link.parentField.toUpperCase());
    if (!field) { wrong[box.name] = t('It could not be checked: the database has no {field}.', { field: `${link.parent}.${link.parentField}` }); continue; }
    const { sql, error } = toLiteral(field.X64_TYPE.toUpperCase(), typed, t);
    const found = !error && (await read((db) => db.query(`SELECT ${field.NAME} FROM ${parent} WHERE ${field.NAME} = ${sql}`, { maxRows: 1 }))).rows.length;
    if (!found) wrong[box.name] = error ?? t('{value} is not in {table}.', { value: typed.trim(), table: parent });
  }
  return wrong;
}

/**
 * Does one change: { todo: 'save' | 'add' | 'delete', table, id, values, was }. `values` and
 * `was` hold text by field name: what is in the form, and what was in it when it opened.
 * { done, id }, or { error }, or { wrong: { field: why } }; `changed` says that the lists are out of date.
 */
export const changeRow = ({ todo, table: asked, id, values, was }) => answer(async () => {
  const { copies, slot, word } = await thisApp(), adding = todo === 'add', t = await speech();
  const shape = await shapeOf(asked, adding);
  if (shape.error) return shape;
  const { table, key, boxes } = shape;
  if (!adding && !/^\d+$/.test(id)) return noRow(t);
  const mine = boxes.filter((b) => (adding ? true : !b.locked && b.name in values && values[b.name] !== was[b.name]));
  if (todo === 'save' && !mine.length) return { done: t('Nothing was different, so nothing was saved.'), id };
  if (mine.some((b) => typeof values[b.name] !== 'string' || (!adding && typeof was[b.name] !== 'string'))) return { error: t('This form is not whole. Open it again.') };

  if (todo !== 'delete') {
    const wrong = await mistakes(shape, mine, values);
    if (Object.keys(wrong).length) return { wrong };
  }
  const sql = adding ? insertOf(table, mine, values) : todo === 'save' ? updateOf(table, key, id, mine, values, was) : `DELETE FROM ${table} WHERE ${key} = ${id}`;
  if (!sql) return { error: t('Fill in at least one box.') };

  // In here only change(): whatever asks thisApp() waits for this turn to end.
  return copies.inTurn(slot, async () => {
    if (slot.word !== word) return gone(t);
    const full = copies.spend(slot, adding, t);
    if (full) return { error: full };
    let result;
    try { result = await change(slot.database, (db) => db.query(sql)); } catch (e) {
      if (!(e instanceof ServerError) || e.closesConnection) throw e;
      return { error: plainRefusal(e.message, boxes, t) };
    }
    if (adding) return { done: t('The row was added.'), id: result.rows.length ? nativeText(result.rows[0][0]).trim() : '', changed: true };
    if (Number(result.affected) === 1) return { done: t(todo === 'save' ? 'The row was saved.' : 'The row was deleted.'), id, changed: true };
    const { rows } = await change(slot.database, (db) => db.query(`SELECT ${key} FROM ${table} WHERE ${key} = ${id}`, { maxRows: 1 }));
    return rows.length ? { error: t('This row was changed in another tab since you opened it. Close the form and open it again.'), changed: true } : noRow(t);
  });
});
