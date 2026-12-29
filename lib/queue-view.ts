import artifact from "@/public/artifacts/dev-queue-v1.json";
import progress from "@/public/artifacts/documentation-progress-v1.json";

/**
 * What is being worked on, from the engine tree's development queue.
 *
 * A page's MDX holds one of these on a line of its own and the docs route swaps
 * it for HTML, like the lesson lists: {{QUEUE:doing|open|parked}},
 * {{QUEUE:projects}} and {{QUEUE:flush}}. {{QUEUE-DATE}} and {{QUEUE-COUNT:<status>}}
 * work inside a sentence. Nothing is typed here.
 */
type Item = { item: string; title: string; kind: string; lane: string; priority: string; status: string };

if (artifact.schema !== "x64base.dev-queue-site.v1") {
  throw new Error("public/artifacts/dev-queue-v1.json is not an x64base.dev-queue-site.v1 artifact");
}
const items = artifact.items as Item[];
const totals = artifact.totals as Record<string, number>;
const unnamed = artifact.not_named as Record<string, number>;
const esc = (s: string) => s.replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;");
const words = (s: string) => esc(s.replace(/_/g, " "));

function table(head: string[], rows: string[][]): string {
  return (
    `<table><thead><tr>${head.map((h) => `<th>${h}</th>`).join("")}</tr></thead><tbody>` +
    rows.map((r) => `<tr>${r.map((c) => `<td>${c}</td>`).join("")}</tr>`).join("") +
    "</tbody></table>"
  );
}

function view(name: string): string {
  if (name === "projects") {
    return table(["Project", "Status", "Kind"], artifact.projects.map((p) => [esc(p.name), words(p.status), words(p.kind)]));
  }
  if (name === "flush") {
    const run = progress.current_vertical;
    const n = (v: number) => v.toLocaleString("en-US");
    return table(["Field", "Last finished run"], [
      ["Run", `<code>${esc(run.run_id)}</code>`],
      ["Finished", run.run_finished_on],
      ["State", words(run.state).replace(/-/g, " ")],
      ["HELP", `${n(run.help_reachable_topics)} topics, ${n(run.help_lines)} lines`],
      ["Commands on this site", n(run.website_command_keys)],
      ["Pages built", n(run.website_static_pages_built)]
    ]);
  }
  const mine = items.filter((i) => i.status === name);
  if (mine.length === 0) throw new Error(`no queue items for ${name}`);
  const more = unnamed[name];
  return (
    table(["Item", "What", "Kind", "Priority", "Lane"],
      mine.map((i) => [`<span class="whitespace-nowrap">${i.item}</span>`, esc(i.title), esc(i.kind), i.priority, `<span class="whitespace-nowrap">${esc(i.lane) || "none"}</span>`])) +
    (more ? `<p>${more} more ${more === 1 ? "is" : "are"} about running our own machines and ${more === 1 ? "is" : "are"} not named here.</p>` : "")
  );
}

export function renderQueueMarkers(html: string): string {
  return html
    .replace(/<p>\{\{QUEUE:([a-z]+)\}\}<\/p>/g, (_m, name: string) => view(name))
    .replace(/\{\{QUEUE-COUNT:([a-z]+)\}\}/g, (_m, name: string) => {
      if (totals[name] === undefined) throw new Error(`no queue count for ${name}`);
      return String(totals[name]);
    })
    .replace(/\{\{QUEUE-DATE\}\}/g, artifact.engine.commit_date);
}
