import fs from "node:fs";
import path from "node:path";

/**
 * Working-log feed for /news, read from the accomplishments ledger.
 *
 * WHERE THE DATA COMES FROM (owner rulings, 2026-12-10). What the project has
 * shipped is recorded once, in the engine tree, as two x64base tables
 * (SYSACCOMP, one row per accomplishment; SYSACCANCH, one row per checkable
 * anchor: a commit, tag or regression test). The engine reads them through
 * itself, checks every anchor resolves, and exports them; this site carries a
 * copy in public/artifacts/accomplishments-v1.json, written by
 * scripts/derive-accomplishments-authority.mjs. NOBODY EDITS THE PAGE OR THE
 * COPY TO ADD NEWS: an entry is added in the engine tree and re-derived here.
 * (Until 2026-12-10 the log was a hand-kept content/news/milestones.json with
 * no anchors at all; it is retired.)
 *
 * On error handling, deliberately: this loader distinguishes THREE states and
 * says which it found, rather than returning an empty list for all of them.
 *
 *   file absent   -> [] plus a build-time warning naming the path
 *   file present, `items` empty -> [] silently, because that is a real answer
 *   file present, malformed     -> THROW, failing the build
 *
 * An empty list and an unreadable file must not look identical. A feed that
 * silently drops rows publishes a shorter history and reports success, which is
 * indistinguishable from having done less work.
 */

export type Evidence = { kind: "commit" | "tag" | "spec"; ref: string; repo?: string };

export type Milestone = {
  id: string;
  date: string;
  title: string;
  summary: string;
  kind: string;
  state: string;
  href?: string;
  writeup?: string;
  note?: string;
  /** Site surfaces that show the entry: log, roadmap-current, roadmap-beta, pinocchio. */
  views: string[];
  evidence: Evidence[];
};

const ARTIFACT = path.join("public", "artifacts", "accomplishments-v1.json");
const DATE_RE = /^\d{4}-\d{2}-\d{2}$/;
const EVIDENCE_KINDS = new Set(["commit", "tag", "spec"]);
export const UNANCHORED = "historical_review_needed";

function fail(detail: string): never {
  throw new Error(
    `milestones: ${ARTIFACT} is malformed -- ${detail}. ` +
      `Re-derive it (scripts/derive-accomplishments-authority.mjs) rather than editing it.`
  );
}

function str(m: Record<string, unknown>, key: string, at: string, required: boolean): string | undefined {
  const v = m[key];
  if (v === undefined && !required) return undefined;
  if (typeof v !== "string" || v.trim() === "") fail(`${at} needs a non-empty \`${key}\``);
  return v;
}

/** Every ledger entry, posts included, in artifact order. */
export function getAccomplishments(): Milestone[] {
  const filePath = path.join(process.cwd(), ARTIFACT);

  if (!fs.existsSync(filePath)) {
    console.warn(`milestones: no ledger copy at ${filePath} -- the working log will render empty.`);
    return [];
  }

  let parsed: unknown;
  try {
    parsed = JSON.parse(fs.readFileSync(filePath, "utf8"));
  } catch (err) {
    fail(`not valid JSON (${(err as Error).message})`);
  }

  if (typeof parsed !== "object" || parsed === null) fail("top level is not an object");
  const items = (parsed as { items?: unknown }).items;
  if (items === undefined) fail("no `items` key");
  if (!Array.isArray(items)) fail("`items` is not an array");

  return items.map((raw, i) => {
    const at = `items[${i}]`;
    if (typeof raw !== "object" || raw === null) fail(`${at} is not an object`);
    const m = raw as Record<string, unknown>;
    const date = str(m, "date", at, true) as string;
    if (!DATE_RE.test(date)) fail(`${at}.date is "${date}", expected YYYY-MM-DD`);
    const evidence = m.evidence;
    if (!Array.isArray(evidence)) fail(`${at}.evidence is not an array`);
    for (const e of evidence) {
      const ev = e as Record<string, unknown>;
      if (!EVIDENCE_KINDS.has(String(ev.kind)) || typeof ev.ref !== "string") {
        fail(`${at}.evidence has an entry that is not a commit, tag or spec with a ref`);
      }
    }
    const views = m.views;
    if (!Array.isArray(views) || views.some((v) => typeof v !== "string")) fail(`${at}.views is not a list of names`);
    const state = str(m, "state", at, true) as string;
    // An entry no page shows (no view, no write-up) may keep its evidence in the
    // engine tree, where the ledger's own check has already resolved it.
    const shown = views.length > 0 || m.writeup !== undefined;
    if (shown && evidence.length === 0 && state !== UNANCHORED) {
      fail(`${at} has no evidence and is not marked ${UNANCHORED}`);
    }
    return {
      id: str(m, "id", at, true) as string,
      date,
      title: str(m, "title", at, true) as string,
      summary: str(m, "summary", at, true) as string,
      kind: str(m, "kind", at, true) as string,
      state,
      href: str(m, "href", at, false),
      writeup: str(m, "writeup", at, false),
      note: str(m, "note", at, false),
      views: views as string[],
      evidence: evidence as Evidence[]
    };
  });
}

/** Ledger entries a given site surface shows, in artifact order (newest first). */
export function getAccomplishmentsFor(view: string): Milestone[] {
  return getAccomplishments().filter((m) => m.views.includes(view));
}

/** The working log: ledger entries whose views include "log". */
export function getMilestones(): Milestone[] {
  return getAccomplishmentsFor("log");
}

/** Newest first. Ties keep ledger order. */
export function getMilestonesSorted(limit?: number): Milestone[] {
  const sorted = [...getMilestones()].sort((a, b) => b.date.localeCompare(a.date));
  return typeof limit === "number" ? sorted.slice(0, limit) : sorted;
}
