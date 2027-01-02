"use client";

import { useState } from "react";
import Link from "@/components/StaticLink";
import map from "@/config/application-map.json";

/*
 * Two charts for /products/application-map: our applications by area of use, and
 * outside programs by the way they connect. The marks are in
 * config/application-map.json; this file is only how they look. Every mark says
 * what it rests on, shown in the bar at the bottom when it is selected.
 */

type State = "W" | "P" | "N";
type Use = { state: string; label: string; why: string };
type Row = { name: string; note: string; href?: string; manual?: { label: string; href: string }; uses: Use[][] };
type Column = { name: string; manual?: { label: string; href: string } };

const STATES: Record<State, { name: string; sign: string; look: string }> = {
  W: { name: "Working now", sign: "●", look: "border-green bg-green text-white dark:text-bg" },
  P: { name: "Could be used", sign: "◆", look: "border-orange bg-orange/10 text-fg" },
  N: { name: "Needs building", sign: "○", look: "border-dashed border-muted bg-card text-fg" }
};
const ORDER: State[] = ["W", "P", "N"];

const applications = map.applications as Row[];
const programs = map.programs as Row[];
const areas: Column[] = map.areas.map((name) => ({ name }));
const routes = map.routes as Column[];
const count = (s: State) => applications.flatMap((r) => r.uses.flat()).filter((u) => u.state === s).length;

export function ApplicationMap() {
  const [show, setShow] = useState<State | null>(null);
  const [picked, setPicked] = useState<{ key: string; title: string; why: string } | null>(null);

  const chart = (id: string, corner: string, columns: Column[], rows: Row[], first: string) => (
    <table className="mt-5 block w-full border-collapse text-left lg:table lg:table-fixed" aria-labelledby={id}>
      <thead className="hidden lg:table-header-group">
        <tr className="border-b-2 border-fg align-bottom text-sm leading-tight">
          <th scope="col" className={`${first} px-1.5 py-2`}>{corner}</th>
          {columns.map((c) => (
            <th key={c.name} scope="col" className="px-1 py-2">
              {c.name}
              {c.manual ? <ManualLink {...c.manual} about={c.name} /> : null}
            </th>
          ))}
        </tr>
      </thead>
      <tbody className="block lg:table-row-group">
        {rows.map((r) => (
          <tr key={r.name} className="block border-b border-border p-3 odd:bg-card lg:table-row lg:p-0">
            <th scope="row" className="block pb-2 align-top text-sm font-semibold leading-snug text-fg lg:table-cell lg:px-1.5 lg:py-2.5">
              {r.href ? <Link href={r.href} className="hover:text-brand hover:underline">{r.name}</Link> : r.name}
              <span className="block text-xs font-normal text-muted">{r.note}</span>
              {r.manual ? <ManualLink {...r.manual} about={r.name} /> : null}
            </th>
            {r.uses.map((uses, i) => (
              <td
                key={columns[i].name}
                className={`${uses.length ? "grid" : "hidden"} grid-cols-[8rem_minmax(0,1fr)] gap-2 py-1 align-top lg:table-cell lg:px-1 lg:py-2`}
              >
                {uses.length ? <span className="pt-1.5 text-xs text-muted lg:hidden">{columns[i].name}</span> : null}
                <div>
                  {uses.map((u) => {
                    const s = STATES[u.state as State];
                    const key = `${id}/${r.name}/${i}/${u.label}`;
                    return (
                      <button
                        key={key}
                        type="button"
                        aria-pressed={picked?.key === key}
                        aria-label={`${s.name}: ${u.label}`}
                        onClick={() => setPicked({ key, title: `${r.name}, ${columns[i].name}: ${s.name.toLowerCase()}`, why: `${u.label}. ${u.why}` })}
                        className={`mb-1 block min-h-9 w-full rounded border px-1.5 py-1 text-left text-xs font-medium leading-snug transition-opacity aria-pressed:ring-2 aria-pressed:ring-brand aria-pressed:ring-offset-1 aria-pressed:ring-offset-bg focus-visible:outline focus-visible:outline-2 focus-visible:outline-offset-2 focus-visible:outline-brand ${s.look} ${show && show !== u.state ? "opacity-20" : ""}`}
                      >
                        <span aria-hidden="true">{s.sign} </span>{u.label}
                      </button>
                    );
                  })}
                </div>
              </td>
            ))}
          </tr>
        ))}
      </tbody>
    </table>
  );

  return (
    <div className="mt-6">
      <div role="group" aria-label="Show" className="flex flex-wrap gap-2">
        {[null, ...ORDER].map((s) => (
          <button
            key={s ?? "all"}
            type="button"
            aria-pressed={show === s}
            onClick={() => setShow(s)}
            className="min-h-11 rounded-md border border-border bg-card px-3.5 py-2 text-sm font-semibold text-fg hover:border-brand aria-pressed:border-brand aria-pressed:bg-brand aria-pressed:text-bg"
          >
            {s ? `${STATES[s].sign} ${STATES[s].name}` : "Show all"}
          </button>
        ))}
      </div>

      <h2 id="our-applications" className="mt-10 scroll-mt-24 text-2xl font-semibold tracking-tight">Our applications</h2>
      <p className="mt-2 max-w-3xl text-muted">
        {applications.length} applications or families: {count("W")} uses work now, {count("P")} could be tried with what
        exists, and {count("N")} need building. The open ground is teaching: most of the pieces are ready, but there is no
        record of a real class using them.
      </p>
      {chart("our-applications", "Application", areas, applications, "w-[14%]")}

      <h2 id="outside-programs" className="mt-12 scroll-mt-24 text-2xl font-semibold tracking-tight">Outside programs that connect</h2>
      <p className="mt-2 max-w-3xl text-muted">
        Every route ends at the same engine. The ODBC driver opens the table files itself. JDBC and the web address go
        through the SQL server.
      </p>
      {chart("outside-programs", "Program", routes, programs, "w-[22%]")}

      <div aria-live="polite" className="sticky bottom-0 z-10 mt-4 border-t-2 border-brand bg-card px-3 py-3 text-sm leading-snug text-fg shadow-soft">
        <strong className="block">{picked ? picked.title : "What a mark rests on"}</strong>
        {picked ? picked.why : "Select a mark in either chart to read it here."}
      </div>
    </div>
  );
}

function ManualLink({ label, href, about }: { label: string; href: string; about: string }) {
  return (
    <a href={href} aria-label={`Manual, ${label}: ${about}`} className="mt-1 block text-xs font-medium text-brand hover:underline">
      Manual: {label}
    </a>
  );
}
