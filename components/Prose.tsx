import type { PropsWithChildren } from "react";
import clsx from "clsx";

export function Prose({ children, className, html }: PropsWithChildren<{ className?: string; html?: string }>) {
  return (
    <article
      className={clsx(
        // prose-invert only under html.dark -- hardcoded invert painted
        // near-white text on the light theme (docs section, 2026-08-11).
        "prose dark:prose-invert max-w-none",
        "prose-a:text-brand prose-a:no-underline hover:prose-a:underline",
        "prose-code:break-words prose-code:whitespace-normal prose-code:rounded prose-code:bg-bg/50 prose-code:px-1 prose-code:py-0.5",
        // No backtick decoration on inline code. Tailwind Typography's default
        // theme paints a literal ` before and after every inline <code> with
        // ::before/::after content, so a <code> cell read as `2026-12-09` --
        // the Pinocchio milestone table, OI-091 (2026-12-13). The chip
        // (background, padding, mono font) already marks it as code.
        "prose-code:before:content-none prose-code:after:content-none",
        // Code BLOCKS. prose-pre:text-fg is load-bearing, not tidying.
        //
        // Tailwind Typography's default `pre` is a dark chip on a light page:
        // it pairs a near-black background with gray-200 TEXT. The line below
        // used to override only the background (bg-bg/30, near-white in the
        // light theme) and left the text at that gray-200 default -- so light
        // mode painted rgb(229,231,235) on rgb(250,251,253). Measured 1.2:1,
        // against 4.5:1 for body text. The blocks were not faint, they were
        // GONE: owner called them "ghost scripts" and could only read them by
        // switching to dark, where the same colour measures 15.3:1.
        //
        // Inline code was never affected -- prose-code has always resolved to
        // a near-black (17.1:1), which is why `DbArea` read fine one line above
        // an invisible .dts block on the same page. That asymmetry is the tell.
        //
        // text-fg follows the theme, so both halves now move together.
        "prose-pre:border prose-pre:border-border prose-pre:bg-bg/30 prose-pre:text-fg",
        // The children of <pre> carry their own colour from the highlighter, so
        // inheritance alone does not reach them.
        "[&_pre_code]:text-fg [&_pre_code_span]:text-inherit",
        // prose-code:whitespace-normal above lets long inline code wrap, but it
        // also matched the <code> inside <pre>, so every multi-line block showed
        // (and copied) as one run-on line. Blocks keep their line breaks; found
        // 2026-12-22 on the Android page. A line that is too long scrolls inside
        // its own block. Wrapping it broke the columns of printed tables on a
        // tablet (the forecast lesson, 2026-12-26).
        "[&_pre_code]:whitespace-pre",
        // The inline chip's padding pushed a block's first line 4px to the right,
        // out of line with the columns below it. The block has its own box.
        "[&_pre_code]:bg-transparent [&_pre_code]:p-0",
        // On tablets and phones a table wider than the page scrolls by itself
        // instead of pushing the whole page sideways (found 2026-12-25 on the
        // Oregon Rain Forest books, at 820 px).
        "max-lg:prose-table:block max-lg:prose-table:overflow-x-auto",
        className
      )}
      dangerouslySetInnerHTML={html ? { __html: html } : undefined}
    >
      {html ? null : children}
    </article>
  );
}
