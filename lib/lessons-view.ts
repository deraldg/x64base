import artifact from "@/public/artifacts/lessons-v1.json";

/**
 * The student and career lesson lists, from the engine tree's lesson registry.
 *
 * A page's MDX holds {{LESSONS:student}} or {{LESSONS:career}} on a line of its
 * own and the docs route swaps it for this HTML, like the ledger views. Nothing
 * is typed here. The output has no heading ids, so the section inventory still
 * sees only the headings the page declares.
 */
type Lesson = {
  id: string;
  title: string;
  lane: string;
  status: string;
  proof_state: string;
  about: string;
  href: string | null;
  series: string | null;
};

if (artifact.schema !== "x64base.lessons-site.v1") {
  throw new Error("public/artifacts/lessons-v1.json is not an x64base.lessons-site.v1 artifact");
}
const lessons = artifact.lessons as Lesson[];
const series = artifact.series as Record<string, { title: string; href: string }>;

const MARKER = /<p>\{\{LESSONS:([a-z]+)\}\}<\/p>/g;
const esc = (s: string) =>
  s.replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;").replace(/"/g, "&quot;");

/** Registry words as a reader reads them. */
const STATUS: Record<string, string> = {
  idea: "Idea",
  draft: "Draft",
  proof_linked: "Draft with proof",
  student_ready_pending: "Nearly ready",
  student_ready: "Ready"
};
const PROOF: Record<string, string> = {
  runtime_observed: "backed by a run",
  observed: "seen in real work",
  validated: "checked by a tool",
  source_defined: "read from source",
  case_registered: "history case"
};

function table(rows: Lesson[]): string {
  const about = rows.some((l) => l.about);
  const body = rows.map((l) => {
    const status = STATUS[l.status];
    const proof = PROOF[l.proof_state];
    if (!status || !proof) throw new Error(`lesson ${l.id}: no reader's word for ${l.status} / ${l.proof_state}`);
    const title = l.href ? `<a href="${esc(l.href)}">${esc(l.title)}</a>` : esc(l.title);
    return `<tr><td>${title}</td>${about ? `<td>${esc(l.about)}</td>` : ""}<td>${status}; ${proof}</td></tr>`;
  });
  return (
    `<table><thead><tr><th>Lesson</th>${about ? "<th>What it is about</th>" : ""}<th>State</th></tr></thead>` +
    `<tbody>${body.join("")}</tbody></table>`
  );
}

export function renderLessons(lane: string): string {
  const mine = lessons.filter((l) => l.lane === lane);
  if (mine.length === 0) throw new Error(`no lessons in the lane ${lane}`);
  const out = Object.entries(series)
    .map(([id, s]) => ({ s, rows: mine.filter((l) => l.series === id) }))
    .filter(({ rows }) => rows.length > 0)
    .map(({ s, rows }) => `<p><strong><a href="${esc(s.href)}">${esc(s.title)}</a></strong></p>${table(rows)}`);
  const single = mine.filter((l) => !l.series);
  if (single.length > 0) out.push((out.length ? "<p><strong>Single lessons</strong></p>" : "") + table(single));
  return out.join("");
}

export function renderLessonMarkers(html: string): string {
  return html.replace(MARKER, (_m, lane: string) => renderLessons(lane));
}
