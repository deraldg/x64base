import artifact from "@/public/artifacts/set-options-v1.json";

/**
 * The SET forms of one group, from the engine's own usage blocks.
 *
 * A page's MDX holds {{SET:<group>}} on a line of its own (the groups are in
 * config/set-groups.json) and the docs route swaps it for this HTML, like the
 * lesson lists. Nothing is typed here.
 */
type SetOption = { name: string; status: string; tier: string; build_gate: string | null; usage: string[]; group: string };

if (artifact.schema !== "x64base.set-options.v1") {
  throw new Error("public/artifacts/set-options-v1.json is not an x64base.set-options.v1 artifact");
}
const options = artifact.options as SetOption[];
const esc = (s: string) => s.replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;");

function renderSetForms(group: string): string {
  const mine = options.filter((o) => o.group === group);
  if (mine.length === 0) throw new Error(`no SET options in the group ${group}`);
  const forms = mine.flatMap((o) => o.usage.filter((u) => !u.endsWith("USAGE|HELP|?")));
  const trial = mine.filter((o) => o.status !== "supported").map((o) => `<code>SET ${esc(o.name)}</code> (${esc(o.status)})`);
  return (
    `<pre><code class="language-text">${esc(forms.join("\n"))}\n</code></pre>` +
    (trial.length ? `<p>Marked in the source as not yet settled: ${trial.join(", ")}.</p>` : "")
  );
}

export function renderSetMarkers(html: string): string {
  return html
    .replace(/\{\{SET-COUNT\}\}/g, String(artifact.totals.options))
    .replace(/<p>\{\{SET:([a-z]+)\}\}<\/p>/g, (_m, group: string) => renderSetForms(group))
    .replace(/\{\{SET-CHECKED\}\}/g, `<code>${artifact.engine.commit_short}</code> (${artifact.engine.commit_date})`);
}
