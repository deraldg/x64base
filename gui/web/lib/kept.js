// @dottalk.file v1
// subsystem: gui
// layer: source
// owns: the answers of slow queries, kept while the page runs, for tables that do not change meanwhile
// project: project.x64base.gui
// lane: AIF-215
// owner: member.derald
// status: experimental
//
// UIDEF_WEB_KEEP=1 says that nobody writes to the tables while the page runs, as on the
// public page, where setup.sh puts new tables and starts the page again. A report that
// takes seconds is then asked once: whoever opens it meanwhile waits for that same answer,
// and later ones get it at once. Queries run one at a time, whatever their databases: right after a
// start, two slow ones together would each take twice as long and pass the server's limit.
// Without the setting every page asks the database.

/** Answers by key. ask(key, run) runs `run` at most once at a time for a key; an answer that
 *  took `slowMs` is kept, up to `mostCells` values in all, and the one unused longest goes first. */
export class Kept {
  #slowMs; #mostCells; #now; #answers = new Map(); #running = new Map(); #cells = 0; #last = Promise.resolve();
  constructor({ slowMs = 100, mostCells = 200_000, now = () => performance.now() } = {}) {
    this.#slowMs = slowMs;
    this.#mostCells = mostCells;
    this.#now = now;
  }
  async ask(key, run) {
    const known = this.#answers.get(key);
    if (known) {
      this.#answers.delete(key);   // a Map is in order of writing: last used goes to the end
      this.#answers.set(key, known);
      return known.answer;
    }
    const running = this.#running.get(key);
    if (running) return running;
    const mine = this.#last.then(async () => {
      const start = this.#now();   // its own time, not the wait
      const answer = await run();
      if (this.#now() - start >= this.#slowMs) this.#keep(key, answer);
      return answer;
    });
    this.#last = mine.catch(() => {});   // a failure does not stop the next one
    this.#running.set(key, mine);
    try { return await mine; } finally { this.#running.delete(key); }
  }
  #keep(key, answer) {
    const cells = 1 + answer.rows.length * answer.columns.length;
    if (cells > this.#mostCells) return;
    this.#answers.set(key, { answer, cells });
    this.#cells += cells;
    for (const [old, { cells: freed }] of this.#answers) {
      if (this.#cells <= this.#mostCells) break;
      this.#answers.delete(old);
      this.#cells -= freed;
    }
  }
}

/** The one of this process, or null without the setting. On globalThis, because Next.js loads this module more than once. */
export const KEPT = process.env.UIDEF_WEB_KEEP === '1' ? (globalThis.x64baseKept ??= new Kept()) : null;
