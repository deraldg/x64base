import type { Metadata } from "next";
import { notFound } from "next/navigation";
import Link from "@/components/StaticLink";
import { Breadcrumbs } from "@/components/Breadcrumbs";
import { SiteSidebar } from "@/components/SiteSidebar";
import { Diagram } from "@/components/Diagram";
import { door, doors } from "@/lib/site-map";

// SANDBOX. One page per door, built from config/site-map.json: its shelves and
// every page on them with the page's own one-line description. Nothing typed.

export function generateStaticParams() {
  return doors().map((d) => ({ door: d.id }));
}

export async function generateMetadata({ params }: { params: Promise<{ door: string }> }): Promise<Metadata> {
  const d = door((await params).door);
  return { title: d?.label ?? "Not found", description: d?.blurb };
}

export default async function DoorPage({ params }: { params: Promise<{ door: string }> }) {
  const d = door((await params).door);
  if (!d) notFound();
  const pages = d.shelves.reduce((n, s) => n + s.pages.length, 0);

  return (
    <div className="flex gap-8">
      <SiteSidebar doors={doors()} />
      <div className="min-w-0 flex-1">
        <Breadcrumbs items={[{ label: "Home", href: "/" }, { label: d.label, href: d.href }]} />
        <h1 className="text-3xl font-semibold tracking-tight">{d.label}</h1>
        <p className="mt-2 text-muted">{d.blurb}</p>
        {d.mission ? (
          <p className="mt-3 border-l-2 border-brand pl-3 text-sm italic text-fg">
            In the site&apos;s own words: {d.mission}
          </p>
        ) : null}
        {d.picture ? (
          <div className="mt-5">
            {d.picture.kind === "diagram" ? (
              <Diagram src={d.picture.src} alt={d.picture.alt} />
            ) : (
              // An illustration fills the column edge to edge; a screenshot is shown
              // whole, uncropped. No white frame: that is for diagrams, whose lines
              // need a white ground in the dark theme.
              <a href={d.picture.src} className="block overflow-hidden rounded-2xl border border-border bg-card">
                {/* eslint-disable-next-line @next/next/no-img-element */}
                <img src={d.picture.src} alt={d.picture.alt} loading="lazy" className={d.picture.kind === "illustration" ? "block max-h-96 w-full object-cover" : "mx-auto block max-h-96 w-auto max-w-full"} />
              </a>
            )}
          </div>
        ) : null}
        <p className="mt-3 text-xs text-muted">
          {d.shelves.length} {d.shelves.length === 1 ? "shelf" : "shelves"}, {pages} links. Built from the page list.
        </p>

        {d.shelves.map((s) => (
          <section key={s.id} id={s.id} className="mt-8 scroll-mt-24">
            <h2 className="text-lg font-semibold tracking-tight">{s.label}</h2>
            {s.grows ? <p className="mt-1 text-xs text-muted">Grows by itself from {s.grows}.</p> : null}
            <ul className="mt-3 divide-y divide-border rounded-2xl border border-border bg-card/40">
              {s.pages.map((p) => (
                <li key={p.href} className="px-4 py-3">
                  <Link href={p.href} className="font-medium text-fg hover:text-brand">
                    {p.label}
                  </Link>
                  {p.description ? <p className="mt-0.5 text-sm text-muted">{p.description}</p> : null}
                </li>
              ))}
            </ul>
          </section>
        ))}
      </div>
    </div>
  );
}
