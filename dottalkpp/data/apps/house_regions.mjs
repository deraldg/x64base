// @dottalk.file v1
// subsystem: gui
// layer: script
// owns: writing HOUSE_Regions.csv, how each region writes dates and numbers, from Unicode's locale data
// project: project.x64base.gui
// lane: AIF-120
// owner: member.derald
// status: experimental
//
// node house_regions.mjs        writes HOUSE_Regions.csv beside it, and says which version of the data
// then, from the data root:     DOTSCRIPT apps/house_regions.dts
//
// The values are from the Unicode Common Locale Data Repository (CLDR), which Node.js
// carries (https://cldr.unicode.org, Unicode License v3; CREDITS.md). Taken from it: the order of day, month
// and year, the mark between them, and the decimal and thousands marks. x64base then
// writes two digits for a day and a month and four for a year, as SET DATE does.
// Left out: regions whose everyday calendar or digits are others (Thailand, Iran, Egypt),
// which these columns can't say. The first region of a language is the one used for the
// language alone, so the order counts.
import { writeFileSync } from 'node:fs';

const REGIONS = `en-US en-GB es-ES fr-FR de-DE it-IT pt-BR nl-NL
  en-CA fr-CA en-AU en-NZ en-IE en-IN en-ZA en-SG en-PH
  es-MX es-US es-AR es-CL es-CO es-PE pt-PT fr-BE nl-BE fr-CH de-CH it-CH de-AT
  da-DK sv-SE nb-NO fi-FI is-IS pl-PL cs-CZ sk-SK hu-HU ro-RO bg-BG hr-HR sl-SI
  el-GR tr-TR ru-RU uk-UA lt-LT lv-LV et-EE he-IL ja-JP zh-CN zh-TW zh-HK ko-KR vi-VN id-ID ms-MY hi-IN`.split(/\s+/);

const day = new Date(Date.UTC(2026, 11, 31)), names = (type) => new Intl.DisplayNames('en', { type });
const countries = names('region'), languages = names('language');
const quoted = (s) => (/[",]/.test(s) ? `"${s.replaceAll('"', '""')}"` : s);
const mark = (s) => { const c = s.replace(/[\u200e\u200f]/g, ''); return /^\s$/.test(c) ? 'space' : c === '\u2019' ? "'" : c; };

const lines = REGIONS.map((id, i) => {
  const [language, country] = id.split('-');
  const date = new Intl.DateTimeFormat(id, { dateStyle: 'short', timeZone: 'UTC', calendar: 'gregory' }).formatToParts(day);
  const number = new Intl.NumberFormat(id, { useGrouping: 'always' }).formatToParts(1234567.5), part = (type) => mark(number.find((p) => p.type === type).value);
  const order = date.map((p) => ({ day: 'D', month: 'M', year: 'Y' }[p.type] ?? '')).join('');
  const between = date[date.findIndex((p) => 'day month year'.includes(p.type)) + 1].value.replace(/[\u200e\u200f\s]/g, '');
  const row = [id, (i + 1) * 10, `${countries.of(country)} (${languages.of(language)})`.normalize('NFD').replace(/[\u0300-\u036f]/g, ''), order, between, part('decimal'), part('group')];
  if (!/^(DMY|MDY|YMD)$/.test(order) || !/^[./-]$/.test(between) || !/^[.,]$/.test(row[5]) || !/^([.,']|space)$/.test(row[6]) || !/^[ -~]+$/.test(row[2])) throw new Error(`${id} does not fit the table: ${row}`);
  return row.map((v) => quoted(String(v))).join(',');
});
writeFileSync(new URL('HOUSE_Regions.csv', import.meta.url), ['Region_ID,Ordinal,Title,Date_Order,Date_Mark,Decimal_Mark,Thousands_Mark', ...lines, ''].join('\n'));
console.log(`${lines.length} regions, from Unicode CLDR ${process.versions.cldr}`);
