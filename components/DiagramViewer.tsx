"use client";

import { useEffect, useLayoutEffect, useRef, useState } from "react";

/**
 * SANDBOX. One viewer for every diagram on the site. A diagram is shown whole
 * in its page; a click opens it here, large enough to read, where it can be
 * dragged, scrolled and zoomed. Mounted once in the layout; it listens for
 * clicks on anything marked data-diagram (lib/diagram-frame.ts and
 * components/Diagram.tsx mark them). Without JavaScript the click still opens
 * the drawing's own file.
 */
export function DiagramViewer() {
  const dialog = useRef<HTMLDialogElement>(null);
  const pane = useRef<HTMLDivElement>(null);
  const [pic, setPic] = useState<{ src: string; alt: string; natural: number } | null>(null);
  const [width, setWidth] = useState(0);
  const [opened, setOpened] = useState(0);

  // After each open, once this drawing is laid out at its own size: start at the top,
  // in the middle, which is where these drawings begin.
  useLayoutEffect(() => {
    const p = pane.current;
    if (p && opened) p.scrollTo((p.scrollWidth - p.clientWidth) / 2, 0);
  }, [opened]);

  const fitWidth = () => (pane.current ? pane.current.clientWidth - 32 : 1200);

  useEffect(() => {
    const onClick = (e: MouseEvent) => {
      if (e.metaKey || e.ctrlKey || e.shiftKey || e.button !== 0) return;
      const frame = (e.target as HTMLElement).closest<HTMLElement>("[data-diagram]");
      if (!frame) return;
      const img = frame.querySelector("img");
      if (!img) return;
      e.preventDefault();
      const natural = Number(frame.dataset.diagramWidth) || img.naturalWidth || 1200;
      setPic({ src: frame.dataset.diagram || img.currentSrc || img.src, alt: img.alt, natural });
      dialog.current?.showModal();
      // Open at the size the drawing was made for, or the window's width if that is wider.
      setWidth(Math.max(natural, Math.min(fitWidth(), natural * 1.5)));
      setOpened((n) => n + 1);
    };
    document.addEventListener("click", onClick);
    return () => document.removeEventListener("click", onClick);
  }, []);

  // A link to a heading or row inside a folded part of a page opens the fold first.
  useEffect(() => {
    const reveal = () => {
      const id = decodeURIComponent(location.hash.slice(1));
      const target = id ? document.getElementById(id) : null;
      if (!target) return;
      let opened = false;
      for (let el = target.parentElement; el; el = el.parentElement) {
        if (el instanceof HTMLDetailsElement && !el.open) { el.open = true; opened = true; }
      }
      if (opened) target.scrollIntoView();
    };
    reveal();
    window.addEventListener("hashchange", reveal);
    return () => window.removeEventListener("hashchange", reveal);
  }, []);

  // Drag to move around a large drawing.
  const drag = useRef<{ x: number; y: number; left: number; top: number } | null>(null);
  const zoom = (factor: number) => setWidth((w) => Math.round(Math.min(Math.max(w * factor, 320), (pic?.natural ?? 1200) * 4)));

  return (
    <dialog ref={dialog} className="diagram-viewer" aria-label={pic?.alt ?? "Diagram"} onClose={() => setPic(null)}>
      <div className="diagram-viewer-bar">
        <span className="diagram-viewer-title">{pic?.alt}</span>
        <button type="button" onClick={() => zoom(1 / 1.25)} aria-label="Smaller">−</button>
        <button type="button" onClick={() => zoom(1.25)} aria-label="Larger">+</button>
        <button type="button" onClick={() => setWidth(fitWidth())}>Fit width</button>
        <button type="button" onClick={() => setWidth(pic?.natural ?? 1200)}>Full size</button>
        {pic ? <a href={pic.src} target="_blank" rel="noreferrer">Open the file</a> : null}
        <button type="button" onClick={() => dialog.current?.close()}>Close</button>
      </div>
      <div
        ref={pane}
        className="diagram-viewer-pane"
        onPointerDown={(e) => {
          const p = pane.current!;
          drag.current = { x: e.clientX, y: e.clientY, left: p.scrollLeft, top: p.scrollTop };
          p.setPointerCapture(e.pointerId);
        }}
        onPointerMove={(e) => {
          if (!drag.current) return;
          const p = pane.current!;
          p.scrollLeft = drag.current.left - (e.clientX - drag.current.x);
          p.scrollTop = drag.current.top - (e.clientY - drag.current.y);
        }}
        onPointerUp={() => (drag.current = null)}
        onPointerCancel={() => (drag.current = null)}
      >
        {pic ? (
          // eslint-disable-next-line @next/next/no-img-element
          <img src={pic.src} alt={pic.alt} draggable={false} style={{ width: width || pic.natural, maxWidth: "none" }} />
        ) : null}
      </div>
    </dialog>
  );
}
