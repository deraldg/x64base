import fs from "node:fs";
import path from "node:path";

/* The measured schema catalog (DQ-0040). Every value comes from
 * public/artifacts/schema-catalog-v1.json, written by
 * scripts/derive-schema-catalog-authority.mjs from the engine tree's
 * labtalk/registries/schema_catalog_v1.json: facts from test_schemas.yaml and
 * dogfood_tables.csv, fields/indexes/relations/rows measured from the data by
 * tools/fullstack_docs/measure_test_schemas.py. No count is typed on the
 * pages that read it. Security catalogs (Identity/RBAC) are never in it. */

export type CatalogField = [name: string, type: string, width: number, decimals: number];
export type CatalogIndex = { name: string; on: string[]; unique?: boolean; kind?: string; expr?: string };
export type CatalogRelation = { parent: string; child: string; on: [string, string][]; name?: string };
export type CatalogTable = {
  name: string;
  kind?: string;
  rows?: number | null;
  primary_key?: string[];
  unique_fields?: string[];   // UNIQUE in the rule tables (SET UNIQUE FIELD <f> ON)
  flavor?: string;
  fields: CatalogField[];
  indexes: CatalogIndex[];
  relations: CatalogRelation[];
  where?: string;
  lane?: string;
  schema_doc?: string;
  seed?: string;
  about?: string;
  note?: string;
  from?: string;
};
export type CatalogLink = { href: string; title: string };
export type CatalogFamily = {
  slug: string;
  id: string;
  kind: "schema" | "catalog";
  category: string;
  name: string;
  purpose: string;
  licence: string;
  credit: string;
  lives: string;
  engines: string[];
  links: CatalogLink[];
  measured: { tables?: number | null; views?: number; rows?: number; rows_note?: string };
  tables: CatalogTable[];
  /* M4c: the family this one is an x64 copy of, and on an original, its copies
   * (a copy has no card or page of its own: it is a section of its original's). */
  copy_of?: string;
  copies?: CatalogFamily[];
};
export type SchemaCatalog = {
  engine: { commit_short: string; commit_date: string };
  totals: { families: number; tables: number; copies?: number };
  categories: string[];
  excluded_groups: string[];
  families: CatalogFamily[];
};

let cached: SchemaCatalog | null = null;
export function loadSchemaCatalog(): SchemaCatalog {
  if (!cached) {
    const file = path.join(process.cwd(), "public", "artifacts", "schema-catalog-v1.json");
    cached = JSON.parse(fs.readFileSync(file, "utf8")) as SchemaCatalog;
  }
  return cached;
}

export function familyBySlug(slug: string): CatalogFamily | undefined {
  return loadSchemaCatalog().families.find((f) => f.slug === slug);
}

export const CATEGORY_TITLE: Record<string, string> = {
  testing: "Testing and benchmarks",
  sample: "Sample and teaching databases",
  development: "Development fixtures",
  system: "System catalogs"
};

export const CATEGORY_BLURB: Record<string, string> = {
  testing: "Oracles checked against SQLite, benchmark bundles derived from public specifications, and regression fixtures.",
  sample: "Databases a learner opens: the ERP, the college, the music store, and the MCC copies in each format.",
  development: "Small tables the engine's developers use to exercise one feature at a time.",
  system: "The engine's own tables: how it describes its commands, its help, its dictionary, its BBS and its runs."
};

export const fmt = (n: number) => n.toLocaleString("en-US");

export function relationCount(f: CatalogFamily): number {
  return f.tables.reduce((n, t) => n + (t.relations?.length ?? 0), 0);
}

/* A table name is safe as an in-page anchor once lower-cased and stripped. */
export function tableAnchor(name: string): string {
  return "t-" + name.toLowerCase().replace(/[^a-z0-9]+/g, "-").replace(/^-|-$/g, "");
}

/* What a family declares, counted the same way for an original and its copy. */
export function keyCounts(f: CatalogFamily) {
  const tables = f.tables.filter((t) => t.kind !== "view");
  return {
    tables: f.tables.length,
    views: f.tables.length - tables.length,
    primaryKeys: tables.filter((t) => (t.primary_key?.length ?? 0) > 0).length,
    relations: relationCount(f),
    indexes: f.tables.reduce((n, t) => n + t.indexes.length, 0),
    unique: f.tables.reduce((n, t) => n + t.indexes.filter((i) => i.unique).length, 0),
    uniqueFields: f.tables.reduce((n, t) => n + (t.unique_fields?.length ?? 0), 0)
  };
}
