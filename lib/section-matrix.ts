import { pageChanged } from "@/lib/page-dates";
import fs from "node:fs";
import path from "node:path";

/**
 * Renders the per-section website matrix (AIF-033 M2) into the matrix page.
 *
 * The data is public/artifacts/website-section-matrix-v1.json, a carried copy
 * of the engine tree's website_section_matrix_v1.csv (see
 * scripts/derive-section-matrix-authority.mjs; integrity is checked at build by
 * scripts/check-section-matrix-artifact.mjs). The page's MDX holds a marker
 * paragraph; the docs route swaps it for this HTML at build time. Nothing here
 * classifies anything: every value printed is a value in the artifact.
 *
 * The generated block deliberately carries NO heading ids: the engine's
 * section_inventory gate counts the page's own H2/H3 anchors, and a heading
 * that exists only in rendered output would be a section no source declares.
 */

export const SECTION_MATRIX_MARKER = "<p>{{SECTION_MATRIX}}</p>";

/**
 * The "Derived from engine commit" line, printed from the artifact. It was typed
 * into the page until 2026-12-22, so every refresh edited the page as well and
 * any two site pull requests clashed on that one line.
 */
export const SECTION_MATRIX_STAMP_MARKER = "<p>{{SECTION_MATRIX_STAMP}}</p>";

type Matrix = {
  engine: { commit_short: string; commit_date: string };
  totals: {
    rows: number;
    pages: number;
    sections: number;
    by_kind_and_update: Record<string, Record<string, number>>;
  };
  unsourced_pages: string[];
  columns: string[];
  rows: string[][];
};

const esc = (s: string) =>
  s.replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;").replace(/"/g, "&quot;");

// The matrix records absolute x64base.com URLs; link within the site instead,
// so the local preview and every mirror stay on their own host.
const local = (url: string) => url.replace(/^https:\/\/x64base\.com/, "");

const num = (n: number) => n.toLocaleString("en-US");

function readMatrix(): Matrix {
  const file = path.join(process.cwd(), "public", "artifacts", "website-section-matrix-v1.json");
  return JSON.parse(fs.readFileSync(file, "utf8")) as Matrix;
}

function renderStamp(m: Matrix): string {
  return (
    `<p><strong>Derived from engine commit <code>${esc(m.engine.commit_short)}</code> ` +
    `(${esc(m.engine.commit_date)}): ${num(m.totals.rows)} rows -- ${num(m.totals.pages)} pages and ` +
    `${num(m.totals.sections)} sections.</strong></p>`
  );
}

/** Swap both matrix markers in a compiled page; any other page is untouched. */
export function renderSectionMatrixMarkers(content: string): string {
  if (!content.includes(SECTION_MATRIX_MARKER) && !content.includes(SECTION_MATRIX_STAMP_MARKER)) return content;
  const m = readMatrix();
  return content
    .replace(SECTION_MATRIX_STAMP_MARKER, () => renderStamp(m))
    .replace(SECTION_MATRIX_MARKER, () => renderSectionMatrix(m));
}

function renderSectionMatrix(m: Matrix): string {
  const c = Object.fromEntries(m.columns.map((k, i) => [k, i])) as Record<string, number>;
  const v = (r: string[], k: string) => r[c[k]] ?? "";

  const out: string[] = [];

  // Grid.
  const kinds = ["static", "dynamic"];
  const bys = ["manual", "automatic", "ai"];
  out.push("<table><thead><tr><th>content_kind</th>");
  for (const b of bys) out.push(`<th style="text-align:right">${b}</th>`);
  out.push("</tr></thead><tbody>");
  for (const k of kinds) {
    out.push(`<tr><td><code>${k}</code></td>`);
    for (const b of bys) out.push(`<td style="text-align:right">${num(m.totals.by_kind_and_update[k]?.[b] ?? 0)}</td>`);
    out.push("</tr>");
  }
  out.push("</tbody></table>");

  // Awaiting owner.
  if (m.unsourced_pages.length) {
    out.push(
      "<blockquote><p><strong>Awaiting an owner decision:</strong> " +
        `${m.unsourced_pages.length} dynamic pages have no tracked source path yet, so no ` +
        "stale report can reach them. They are marked <code>UNSOURCED</code> in the engine " +
        "tree's overrides file, and the owner decides each one. " +
        m.unsourced_pages.map((r) => `<a href="/${esc(r)}">${esc(r)}</a>`).join(", ") +
        ".</p></blockquote>"
    );
  }

  // Group sections under pages.
  const pages = m.rows.filter((r) => v(r, "level") === "0");
  const sectionsOf = new Map<string, string[][]>();
  for (const r of m.rows) {
    if (v(r, "level") === "0") continue;
    const list = sectionsOf.get(v(r, "route")) ?? [];
    list.push(r);
    sectionsOf.set(v(r, "route"), list);
  }

  // Page table.
  out.push(
    "<table><thead><tr><th>Page</th><th>Class</th><th>Kind</th><th>Update by</th>" +
      '<th style="text-align:right">Sections</th><th>Last change</th><th>Source of record</th></tr></thead><tbody>'
  );
  for (const p of pages) {
    const route = v(p, "route");
    out.push(
      `<tr><td><a href="${esc(local(v(p, "url")))}">${esc(route)}</a></td>` +
        `<td>${esc(v(p, "legacy_class"))}</td><td>${esc(v(p, "content_kind"))}</td>` +
        `<td>${esc(v(p, "update_by"))}</td>` +
        `<td style="text-align:right">${(sectionsOf.get(route) ?? []).length}</td>` +
        `<td class="whitespace-nowrap">${pageChanged(route)}</td>` +
        `<td>${esc(v(p, "source_of_record"))}</td></tr>`
    );
  }
  out.push("</tbody></table>");

  // Per-page section lists.
  out.push(
    "<p>Last change is the day the page's own file last changed, read from the site's history " +
      "when it is built. It does not mean that anyone checked the page that day. A page made " +
      "from a template and a data file has no date.</p>" +
      "<p>Each page below opens to its sections. A section shows a kind or update value only " +
      "where it differs from its page; otherwise it inherits the page's.</p>"
  );
  for (const p of pages) {
    const route = v(p, "route");
    const secs = sectionsOf.get(route) ?? [];
    if (!secs.length) continue;
    out.push(`<details><summary>${esc(route)} (${secs.length})</summary><ul>`);
    for (const s of secs) {
      const notes: string[] = [];
      if (v(s, "content_kind") !== v(p, "content_kind")) notes.push(`kind ${esc(v(s, "content_kind"))}`);
      if (v(s, "update_by") !== v(p, "update_by")) notes.push(`update by ${esc(v(s, "update_by"))}`);
      if (v(s, "freshness_contract")) notes.push(`freshness <code>${esc(v(s, "freshness_contract"))}</code>`);
      if (v(s, "last_reconciled_commit")) {
        notes.push(
          `reconciled <code>${esc(v(s, "last_reconciled_commit"))}</code> ${esc(v(s, "last_reconciled_date"))}`
        );
      }
      const indent = v(s, "level") === "3" ? ' style="margin-left:1.25rem"' : "";
      out.push(
        `<li${indent}><a href="${esc(local(v(s, "url")))}">${esc(v(s, "heading"))}</a>` +
          (notes.length ? ` -- ${notes.join("; ")}` : "") +
          "</li>"
      );
    }
    out.push("</ul></details>");
  }

  return out.join("\n");
}
