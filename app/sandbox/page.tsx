import type { Metadata } from "next";
import Link from "@/components/StaticLink";
import { docsSidebar } from "@/config/sidebars";
import { primaryNav as oldPrimary, moreNav as oldMore } from "@/config/nav";
import { doors, report } from "@/lib/site-map";

// SANDBOX. The old left column and the new one, side by side, with the counts
// taken from the two lists themselves when this page is built.

export const metadata: Metadata = {
  title: "Sandbox: old and new menus",
  description: "The typed left column beside the one built from the page list."
};

export default function SandboxPage() {
  const all = doors();
  const r = report();
  const oldLinks = docsSidebar.reduce((n, g) => n + g.items.length, 0);
  const oldHrefs = new Set(docsSidebar.flatMap((g) => g.items.map((i) => i.href)));
  const newHrefs = new Set(all.flatMap((d) => d.shelves.flatMap((s) => s.pages.map((p) => p.href))));
  const gained = [...newHrefs].filter((h) => !oldHrefs.has(h));
  const biggestShelf = Math.max(...all.flatMap((d) => d.shelves.map((s) => s.pages.length)));
  const mostShelves = Math.max(...all.map((d) => d.shelves.length));

  const rows: [string, string, string][] = [
    ["Links a reader sees in the left column on one page", `${oldLinks}, all of them`, `${all.length} doors, then at most ${mostShelves} shelves and ${biggestShelf} links of the open shelf`],
    ["Pages the left column can reach", `${oldHrefs.size}`, `${newHrefs.size} (${gained.length} it did not list before)`],
    ["Content pages with a place", "not checked", `${r.placed} of ${r.contentPages}; ${r.hidden.length} hidden with a reason; ${r.unplaced.length} with none`],
    ["Top menu entries", `${oldPrimary.length} plus ${oldMore.length} under More`, `${all.length} doors plus Search`],
    ["Where a link is typed", "config/sidebars.ts, config/nav.ts and the Documentation page", "config/site-map.json, once"]
  ];

  return (
    <div>
      <h1 className="text-3xl font-semibold tracking-tight">Old and new menus</h1>
      <p className="mt-2 text-muted">
        This is the sandbox for the plan to streamline the site. No page text and no page address is changed here: only
        the menus, which are now built from one list. Open any documentation page to use the new left column.
      </p>

      <div className="mt-6 overflow-x-auto rounded-2xl border border-border">
        <table className="w-full text-left text-sm">
          <thead className="bg-card/60 text-xs uppercase tracking-wider text-muted">
            <tr>
              <th className="px-4 py-2">Counted when this page was built</th>
              <th className="px-4 py-2">Typed menus (today)</th>
              <th className="px-4 py-2">Built menus (sandbox)</th>
            </tr>
          </thead>
          <tbody className="divide-y divide-border">
            {rows.map(([what, before, after]) => (
              <tr key={what}>
                <td className="px-4 py-2 font-medium">{what}</td>
                <td className="px-4 py-2 text-muted">{before}</td>
                <td className="px-4 py-2">{after}</td>
              </tr>
            ))}
          </tbody>
        </table>
      </div>

      <div className="mt-8 grid gap-6 md:grid-cols-2">
        <section>
          <h2 className="text-lg font-semibold tracking-tight">Today: {oldLinks} links, always open</h2>
          <div className="mt-3 rounded-2xl border border-border bg-card/40 p-3">
            {docsSidebar.map((g) => (
              <div key={g.label} className="mb-4 last:mb-0">
                <div className="px-2 pb-1 text-xs font-semibold uppercase tracking-wider text-muted">
                  {g.label} ({g.items.length})
                </div>
                <div className="flex flex-col">
                  {g.items.map((i) => (
                    <Link key={i.href} href={i.href} className="rounded-lg px-2 py-1 text-sm text-muted hover:text-fg">
                      {i.label}
                    </Link>
                  ))}
                </div>
              </div>
            ))}
          </div>
        </section>

        <section>
          <h2 className="text-lg font-semibold tracking-tight">Sandbox: {all.length} doors; open a shelf to see its pages</h2>
          <div className="mt-3 rounded-2xl border border-border bg-card/40 p-3">
            {all.map((d) => (
              <div key={d.id} className="mb-4 last:mb-0">
                <Link href={d.href} className="px-2 text-sm font-semibold tracking-tight text-fg hover:text-brand">
                  {d.label}
                </Link>
                <div className="ml-3 mt-1 border-l border-border pl-2">
                  {d.shelves.map((s) => (
                    <details key={s.id} className="group">
                      <summary className="cursor-pointer rounded-lg px-2 py-1 text-xs font-semibold uppercase tracking-wider text-muted hover:text-fg">
                        {s.label} ({s.pages.length}){s.grows ? " · grows by itself" : ""}
                      </summary>
                      <div className="mb-1 flex flex-col">
                        {s.pages.map((p) => (
                          <Link key={p.href} href={p.href} className="rounded-lg px-2 py-1 text-sm text-muted hover:text-fg">
                            {p.label}
                            {oldHrefs.has(p.href) ? null : <span className="ml-2 font-mono text-[10px] text-brand">new to the menu</span>}
                          </Link>
                        ))}
                      </div>
                    </details>
                  ))}
                </div>
              </div>
            ))}
          </div>
        </section>
      </div>

      <section className="mt-8">
        <h2 className="text-lg font-semibold tracking-tight">Pages kept out of the menu, and why ({r.hidden.length})</h2>
        <ul className="mt-3 divide-y divide-border rounded-2xl border border-border bg-card/40 text-sm">
          {r.hidden
            .filter((h) => !h.href.startsWith("/news/"))
            .map((h) => (
              <li key={h.href} className="px-4 py-2">
                <Link href={h.href} className="font-mono text-xs text-fg hover:text-brand">
                  {h.href}
                </Link>
                <span className="ml-2 text-muted">{h.why}</span>
              </li>
            ))}
          <li className="px-4 py-2 text-muted">
            {r.hidden.filter((h) => h.href.startsWith("/news/")).length} news items: reached from the News page, newest first.
          </li>
        </ul>
      </section>
    </div>
  );
}
