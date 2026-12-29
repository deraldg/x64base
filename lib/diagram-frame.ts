import fs from "node:fs";
import path from "node:path";

/**
 * SANDBOX. One site-wide rule for diagram size, applied to every page's
 * compiled HTML so that no page needs its own sizes.
 *
 * The rule (the same one the schemas and SelfDoc fixes used by hand):
 *   - a diagram is always shown whole in the text column: never cut off, never
 *     scrolled sideways inside a frame (Derald's screenshot, 2026-12-28, of a
 *     data-flow diagram drawn huge and sliced at the frame's edge);
 *   - when that makes its labels smaller than MIN_LABEL px, the frame says so
 *     and a click opens the large viewer (components/DiagramViewer.tsx), where
 *     it can be read, dragged and zoomed;
 *   - it sits on white in both themes, because the drawings' lines are dark;
 *   - a click opens the drawing by itself, full size.
 *
 * "Diagram" means an SVG under /images or /diagrams. Screenshots and photos
 * are left alone. Width and label size are read from the file when the page is
 * built, so a redrawn diagram is re-measured with no edit here.
 */

export const MIN_LABEL = 11;
/** Widest a picture can be in the documentation text column, in px. */
export const COLUMN = 832;
/** A diagram is never shown taller than this in a page; the viewer shows it full size. */
export const MAX_HEIGHT = 1400;

export type DiagramSize = { src: string; width: number; height: number; label: number; shownAt: number; minWidth: number };

const cache = new Map<string, DiagramSize | null>();

export function measure(src: string): DiagramSize | null {
  if (cache.has(src)) return cache.get(src)!;
  let out: DiagramSize | null = null;
  const file = path.join(/*turbopackIgnore: true*/ process.cwd(), "public", src.split(/[?#]/)[0]);
  if (/\.svg$/i.test(file) && fs.existsSync(file)) {
    const svg = fs.readFileSync(file, "utf8");
    const box = svg.match(/viewBox="[\d.\-]+[ ,]+[\d.\-]+[ ,]+([\d.]+)[ ,]+([\d.]+)"/);
    if (box) {
      const width = Number(box[1]);
      const height = Number(box[2]);
      // The label size: the smallest font the drawing uses at least twice
      // (one-off small print is not what a reader has to follow). Mermaid
      // drawings declare 16 px once on the root, so 16 is the fallback.
      const counts = new Map<number, number>();
      for (const m of svg.matchAll(/font-size(?::\s*|=")([\d.]+)/g)) {
        const n = Number(m[1]);
        if (n >= 6) counts.set(n, (counts.get(n) ?? 0) + 1);
      }
      const repeated = [...counts].filter(([, c]) => c >= 2).map(([n]) => n);
      const label = repeated.length ? Math.min(...repeated) : 16;
      // Modest in the page: no wider than the column and no taller than MAX_HEIGHT.
      const fit = Math.min(COLUMN, width, (MAX_HEIGHT * width) / height);
      const minWidth = Math.min(width, Math.ceil((width * MIN_LABEL) / label));
      out = { src, width, height, label, shownAt: (label * fit) / width, minWidth };
    }
  }
  cache.set(src, out);
  return out;
}

/** Wrap every diagram in a compiled page in its frame. Other pictures are untouched. */
export function frameDiagrams(html: string): string {
  return html.replace(/<img\b([^>]*?)\bsrc="(\/(?:images|diagrams)\/[^"]+\.svg)"([^>]*)>/g, (all, pre, src, post) => {
    const d = measure(src);
    if (!d) return all;
    const small = d.shownAt < MIN_LABEL;
    return (
      `<span class="diagram-frame" data-diagram="${src}" data-diagram-width="${Math.ceil(d.width)}" title="Open large to read, drag and zoom">` +
      `<img${pre}src="${src}"${post} style="max-width:${Math.ceil(Math.min(d.width, (MAX_HEIGHT * d.width) / d.height))}px">` +
      `<span class="diagram-hint">${small ? "Small here. Click to open it large and read it." : "Click to open large."}</span>` +
      `</span>`
    );
  });
}

/** Every diagram file, measured: for the sandbox's report. */
export function allDiagrams(): DiagramSize[] {
  const out: DiagramSize[] = [];
  const walk = (dir: string) => {
    if (!fs.existsSync(dir)) return;
    for (const e of fs.readdirSync(dir, { withFileTypes: true })) {
      const full = path.join(dir, e.name);
      if (e.isDirectory()) walk(full);
      else if (e.name.endsWith(".svg")) {
        const d = measure("/" + path.relative(path.join(process.cwd(), "public"), full).replace(/\\/g, "/"));
        if (d) out.push(d);
      }
    }
  };
  walk(path.join(/*turbopackIgnore: true*/ process.cwd(), "public", "images"));
  walk(path.join(/*turbopackIgnore: true*/ process.cwd(), "public", "diagrams"));
  return out.sort((a, b) => a.shownAt - b.shownAt);
}
