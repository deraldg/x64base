// @dottalk.file v1
// subsystem: gui
// layer: source
// owns: the SELECT of a list, a value from a row as a literal in it, and a clicked name as a word of its own
// project: project.x64base.gui
// lane: AIF-201
// owner: member.derald
// status: experimental
//
// XWP has no parameters yet, so a value goes in the text of the SELECT. The number rule
// is to_literal() of gui/uidef/uidef_sql_literal.hpp; the text rule is text() of the
// JDBC driver's Parameters.java, because SQLSEL reads a backslash as an escape.

/** The literal for a field of x64 type `type`, or undefined when `text` cannot be one. */
export function literal(type, text) {
  if ('NFIBY'.includes(type)) return /^-?\d+(\.\d+)?$/.test(text) ? `(${text})` : undefined;
  if (type === 'C' || type === 'V') return text.includes('\0') ? undefined : `('${text.replaceAll('\\', '\\\\').replaceAll("'", "''")}')`;
  return undefined;
}

/** The rows of a table, or of a view's SELECT, whose fields pass `where`. The server knows
 *  no views, so a view that follows another list is put in the FROM; its own order stays. */
export function rowsOf(table, view, where) {
  if (view && !where) return view;
  return `SELECT * FROM ${view ? `(${view}) v` : table}${where && ` WHERE ${where}`}`;
}

/** `name` with the spaces it needs to stay a word of its own between `before` and `after`. */
export const asWord = (before, name, after) => `${/[^\s.(]$/.test(before) ? ' ' : ''}${name}${/^[\w'"]/.test(after) ? ' ' : ''}`;

/** The query a link brings along, as in /sql#ask=SELECT%201, or ''. What follows the # stays in the browser. */
export function askedBy(hash) {
  if (!hash.startsWith('#ask=')) return '';
  try { return decodeURIComponent(hash.slice(5)); } catch { return ''; }
}
