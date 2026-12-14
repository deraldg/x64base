import Link from "@/components/StaticLink";
import { ReleaseStamp } from "@/components/ReleaseStamp";
import { VisitorCount } from "@/components/VisitorCount";

export function Footer() {
  return (
    <footer className="border-t border-border bg-bg/40">
      <div className="mx-auto w-full max-w-6xl px-4 py-10">
        <div className="flex flex-col gap-6 md:flex-row md:items-start md:justify-between">
          <div className="max-w-xl">
            <div className="font-semibold">x64base</div>
            <p className="mt-2 text-sm text-muted">
              A modern 64-bit research evolution of the xBase lineage. Born in 1993. Reimagined for 2026.
            </p>
            <div className="mt-4 flex flex-wrap gap-4 text-xs">
              <a
                href="https://github.com/deraldg/x64base"
                target="_blank"
                rel="noreferrer"
                className="text-muted hover:text-fg"
              >
                GitHub: x64base
              </a>
              <Link href="/docs/dev/selfdoc-website-publication" className="text-muted hover:text-fg">
                SelfDoc → Website
              </Link>
              <Link href="/downloads" className="text-muted hover:text-fg">
                Downloads
              </Link>
            </div>
            <div className="mt-4">
              <div className="text-xs font-semibold uppercase tracking-wide text-muted">
                Credits &amp; Contributors
              </div>
              <div className="mt-2 flex flex-wrap gap-4 text-xs">
                <Link href="/about/contributors" className="text-muted hover:text-fg">
                  Contributors
                </Link>
                <Link href="/docs/dev/third-party-acknowledgements" className="text-muted hover:text-fg">
                  Third-party credits
                </Link>
              </div>
            </div>
          </div>
          <div className="grid grid-cols-2 gap-3 text-sm">
            <Link href="/docs" className="text-muted hover:text-fg">
              Documentation
            </Link>
            <Link href="/products" className="text-muted hover:text-fg">
              Products
            </Link>
            <Link href="/downloads" className="text-muted hover:text-fg">
              Downloads
            </Link>
            <Link href="/docs/dev/coined-vocabulary-index" className="text-muted hover:text-fg">
              Glossary
            </Link>
            <Link href="/news" className="text-muted hover:text-fg">
              News
            </Link>
            <Link href="/contact" className="text-muted hover:text-fg">
              Contact
            </Link>
          </div>
        </div>

        <div className="mt-8 flex flex-col gap-3 border-t border-border pt-6 text-xs text-muted md:flex-row md:items-center md:justify-between">
          <span>© 1993–2026 Derald R Grimwood Jr. Dual-licensed: GPLv3, or a <a href="/licensing" className="hover:text-fg hover:underline">commercial license</a>. <a href="/about/legal" className="hover:text-fg hover:underline">Legal, warranty &amp; trademarks</a>.</span>
          <span className="flex flex-wrap items-center gap-x-3 gap-y-1">
            <span className="font-mono">DBF_64 • FPT64 • Indexing • Education-first</span>
            <ReleaseStamp />
            <VisitorCount />
          </span>
        </div>
      </div>
    </footer>
  );
}
