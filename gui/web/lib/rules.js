// @dottalk.file v1
// subsystem: gui
// layer: source
// owns: the rules a changed row must pass, and the statements that change one
// project: project.x64base.gui
// lane: AIF-215
// owner: member.derald
// status: experimental
//
// The rules and most of the words are those of gui/uidef/uidef_rules.hpp and
// uidef_sql_literal.hpp, which have the authority: the desktop app and this page must
// behave alike. Two things differ. The page saves a whole row at once, where the desktop
// app stages one cell. And a link to another table is checked whether its table calls it
// HARD or SOFT, because a visitor has no other way to see that a number means nothing.
// No Next.js and no React here.

import { plain } from './words.js';

/** Types a box can't hold. The desktop app's Add row form leaves out the same ones, and B. */
const NO_BOX = 'TGW';

/**
 * What was typed, as a SQLSEL literal: { sql } or { error }. A blank number or date is NULL.
 * A backslash is an escape in SQLSEL, so it is doubled.
 */
export function toLiteral(type, typed, t = plain) {
  const v = typed.trim();
  switch (type) {
    case 'N': case 'F': case 'I': case 'B': case 'Y':
      if (!v) return { sql: 'NULL' };
      return /^-?\d+(\.\d+)?$/.test(v) ? { sql: v } : { error: t("'{value}' is not a number.", { value: v }) };
    case 'D': {
      if (!v) return { sql: 'NULL' };
      const m = /^(\d{4})-?(\d{2})-?(\d{2})$/.exec(v);
      return m ? { sql: `DATE '${m[1]}-${m[2]}-${m[3]}'` } : { error: t("'{value}' is not a date (YYYY-MM-DD).", { value: v }) };
    }
    case 'L':
      if (/^(T|Y|\.T\.|TRUE)$/i.test(v)) return { sql: 'TRUE' };
      return /^(F|N|\.F\.|FALSE)$/i.test(v) ? { sql: 'FALSE' } : { error: t("'{value}' is not T or F.", { value: v }) };
    case 'C': case 'V': case 'M':
      if (typed.includes('\0') || !typed.isWellFormed()) return { error: t('This text has a character that cannot be stored.') };
      return { sql: `'${typed.replaceAll('\\', '\\\\').replaceAll("'", "''")}'` };
    default: return { error: t('Fields of type {type} are not edited here.', { type }) };
  }
}

/** SQL that is true while a field still holds `was`, what the form showed; '' for a type that is not compared. */
export function stillHolds({ name, type }, was) {
  if ('BMTGW'.includes(type)) return '';
  if (!was.trim()) return `(${name} IS NULL OR EMPTY(${name}))`;
  const { sql } = toLiteral(type, was);
  return sql && sql !== 'NULL' ? `${name} = ${sql}` : '';
}

/**
 * The boxes of the form for a row: { name, caption, type, length, decimals, required,
 * standard, help, locked, parent }. `hints` is hintsOf() of lib/app.js, `unique` the fields
 * of unique keys and `links` [{ field, parent }], names in capitals. A new row has no box for
 * what can't be typed; a saved one shows it, locked and with the reason.
 */
export function boxesOf({ hints, key, unique = [], links = [], adding, t = plain }) {
  return [...hints.values()].flatMap((h) => {
    const name = h.NAME, upper = name.toUpperCase(), type = h.X64_TYPE.toUpperCase(), caption = h.CAPTION || name;
    if (h.HIDDEN === 'YES' || upper === key.toUpperCase()) return [];
    if (adding && (NO_BOX.includes(type) || type === 'B')) return [];
    const locked = adding ? '' : NO_BOX.includes(type) ? t('Fields of type {type} are not edited here.', { type })
      : unique.includes(upper) ? t("{field} is set when the row is added and can't be changed.", { field: caption }) : '';
    return [{
      name, caption, type, length: Number(h.FIELD_LENGTH), decimals: Number(h.FIELD_DECIMALS), help: h.HELP, locked,
      required: h.REQUIRED === 'YES' && !(adding && h.DEFAULT_VALUE), standard: h.DEFAULT_VALUE, parent: links.find((l) => l.field === upper)?.parent ?? '',
    }];
  });
}

/** What is wrong with a value typed in a box, before the database is asked; or ''. */
export function wrongWith(box, typed, t = plain) {
  if (box.locked) return box.locked;
  if (box.required && !typed.trim()) return t('A value is required.');
  // The engine would refuse it too, in the words of a program.
  if (box.type === 'C' && typed.trimEnd().length > box.length) return t('At most {n} characters fit.', { n: box.length });
  return toLiteral(box.type, typed, t).error ?? '';
}

/** The INSERT for `values` ({ name: typed }); a blank box is left out. '' when all are blank. */
export function insertOf(table, boxes, values) {
  const filled = boxes.filter((b) => values[b.name]?.trim());
  return filled.length ? `INSERT INTO ${table} (${filled.map((b) => b.name).join(', ')}) VALUES (${filled.map((b) => toLiteral(b.type, values[b.name]).sql).join(', ')})` : '';
}

/** The UPDATE of the row whose key is `id`, as long as each changed field still holds what the form showed. */
export function updateOf(table, key, id, boxes, values, was) {
  const checks = boxes.map((b) => stillHolds(b, was[b.name])).filter(Boolean);
  return `UPDATE ${table} SET ${boxes.map((b) => `${b.name} = ${toLiteral(b.type, values[b.name]).sql}`).join(', ')} WHERE ${[`${key} = ${id}`, ...checks].join(' AND ')}`;
}

/** The engine's refusal of a change as one sentence for the person at the form. */
export function plainRefusal(said, boxes, t = plain) {
  const captionOf = (name) => boxes.find((b) => b.name.toUpperCase() === name.trim().toUpperCase())?.caption ?? name.trim();
  const twice = /would repeat unique key \S+ \(([^)]*)\) = (.*?), already held by /.exec(said);
  if (twice) return t('{fields}: {value} is already used by another row. Nothing was written.', { fields: twice[1].split(',').map(captionOf).join(', '), value: twice[2] });
  const why = said.split(/(?:INSERT|UPDATE|DELETE) refused -- /).at(-1);
  return why.replace(/(^|; )(\w+): a value is required(?: \(\w+ is required\))?/gi, (_, before, name) => `${before && '. '}${t('{field}: a value is required', { field: captionOf(name) })}`);
}
