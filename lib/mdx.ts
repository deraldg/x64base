import matter from "gray-matter";
import rehypeAutolinkHeadings from "rehype-autolink-headings";
import rehypeRaw from "rehype-raw";
import rehypeSanitize from "rehype-sanitize";
import rehypeSlug from "rehype-slug";
import rehypeStringify from "rehype-stringify";
import remarkGfm from "remark-gfm";
import remarkParse from "remark-parse";
import remarkRehype from "remark-rehype";
import { unified } from "unified";
import { readTextFile } from "@/lib/content";
import { fillFacts } from "@/scripts/lib/site-facts.mjs";

export type MdxFrontmatter = {
  title?: string;
  description?: string;
  date?: string;
  /** Optional page hero rendered above the content, e.g. "campus-map" (products/labtalk). */
  hero?: string;
};

export async function compileMdxFromFile(filePath: string) {
  // {{FACT:<id>}} becomes the measured value; see config/site-facts.json.
  const raw = fillFacts(readTextFile(filePath), filePath);
  const parsed = matter(raw);
  const rendered = await unified()
    .use(remarkParse)
    .use(remarkGfm)
    .use(remarkRehype, { allowDangerousHtml: true })
    .use(rehypeRaw)
    .use(rehypeSanitize)
    .use(rehypeSlug)
    .use(rehypeAutolinkHeadings, {
      behavior: "wrap",
      properties: { className: "no-underline" }
    })
    .use(rehypeStringify)
    .process(parsed.content);

  return { frontmatter: parsed.data as MdxFrontmatter, content: String(rendered) };
}
