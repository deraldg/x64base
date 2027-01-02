import Link from "@/components/StaticLink";
import { getNewsPostsByCategory } from "@/lib/news";
import WorkingLog from "@/components/WorkingLog";
import type { Metadata } from "next";

export const metadata: Metadata = {
  title: "In-depth write-ups",
  description:
    "Longer accounts behind lines of the x64base and DotTalk++ working log, with the full log below."
};

export default function AnnouncementsPage() {
  const posts = getNewsPostsByCategory("announcements");

  return (
    <div className="space-y-8">
      <header className="max-w-2xl space-y-3">
        <h1 className="text-3xl font-semibold tracking-tight">In-depth write-ups</h1>
        <p className="text-muted">
          Longer accounts behind some lines of the working log, newest first. The full log, with the
          commits, releases and tests behind each line, is below.
        </p>
      </header>

      <div className="grid gap-3">
        {posts.map((p) => (
          <Link
            key={p.slug}
            href={`/news/${p.category}/${p.slug}`}
            className="rounded-2xl border border-border bg-card/30 p-5 hover:bg-card/40"
          >
            <div className="flex flex-wrap items-center justify-between gap-3">
              <div className="font-semibold">{p.frontmatter.title ?? p.slug}</div>
              <div className="font-mono text-xs text-muted">{p.frontmatter.date ?? ""}</div>
            </div>
            {p.frontmatter.description ? <p className="mt-2 text-sm text-muted">{p.frontmatter.description}</p> : null}
          </Link>
        ))}
      </div>

      <div id="full-log" className="scroll-mt-24">
        <WorkingLog />
      </div>
    </div>
  );
}
