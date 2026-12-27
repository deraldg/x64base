"use client";

import Link from "@/components/StaticLink";
import { usePathname } from "next/navigation";
import { useEffect, useState } from "react";
import clsx from "clsx";
import { ChevronRight } from "lucide-react";
import type { MapDoor } from "@/lib/site-map";

const norm = (href: string) => href.replace(/\/+$/, "") || "/";

/**
 * SANDBOX. The left column, built from config/site-map.json (lib/site-map.ts).
 *
 * It lists the six doors and opens only the door and the shelf the reader is
 * in, so a page shows a handful of links where the typed column showed all of
 * them. A reader can open any other door or shelf; nothing is out of reach.
 */
export function SiteSidebar({ doors }: { doors: MapDoor[] }) {
  const routePathname = usePathname();
  const [mounted, setMounted] = useState(false);
  const [openDoor, setOpenDoor] = useState<string | null>(null);
  const [openShelf, setOpenShelf] = useState<string | null>(null);

  // Same reason as the old Sidebar: derive from the client path only after mount.
  useEffect(() => setMounted(true), []);
  const pathname = mounted ? norm(routePathname) : "";

  useEffect(() => {
    if (!pathname) return;
    for (const d of doors) {
      if (norm(d.href) === pathname) {
        setOpenDoor(d.id);
        return;
      }
      for (const s of d.shelves) {
        if (s.pages.some((p) => !p.also && norm(p.href) === pathname)) {
          setOpenDoor(d.id);
          setOpenShelf(`${d.id}/${s.id}`);
          // Stop at the most specific shelf: a company's own shelf, not its card.
          if (s.id.startsWith("companies-")) return;
        }
      }
    }
  }, [pathname, doors]);

  return (
    <aside className="sticky top-20 hidden h-[calc(100vh-6rem)] w-64 shrink-0 overflow-y-auto pr-2 md:block">
      <nav aria-label="Site sections" className="rounded-2xl border border-border bg-card/40 p-3">
        {doors.map((d) => {
          const doorOpen = openDoor === d.id;
          return (
            <div key={d.id} className="mb-1 last:mb-0">
              <div className="flex items-center">
                <button
                  type="button"
                  aria-expanded={doorOpen}
                  aria-label={`${doorOpen ? "Close" : "Open"} ${d.label}`}
                  onClick={() => setOpenDoor(doorOpen ? null : d.id)}
                  className="rounded-lg p-1.5 text-muted hover:bg-bg/40 hover:text-fg"
                >
                  <ChevronRight size={14} className={clsx("transition", doorOpen && "rotate-90")} />
                </button>
                <Link
                  href={d.href}
                  className={clsx(
                    "flex-1 rounded-xl px-1.5 py-1.5 text-sm font-semibold tracking-tight transition",
                    doorOpen ? "text-fg" : "text-muted hover:text-fg"
                  )}
                >
                  {d.label}
                </Link>
              </div>
              {doorOpen ? (
                <div className="mb-2 ml-3 border-l border-border pl-2">
                  {d.shelves.map((s) => {
                    const key = `${d.id}/${s.id}`;
                    const shelfOpen = openShelf === key || d.shelves.length === 1;
                    return (
                      <div key={s.id}>
                        {d.shelves.length > 1 ? (
                          <button
                            type="button"
                            aria-expanded={shelfOpen}
                            onClick={() => setOpenShelf(shelfOpen ? null : key)}
                            className={clsx(
                              "flex w-full items-center justify-between rounded-xl px-2 py-1.5 text-left text-xs font-semibold uppercase tracking-wider transition",
                              shelfOpen ? "text-fg" : "text-muted hover:text-fg"
                            )}
                          >
                            <span>{s.label}</span>
                            <span className="font-mono text-[10px] font-normal text-muted">{s.pages.length}</span>
                          </button>
                        ) : null}
                        {shelfOpen ? (
                          <div className="mb-1 flex flex-col gap-0.5">
                            {s.pages.map((p) => {
                              const active = !p.also && pathname === norm(p.href);
                              return (
                                <Link
                                  key={p.href}
                                  href={p.href}
                                  aria-current={active ? "page" : undefined}
                                  className={clsx(
                                    "rounded-xl px-2 py-1.5 text-sm transition",
                                    active ? "bg-bg/60 text-fg" : "text-muted hover:bg-bg/40 hover:text-fg"
                                  )}
                                >
                                  {p.label}
                                </Link>
                              );
                            })}
                          </div>
                        ) : null}
                      </div>
                    );
                  })}
                </div>
              ) : null}
            </div>
          );
        })}
      </nav>
    </aside>
  );
}
