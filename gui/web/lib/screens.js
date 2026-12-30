// @dottalk.file v1
// subsystem: gui
// layer: source
// owns: what the rows of a table of designed screens mean on a web page
// project: project.x64base.gui
// lane: AIF-201
// owner: member.derald
// status: experimental
//
// The rules of gui/uidef/uidef_document.cpp (which part can be drawn, a view inside a
// view) and of follow() in uidef_screen.cpp (which list follows which), which have the
// authority: one table, two renderers. No Next.js and no React here.

/** The columns read. The others of a UIDEF document say nothing to this page. */
const COLUMNS = ['reckind', 'objid', 'parent', 'ordinal', 'kind', 'flow', 'binding', 'props', 'source'];
const HOLDERS = new Set(['form', 'panel', 'page', 'pageset']);
const DRAWN = new Set([...HOLDERS, 'label', 'grid', 'statusbar']);
const RECORD = new Set(['text', 'check']);   // boxes that show one record
const NO = new Set(['', 'false', '.f.', 'f', '0', 'no', 'off']);
const DEFAULT_ROWS = 20, MOST_ROWS = 200;

/** Each "Name = value" line, as [name in lower case, value]. */
const lines = (text) => text.split(/\r?\n/).flatMap((line) => {
  const at = line.indexOf(' = ');
  return at < 0 ? [] : [[line.slice(0, at).trim().toLowerCase(), line.slice(at + 3).trim()]];
});
const properties = (text) => Object.fromEntries(lines(text).map(([name, value]) => [name, value.replace(/^"+|"+$/g, '')]));

/** The rows of `SELECT * FROM <table of screens>` as records with the names used here. */
export function screenRows({ columns, rows }) {
  const at = Object.fromEntries(columns.map((c, i) => [c.name.toLowerCase(), i]));
  const missing = COLUMNS.filter((n) => !(n in at));
  if (missing.length) throw new Error(`The table of screens has no column ${missing.join(', ')}.`);
  return rows.map((row) => Object.fromEntries(COLUMNS.map((n) => [n, String(row[at[n]] ?? '').trim()])));
}

const AFTER_A_TABLE = /^\s*(WHERE|GROUP|ORDER|HAVING|LIMIT|JOIN|INNER|LEFT|RIGHT|FULL|CROSS|NATURAL|ON|USING|UNION|INTERSECT|EXCEPT)(\s|$)/i;

/** A SELECT that reads another view gets that view's SELECT in its place: the server knows no views. */
function wholeSelect(views, key, above = []) {
  if (above.includes(key)) throw new Error(`The view ${views.get(key).name} reads itself.`);
  const { select } = views.get(key);
  return select.replace(/\b(FROM|JOIN)\s+(\w+)/gi, (all, word, name, at) => {
    if (!views.has(name.toLowerCase())) return all;
    const rest = select.slice(at + all.length);
    const named = /^\s*\w+(\s|$)/.test(rest) && !AFTER_A_TABLE.test(rest);
    return `${word} (${wholeSelect(views, name.toLowerCase(), [...above, key])})${named ? '' : ` AS ${name}`}`;
  });
}

function readSource(doc, source) {
  const views = new Map();
  let alias = '';
  for (const [name, value] of lines(source)) {
    if (name === 'alias') alias = value.toLowerCase();
    else if (name === 'table' && alias) { if (!doc.tables.has(alias)) doc.tables.set(alias, value.replace(/\.dbf$/i, '')); }
    else if (name === 'relation') {
      const [, parent, child, on] = /^(.+?) -> (.+?) ON (.+)$/.exec(value) ?? [];
      if (on) doc.relations.push({ parent: parent.trim().toLowerCase(), child: child.trim().toLowerCase(), on: on.trim() });
      else doc.problems.push(`The relation "${value}" has no ON field.`);
    } else if (name === 'view') {
      const [, view, select] = /^(\w+)\s+AS\s+(SELECT\s.+)$/i.exec(value) ?? [];
      if (!select) throw new Error(`A View line must be <name> AS SELECT ..., not "${value}".`);
      views.set(view.toLowerCase(), { name: view, select });
    }
  }
  for (const key of views.keys()) doc.views.set(key, wholeSelect(views, key));
}

const SELECTORS = new Set(['', 'left', 'right', 'both', 'none']);   // '' = the row does not say

/** Why a part is left out, or ''. */
function whyNot(doc, part) {
  const { kind, binding, props } = part, holder = doc.parts.get(part.parent).kind;
  if (RECORD.has(kind)) return 'a box that shows one record is only in the desktop app so far.';
  if (!DRAWN.has(kind)) return `a ${kind || 'part of no kind'} cannot be drawn here.`;
  if (kind === 'form') return 'a window inside a window cannot be drawn.';
  if (!HOLDERS.has(holder)) return `it is inside a ${holder}, which holds nothing.`;
  if ((kind === 'page') !== (holder === 'pageset')) return kind === 'page' ? 'a page must be in a pageset.' : 'a pageset holds only pages.';
  if (kind !== 'grid') return '';
  const fields = binding.split(',').map((f) => /^\s*(\w+)\.(\*|\w+)\s*$/.exec(f));
  if (fields.some((f) => !f || f[1].toLowerCase() !== fields[0][1].toLowerCase())) return `its BINDING "${binding}" must name one table, such as students.*`;
  if (!doc.tables.has(fields[0][1].toLowerCase())) return `SOURCE opens no table ${fields[0][1]}.`;
  if (!SELECTORS.has((props.rowselector ?? '').toLowerCase())) return `RowSelector ${props.rowselector} is not left, right, both or none.`;
  if (props.view && !doc.views.has(props.view.toLowerCase())) return `SOURCE has no View ${props.view}.`;
  if (props.filter) return 'a list with a Filter of its own is only in the desktop app so far.';
  return '';
}

/**
 * The document: { error, problems, form, parts, tables, relations, views, screens }.
 * `parts` maps an id to { id, parent, kind, flow, binding, props, under }; `under` holds
 * the ids of the parts in it that are drawn, in order. `screens` has every tab as
 * { id, path }, the way a menu row can name it.
 */
export function readScreens(rows) {
  const doc = { error: '', problems: [], form: '', parts: new Map(), tables: new Map(), relations: [], views: new Map(), screens: [] };
  try {
    for (const r of rows) if (r.reckind.toUpperCase() === 'DOC') readSource(doc, r.source);
  } catch (e) { doc.error = e.message; return doc; }

  const asked = new Map();   // every row's, before any is refused
  const objects = rows.filter((r) => r.reckind.toUpperCase() === 'OBJ').sort((a, b) => Number(a.ordinal) - Number(b.ordinal));
  for (const r of objects) {
    if (!r.objid) { doc.problems.push('A row has no OBJID, so it is left out.'); continue; }
    if (doc.parts.has(r.objid)) { doc.problems.push(`There are two rows with the OBJID ${r.objid}; the second is left out.`); continue; }
    const part = { id: r.objid, parent: r.parent, kind: r.kind.toLowerCase(), flow: r.flow.toLowerCase(), binding: r.binding, props: properties(r.props), under: [] };
    doc.parts.set(part.id, part);
    if (!part.parent && part.kind === 'form' && NO.has((part.props.modal ?? '').toLowerCase()) && !doc.form) doc.form = part.id;
    else asked.set(part.parent, [...(asked.get(part.parent) ?? []), part.id]);
  }
  if (!doc.form) { doc.error = 'The table of screens has no window: a row of KIND form with no PARENT.'; return doc; }

  // From the window down, so a row in no window, or in itself, is never met.
  const met = new Set([doc.form]);
  const keep = (id, drawn, path) => {
    for (const child of asked.get(id) ?? []) {
      met.add(child);
      const part = doc.parts.get(child);
      const why = drawn ? whyNot(doc, part) : '';
      if (why) doc.problems.push(`${child} is left out: ${why}`);
      const good = drawn && !why;
      const here = part.kind === 'page' ? [...path, part.props.caption ?? ''] : path;
      if (good) {
        doc.parts.get(id).under.push(child);
        if (part.kind === 'page') doc.screens.push({ id: child, path: here.join(' / ') });
      }
      keep(child, good, here);
    }
  };
  keep(doc.form, true, []);
  for (const id of doc.parts.keys()) if (!met.has(id)) doc.problems.push(`${id} is left out: it is not in the window ${doc.form}.`);
  return doc;
}

/** The screen a menu row names, by its id or by its captions ("Sales / Orders"); undefined when there is none. */
export function findScreen(screens, target) {
  const id = target.trim().toLowerCase(), path = target.split('/').map((p) => p.trim().toLowerCase()).join(' / ');
  return screens.find((s) => s.id.toLowerCase() === id) ?? screens.find((s) => s.path.toLowerCase() === path);
}

// The page or window a part is in, then the ones around that.
function pagesAbove(doc, id) {
  const out = [];
  for (let up = doc.parts.get(id)?.parent; up; up = doc.parts.get(up)?.parent)
    if (['page', 'form'].includes(doc.parts.get(up)?.kind)) out.push(up);
  return out;
}
const aliasOf = (part) => part.binding.split('.')[0].trim().toLowerCase();
const within = (doc, id) => [id, ...doc.parts.get(id).under.flatMap((c) => within(doc, c))];

/**
 * What one list asks for: { id, caption, table, fields, select, rows, follows, selector }.
 * `follows` is { list, field }: the nearest list above it, on its page or a page around
 * that, whose table SOURCE makes a parent of its own; it shows the rows whose field has
 * the value that field has in the row selected there.
 */
export function listOf(doc, id) {
  const part = doc.parts.get(id);
  if (part?.kind !== 'grid' || !doc.parts.get(part.parent)?.under.includes(id)) return undefined;
  const alias = aliasOf(part), above = pagesAbove(doc, id);
  const grids = within(doc, doc.form).filter((g) => doc.parts.get(g).kind === 'grid');
  let follows = null;
  for (const g of grids.slice(0, grids.indexOf(id)).reverse()) {
    const [page] = pagesAbove(doc, g);
    if (page !== above[0] && !(doc.parts.get(page).kind === 'page' && above.includes(page))) continue;
    const relation = doc.relations.find((r) => r.parent === aliasOf(doc.parts.get(g)) && r.child === alias);
    if (relation) { follows = { list: g, field: relation.on }; break; }
  }
  const fields = part.binding.split(',').map((f) => f.split('.')[1].trim());
  const limit = Number(part.props.rowlimit) || DEFAULT_ROWS;
  return {
    id, caption: part.props.caption || doc.tables.get(alias), table: doc.tables.get(alias),
    fields: fields.includes('*') ? [] : fields, select: part.props.view ? doc.views.get(part.props.view.toLowerCase()) : '',
    rows: Math.min(Math.max(limit, 1), MOST_ROWS), follows,
    selector: (part.props.rowselector ?? '').toLowerCase(),
  };
}

/**
 * The page to draw for a screen: { id, path, tabs, body, open } or undefined.
 * tabs: the rows of tabs around it, outermost first, each [{ id, caption, current }].
 * body: the part that holds the lists, as a tree of { id, kind, caption, flow, weight,
 * under } and, for a grid, `list`, where `leads` says another list follows it. open: which page of each pageset in the body to show.
 */
export function sheetOf(doc, asked) {
  const screen = findScreen(doc.screens, asked);
  if (!screen) return undefined;
  const wanted = new Set([screen.id, ...pagesAbove(doc, screen.id)]);
  const chosen = (set) => set.under.find((p) => wanted.has(p)) ?? set.under[0];
  const caption = (id) => doc.parts.get(id).props.caption ?? '';
  const drawn = (id) => doc.parts.get(id).under.map((c) => doc.parts.get(c)).filter((c) => c.kind !== 'statusbar');

  // Down through pages that hold nothing but tabs.
  const tabs = [];
  let at = doc.form;
  for (;;) {
    const [only, second] = drawn(at);
    if (only?.kind !== 'pageset' || second || !only.under.length) break;
    at = chosen(only);
    tabs.push(only.under.map((id) => ({ id, caption: caption(id), current: id === at })));
  }
  const open = {}, led = new Set(within(doc, at).map((id) => listOf(doc, id)?.follows?.list));
  const tree = (id) => {
    const p = doc.parts.get(id);
    if (p.kind === 'pageset') open[id] = chosen(p);
    return {
      id, kind: p.kind, caption: caption(id), flow: p.flow, weight: Number(p.props.weight) || 0,
      ...(p.kind === 'grid' ? { list: { ...listOf(doc, id), select: undefined, leads: led.has(id) } } : {}),
      under: drawn(id).map((c) => tree(c.id)),
    };
  };
  const path = tabs.map((row) => row.find((t) => t.current).caption).join(' / ');
  return { id: at, path, tabs, body: tree(at), open };
}
