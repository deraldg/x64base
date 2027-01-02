// @dottalk.file v1
// subsystem: gui
// layer: source
// owns: how a moment (a T field, stored in UTC) reads in the reader's time zone, on a web page
// project: project.x64base.gui
// lane: AIF-120, AIF-201
// owner: member.derald
// status: experimental
//
// The rules of gui/uidef/uidef_zone.cpp; test/zone_cases.txt is run against both. They are
// explained in dottalkpp/data/apps/README.md, "Time zone". The zones and their clock changes
// are JavaScript's own (Intl). No Next.js and no React here.
import { applyForType } from './picture.js';

/** The reader's pick, and what the browser says its zone is: cookies, because the server writes the values. */
export const ZONE_COOKIE = 'x64base-web.time-zone', CLOCK_COOKIE = 'x64base-web.browser-zone';

const clocks = new Map();
// A clock of that zone, or null when it is no zone. Kept: making one is slow. The name can
// come from a cookie, so the map has an end.
function clock(name) {
  if (!name) return null;
  if (!clocks.has(name)) {
    if (clocks.size > 1000) clocks.clear();
    let made = null;
    try {
      // "+05:00" is a zone to some browsers, and a name to nobody.
      if (/^[A-Za-z]/.test(name)) made = new Intl.DateTimeFormat('en-US', { timeZone: name, calendar: 'gregory', hourCycle: 'h23', year: 'numeric', month: 'numeric', day: 'numeric', hour: 'numeric', minute: 'numeric', second: 'numeric' });
    } catch { /* no zone */ }
    clocks.set(name, made);
  }
  return clocks.get(name);
}
export const isZone = (name) => name === 'UTC' || !!clock(name);

// How far the zone's clocks are from UTC at that moment, in seconds.
function offset(name, ms) {
  const of = name !== 'UTC' && clock(name);
  if (!of) return 0;
  const p = Object.fromEntries(of.formatToParts(ms).map(({ type, value }) => [type, Number(value)]));
  return Date.UTC(p.year, p.month - 1, p.day, p.hour, p.minute, p.second) / 1000 - Math.floor(ms / 1000);
}

// UTC, UTC-8, UTC+5:30
function difference(seconds) {
  if (!seconds) return 'UTC';
  const minutes = Math.floor(Math.abs(seconds) / 60), rest = minutes % 60;
  return `UTC${seconds < 0 ? '-' : '+'}${Math.floor(minutes / 60)}${rest ? `:${String(rest).padStart(2, '0')}` : ''}`;
}

/** What decides, the later ones first: the app's own Time_Zone ('auto' = `computer`), the reader's zone. A name that is no zone is passed over; then UTC. */
export function chosenZone({ app, computer = '', person = '' }) {
  if (isZone(person)) return person;
  const own = app === 'auto' ? computer : app;
  return isZone(own) ? own : 'UTC';
}

// Browsers still list these places by the name they had before (the time zone database's "backward" file).
const PRESENT = { 'Africa/Asmera': 'Africa/Asmara', 'America/Buenos_Aires': 'America/Argentina/Buenos_Aires', 'America/Catamarca': 'America/Argentina/Catamarca', 'America/Cordoba': 'America/Argentina/Cordoba',
  'America/Jujuy': 'America/Argentina/Jujuy', 'America/Mendoza': 'America/Argentina/Mendoza', 'America/Coral_Harbour': 'America/Atikokan', 'America/Godthab': 'America/Nuuk', 'America/Indianapolis': 'America/Indiana/Indianapolis',
  'America/Louisville': 'America/Kentucky/Louisville', 'Asia/Calcutta': 'Asia/Kolkata', 'Asia/Katmandu': 'Asia/Kathmandu', 'Asia/Rangoon': 'Asia/Yangon', 'Asia/Saigon': 'Asia/Ho_Chi_Minh', 'Atlantic/Faeroe': 'Atlantic/Faroe',
  'Europe/Kiev': 'Europe/Kyiv', 'Pacific/Enderbury': 'Pacific/Kanton', 'Pacific/Ponape': 'Pacific/Pohnpei', 'Pacific/Truk': 'Pacific/Chuuk' };
const present = (name) => (PRESENT[name] && isZone(PRESENT[name]) ? PRESENT[name] : name);

/** What can be picked: UTC, then every place by name, and `also` when it is another. */
export function zoneNames(also = '') {
  const all = new Set(Intl.supportedValuesOf('timeZone').filter((n) => n.includes('/') && !n.startsWith('Etc/')).map(present));
  if (also && also !== 'UTC') all.add(also);
  return ['UTC', ...[...all].sort()];
}

/** "America/Los Angeles (UTC-8)", with the difference it has now: what a choice shows. */
export const zoneTitle = (name, now = Date.now()) => {
  const is = difference(offset(name, now));
  return is === name ? name : `${present(name).replaceAll('_', ' ')} (${is})`;
};

/** A T field shown without a picture, or through one with room for more than a day, is a moment. Through any other picture it is a day, and a day never moves. */
export function isMoment(picture) {
  const [, codes = '', places = ''] = /^@(\S*) ?(.*)$/.exec(picture) ?? [null, '', picture];
  return !/d/i.test(codes) && (!places || places.replace(/[^9#AaNnLlXx!]/g, '').length > 8);
}

/** A Date as the zone's clocks showed it, with the difference: 12/31/2026 13:45:05 UTC-8. */
export function momentText(date, picture, zone, style) {
  const ms = date.getTime(), off = offset(zone, ms);
  const now = new Date(ms + off * 1000).toISOString().slice(0, 19).replace(/[-:T]/g, '');
  const text = picture ? applyForType(now, 'T', picture, style)
    : `${applyForType(now.slice(0, 8), 'D', '@D', style)} ${now.slice(8, 10)}:${now.slice(10, 12)}:${now.slice(12)}`;
  return `${text} ${difference(off)}`;
}
