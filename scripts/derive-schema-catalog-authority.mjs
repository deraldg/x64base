/**
 * Re-derive public/artifacts/schema-catalog-v1.json FROM THE ENGINE TREE.
 *
 *   node scripts/derive-schema-catalog-authority.mjs --engine <path-to-engine-tree>
 *   node scripts/derive-schema-catalog-authority.mjs --engine <path> --check
 *
 * WHAT IT CARRIES. The /schemas cards and the /schemas/<family>/ drill-down
 * pages (DQ-0040, owner 2026-12-16: "update the schemas section of the website
 * to reflect all of our current work, also make the cards drill down"; public =
 * "all catalogs but security"). The engine tree keeps the facts a person
 * decides in labtalk/registries/test_schemas.yaml (schemas and catalogs) and
 * labtalk/registries/dogfood_tables.csv (the house tables);
 * tools/fullstack_docs/measure_test_schemas.py measures every table's fields,
 * indexes, relations and row count from the data into
 * labtalk/registries/schema_catalog_v1.json. This script carries that JSON
 * across, adds each family's page slug, and refuses a security catalog.
 *
 * WHAT IT DROPS. The measure specs (measured_from) stay in the engine tree.
 * Nothing is reworded: change the registry, re-measure, re-derive.
 *
 * Same contract as the other derive-*-authority.mjs generators: --engine,
 * --artifact-path, --print and --check, and an `engine` provenance block.
 */

import path from "node:path";
import { execFileSync } from "node:child_process";
import {
  resolveEngine,
  reader,
  provenance,
  checkAgainstDisk,
  writeArtifact
} from "./lib/engine-facts.mjs";

const TOOL = "derive-schema-catalog-authority";
const args = process.argv.slice(2);
const OUT = path.join(process.cwd(), "public", "artifacts", "schema-catalog-v1.json");
const SOURCE = "labtalk/registries/schema_catalog_v1.json";
// Owner ruling 2026-12-16: every catalog is public except security.
const NEVER_PUBLISHED = new Set(["identity"]);

if (args.includes("--artifact-path")) {
  console.log(path.relative(process.cwd(), OUT).split(path.sep).join("/"));
  process.exit(0);
}
const CHECK_ONLY = args.includes("--check");
const engine = resolveEngine(args, TOOL);
const read = reader(engine);

function fail(msg) {
  console.error(`${TOOL}: ${msg}`);
  process.exit(2);
}

let doc;
try {
  doc = JSON.parse(read(...SOURCE.split("/")));
} catch (err) {
  fail(`cannot read ${SOURCE} (${err.message}).\n` +
    "  Run `python tools/fullstack_docs/measure_test_schemas.py --data-root <data> --write` in the engine tree.");
}
if (doc.schema !== "x64base.schema_catalog.v1" || !Array.isArray(doc.families)) {
  fail(`${SOURCE} is not an x64base.schema_catalog.v1 measurement.`);
}
const excluded = new Set(doc.excluded_groups ?? []);
for (const g of NEVER_PUBLISHED) {
  if (!excluded.has(g)) fail(`${SOURCE} does not exclude the security group ${g}; refusing to publish it.`);
}

// The page slug: the family id with every '.' and '_' as '-'
// (schema.cascade_erp -> schema-cascade-erp). Unique by construction, checked.
const slugOf = (id) => id.toLowerCase().replace(/[._]/g, "-");

// The engine harvest (M2, DESCRIBE DATABASE) gives a CDX/CNX tag's key as its
// expression text ("AP_Invoice_ID", "PlaylistId,TrackId"); SQLite indexes give
// a column list. The page wants a list either way: plain field lists are split,
// any other expression stays whole. Where the tag lives (container, format,
// lmdb) stays in the engine tree, like measured_from.
const normIndex = (i) => {
  const on = Array.isArray(i.on)
    ? i.on
    : /^[A-Za-z_][A-Za-z0-9_]*(\s*,\s*[A-Za-z_][A-Za-z0-9_]*)*$/.test(String(i.on ?? "").trim())
      ? String(i.on).split(",").map((x) => x.trim())
      : [String(i.on ?? "")];
  const out = { name: i.name, on };
  if (i.unique === true) out.unique = true;
  if (i.format) out.kind = i.format;
  return out;
};
// Per-table display bindings and the harvest's detail_source stay in the
// engine tree (the Workbench Metadata page shows them); the page shows
// fields, keys, indexes and relations.
// A DDL sidecar relation (DESCRIBE DATABASE) names its column pairs as
// {child, parent}; the SQLite harvest gives [parent, child] pairs already.
const normRelation = (r) => ({
  ...r,
  on: (r.on ?? []).map((p) => (Array.isArray(p) ? p : [p.parent, p.child]))
});
// A field marked UNIQUE in the rule tables (SET UNIQUE FIELD <f> ON, written to
// SYSRULEBIND or the text rules, AIF-184) is the third kind of uniqueness, next
// to the header's primary key and a unique index tag: carried as unique_fields.
const normTable = ({ display, detail_source, rules, ...t }) => ({
  ...t,
  ...((rules?.bindings ?? []).some((b) => b.unique)
    ? { unique_fields: rules.bindings.filter((b) => b.unique).map((b) => b.field) }
    : {}),
  indexes: (t.indexes ?? []).map(normIndex),
  relations: (t.relations ?? []).map(normRelation)
});

const seen = new Map();
const all = doc.families.map((f) => {
  const groups = f.measured_from?.register_groups ?? [];
  const bad = groups.filter((g) => NEVER_PUBLISHED.has(g));
  if (bad.length) fail(`${f.id} carries the security group(s) ${bad.join(", ")}; refusing to publish it.`);
  if (!doc.categories.includes(f.category)) fail(`${f.id} has category ${f.category}, not one of ${doc.categories.join(", ")}.`);
  const slug = slugOf(f.id);
  if (seen.has(slug)) fail(`${f.id} and ${seen.get(slug)} both make the page slug ${slug}.`);
  seen.set(slug, f.id);
  const { measured_from, ...rest } = f;
  return { slug, ...rest, tables: (f.tables ?? []).map(normTable) };
});

// An x64 copy (copy_of in test_schemas.yaml, M4c) is not a card or a page of
// its own: owner card 2026-12-19 PT, "Copy line on original page". It rides on
// its original as `copies`, and the original's page shows it as a section.
const byId = new Map(all.map((f) => [f.id, f]));
for (const f of all) {
  if (!f.copy_of) continue;
  const o = byId.get(f.copy_of);
  if (!o) fail(`${f.id} is a copy of ${f.copy_of}, which is not in the catalog.`);
  if (o.copy_of) fail(`${f.id} is a copy of ${f.copy_of}, which is itself a copy.`);
  (o.copies ??= []).push(f);
}
const families = all.filter((f) => !f.copy_of);
const copies = all.length - families.length;

const engineProv = provenance(engine);
// --untracked-files=all: the engine clone sets status.showUntrackedFiles=no.
engineProv.source_matches_commit =
  execFileSync(
    "git",
    ["--no-optional-locks", "-C", engine, "status", "--porcelain", "--untracked-files=all", "--", SOURCE],
    { encoding: "utf8" }
  ).trim() === "";

const authority = {
  schema: "x64base.schema-catalog-site.v1",
  note:
    "GENERATED by scripts/derive-schema-catalog-authority.mjs from the engine tree's " +
    "labtalk/registries/schema_catalog_v1.json (facts from test_schemas.yaml and " +
    "dogfood_tables.csv, measured by tools/fullstack_docs/measure_test_schemas.py). Do not hand-edit.",
  derived_on: new Date().toISOString().slice(0, 10),
  engine: engineProv,
  source: SOURCE,
  totals: {
    families: families.length,
    tables: families.reduce((n, f) => n + f.tables.length, 0),
    copies
  },
  categories: doc.categories,
  field_columns: doc.field_columns,
  excluded_groups: doc.excluded_groups,
  families
};

const rendered =
  JSON.stringify(authority, null, 1).replace(
    /[\u007f-\uffff]/g,
    (ch) => "\\u" + ch.charCodeAt(0).toString(16).padStart(4, "0")
  ) + "\n";
if (args.includes("--print")) {
  process.stdout.write(rendered);
  process.exit(0);
}
if (CHECK_ONLY) {
  process.exit(checkAgainstDisk(OUT, rendered, engineProv, TOOL));
}
writeArtifact(OUT, rendered);
console.log(
  `${TOOL}: wrote ${path.relative(process.cwd(), OUT)} -- ${families.length} families, ` +
    `${authority.totals.tables} tables (+${copies} x64 copies on their originals' pages) at engine ${engineProv.commit_short}.`
);
