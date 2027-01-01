// @dottalk.file v1
// subsystem: gui
// layer: source
// owns: how a region writes dates and numbers, a row of HOUSE_Regions, on a web page
// project: project.x64base.gui
// lane: AIF-120, AIF-201
// owner: member.derald
// status: experimental
//
// The rules of gui/uidef/uidef_region.cpp; test/region_cases.txt is run against both. The
// columns are explained in dottalkpp/data/apps/README.md, "Language, region and time
// zone". No Next.js and no React here.
import { PLAIN_STYLE, applyForType } from './picture.js';

/** The reader's choices: cookies, because the server writes the values. */
export const REGION_COOKIE = 'x64base-web.region', DATE_COOKIE = 'x64base-web.date-format';

/** The date formats by their SET DATE names (AIF-182 ruling 3). */
export const FORMATS = {
  AMERICAN: ['MDY', '/'], ANSI: ['YMD', '.'], BRITISH: ['DMY', '/'], FRENCH: ['DMY', '/'], GERMAN: ['DMY', '.'], ITALIAN: ['DMY', '-'],
  JAPAN: ['YMD', '/'], TAIWAN: ['YMD', '/'], USA: ['MDY', '-'], MDY: ['MDY', '/'], DMY: ['DMY', '/'], YMD: ['YMD', '/'],
};
const COLUMNS = ['region_id', 'ordinal', 'title', 'date_order', 'date_mark', 'decimal_mark', 'thousands_mark'];

// "zh_Hant_TW.UTF-8" to ['zh', 'tw']; a part that is not there is ''.
function codeOf(text) {
  const [language, ...rest] = text.split(/[.@]/)[0].toLowerCase().replaceAll('_', '-').split('-');
  return [language, rest.find((p) => p.length === 2) ?? ''];
}
const exact = (rows, id) => rows.find((r) => r.id.toLowerCase() === (id ?? '').toLowerCase());

/** The regions, from `SELECT * FROM <table of regions>`: { rows: [{ id, title, style }], problems }. */
export function readRegions({ columns, rows }) {
  const at = Object.fromEntries(columns.map((c, i) => [c.name.toLowerCase(), i]));
  const missing = COLUMNS.filter((n) => !(n in at));
  if (missing.length) return { rows: [], problems: [`The table of regions has no column ${missing.join(', ')}.`] };
  const out = [], problems = [];
  for (const row of [...rows].sort((a, b) => Number(a[at.ordinal] ?? 0) - Number(b[at.ordinal] ?? 0))) {
    const [id, , title, order, mark, decimal, thousands] = COLUMNS.map((n) => String(row[at[n]] ?? '').trim());
    const say = (what) => problems.push(`Region ${id}: ${what} It is left out.`);
    if (!codeOf(id)[1]) say('Region_ID must be a language and a country, such as de-DE.');
    else if (exact(out, id)) say('another row has the same Region_ID.');
    else if (!['DMY', 'MDY', 'YMD'].includes(order)) say(`Date_Order must be DMY, MDY or YMD, not "${order}".`);
    else if (!['/', '.', '-'].includes(mark)) say(`Date_Mark must be / . or -, not "${mark}".`);
    else if (!['.', ','].includes(decimal)) say(`Decimal_Mark must be a point or a comma, not "${decimal}".`);
    else if (!['.', ',', "'", 'space'].includes(thousands) || thousands === decimal) say(`Thousands_Mark must be a point, a comma, ' or the word space, and not the decimal mark; not "${thousands}".`);
    else out.push({ id, title: title || id, style: { order, mark, decimal, thousands: thousands === 'space' ? '\u00a0' : thousands } });
  }
  return { rows: out, problems };
}

/** The region for a code: the same language and country, else the country, else the language, else undefined. */
export function findRegion(rows, code) {
  const [language, country] = codeOf(code), has = rows.map((r) => [r, ...codeOf(r.id)]);
  return (has.find(([, l, c]) => l === language && c === country) ?? has.find(([, , c]) => c === country) ?? has.find(([, l]) => l === language))?.[0];
}

/** The first language a browser asks for: the `auto` of a page. */
export const browserCode = (header) => (header ?? '').split(',')[0].split(';')[0].trim().replace('*', '');

// What decides, the later ones first: the app's own Region ('auto' = `computer`), the
// reader's region, the reader's date format. '' = nothing said.
export const ownRegion = (rows, { app, computer }) => {
  const code = app.toLowerCase() === 'auto' ? computer : app;
  return code ? findRegion(rows, code) : undefined;
};
export const chosenRegion = (rows, wishes) => exact(rows, wishes.person) ?? ownRegion(rows, wishes);
export function styleOf(rows, wishes) {
  const style = chosenRegion(rows, wishes)?.style ?? PLAIN_STYLE, [order, mark] = FORMATS[(wishes.format ?? '').toUpperCase()] ?? [style.order, style.mark];
  return { ...style, order, mark };
}

/** 31 December 2026, and a number, written like that: what a choice shows. */
export const dayLike = (style) => applyForType('20261231', 'D', '@D', style);
export const numberLike = (style) => applyForType('1234.56', 'N', '9,999.99', style);
/** A count of rows, such as 1,234. */
export const countLike = (n, { thousands } = PLAIN_STYLE) => String(n).replace(/\B(?=(\d{3})+$)/g, thousands);
