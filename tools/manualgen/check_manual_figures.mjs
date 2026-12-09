// check_manual_figures.mjs -- MDO figure rule 5: the print check.
//
// A manual build is not done until every figure in the rendered HTML, laid
// out for print exactly as Chromium prints the PDF, passes:
//   * it loaded (the image is embedded and decodes),
//   * it is no wider than the text column,
//   * it is no taller than one page of body text (rule 2),
//   * its caption ("Figure ...") is the very next block (rule 3),
//   * nothing after it starts above its bottom edge (no overlap).
//
// Rules: docs/maintenance/MANUAL_ASSEMBLY_M2_PART_CONTRACTS_V1.md,
// "assembler:diagrams" and "MDO figure presentation rule".
// Measured cause it guards (2026-12-09): a 729x3855 PFD scaled to column
// width only ran about four pages tall and printed over DEV-32/33.
//
// Free tools only, no packages: Node (built-in WebSocket and fetch) drives
// Chromium over the DevTools protocol.
//
// Usage:
//   node tools/manualgen/check_manual_figures.mjs --html <manual.html>
//        --chromium <chrome.exe> [--json <out.json>]
// Exit: 0 all figures pass, 1 a figure fails, 2 the check could not run.

import { spawn } from "node:child_process";
import { mkdtempSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join, resolve } from "node:path";
import { pathToFileURL } from "node:url";

// Page geometry must match manual_render.css (@page Letter, 0.6in sides,
// img max-height 8.6in). One CSS inch is 96 px.
const PX = 96;
const COLUMN_IN = 8.5 - 0.6 - 0.6;
const MAX_FIGURE_IN = 8.6;

function arg(name) {
  const i = process.argv.indexOf(name);
  return i > 0 ? process.argv[i + 1] : undefined;
}

function unrun(msg) {
  console.error("manual figures: UNRUN -- " + msg);
  process.exit(2);
}

const html = arg("--html");
const chromium = arg("--chromium") || process.env.X64BASE_CHROMIUM;
const jsonOut = arg("--json");
if (!html) unrun("--html is required");
if (!chromium) unrun("--chromium (or X64BASE_CHROMIUM) is required");
if (typeof WebSocket !== "function") unrun("this Node has no built-in WebSocket (need Node 22+)");

const profile = mkdtempSync(join(tmpdir(), "mdo-figcheck-"));
const browser = spawn(chromium, [
  "--headless=new", "--disable-gpu", "--no-first-run", "--no-default-browser-check",
  "--remote-debugging-port=0", `--user-data-dir=${profile}`, "about:blank",
], { stdio: ["ignore", "ignore", "pipe"] });

function cleanup() {
  try { browser.kill(); } catch {}
  // Chromium may hold the profile for a moment after the kill.
  setTimeout(() => { try { rmSync(profile, { recursive: true, force: true }); } catch {} }, 500);
}

const wsUrl = await new Promise((ok, fail) => {
  let buf = "";
  const t = setTimeout(() => fail(new Error("Chromium did not open a debugging port")), 30000);
  browser.stderr.on("data", (d) => {
    buf += d.toString();
    const m = buf.match(/DevTools listening on (ws:\/\/\S+)/);
    if (m) { clearTimeout(t); ok(m[1]); }
  });
  browser.on("exit", (c) => { clearTimeout(t); fail(new Error("Chromium exited with " + c)); });
}).catch((e) => { cleanup(); unrun(e.message); });

const port = new URL(wsUrl).port;
const target = await (await fetch(`http://127.0.0.1:${port}/json/new?about:blank`, { method: "PUT" })).json();
const ws = new WebSocket(target.webSocketDebuggerUrl);
await new Promise((ok, fail) => { ws.onopen = ok; ws.onerror = fail; });

let nextId = 0;
const pending = new Map();
const waiters = [];
ws.onmessage = (ev) => {
  const msg = JSON.parse(ev.data);
  if (msg.id && pending.has(msg.id)) {
    const { ok, fail } = pending.get(msg.id);
    pending.delete(msg.id);
    msg.error ? fail(new Error(msg.error.message)) : ok(msg.result);
  } else if (msg.method) {
    for (const w of waiters.splice(0)) w(msg);
  }
};
const send = (method, params = {}) => new Promise((ok, fail) => {
  const id = ++nextId;
  pending.set(id, { ok, fail });
  ws.send(JSON.stringify({ id, method, params }));
});
const loaded = () => new Promise((ok) => {
  const listen = (m) => (m.method === "Page.loadEventFired" ? ok() : waiters.push(listen));
  waiters.push(listen);
});

let figures;
try {
  await send("Page.enable");
  await send("Emulation.setDeviceMetricsOverride", {
    width: Math.round(COLUMN_IN * PX), height: 1000, deviceScaleFactor: 1, mobile: false,
  });
  await send("Emulation.setEmulatedMedia", { media: "print" });
  const done = loaded();
  await send("Page.navigate", { url: pathToFileURL(resolve(html)).href });
  await done;
  const { result } = await send("Runtime.evaluate", {
    returnByValue: true, awaitPromise: true,
    expression: `(async () => {
      const imgs = [...document.querySelectorAll("img")];
      await Promise.all(imgs.map((i) => i.decode().catch(() => null)));
      const col = document.body.clientWidth + 1;
      const maxH = ${MAX_FIGURE_IN * PX} + 1;
      return imgs.map((img, i) => {
        const r = img.getBoundingClientRect();
        const block = img.closest("p, figure") || img;
        const next = block.nextElementSibling;
        const nr = next ? next.getBoundingClientRect() : null;
        return {
          index: i,
          title: img.getAttribute("alt") || "",
          loaded: img.complete && img.naturalWidth > 0,
          width: Math.round(r.width), height: Math.round(r.height),
          too_wide: r.width > col,
          too_tall: r.height > maxH,
          caption_follows: !!next && /^\\s*Figure\\b/.test(next.textContent || ""),
          overlaps_next: nr ? nr.top < r.bottom - 1 : false,
        };
      });
    })()`,
  });
  figures = result.value;
} catch (e) {
  ws.close(); cleanup(); unrun(e.message);
}
ws.close();
cleanup();

const failed = figures.filter((f) =>
  !f.loaded || f.too_wide || f.too_tall || !f.caption_follows || f.overlaps_next);
if (jsonOut) writeFileSync(jsonOut, JSON.stringify({ figures, failed: failed.length }, null, 2));
for (const f of failed) {
  const why = [!f.loaded && "did not load", f.too_wide && "wider than the column",
    f.too_tall && "taller than one page", !f.caption_follows && "caption is not the next block",
    f.overlaps_next && "overlaps the next block"].filter(Boolean).join(", ");
  console.log(`FAIL figure ${f.index} "${f.title}" (${f.width}x${f.height}): ${why}`);
}
console.log(`manual figures: ${failed.length ? "FAIL" : "PASS"} -- ${figures.length} checked, ${failed.length} failed`);
process.exit(failed.length ? 1 : 0);
