import { MAX_HEIGHT, measure } from "@/lib/diagram-frame";

/**
 * SANDBOX. A diagram on a page that is not written in MDX (the schema pages).
 * Same rule as lib/diagram-frame.ts: labels never under 11 px, a white frame,
 * sideways scroll inside the frame when the drawing is wider than the page.
 * A tall drawing is not blown up to the full page width: it is shown close to
 * the smallest size at which its labels still read.
 */
// modest: a small copy beside a page title (door pages; owner 2026-12-29, "do
// all" after "way to in your face"). It is not meant to be read at that size:
// a click opens it large in the viewer.
export function Diagram({ src, alt, breakout = false, fit = false, modest = false }: { src: string; alt: string; breakout?: boolean; fit?: boolean; modest?: boolean }) {
  const d = measure(src);
  const tall = d ? d.height > d.width * 1.4 : false;
  // fit: a door picture is shown whole in the column, never scrolled or cut off.
  const min = fit ? undefined : d ? Math.min(d.minWidth, d.width) : undefined;
  // Shown close to the smallest size at which the labels still read, never blown up.
  const max = d ? Math.ceil(Math.min(fit ? d.width : Math.min(d.width, d.minWidth * 1.08), (MAX_HEIGHT * d.width) / d.height)) : undefined;
  // A drawing too wide for the page column may use the whole window instead.
  const wide = breakout && !!d && (min ?? 0) > 1100;
  const frame = wide
    ? { width: `min(${(max ?? 0) + 26}px, calc(100vw - 3rem))`, marginLeft: "50%", transform: "translateX(-50%)" }
    : undefined;
  return (
    <a
      style={frame}
      href={src}
      title="Open large to read, drag and zoom"
      data-diagram={src}
      data-diagram-width={d ? Math.ceil(d.width) : undefined}
      className={modest ? "block w-full shrink-0 rounded-lg border border-border bg-white p-2 sm:w-72" : "block overflow-x-auto rounded-lg border border-border bg-white p-3"}
    >
      {/* eslint-disable-next-line @next/next/no-img-element */}
      <img
        src={src}
        alt={alt}
        width={d ? Math.round(d.width) : undefined}
        height={d ? Math.round(d.height) : undefined}
        loading="lazy"
        className="mx-auto block h-auto w-full"
        style={modest ? undefined : { minWidth: min, maxWidth: max }}
      />
      {modest ? (
        <span className="diagram-hint">Click to open large.</span>
      ) : fit ? (
        <span className="diagram-hint">
          {d && d.shownAt < 11 ? "Small here. Click to open it large and read it." : "Click to open large."}
        </span>
      ) : null}
    </a>
  );
}
