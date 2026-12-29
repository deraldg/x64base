import type { Metadata } from "next";
import Link from "@/components/StaticLink";
import { SiteSidebar } from "@/components/SiteSidebar";
import { Breadcrumbs } from "@/components/Breadcrumbs";
import { Prose } from "@/components/Prose";
import { assertSiteMap, doors, placeOf, reading } from "@/lib/site-map";
import { compileMdxFromFile } from "@/lib/mdx";
import { metadataFromFrontmatter } from "@/lib/seo";
import { resolveMdxPath, walkMdx } from "@/lib/content";
import { renderSectionMatrixMarkers } from "@/lib/section-matrix";
import { renderLedgerMarkers } from "@/lib/ledger-view";
import { renderLessonMarkers } from "@/lib/lessons-view";
import { renderSetMarkers } from "@/lib/set-view";
import { renderQueueMarkers } from "@/lib/queue-view";
import { frameDiagrams } from "@/lib/diagram-frame";
import { StoryboardChain } from "@/components/StoryboardChain";
import { STORYBOARD_MARKER } from "@/lib/storyboard-chain";
import { foldLong } from "@/lib/fold-long";

export async function generateStaticParams() {
  // SANDBOX: the page list must match the pages before anything is built.
  assertSiteMap();
  const all = walkMdx("docs");
  return all.map((r) => ({ slug: r.slug }));
}

export async function generateMetadata({
  params
}: {
  params: Promise<{ slug: string[] }>;
}): Promise<Metadata> {
  const { slug } = await params;
  const filePath = resolveMdxPath("docs", slug);
  const { frontmatter } = await compileMdxFromFile(filePath);
  return metadataFromFrontmatter(frontmatter, `/docs/${slug.join("/")}`);
}

export default async function DocsPage({ params }: { params: Promise<{ slug: string[] }> }) {
  const { slug } = await params;
  const filePath = resolveMdxPath("docs", slug);
  const compiled = await compileMdxFromFile(filePath);
  const { frontmatter } = compiled;
  // The website documentation matrix renders its per-section table from a
  // derived artifact; see lib/section-matrix.ts. Any other page is untouched.
  // Ledger views ({{LEDGER:<view>}}) render rows of the accomplishments ledger;
  // see lib/ledger-view.ts (roadmap and Pinocchio, owner ruling 2026-12-11).
  // {{LESSONS:...}}, {{SET:...}} and {{QUEUE:...}} are lists from the engine tree; see
  // lib/lessons-view.ts, lib/set-view.ts and lib/queue-view.ts.
  // SANDBOX: a generator's region marker ({/* name:begin ... */}) is a note for tools, not for
  // readers. The pages are compiled as Markdown, so without this it showed as text.
  const unfolded = frameDiagrams(
    [renderSectionMatrixMarkers, renderLedgerMarkers, renderLessonMarkers, renderSetMarkers, renderQueueMarkers]
      .reduce((html, render) => render(html), compiled.content)
  ).replace(/<p>\{\/\*[\s\S]*?\*\/\}<\/p>\n?/g, "");
  // SANDBOX: the matrix page's long tables and dated records are folded; see lib/fold-long.ts.
  const rendered = slug.join("/") === "dev/website-documentation-matrix" ? foldLong(unfolded) : unfolded;
  // {{STORYBOARD}} on its own line is where the chain of lessons is drawn.
  const [content, afterChain] = rendered.split(STORYBOARD_MARKER);

  const href = `/docs/${slug.join("/")}`;
  // SANDBOX: place, previous and next all come from config/site-map.json.
  const flat = reading();
  const place = placeOf(href);
  const idx = flat.findIndex((i) => i.href === href);
  const prev = idx > 0 ? flat[idx - 1] : null;
  const next = idx >= 0 && idx < flat.length - 1 ? flat[idx + 1] : null;

  return (
    <div className="flex gap-8">
      <SiteSidebar doors={doors()} />

      <div className="min-w-0 flex-1">
        <Breadcrumbs
          items={[
            { label: "Home", href: "/" },
            ...(place
              ? [{ label: place.door.label, href: place.door.href }, { label: place.shelf.label, href: `${place.door.href}#${place.shelf.id}` }]
              : [{ label: "Documentation", href: "/docs" }]),
            { label: frontmatter.title ?? slug[slug.length - 1], href }
          ]}
        />

        <h1 className="text-3xl font-semibold tracking-tight">{frontmatter.title}</h1>
        {frontmatter.description ? <p className="mt-2 text-muted">{frontmatter.description}</p> : null}

        <div className="mt-8">
          <Prose html={content} />
          {afterChain !== undefined ? (
            <>
              <StoryboardChain />
              <Prose html={afterChain} />
            </>
          ) : null}
        </div>

        <div className="mt-10 flex flex-col gap-3 border-t border-border pt-6 text-sm md:flex-row md:items-center md:justify-between">
          <div>
            {prev ? (
              <Link href={prev.href} className="text-muted hover:text-fg">
                ← {prev.label}
              </Link>
            ) : null}
          </div>
          <div>
            {next ? (
              <Link href={next.href} className="text-muted hover:text-fg">
                {next.label} →
              </Link>
            ) : null}
          </div>
        </div>
      </div>
    </div>
  );
}
