"use client";

import { useEffect, useRef } from "react";

/**
 * SANDBOX. A picture the reader can enlarge to read it (Derald, 2026-12-28:
 * "make each card enlarge so the reader can read the image"). Click or press
 * Enter to open it large over the page; click anywhere, the Close button or
 * Escape closes it. Without JavaScript the picture is a plain link to its file.
 */
export function Enlarge({
  src,
  alt,
  width,
  height,
  className = "",
  imgClassName = "h-auto w-full",
}: {
  src: string;
  alt: string;
  width?: number;
  height?: number;
  className?: string;
  imgClassName?: string;
}) {
  const dialog = useRef<HTMLDialogElement>(null);
  useEffect(() => {
    const d = dialog.current;
    if (!d) return;
    const onClick = () => d.close();
    d.addEventListener("click", onClick);
    return () => d.removeEventListener("click", onClick);
  }, []);
  return (
    <>
      <a
        href={src}
        title="Enlarge this picture"
        aria-label={`Enlarge: ${alt}`}
        className={`group relative block cursor-zoom-in ${className}`}
        onClick={(e) => {
          if (e.metaKey || e.ctrlKey || e.shiftKey) return;
          e.preventDefault();
          dialog.current?.showModal();
        }}
      >
        {/* eslint-disable-next-line @next/next/no-img-element */}
        <img src={src} alt={alt} width={width} height={height} loading="lazy" className={imgClassName} />
        <span
          aria-hidden="true"
          className="pointer-events-none absolute bottom-2 right-2 rounded-md bg-black/60 px-2 py-1 text-xs font-medium text-white opacity-0 transition-opacity group-hover:opacity-100 group-focus-visible:opacity-100"
        >
          Enlarge
        </span>
      </a>
      <dialog
        ref={dialog}
        aria-label={alt}
        className="m-auto max-h-[94vh] max-w-[96vw] cursor-zoom-out overflow-auto rounded-xl border border-border bg-black p-0 backdrop:bg-black/80"
      >
        {/* eslint-disable-next-line @next/next/no-img-element */}
        <img src={src} alt={alt} width={width} height={height} className="block h-auto max-h-[86vh] w-auto max-w-[96vw]" />
        {/* Under the picture, so it never covers part of it. */}
        <form method="dialog" className="flex items-center justify-between gap-4 px-3 py-2 text-sm text-white/80">
          <span>{alt}</span>
          <button className="rounded-md bg-white/10 px-3 py-1 font-medium text-white hover:bg-white/20">Close</button>
        </form>
      </dialog>
    </>
  );
}
