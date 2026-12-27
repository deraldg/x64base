import type { Metadata } from "next";
import Link from "@/components/StaticLink";
import { ArrowRight } from "lucide-react";
import { SampleCompanies } from "@/components/SampleCompanies";
import { homeCards } from "@/lib/home-cards";
import { doors } from "@/lib/site-map";

// SANDBOX. A shorter cover page. Everything on it is built from a list that
// already exists: the six doors (config/site-map.json), the sample companies
// and the "new" cards (both from the engine tree). It types no page list of
// its own. The real cover page (app/page.tsx) is unchanged.

export const metadata: Metadata = {
  title: "Sandbox: a shorter cover page",
  description: "The six doors, the sample companies, the storyboard and what is new."
};

const panels = [1, 2, 3, 4, 5, 6, 7, 8].map((n) => `/images/labtalk/storyboard/storyboard-panel-0${n}.jpg`);

export default function CoverPage() {
  const all = doors();
  return (
    <div className="space-y-14">
      <section className="grid items-center gap-10 lg:grid-cols-[0.95fr_1.05fr]">
        <div className="max-w-2xl">
          <p className="font-mono text-xs uppercase tracking-[0.24em] text-brand">x64base</p>
          <h1 className="mt-4 text-4xl font-semibold tracking-tight text-fg md:text-5xl">
            A glass-box database engine for building and teaching data systems.
          </h1>
          <p className="mt-5 text-lg leading-8 text-muted">
            Open the engine, run its command language, and learn how data systems work from a real one.
          </p>
          <div className="mt-6 flex flex-wrap gap-3">
            <Link href="/docs/getting-started/overview" className="inline-flex items-center gap-2 rounded-lg bg-brand px-4 py-2 text-sm font-semibold text-white">
              Start reading <ArrowRight size={14} aria-hidden="true" />
            </Link>
            <Link href="/downloads" className="rounded-lg border border-border bg-card/60 px-4 py-2 text-sm font-semibold text-fg hover:border-brand/60">
              Downloads
            </Link>
          </div>
        </div>
        {/* eslint-disable-next-line @next/next/no-img-element */}
        <img
          src="/x64base-hero-engine.png"
          alt="Abstract x64base database engine made from record grids, index nodes, and memo blocks"
          width={1717}
          height={916}
          className="w-full rounded-2xl border border-border shadow-soft"
        />
      </section>

      <section aria-labelledby="doors">
        <h2 id="doors" className="text-2xl font-semibold tracking-tight">Six doors</h2>
        <p className="mt-2 text-muted">Everything on the site is behind one of these.</p>
        <ul className="mt-5 grid gap-5 sm:grid-cols-2 lg:grid-cols-3">
          {all.map((d) => (
            <li key={d.id} className="group relative flex flex-col overflow-hidden rounded-2xl border border-border bg-card/70 shadow-soft transition hover:border-brand/60">
              {d.picture ? (
                // Pictures sit on white: several are drawings with dark lines.
                // eslint-disable-next-line @next/next/no-img-element
                <img src={d.picture.src} alt={d.picture.alt} className="h-40 w-full border-b border-border bg-white object-cover object-top" />
              ) : null}
              <div className="flex flex-1 flex-col p-5">
                <h3 className="text-lg font-semibold tracking-tight">
                  <Link href={d.href} className="after:absolute after:inset-0">{d.label}</Link>
                </h3>
                <p className="mt-2 flex-1 text-sm leading-6 text-muted">{d.blurb}</p>
                <p className="mt-3 font-mono text-xs text-muted">
                  {d.shelves.map((s) => s.label).slice(0, 4).join(" · ")}
                  {d.shelves.length > 4 ? ` · ${d.shelves.length - 4} more` : ""}
                </p>
              </div>
            </li>
          ))}
        </ul>
      </section>

      <SampleCompanies />

      <section aria-labelledby="storyboard">
        <h2 id="storyboard" className="text-2xl font-semibold tracking-tight">The story of data systems, in eight panels</h2>
        <p className="mt-2 max-w-3xl text-muted">
          How data systems grew over the decades, and where this engine sits in that line.{" "}
          <Link href="/docs/labtalk/cases-storyboard" className="font-semibold text-brand hover:underline">Open the storyboard</Link>
        </p>
        <div className="mt-5 grid grid-cols-2 gap-3 md:grid-cols-4">
          {panels.map((src, i) => (
            <Link key={src} href="/docs/labtalk/cases-storyboard" className="block overflow-hidden rounded-xl border border-border">
              {/* eslint-disable-next-line @next/next/no-img-element */}
              <img src={src} alt={`Storyboard panel ${i + 1}`} width={960} height={540} loading="lazy" className="h-auto w-full" />
            </Link>
          ))}
        </div>
      </section>

      <section aria-labelledby="new" className="rounded-2xl border border-border bg-card/40 p-5">
        <h2 id="new" className="text-2xl font-semibold tracking-tight">New in x64base</h2>
        <p className="mt-2 text-sm text-muted">
          The dated record is in <Link href="/news" className="font-semibold text-brand hover:underline">News</Link>.
        </p>
        <div className="mt-5 grid gap-4 md:grid-cols-2 lg:grid-cols-3">
          {homeCards.slice(0, 6).map((card) => (
            <a key={card.anchor_id} href={card.href} className="rounded-lg border border-border bg-card/70 p-5 shadow-soft transition hover:border-brand/60">
              <p className="font-mono text-xs text-muted">{card.kicker}</p>
              <h3 className="mt-2 text-lg font-semibold tracking-tight">{card.title}</h3>
              <p className="mt-2 text-sm leading-6 text-muted">{card.summary}</p>
            </a>
          ))}
        </div>
      </section>
    </div>
  );
}
