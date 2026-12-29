import Link from "@/components/StaticLink";
import { getAllNewsPosts } from "@/lib/news";
import WorkingLog from "@/components/WorkingLog";
import type { Metadata } from "next";

export const metadata: Metadata = {
  title: "News",
  description:
    "Milestones and working announcements from the x64base, DotTalk++, and LabTalk lanes -- written from proofs, not positioning."
};

export default function NewsPage() {
  const allPosts = getAllNewsPosts().sort((a, b) => (b.frontmatter.date ?? "").localeCompare(a.frontmatter.date ?? ""));
  const posts = allPosts
    .filter((p) => p.category === "announcements")
    .slice(0, 3);
  const pressReleaseCount = allPosts.filter((p) => p.category === "press-releases").length;

  return (
    <div className="space-y-8">
      <header className="max-w-2xl space-y-3">
        <h1 className="text-3xl font-semibold tracking-tight">News</h1>
        <p className="text-muted">
          Milestones and working announcements from the engine, shell, and campus lanes. Entries are
          written from proofs and transcripts -- when something is demonstrated, it gets reported;
          when it is not, it does not appear here.
        </p>
      </header>

      <WorkingLog limit={12} />

      <p className="text-sm">
        <Link href="/news/announcements#full-log" className="text-muted hover:text-fg hover:underline">
          Full log: every entry, newest first →
        </Link>
      </p>

      {/*
        Long-form write-ups, demoted on purpose (owner 2026-12-10): this block used to
        be "Latest announcements", eight cards whose newest was months older than the
        top of the log, so the bottom of the page contradicted the top. The working
        log above is the current record; these are the longer stories behind some of
        its lines, linked from those lines too.
      */}
      <section className="rounded-2xl border border-dashed border-border bg-card/10 p-5">
        <div className="flex flex-wrap items-end justify-between gap-3">
          <div>
            <h2 className="text-sm font-semibold tracking-tight">In-depth write-ups</h2>
            <p className="mt-1 text-sm text-muted">
              The working log above is the current record. These are longer accounts behind some of its lines.
            </p>
          </div>
          <Link href="/news/announcements" className="text-sm text-muted hover:text-fg">
            All write-ups →
          </Link>
        </div>

        <ul className="mt-3 space-y-1">
          {posts.map((p) => (
            <li key={`${p.category}/${p.slug}`} className="flex flex-wrap items-baseline gap-x-3 text-sm">
              <span className="font-mono text-xs text-muted">{p.frontmatter.date ?? ""}</span>
              <Link href={`/news/${p.category}/${p.slug}`} className="text-muted hover:text-fg hover:underline">
                {p.frontmatter.title ?? p.slug}
              </Link>
            </li>
          ))}
        </ul>
      </section>

      <section className="rounded-2xl border border-dashed border-border bg-card/10 p-5">
        <div className="flex flex-wrap items-center justify-between gap-3">
          <div>
            <h2 className="text-sm font-semibold tracking-tight">Press releases</h2>
            <p className="mt-1 text-sm text-muted">
              Deliberately minimal for now: {pressReleaseCount} early posts are retained as history, and a
              proper press surface is an open to-do -- it will be built when there is a release to
              press about, not before.
            </p>
          </div>
          <Link href="/news/press-releases" className="text-sm text-muted hover:text-fg">
            Archive →
          </Link>
        </div>
      </section>
    </div>
  );
}
