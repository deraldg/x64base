// @dottalk.file v1
// subsystem: gui
// layer: source
// owns: practice copies: which visitor has which copy of an app's tables, how long, and how a copy gets its first data back
// project: project.x64base.gui
// lane: AIF-215
// owner: member.derald
// status: experimental
//
// An app's row can name a folder in Practice (lib/apps.js). In it, original/ holds the
// tables as they were made (dbf/ and what belongs to it) and is only read; 1/live, 2/live and
// so on each hold a copy of that. The SQL server serves 2/live/dbf as cascade_try2,
// read_write, when the app's database is cascade. One visitor has a copy at a time, by a random word in a cookie, and
// nobody else can see it. What is given out has just been put back, so nothing a visitor
// typed reaches the next one. Who has what is only in this process: after a restart every copy
// is free, and put back before it is given out again.
//
// Refreshing makes the new folder beside the old one and changes their names, so this
// process must be allowed to write there, and nowhere else (tools/sqld/public_page).
import { randomBytes } from 'node:crypto';
import { readdirSync } from 'node:fs';
import { cp, rename, rm } from 'node:fs/promises';
import path from 'node:path';
import { plain } from './words.js';

/** The visitor's word. The browser can't read it, only send it back. */
export const PRACTICE_COOKIE = 'x64base-web.practice';
export const QUIET_MINUTES = 30;
/** `each`: copies for one address, which can be a class. `idleMinutes`: a copy nobody changed is given on after this. */
const LIMITS = { each: 4, idleMinutes: 5, changes: 500, added: 200 };
const MINUTE = 60_000;

/** rename(); on Windows it is refused until the process of the last connection has ended. */
async function move(from, to) {
  for (let i = 0; ; ++i) {
    try { return await rename(from, to); } catch (e) {
      if (i === 50 || !['EPERM', 'EBUSY', 'EACCES'].includes(e.code)) throw e;
      await new Promise((r) => setTimeout(r, 100));
    }
  }
}

/** The copies of one app. `whileClosed(database, work)` runs `work` while no
 *  connection to a copy is open; `now` is for the tests. */
export class Copies {
  #folder; #whileClosed; #now; #limits; #slots;
  constructor({ folder, database, whileClosed, now = Date.now, limits = {} }) {
    this.#folder = folder;
    this.#whileClosed = whileClosed;
    this.#now = now;
    this.#limits = { ...LIMITS, ...limits };
    const names = readdirSync(folder).filter((n) => /^[1-9]\d*$/.test(n)).sort((a, b) => a - b);
    this.#slots = names.map((n) => ({ folder: path.join(folder, n), database: `${database}_try${n}`, word: '', who: '', at: 0, changes: 0, added: 0, turn: Promise.resolve() }));
  }

  get count() { return this.#slots.length; }

  #quiet(slot) { return this.#now() - slot.at; }
  #free(slot) { return !slot.word || this.#quiet(slot) >= QUIET_MINUTES * MINUTE; }

  /** The copy this word has, or undefined; it counts as used now. */
  of(word) {
    const slot = word && this.#slots.find((s) => s.word === word);
    if (!slot || this.#free(slot)) return undefined;
    slot.at = this.#now();
    return slot;
  }

  /** A copy for the visitor at `who`, with its first data: { word } or { full }, a sentence. */
  async begin(who, t = plain) {
    if (this.#slots.filter((s) => s.who === who && !this.#free(s)).length >= this.#limits.each)
      return { full: t('Your address already has several practice copies open. Try again when one of them has been left alone for a while.') };
    const slot = this.#slots.find((s) => this.#free(s))
      ?? this.#slots.filter((s) => !s.changes && this.#quiet(s) >= this.#limits.idleMinutes * MINUTE).sort((a, b) => a.at - b.at)[0];
    if (!slot) {
      const left = Math.min(...this.#slots.map((s) => QUIET_MINUTES * MINUTE - this.#quiet(s)));
      return { full: t('All {n} practice copies are in use. One is free in {minutes} minutes at the latest, if its visitor has left. You can look around meanwhile.', { n: this.#slots.length, minutes: Math.max(1, Math.ceil(left / MINUTE)) }) };
    }
    const word = randomBytes(24).toString('base64url');
    Object.assign(slot, { word, who, at: this.#now() });   // before anything is awaited, so nobody else gets it
    try { await this.refresh(slot); } catch (e) {
      if (slot.word === word) slot.word = '';
      throw e;
    }
    return { word };
  }

  /** Gives a copy back. What is in it goes when the next visitor gets it. */
  end(slot) {
    slot.word = '';
    return this.#whileClosed(slot.database, () => {});
  }

  /** Runs `work` when the changes and refreshes before it are done. */
  inTurn(slot, work) {
    const run = slot.turn.then(work);
    slot.turn = run.catch(() => {});
    return run;
  }

  /** Puts the first data back. */
  refresh(slot) {
    return this.inTurn(slot, async () => {
      const fresh = path.join(slot.folder, 'new'), old = path.join(slot.folder, 'old');
      await rm(fresh, { recursive: true, force: true });
      await rm(old, { recursive: true, force: true });
      await cp(path.join(this.#folder, 'original'), fresh, { recursive: true });
      await this.#whileClosed(slot.database, async () => {
        await move(path.join(slot.folder, 'live'), old).catch((e) => { if (e.code !== 'ENOENT') throw e; });   // stopped half-way the last time
        await move(fresh, path.join(slot.folder, 'live'));
      });
      await rm(old, { recursive: true, force: true });
      Object.assign(slot, { changes: 0, added: 0 });
    });
  }

  /** Counts one change, or says why there can be no more. */
  spend(slot, adding, t = plain) {
    if (slot.changes >= this.#limits.changes || (adding && slot.added >= this.#limits.added))
      return t('That is as much as one practice copy takes. Press Refresh data to start again with the first data.');
    ++slot.changes;
    if (adding) ++slot.added;
    return '';
  }
}
