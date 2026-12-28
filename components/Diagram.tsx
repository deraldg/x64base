import { measure } from "@/lib/diagram-frame";

/**
 * SANDBOX. A diagram on a page that is not written in MDX (the schema pages).
 * Same rule as lib/diagram-frame.ts: labels never under 11 px, a white frame,
 * sideways scroll inside the frame when the drawing is wider than the page.
 * A tall drawing is not blown up to the full page width: it is shown close to
 * the smallest size at which its labels still read.
 */
export function Diagram({ src, alt }: { src: string; alt: string }) {
  const d = measure(src);
  const tall = d ? d.height > d.width * 1.4 : false;
  const min = d ? Math.min(d.minWidth, d.width) : undefined;
  const max = d ? Math.ceil(tall ? Math.min(d.width, d.minWidth * 1.08) : d.width) : undefined;
  return (
    <a
      href={src}
      title="Open the diagram by itself, full size"
      className="block overflow-x-auto rounded-lg border border-border bg-white p-3"
    >
      {/* eslint-disable-next-line @next/next/no-img-element */}
      <img
        src={src}
        alt={alt}
        width={d ? Math.round(d.width) : undefined}
        height={d ? Math.round(d.height) : undefined}
        loading="lazy"
        className="mx-auto block h-auto w-full"
        style={{ minWidth: min, maxWidth: max }}
      />
    </a>
  );
}
