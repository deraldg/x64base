import { getAccomplishmentsFor, UNANCHORED, type Milestone } from "@/lib/milestones";

/**
 * Renders a view of the accomplishments ledger into a docs page (ruling 5,
 * owner 2026-12-11: the roadmap's "built" tables and the Pinocchio proof record
 * are views of the ledger, like the /news working log).
 *
 * A page's MDX holds a marker paragraph, {{LEDGER:<view>}}, and the docs route
 * swaps it for this HTML at build time -- the same mechanism as the section
 * matrix (lib/section-matrix.ts). Nothing here words or classifies anything:
 * every value printed is a value in public/artifacts/accomplishments-v1.json.
 * Like the matrix block, the output carries NO heading ids, so the engine's
 * section_inventory gate sees only the headings the MDX declares.
 */

export const LEDGER_MARKER = /<p>\{\{LEDGER:([a-z-]+)\}\}<\/p>/g;

const esc = (s: string) =>
  s.replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;").replace(/"/g, "&quot;");

/** Proof states as a reader reads them (labtalk/registries/proofs.yaml ids). */
const STATE_LABEL: Record<string, string> = {
  idea: "idea",
  design_intended: "designed",
  source_defined: "in source",
  runtime_observed: "observed running",
  help_documented: "documented",
  validated: "validated",
  [UNANCHORED]: "historical, unanchored"
};

const KIND_LABEL: Record<string, string> = { commit: "commit", tag: "release", spec: "test" };

function evidence(m: Milestone): string {
  if (m.state === UNANCHORED || m.evidence.length === 0) {
    return `none kept${m.note ? ` (${esc(m.note)})` : ""}`;
  }
  return m.evidence
    .map((e) => `${KIND_LABEL[e.kind]} <code>${esc(e.ref)}</code>${e.kind === "commit" && e.repo === "site" ? " (site)" : ""}`)
    .join(", ");
}

export function renderLedgerView(view: string): string {
  const rows = getAccomplishmentsFor(view);
  if (rows.length === 0) {
    return `<p><em>No ledger entries carry the view <code>${esc(view)}</code>.</em></p>`;
  }
  const out: string[] = [];
  out.push("<table><thead><tr><th>Date</th><th>What</th><th>State</th><th>Evidence</th></tr></thead><tbody>");
  for (const m of rows) {
    const title = m.href ? `<a href="${esc(m.href)}">${esc(m.title)}</a>` : esc(m.title);
    out.push(
      `<tr id="${esc(m.id)}"><td><code>${esc(m.date)}</code></td>` +
        `<td><strong>${title}</strong><br/>${esc(m.summary)}</td>` +
        `<td>${esc(STATE_LABEL[m.state] ?? m.state)}</td>` +
        `<td>${evidence(m)}</td></tr>`
    );
  }
  out.push("</tbody></table>");
  return out.join("");
}

export function renderLedgerMarkers(html: string): string {
  return html.replace(LEDGER_MARKER, (_m, view: string) => renderLedgerView(view));
}
