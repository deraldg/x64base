import Link from "@/components/StaticLink";
import { ArrowRight } from "lucide-react";
import { storyboardChain } from "@/lib/storyboard-chain";

/*
 * One question, asked at every stop from punch cards to an AI. The stops come
 * from the engine tree (see lib/storyboard-chain.ts); this file is only how they
 * look. Like the ledger views, it adds no heading ids of its own.
 *
 * The printed lines are the point: the same money in seven different forms. The
 * soldier's pay is marked wherever a stop prints it.
 */

const PAY = /(1,?023\.00)/;

function Printed({ line }: { line: string }) {
  return (
    <>
      {line.split(PAY).map((part, i) =>
        PAY.test(part) ? (
          <mark key={i} className="rounded bg-brand/20 px-0.5 font-semibold text-fg">{part}</mark>
        ) : (
          part
        )
      )}
    </>
  );
}

export function StoryboardChain() {
  const { question, answer, simulation, stops } = storyboardChain;
  return (
    <div className="mb-10">
      <p className="text-xl font-semibold leading-8 text-fg">{question}</p>
      <p className="mt-2 max-w-3xl leading-7 text-muted">
        {answer} Each system below hands its records to the next one, and each must give the same answer. Follow the
        question through {stops.length} lessons, and see what goes wrong at every stop.
      </p>
      <p className="mt-2 max-w-3xl text-sm leading-6 text-muted">{simulation}</p>

      <ol className="mt-8 list-none p-0">
        {stops.map((s, i) => (
          <li key={s.href} className="relative border-l-2 border-border pb-10 pl-8 last:border-transparent last:pb-0">
            <span
              aria-hidden="true"
              className="absolute -left-[17px] top-0 flex h-8 w-8 items-center justify-center rounded-full border-2 border-brand bg-bg text-sm font-semibold text-brand"
            >
              {i + 1}
            </span>
            <p className="pt-1 text-sm font-medium text-brand">{s.stage}</p>
            <h3 className="mt-1 text-lg font-semibold tracking-tight text-fg">
              <Link href={s.href} className="hover:text-brand hover:underline">{s.title}</Link>
            </h3>
            <p className="mt-2 max-w-2xl leading-7 text-muted">{s.scene}</p>

            <figure className="mt-4 rounded-lg border border-border bg-card/70 px-4 py-3">
              <figcaption className="text-xs text-muted">{s.shows.caption}</figcaption>
              <pre tabIndex={0} className="mt-2 overflow-x-auto whitespace-pre-wrap font-mono text-xs leading-5 text-fg sm:whitespace-pre">
                {s.shows.lines.map((line, n) => (
                  <span key={n} className="block pl-4 -indent-4 sm:pl-0 sm:indent-0"><Printed line={line} /></span>
                ))}
              </pre>
            </figure>

            <p className="mt-3 max-w-2xl leading-7 text-muted">
              <strong className="font-semibold text-fg">What goes wrong:</strong> {s.trap}
            </p>
            <p className="mt-2 flex flex-wrap gap-x-6 text-sm font-semibold">
              <Link href={s.href} aria-label={`Open the lesson ${s.title}`} className="inline-flex items-center gap-1 py-1 text-brand hover:underline">
                Open the lesson <ArrowRight size={14} aria-hidden="true" />
              </Link>
              {s.try ? (
                <a href={s.try.href} className="py-1 text-brand hover:underline">{s.try.label}</a>
              ) : null}
            </p>
          </li>
        ))}
      </ol>
    </div>
  );
}
