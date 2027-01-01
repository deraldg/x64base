// @dottalk.file v1
// subsystem: gui
// layer: source
// owns: what changes when strangers may use the page: its one public address, and how much one visitor may ask for
// project: project.x64base.gui
// lane: AIF-215
// owner: member.derald
// status: experimental
//
// UIDEF_WEB_PUBLIC is the page's public address, such as https://try.example.org. Empty,
// nothing here applies and the page answers only on this computer. A web server in front
// (tools/sqld/public_page) holds the certificate and passes requests on to 127.0.0.1.

import { plain } from './words.js';

/** The address in `text` as { origin, host }, null when there is none. A mistake is thrown. */
export function readPublic(text, name = 'UIDEF_WEB_PUBLIC') {
  if (!text) return null;
  let url;
  try { url = new URL(text); } catch { throw new Error(`${name} is not an address: ${text}`); }
  // http only for trying it out on this computer, where nothing travels.
  if (url.protocol !== 'https:' && !(url.protocol === 'http:' && url.hostname === '127.0.0.1')) throw new Error(`${name} must start with https:// (${text})`);
  if (text.toLowerCase().replace(/\/$/, '') !== url.origin) throw new Error(`${name} is only https:// and a name: ${url.origin}, not ${text}`);
  return { origin: url.origin, host: url.host };
}

export const PUBLIC = readPublic(process.env.UIDEF_WEB_PUBLIC ?? '');
/** The site's home page, which says what all this is: every page here links to it. '' without one. */
export const HOME = readPublic(process.env.UIDEF_WEB_HOME ?? '', 'UIDEF_WEB_HOME')?.origin ?? '';

/**
 * What a visitor may ask for. Without a public address there is one reader and no limit
 * but the login's. A visitor is an address, and a whole class can share one: hence two
 * queries at once, and a pace no single reader reaches.
 */
export const LIMITS = PUBLIC
  ? { queryBytes: 4000, rowSteps: [200, 1000], sqlConnections: 3, sqlRunning: 3, queriesAtOnce: 8, queriesEach: 2, queriesPerMinute: 60, requestsPerMinute: 600, changeBytes: 12_000, changesPerMinute: 60, copiesPerMinute: 10, copiesRunning: 2 }
  : { queryBytes: 100_000, rowSteps: [200, 1000, 5000], sqlConnections: 1, sqlRunning: Infinity, queriesAtOnce: Infinity, queriesEach: Infinity, queriesPerMinute: Infinity, requestsPerMinute: Infinity, changeBytes: 100_000, changesPerMinute: Infinity, copiesPerMinute: Infinity, copiesRunning: Infinity };

/**
 * Who is asking, from the X-Forwarded-For header: the last address, because the web
 * server in front wrote it and a visitor can write any before it. An IPv6 visitor holds
 * a whole /64, so those count as one.
 */
export function visitorOf(forwardedFor) {
  const last = (forwardedFor ?? '').split(',').at(-1).trim().toLowerCase().replace(/^::ffff:(?=\d+\.)/, '');
  if (!last.includes(':')) return last || 'unknown';
  const [head, tail] = last.split('%')[0].split('::');
  const groups = head ? head.split(':') : [];
  if (tail !== undefined) {
    const after = tail ? tail.split(':') : [];
    while (groups.length + after.length < 8) groups.push('0');
    groups.push(...after);
  }
  return `${groups.slice(0, 4).map((g) => g.replace(/^0+(?=.)/, '')).join(':')}::/64`;
}

/**
 * Counts what each visitor asks for: `perMinute` at a steady pace, and as many at once
 * after a quiet minute. take(who) answers 0 for yes, or the seconds to wait. It
 * remembers `most` visitors; when that is full of busy ones, a new one waits too.
 */
export class Pace {
  #perMinute; #most; #now; #seen = new Map();   // who -> { left, at }
  constructor(perMinute, { most = 10_000, now = () => performance.now() } = {}) {
    this.#perMinute = perMinute;
    this.#most = most;
    this.#now = now;
  }
  #leftOf({ left, at }, now) { return Math.min(this.#perMinute, left + ((now - at) / 60_000) * this.#perMinute); }
  take(who) {
    if (this.#perMinute === Infinity) return 0;
    const now = this.#now(), known = this.#seen.get(who);
    if (!known && this.#seen.size >= this.#most) {
      for (const [key, v] of this.#seen) if (this.#leftOf(v, now) >= this.#perMinute) this.#seen.delete(key);   // back to full: as if never seen
      if (this.#seen.size >= this.#most) return 60;
    }
    const left = known ? this.#leftOf(known, now) : this.#perMinute;
    if (left < 1) return Math.ceil((1 - left) * (60 / this.#perMinute));
    this.#seen.set(who, { left: left - 1, at: now });
    return 0;
  }
}

/** Queries running or waiting: `each` for one visitor, `most` for all. enter() answers a leave(), or why not. */
export class Room {
  #most; #each; #inside = new Map(); #count = 0;
  constructor(most, each) { this.#most = most; this.#each = each; }
  enter(who, t = plain) {
    const mine = this.#inside.get(who) ?? 0;
    if (mine >= this.#each) return t('Queries from your address are still running. Wait for one to end, or stop it, then run this one.');
    if (this.#count >= this.#most) return t('Many people are running queries right now. Try again in a few seconds.');
    this.#inside.set(who, mine + 1);
    ++this.#count;
    let left = false;
    return () => {
      if (left) return;
      left = true;
      --this.#count;
      const now = this.#inside.get(who) - 1;
      if (now) this.#inside.set(who, now); else this.#inside.delete(who);
    };
  }
}
