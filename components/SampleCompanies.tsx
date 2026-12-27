import Link from "@/components/StaticLink";
import { ArrowRight } from "lucide-react";
import { sampleCompanies } from "@/lib/sample-companies";

/*
 * The sample companies, as cards under the campus picture on /products/labtalk.
 * The cards come from the engine tree (see lib/sample-companies.ts); this file is
 * only how they look. The pictures stay light in the dark theme, as the campus
 * picture does.
 */

export function SampleCompanies() {
  return (
    <section aria-labelledby="sample-companies" className="mt-10">
      <h2 id="sample-companies" className="scroll-mt-24 text-2xl font-semibold tracking-tight">
        Step inside a sample company
      </h2>
      <p className="mt-2 max-w-3xl text-muted">
        All made up, all on x64base. Open the records and see how a business works.
      </p>

      <ul className="mt-5 grid gap-5 sm:grid-cols-2 md:[grid-template-columns:repeat(auto-fit,minmax(230px,1fr))]">
        {sampleCompanies.map((c) => (
          <li
            key={c.id}
            className="group relative flex flex-col overflow-hidden rounded-2xl border border-border bg-card/70 shadow-soft transition hover:-translate-y-1 hover:border-brand/60 focus-within:border-brand motion-reduce:transform-none motion-reduce:transition-none"
          >
            {/* eslint-disable-next-line @next/next/no-img-element */}
            <img
              src={`data:image/svg+xml,${encodeURIComponent(c.picture)}`}
              alt=""
              width={320}
              height={180}
              className="block h-auto w-full"
            />

            <div className="flex grow flex-col p-5">
              <h3 className="text-lg font-semibold tracking-tight text-fg">{c.name}</h3>
              <p className="text-sm text-brand">{c.makes}</p>
              <p className="mt-3 text-sm leading-6 text-muted">{c.hook}</p>

              {/* The main link covers the whole card; the small ones sit above it. */}
              <Link
                href={c.href}
                className="mt-auto inline-flex items-center gap-1 pt-4 text-sm font-semibold text-brand outline-none after:absolute after:inset-0 after:rounded-2xl group-hover:underline focus-visible:after:ring-2 focus-visible:after:ring-brand"
              >
                {c.open} <ArrowRight size={14} aria-hidden="true" />
              </Link>
              <p className="mt-3 flex flex-wrap gap-x-4 border-t border-border pt-2 text-sm">
                {c.links.map((l) => (
                  <Link key={l.href} href={l.href} className="relative z-10 py-1 text-muted hover:text-brand hover:underline">
                    {l.label}
                  </Link>
                ))}
              </p>
            </div>
          </li>
        ))}
      </ul>

      <p className="mt-4 text-sm text-muted">
        Want more data to explore? A music store, a college, benchmarks and more are in the{" "}
        <Link href="/schemas#schema-catalog" className="text-brand hover:underline">schema catalog</Link>.
      </p>
    </section>
  );
}
