// SANDBOX. Splits the Cascade ERP module map into one overview and one small
// drawing per module, so that no drawing is taller than a screen.
//
// The tables, modules and links are READ from the one master source,
// diagrams/sources/cascade_erp_module_schema_v1.mmd. Nothing is typed twice:
// change the master and run this again.
//
//   node scripts/sandbox-module-diagrams.mjs
//
// The drawings are written here as plain SVG text, with a fixed layout, and
// not by Mermaid: Mermaid routed lines behind boxes they do not belong to, so
// a reader saw links that are not there. Here a line only ever crosses empty
// space: what feeds a module is on its left, what it feeds is on its right.
import { readFileSync, writeFileSync, mkdirSync } from "node:fs";
import { join, dirname } from "node:path";
import { fileURLToPath } from "node:url";

const root = join(dirname(fileURLToPath(import.meta.url)), "..");
const src = readFileSync(join(root, "diagrams/sources/cascade_erp_module_schema_v1.mmd"), "utf8");

const modules = [];
const owner = new Map();
const label = new Map();
let cur = null;
const edges = [];
for (const line of src.split(/\r?\n/)) {
  let m;
  if ((m = line.match(/^\s*subgraph (\w+)\["(.+?) - (\d+) tables"\]/))) {
    cur = { id: m[1], name: m[2], tables: Number(m[3]), nodes: [] };
    modules.push(cur);
  } else if (/^\s*end\s*$/.test(line)) cur = null;
  else if (cur && (m = line.match(/^\s*(\w+)\["(.+)"\]/))) {
    cur.nodes.push(m[1]);
    owner.set(m[1], cur);
    label.set(m[1], m[2]);
  } else if ((m = line.match(/^\s*(\w+) --> (\w+)\s*$/))) edges.push([m[1], m[2]]);
}
const hubs = new Set((src.match(/class ([\w,]+) hub;/)?.[1] ?? "").split(","));
const slug = (mod) => mod.name.toLowerCase();
const imgDir = join(root, "public/images/schemas/modules");
mkdirSync(imgDir, { recursive: true });

// ---- drawing helpers -------------------------------------------------------
const F = 14;            // label size, px
const LH = 19;           // line height
const CW = 7.9;          // generous width of one character at 14 px
const esc = (t) => t.replace(/&/g, "&amp;").replace(/</g, "&lt;");
const boxSize = (lines) => ({ w: Math.ceil(Math.max(...lines.map((l) => l.length)) * CW) + 30, h: lines.length * LH + 18 });
const STYLE = `<style>text{font-family:"Segoe UI",Inter,Arial,sans-serif;font-size:${F}px}.t{fill:#e9f0ff}.d{fill:#172334}.b{font-weight:600}.cap{fill:#52616c}</style>`;
const MARK = `<defs><marker id="a" viewBox="0 0 10 10" refX="9" refY="5" markerWidth="7" markerHeight="7" orient="auto"><path d="M0 0L10 5L0 10z" fill="#52616c"/></marker></defs>`;
function box(x, y, w, h, lines, kind) {
  const look = { table: 'fill="#101d2e" stroke="#1e2e48"', hub: 'fill="#0d2a35" stroke="#60c8d4" stroke-width="2"', other: 'fill="#ffffff" stroke="#52616c" stroke-dasharray="5 4"', module: 'fill="#fff4dc" stroke="#52616c"' }[kind];
  const cls = kind === "table" || kind === "hub" ? "t" : "d";
  const y0 = y + h / 2 - ((lines.length - 1) * LH) / 2;
  return (
    `<rect x="${x}" y="${y}" width="${w}" height="${h}" rx="4" ${look}/>` +
    lines.map((l, i) => `<text class="${cls}${(kind === "other" || kind === "module") && i === 0 ? " b" : ""}" x="${x + w / 2}" y="${y0 + i * LH}" text-anchor="middle" dominant-baseline="central">${esc(l)}</text>`).join("")
  );
}
const line = (x1, y1, x2, y2) => {
  const mx = (x1 + x2) / 2;
  return `<path d="M${x1} ${y1}C${mx} ${y1} ${mx} ${y2} ${x2} ${y2}" fill="none" stroke="#52616c" stroke-width="1.3" marker-end="url(#a)"/>`;
};
const svg = (w, h, title, parts) =>
  `<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 ${w} ${h}" width="${w}" height="${h}" font-size="${F}" role="img"><title>${esc(title)}</title>${STYLE}${MARK}${parts.join("")}</svg>\n`;

const written = [];
const save = (name, text) => {
  writeFileSync(join(imgDir, name), text);
  written.push(`public/images/schemas/modules/${name}`);
};

// ---- the overview: modules on a ring, so a line crosses only the middle ----
const pairs = new Map();
for (const [a, b] of edges) {
  const A = owner.get(a), B = owner.get(b);
  if (A !== B) pairs.set(`${A.id}>${B.id}`, [A, B]);
}
{
  const W = 760, H = 500, cx = W / 2, cy = H / 2, rx = 270, ry = 190;
  const pos = new Map();
  modules.forEach((m, i) => {
    const ang = -Math.PI / 2 + (i * 2 * Math.PI) / modules.length;
    const lines = [m.name, `${m.tables} tables`];
    const { w, h } = boxSize(lines);
    pos.set(m.id, { x: cx + rx * Math.cos(ang), y: cy + ry * Math.sin(ang), w, h, lines });
  });
  // Where the straight line between two box centres leaves a box.
  const edgePoint = (p, q) => {
    const dx = q.x - p.x, dy = q.y - p.y;
    const k = Math.min(Math.abs((p.w / 2 + 3) / (dx || 1e-9)), Math.abs((p.h / 2 + 3) / (dy || 1e-9)));
    return [p.x + dx * k, p.y + dy * k];
  };
  const parts = [];
  for (const [A, B] of pairs.values()) {
    const p = pos.get(A.id), q = pos.get(B.id);
    const [x1, y1] = edgePoint(p, q), [x2, y2] = edgePoint(q, p);
    parts.push(`<path d="M${x1.toFixed(1)} ${y1.toFixed(1)}L${x2.toFixed(1)} ${y2.toFixed(1)}" fill="none" stroke="#52616c" stroke-width="1.3" marker-end="url(#a)"/>`);
  }
  for (const p of pos.values()) parts.push(box(p.x - p.w / 2, p.y - p.h / 2, p.w, p.h, p.lines, "module"));
  save("cascade-modules-overview.svg", svg(W, H, "The seven modules of the Cascade ERP schema and which links to which", parts));
}

// ---- one drawing per module: feeds on the left, tables in the middle, fed on the right
const data = { source: "diagrams/sources/cascade_erp_module_schema_v1.mmd", overview: "/images/schemas/modules/cascade-modules-overview.svg", modules: [] };
for (const mod of modules) {
  const mine = new Set(mod.nodes);
  const group = (pick) => {
    const g = new Map();
    for (const [a, b] of edges) {
      const [inside, outside] = pick(a, b);
      if (!inside) continue;
      const o = owner.get(outside);
      if (!g.has(o.id)) g.set(o.id, { mod: o, names: new Set(), to: new Set() });
      label.get(outside).split("<br/>").forEach((n) => g.get(o.id).names.add(n));
      g.get(o.id).to.add(inside);
    }
    return [...g.values()].map((x) => ({ ...x, lines: [x.mod.name, ...x.names] }));
  };
  const left = group((a, b) => (mine.has(b) && !mine.has(a) ? [b, a] : [null]));
  const right = group((a, b) => (mine.has(a) && !mine.has(b) ? [a, b] : [null]));
  const inner = edges.filter(([a, b]) => mine.has(a) && mine.has(b));
  const mid = mod.nodes.map((n) => ({ id: n, lines: label.get(n).split("<br/>") }));

  const GAP = 18, LANE = 110, PAD = 28, TOP = 46;
  const colW = (col) => (col.length ? Math.max(...col.map((c) => boxSize(c.lines).w)) : 0);
  const colH = (col) => col.reduce((s, c) => s + boxSize(c.lines).h, 0) + GAP * Math.max(0, col.length - 1);
  const lw = colW(left), mw = colW(mid), rw = colW(right);
  const arcs = inner.length ? 44 + 14 * inner.length : 0; // room inside the frame for links between its own tables
  const frameW = mw + PAD * 2 + arcs;
  const bodyH = Math.max(colH(left), colH(mid), colH(right));
  const H = TOP + bodyH + PAD * 2 + 8;
  const xL = 12, xF = xL + (lw ? lw + LANE : 0), xM = xF + PAD + arcs, xR = xF + frameW + (rw ? LANE : 0);
  const W = xR + rw + 12;
  const place = (col, x, w) => {
    let y = TOP + PAD + (bodyH - colH(col)) / 2;
    for (const c of col) {
      const s = boxSize(c.lines);
      // The module's own tables share one width, so their sides line up.
      const bw = col === mid ? w : s.w;
      Object.assign(c, { x: x + (w - bw) / 2, y, w: bw, h: s.h });
      y += s.h + GAP;
    }
  };
  place(left, xL, lw); place(mid, xM, mw); place(right, xR, rw);
  const at = new Map(mid.map((c) => [c.id, c]));
  const parts = [
    `<rect x="${xF}" y="${TOP}" width="${frameW}" height="${bodyH + PAD * 2}" rx="6" fill="#fff4dc" stroke="#e6d6ad"/>`,
    `<text class="d b" x="${xF + frameW / 2}" y="${TOP - 16}" text-anchor="middle">${esc(`${mod.name} - ${mod.tables} tables`)}</text>`
  ];
  // Spread the ends of several lines along a box's side so they do not pile up.
  const spread = (c, i, n) => c.y + (c.h * (i + 1)) / (n + 1);
  for (const g of left) {
    const tos = [...g.to];
    tos.forEach((t, i) => {
      const c = at.get(t);
      const k = left.filter((o) => o.to.has(t)).indexOf(g), n = left.filter((o) => o.to.has(t)).length;
      parts.push(line(g.x + g.w, spread(g, i, tos.length), c.x - 2, spread(c, k, n)));
    });
  }
  for (const g of right) {
    const froms = [...g.to];
    froms.forEach((t, i) => {
      const c = at.get(t);
      const outs = right.filter((o) => o.to.has(t));
      parts.push(line(c.x + c.w, spread(c, outs.indexOf(g), outs.length), g.x - 2, spread(g, i, froms.length)));
    });
  }
  // Links between the module's own tables: arcs on the left, inside the frame.
  inner.forEach(([a, b], i) => {
    const p = at.get(a), q = at.get(b);
    const x = xM - 26 - 14 * i;
    const y1 = p.y + p.h / 2 + (i % 3 - 1) * 5, y2 = q.y + q.h / 2 + (i % 3 - 1) * 5;
    parts.push(`<path d="M${p.x} ${y1}H${x + 8}Q${x} ${y1} ${x} ${y1 + Math.sign(y2 - y1) * 8}V${y2 - Math.sign(y2 - y1) * 8}Q${x} ${y2} ${x + 8} ${y2}H${q.x - 2}" fill="none" stroke="#52616c" stroke-width="1.3" marker-end="url(#a)"/>`);
  });
  for (const c of mid) parts.push(box(c.x, c.y, c.w, c.h, c.lines, hubs.has(c.id) ? "hub" : "table"));
  for (const g of [...left, ...right]) parts.push(box(g.x, g.y, g.w, g.h, g.lines, "other"));
  const name = `cascade-module-${slug(mod)}.svg`;
  const feeds = left.map((g) => g.mod.name), fed = right.map((g) => g.mod.name);
  save(name, svg(Math.ceil(W), Math.ceil(H), `${mod.name} module: its tables, what feeds them and what they feed`, parts));
  data.modules.push({ id: slug(mod), name: mod.name, tables: mod.tables, src: `/images/schemas/modules/${name}`, fedBy: feeds, feeds: fed, linksTo: [...new Set([...feeds, ...fed])] });
}
writeFileSync(join(root, "config/cascade-module-diagrams.json"), JSON.stringify(data, null, 2) + "\n");

// Register the drawings as hand-written SVG (class site-svg): each file is its own source.
const regPath = join(root, "diagrams/image-sources.json");
const reg = JSON.parse(readFileSync(regPath, "utf8"));
for (const p of written) if (!reg.entries.some((e) => e.path === p)) reg.entries.push({ path: p, class: "site-svg" });
reg.entries.sort((a, b) => a.path.localeCompare(b.path));
writeFileSync(regPath, JSON.stringify(reg, null, 2) + "\n");
console.log(`drew ${written.length} drawings from ${modules.length} modules, ${edges.length} links`);
