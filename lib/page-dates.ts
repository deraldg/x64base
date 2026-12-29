import { execFileSync } from "node:child_process";
import fs from "node:fs";

/**
 * The day each page's own file last changed, from this repository's history.
 * It is read while the site is built, so nobody has to keep it.
 *
 * It says "changed", not "checked": history cannot know that someone read a
 * page and found it right. That stays in the matrix's reconciled columns.
 *
 * A copy made with only part of the history gives the oldest commit it has for
 * every older file. Those dates would be wrong, so they are left out.
 */
let dates: Map<string, string> | null = null;

function read(): Map<string, string> {
  const git = (...a: string[]) =>
    execFileSync("git", ["--no-optional-locks", "-c", "core.quotepath=off", ...a], {
      encoding: "utf8", maxBuffer: 1 << 28, stdio: ["ignore", "pipe", "ignore"]
    });
  const found = new Map<string, string>();
  try {
    const cut = git("rev-parse", "--git-path", "shallow").trim();
    const edge = new Set(fs.existsSync(cut) ? fs.readFileSync(cut, "utf8").split(/\s+/) : []);
    let day = "";
    for (const line of git("log", "--format=%x01%H %cs", "--name-only", "--no-renames", "--", "content", "app").split("\n")) {
      if (line.startsWith("\x01")) {
        const [hash, on] = line.slice(1).split(" ");
        day = edge.has(hash) ? "" : on;
      } else if (line && !found.has(line)) found.set(line, day);
    }
  } catch {
    // No git here (an unpacked archive): the column stays empty.
  }
  return found;
}

/** "2026-12-29", or "" when the history does not say. */
export function pageChanged(route: string): string {
  dates ??= read();
  for (const file of [`content/${route}.mdx`, `content/${route}/index.mdx`, route === "/" ? "app/page.tsx" : `app/${route}/page.tsx`]) {
    if (dates.has(file)) return dates.get(file)!;
  }
  return "";
}
