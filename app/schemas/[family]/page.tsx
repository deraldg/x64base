import type { Metadata } from "next";
import Link from "@/components/StaticLink";
import { Breadcrumbs } from "@/components/Breadcrumbs";
import { notFound } from "next/navigation";
import { ArrowRight } from "lucide-react";
import {
  CATEGORY_TITLE,
  type CatalogTable,
  familyBySlug,
  fmt,
  keyCounts,
  loadSchemaCatalog,
  relationCount,
  tableAnchor
} from "@/lib/schema-catalog";

/* One page per schema family or house catalog (DQ-0040: "make the cards drill
 * down"). Every value is read from public/artifacts/schema-catalog-v1.json;
 * see lib/schema-catalog.ts for where it comes from. Nothing here is typed. */

export const dynamicParams = false;

export function generateStaticParams() {
  return loadSchemaCatalog().families.map((f) => ({ family: f.slug }));
}

export async function generateMetadata({
  params
}: {
  params: Promise<{ family: string }>;
}): Promise<Metadata> {
  const { family } = await params;
  const f = familyBySlug(family);
  if (!f) return {};
  return {
    title: `${f.name} -- schema`,
    description: `${f.name}: ${f.purpose}. Tables, fields, indexes and relations, measured from the data.`,
    alternates: { canonical: `/schemas/${f.slug}/` }
  };
}

/* A copy's cards sit on the same page as the original's, and Chinook's copy
 * keeps the original's table names, so a copy's anchors carry a prefix; its
 * relations name the original's (logical) tables, which a prefixed copy table
 * (CASCADE_Purchase_Orders) answers by its shortest "_" suffix. */
function anchorIn(tables: CatalogTable[], prefix: string) {
  return (name: string) => {
    const hit = tables
      .filter((x) => x.name.toLowerCase() === name.toLowerCase() || x.name.toLowerCase().endsWith("_" + name.toLowerCase()))
      .sort((p, q) => p.name.length - q.name.length)[0];
    return prefix + tableAnchor(hit ? hit.name : name);
  };
}

function TableCard({ t, anchor = tableAnchor }: { t: CatalogTable; anchor?: (name: string) => string }) {
  return (
    <article id={anchor(t.name)} className="min-w-0 scroll-mt-24 rounded-lg border border-border bg-card/50 p-5 [overflow-wrap:anywhere]">
      <div className="flex flex-wrap items-start justify-between gap-3">
        <h3 className="font-mono text-lg font-semibold text-fg">
          {t.name}
          {t.kind === "view" ? <span className="ml-2 text-xs font-normal text-orange">view</span> : null}
        </h3>
        <span className="whitespace-nowrap rounded-full border border-border px-2 py-1 font-mono text-[10px] text-brand">
          {t.fields.length} fields
          {typeof t.rows === "number" ? `, ${fmt(t.rows)} rows` : ""}
        </span>
      </div>
      {t.about ? <p className="mt-2 text-sm leading-6 text-muted">{t.about}</p> : null}
      {t.note ? <p className="mt-2 text-sm leading-6 text-muted"><em>{t.note}</em></p> : null}
      <dl className="mt-3 grid gap-x-4 gap-y-1 font-mono text-[11px] text-muted sm:grid-cols-[auto_1fr]">
        {t.primary_key?.length ? (<><dt className="text-fg">primary key</dt><dd>{t.primary_key.join(", ")}</dd></>) : null}
        {t.unique_fields?.length ? (<><dt className="text-fg">unique (rule)</dt><dd>{t.unique_fields.join(", ")}</dd></>) : null}
        {t.where ? (<><dt className="text-fg">lives</dt><dd>{t.where}</dd></>) : null}
        {t.from ? (<><dt className="text-fg">declared in</dt><dd>{t.from}</dd></>) : null}
        {t.lane ? (<><dt className="text-fg">lane</dt><dd>{t.lane}</dd></>) : null}
        {t.schema_doc ? (<><dt className="text-fg">schema doc</dt><dd>{t.schema_doc}</dd></>) : null}
        {t.seed ? (<><dt className="text-fg">seed</dt><dd>{t.seed}</dd></>) : null}
      </dl>
      {t.fields.length ? (
        <div className="mt-4 overflow-x-auto">
          <table className="w-full min-w-[420px] border-collapse font-mono text-xs">
            <thead>
              <tr className="border-b border-border text-left text-muted">
                <th className="py-1 pr-4 font-normal">field</th>
                <th className="py-1 pr-4 font-normal">type</th>
                <th className="py-1 pr-4 font-normal">width</th>
                <th className="py-1 font-normal">dec</th>
              </tr>
            </thead>
            <tbody>
              {t.fields.map(([name, type, width, dec]) => (
                <tr key={name} className="border-b border-border/40">
                  <td className="py-1 pr-4 text-fg">{name}</td>
                  <td className="py-1 pr-4 text-muted">{type}</td>
                  <td className="py-1 pr-4 text-muted">{width || ""}</td>
                  <td className="py-1 text-muted">{dec || ""}</td>
                </tr>
              ))}
            </tbody>
          </table>
        </div>
      ) : (
        <p className="mt-4 text-sm text-muted">No fields measured: the table was not on the measuring machine.</p>
      )}
      {t.indexes.length ? (
        <div className="mt-4">
          <h4 className="font-mono text-[11px] uppercase tracking-[0.16em] text-brand">indexes</h4>
          <ul className="mt-1 space-y-1 font-mono text-xs text-muted">
            {t.indexes.map((i) => (
              <li key={i.name}>
                <span className="text-fg">{i.name}</span> on ({i.on.join(", ")}){i.unique ? " unique" : ""}
              </li>
            ))}
          </ul>
        </div>
      ) : null}
      {t.relations.length ? (
        <div className="mt-4">
          <h4 className="font-mono text-[11px] uppercase tracking-[0.16em] text-brand">relations</h4>
          <ul className="mt-1 space-y-1 font-mono text-xs text-muted">
            {t.relations.map((r, k) => (
              <li key={k}>
                <a href={`#${anchor(r.parent)}`} className="text-fg hover:underline">{r.parent}</a>
                {" -> "}
                <a href={`#${anchor(r.child)}`} className="text-fg hover:underline">{r.child}</a>
                {" on "}
                {r.on.map(([p, c]) => (p === c ? p : `${p} = ${c}`)).join(", ")}
              </li>
            ))}
          </ul>
        </div>
      ) : null}
    </article>
  );
}

export default async function SchemaFamilyPage({ params }: { params: Promise<{ family: string }> }) {
  const { family } = await params;
  const f = familyBySlug(family);
  if (!f) notFound();
  const catalog = loadSchemaCatalog();
  const rels = relationCount(f);
  const stats: [string, string][] = [
    [String(f.measured.tables ?? f.tables.length), f.kind === "catalog" ? "house tables" : "tables"],
  ];
  if (f.measured.views) stats.push([String(f.measured.views), "views"]);
  if (typeof f.measured.rows === "number") stats.push([fmt(f.measured.rows), "rows"]);
  if (rels) stats.push([String(rels), "relations"]);

  return (
    <div className="space-y-10">
      <Breadcrumbs
        items={[
          { label: "Home", href: "/" },
          { label: "Schemas", href: "/schemas" },
          { label: f.name, href: `/schemas/${f.slug}` }
        ]}
      />
      <header className="max-w-4xl border-b border-border pb-8">
        <p className="font-mono text-xs uppercase tracking-[0.24em] text-brand">
          {CATEGORY_TITLE[f.category] ?? f.category} / {f.kind}
        </p>
        <h1 className="mt-3 text-3xl font-semibold tracking-tight md:text-4xl">{f.name}</h1>
        <p className="mt-4 leading-7 text-muted">{f.purpose}</p>
        {f.engines.length ? (
          <div className="mt-4 flex flex-wrap gap-2">
            {f.engines.map((e) => (
              <span key={e} className="rounded-full border border-border px-2 py-1 font-mono text-[11px] text-brand">{e}</span>
            ))}
          </div>
        ) : null}
        {f.lives ? <p className="mt-4 font-mono text-[11px] text-muted">lives: {f.lives}</p> : null}
        {f.licence ? <p className="mt-2 text-sm leading-6 text-muted"><strong className="text-fg">Licence:</strong> {f.licence}</p> : null}
        {f.credit ? <p className="mt-2 text-sm leading-6 text-muted">{f.credit}</p> : null}
        {f.links.length ? (
          <div className="mt-5 flex flex-wrap gap-4">
            {f.links.map((l) => (
              <Link key={l.href} href={l.href} className="inline-flex items-center gap-2 text-sm font-semibold text-brand hover:underline">
                {l.title} <ArrowRight size={14} aria-hidden="true" />
              </Link>
            ))}
          </div>
        ) : null}
      </header>

      <section className="grid gap-4 sm:grid-cols-2 lg:grid-cols-4">
        {stats.map(([value, label]) => (
          <div key={label} className="rounded-lg border border-border bg-card/60 p-5">
            <div className="font-mono text-3xl text-fg">{value}</div>
            <div className="mt-1 text-sm text-muted">{label}</div>
          </div>
        ))}
      </section>

      <section className="rounded-lg border border-border bg-card/30 p-5">
        <h2 className="font-mono text-xs uppercase tracking-[0.22em] text-brand">tables</h2>
        <ul className="mt-3 flex flex-wrap gap-2 font-mono text-xs">
          {f.tables.map((t) => (
            <li key={t.name}>
              <a href={`#${tableAnchor(t.name)}`} className="rounded-md border border-border px-2 py-1 text-muted hover:text-fg">
                {t.name}
              </a>
            </li>
          ))}
        </ul>
        <p className="mt-4 text-xs leading-5 text-muted">
          Measured from the data at engine commit <span className="font-mono">{catalog.engine.commit_short}</span>
          {f.measured.rows_note ? `; rows: ${f.measured.rows_note}` : ""}. A DBF header row count includes
          deleted records.
        </p>
      </section>

      <section className="grid gap-4 lg:grid-cols-2">
        {f.tables.map((t) => <TableCard key={t.name} t={t} />)}
      </section>

      {(f.copies ?? []).map((c) => {
        const a = keyCounts(f);
        const b = keyCounts(c);
        const rows: [string, number, number][] = [
          ["tables, views included", a.tables, b.tables],
          ["of them views (the copy keeps a view's rows as a table)", a.views, b.views],
          ["tables with a primary key", a.primaryKeys, b.primaryKeys],
          ["relations", a.relations, b.relations],
          ["indexes", a.indexes, b.indexes],
          ["unique indexes", a.unique, b.unique],
          ["UNIQUE fields in the rule tables", a.uniqueFields, b.uniqueFields]
        ];
        return (
          <section key={c.id} id="x64-copy" className="scroll-mt-24 space-y-5 border-t border-border pt-8">
            <div className="max-w-4xl">
              <p className="font-mono text-xs uppercase tracking-[0.24em] text-brand">x64 copy</p>
              <h2 className="mt-2 text-2xl font-semibold tracking-tight">{c.name}</h2>
              <p className="mt-3 leading-7 text-muted">{c.purpose}</p>
              {c.lives ? <p className="mt-3 font-mono text-[11px] text-muted">lives: {c.lives}</p> : null}
              {c.engines.length ? (
                <div className="mt-3 flex flex-wrap gap-2">
                  {c.engines.map((e) => (
                    <span key={e} className="rounded-full border border-border px-2 py-1 font-mono text-[11px] text-brand">{e}</span>
                  ))}
                </div>
              ) : null}
            </div>
            <div className="overflow-x-auto rounded-lg border border-border bg-card/30 p-5">
              <table className="w-full min-w-[420px] border-collapse font-mono text-xs">
                <thead>
                  <tr className="border-b border-border text-left text-muted">
                    <th className="py-1 pr-4 font-normal">declared</th>
                    <th className="py-1 pr-4 font-normal">original</th>
                    <th className="py-1 font-normal">x64 copy</th>
                  </tr>
                </thead>
                <tbody>
                  {rows.map(([label, x, y]) => (
                    <tr key={label} className="border-b border-border/40">
                      <td className="py-1 pr-4 text-fg">{label}</td>
                      <td className="py-1 pr-4 text-muted">{x}</td>
                      <td className={`py-1 ${x === y ? "text-muted" : "text-orange"}`}>{y}</td>
                    </tr>
                  ))}
                </tbody>
              </table>
              <p className="mt-4 text-xs leading-5 text-muted">
                Both sides measured from their own files at engine commit{" "}
                <span className="font-mono">{catalog.engine.commit_short}</span> ({catalog.engine.commit_date}).
                The copy indexes every key field, so it has more indexes than its original by design. x64 keeps
                uniqueness three ways: the primary key in the table header (SET UNIQUE FIELD f PRIMARY), a unique
                index tag, and a UNIQUE field in the rule tables (SET UNIQUE FIELD f ON); an original&apos;s unique
                index is carried when the copy has either of the last two on that field. Every
                difference, table by table: <span className="font-mono">DDICT DIFF COPY {c.id}</span>, or the
                Workbench Metadata page, Compare copy with its original.
              </p>
            </div>
            <details className="rounded-lg border border-border bg-card/30 p-5">
              <summary className="cursor-pointer font-mono text-xs uppercase tracking-[0.22em] text-brand">
                the copy&apos;s {c.tables.length} tables
              </summary>
              <div className="mt-4 grid gap-4 lg:grid-cols-2">
                {c.tables.map((t) => <TableCard key={t.name} t={t} anchor={anchorIn(c.tables, "copy-")} />)}
              </div>
            </details>
          </section>
        );
      })}

      <p className="text-sm text-muted">
        <Link href="/schemas" className="text-brand hover:underline">Back to all schemas</Link>
      </p>
    </div>
  );
}
