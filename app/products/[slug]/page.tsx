import type { Metadata } from "next";
import { ApplicationMap } from "@/components/ApplicationMap";
import { Breadcrumbs } from "@/components/Breadcrumbs";
import { CampusMap } from "@/components/CampusMap";
import { Prose } from "@/components/Prose";
import { SampleCompanies } from "@/components/SampleCompanies";
import { compileMdxFromFile } from "@/lib/mdx";
import { metadataFromFrontmatter } from "@/lib/seo";
import { resolveMdxPath, walkMdx } from "@/lib/content";
import { frameDiagrams } from "@/lib/diagram-frame";

export async function generateStaticParams() {
  const all = walkMdx("products");
  return all.map((r) => ({ slug: r.slug[0] }));
}

export async function generateMetadata({
  params
}: {
  params: Promise<{ slug: string }>;
}): Promise<Metadata> {
  const { slug } = await params;
  const filePath = resolveMdxPath("products", [slug]);
  const { frontmatter } = await compileMdxFromFile(filePath);
  return metadataFromFrontmatter(frontmatter, `/products/${slug}`);
}

export default async function ProductPage({ params }: { params: Promise<{ slug: string }> }) {
  const { slug } = await params;
  const filePath = resolveMdxPath("products", [slug]);
  const { frontmatter, content } = await compileMdxFromFile(filePath);

  return (
    <div>
      <Breadcrumbs
        items={[
          { label: "Home", href: "/" },
          { label: "Products", href: "/products" },
          { label: frontmatter.title ?? slug, href: `/products/${slug}` }
        ]}
      />

      <h1 className="text-3xl font-semibold tracking-tight">{frontmatter.title}</h1>
      {frontmatter.description ? <p className="mt-2 text-muted">{frontmatter.description}</p> : null}

      {frontmatter.hero === "campus-map" ? (
        <>
          <CampusMap />
          <SampleCompanies />
        </>
      ) : null}

      {frontmatter.hero === "application-map" ? <ApplicationMap /> : null}

      <div className="mt-8">
        <Prose html={frameDiagrams(content)} />
      </div>
    </div>
  );
}
