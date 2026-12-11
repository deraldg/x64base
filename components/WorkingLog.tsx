import Link from "@/components/StaticLink";
import { getMilestonesSorted, UNANCHORED, type Evidence } from "@/lib/milestones";

/**
 * Working log -- what the project has shipped, newest first, each line with the
 * evidence a reader can check.
 *
 * ONE renderer, used by /news and /news/announcements. It lives here rather
 * than inline in either page for a specific reason: the same markup copied into
 * two pages is two restatements of one thing, and they diverge.
 *
 * Data comes from the accomplishments ledger (see lib/milestones.ts). To add a
 * milestone, add it to the ledger in the engine tree and re-derive -- never
 * edit this component and never edit a page.
 *
 * THE EVIDENCE LINE (owner ruling 2026-12-10). Each entry names the commits,
 * release tags and regression tests that back it, as plain references a reader
 * can look up. An entry from before anchors were kept says so instead; it is
 * never given a guessed anchor.
 */

type WorkingLogProps = {
  /** Cap the number of entries. Omit to render the whole feed. */
  limit?: number;
  /** Heading text, so the archive page can title it differently if needed. */
  heading?: string;
  /** Short line under the heading. Pass null to omit it. */
  blurb?: string | null;
};

const LABEL: Record<Evidence["kind"], string> = { commit: "commit", tag: "release", spec: "test" };

function EvidenceLine({ evidence, state }: { evidence: Evidence[]; state: string }) {
  if (state === UNANCHORED || evidence.length === 0) {
    return <p className="mt-1 text-xs text-muted">Evidence: none kept (recorded before anchors were).</p>;
  }
  return (
    <p className="mt-1 text-xs text-muted">
      Evidence:{" "}
      {evidence.map((e, i) => (
        <span key={`${e.kind}-${e.ref}`}>
          {i > 0 ? ", " : ""}
          {LABEL[e.kind]} <code className="font-mono">{e.ref}</code>
          {e.kind === "commit" && e.repo === "site" ? " (site)" : ""}
        </span>
      ))}
    </p>
  );
}

export default function WorkingLog({
  limit,
  heading = "Working log",
  blurb = "What shipped, newest first, with the commits, releases and tests behind each line."
}: WorkingLogProps) {
  const milestones = getMilestonesSorted(limit);
  if (milestones.length === 0) return null;

  return (
    <section className="rounded-2xl border border-border bg-card/30 p-6">
      <div className="flex flex-wrap items-end justify-between gap-3">
        <h2 className="text-lg font-semibold tracking-tight">{heading}</h2>
        {blurb ? <p className="text-xs text-muted">{blurb}</p> : null}
      </div>

      <ol className="mt-4 space-y-4">
        {milestones.map((m) => (
          <li key={m.id} id={m.id} className="border-l-2 border-border pl-4">
            <div className="flex flex-wrap items-baseline gap-x-3 gap-y-1">
              <span className="font-mono text-xs text-muted">{m.date}</span>
              <span className="font-semibold">
                {m.href ? (
                  <Link href={m.href} className="hover:underline">
                    {m.title}
                  </Link>
                ) : (
                  m.title
                )}
              </span>
              <span className="rounded-full border border-border px-2 py-0.5 text-xs uppercase tracking-[0.14em] text-muted">
                {m.kind}
              </span>
            </div>
            <p className="mt-1 text-sm text-muted">{m.summary}</p>
            <EvidenceLine evidence={m.evidence} state={m.state} />
            {m.writeup ? (
              <p className="mt-1 text-xs">
                <Link href={m.writeup} className="text-muted hover:text-fg hover:underline">
                  Read the write-up
                </Link>
              </p>
            ) : null}
          </li>
        ))}
      </ol>
    </section>
  );
}
