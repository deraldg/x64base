// SANDBOX. Redraws the diagrams whose labels are too small to read in the page.
//
// Each drawing is READ from the same Mermaid source the original was made from
// (diagrams/sources/*.mmd), so no box, line or label is typed twice. What
// changes is the layout: the drawing is made upright and narrow enough for the
// text column, with 14 px labels, and every line is routed around the boxes
// (ELK's layered layout with right-angle routing), so a line never runs behind
// a box it does not belong to and labels do not sit on each other.
//
//   node scripts/sandbox-redraw-diagrams.mjs            draw every one listed in REDRAW
//   node scripts/sandbox-redraw-diagrams.mjs <name>     draw one
//
// Output: public/images/redrawn/<name>.svg, registered as site-svg. The Mermaid
// originals stay where they are; pages point at the redrawn file.
import { readFileSync, writeFileSync, mkdirSync } from "node:fs";
import { join, dirname } from "node:path";
import { fileURLToPath } from "node:url";
import ELK from "elkjs";

const root = join(dirname(fileURLToPath(import.meta.url)), "..");

// name: [source file, most boxes side by side, options]
// Tried and left as Mermaid for now, because the result was no easier to read: the level 2
// promotion DFD, the AI portal DFD, the campus relationship map and the public sites connection.
export const REDRAW = {
  "help-message-selfdoc-context-dfd": ["help_message_selfdoc_context_dfd_v1.mmd", 3],
  "help-message-selfdoc-level1-dfd": ["help_message_selfdoc_level1_dfd_v1.mmd", 3, { layering: "LONGEST_PATH" }],
  "help-message-selfdoc-level2-runtime-dfd": ["help_message_selfdoc_level2_runtime_dfd_v1.mmd", 3, { wrapAt: 16, edgeWrap: 14, layering: "NETWORK_SIMPLEX" }],
  "database-ecology-schema-catalog": ["database_ecology_schema_catalog_v1.mmd", 3, { wrapAt: 19, layering: "NETWORK_SIMPLEX" }],
  "cascade-dual-carrier-schema": ["cascade_dual_carrier_schema_v1.mmd", 3],
  "selfdoc-full-stack-docpush-dfd": ["selfdoc_full_stack_docpush_dfd_v1.mmd", 3],
  "x64base-com-site-architecture": ["x64base_com_site_architecture_v1.mmd", 3],
  "dottalkpp-com-site-architecture": ["dottalkpp_com_site_architecture_v1.mmd", 3],
  "dottalk-runtime-promotion-path": ["dottalk_runtime_promotion_path_v2.mmd", 3],
  // One long chain: wrapped into columns so it is not one screen wide and five tall.
  "ai-portal-pfd": ["ai_portal_pfd_v1.mmd", 3, { folds: 0, layering: "LONGEST_PATH", elk: { "elk.layered.wrapping.strategy": "MULTI_EDGE", "elk.aspectRatio": "0.5", "elk.layered.wrapping.additionalEdgeSpacing": "12" } }],
  "security-doors": ["security_doors_v1.mmd", 3, { dir: "RIGHT", layering: "NETWORK_SIMPLEX" }],
  "bbs-message-parts-path": ["bbs_message_parts_path_v1.mmd", 3, { elk: { "elk.layered.considerModelOrder.strategy": "NODES_AND_EDGES", "elk.layered.crossingMinimization.forceNodeModelOrder": "true" } }],
};

// ---- read the Mermaid flowchart ---------------------------------------------
const SHAPES = [
  [/^\[\["(.*)"\]\]$/s, "store"], [/^\[\[(.*)\]\]$/s, "store"],
  [/^\(\["(.*)"\]\)$/s, "round"], [/^\(\[(.*)\]\)$/s, "round"],
  [/^\[\("(.*)"\)\]$/s, "store"], [/^\[\((.*)\)\]$/s, "store"],
  [/^\{\{"(.*)"\}\}$/s, "gate"], [/^\{"(.*)"\}$/s, "gate"], [/^\{(.*)\}$/s, "gate"],
  [/^\(\("(.*)"\)\)$/s, "round"], [/^\("(.*)"\)$/s, "round"], [/^\((.*)\)$/s, "round"],
  [/^\["(.*)"\]$/s, "box"], [/^\[(.*)\]$/s, "box"],
];
const clean = (t) => t.replace(/<br\s*\/?>|\\n/gi, "\n").replace(/&quot;|#quot;/g, '"').replace(/&amp;/g, "&").replace(/<\/?[a-z][^>]*>/gi, "").trim();

export function parse(text) {
  // A Mermaid file may open with a YAML block (--- config: ... ---). It is settings, not boxes.
  text = text.replace(/^\uFEFF?\s*---\r?\n[\s\S]*?\r?\n---\r?\n/, "");
  const nodes = new Map(); // id -> {id,label,shape,group,cls}
  const edges = [];
  const groups = new Map(); // id -> {id,label,parent}
  const stack = [];
  const unread = [];
  const touch = (id) => {
    if (!nodes.has(id)) nodes.set(id, { id, label: id, shape: "box", group: stack.at(-1) ?? null });
    return nodes.get(id);
  };
  // one "id" or "id[shape]" token at the start of s; returns [id, rest]
  const takeNode = (s) => {
    const m = s.match(/^\s*([A-Za-z_][\w.-]*)/);
    if (!m) return null;
    let rest = s.slice(m[0].length);
    const n = touch(m[1]);
    const open = rest.match(/^(\[\[|\(\[|\[\(|\{\{|\(\(|\[|\(|\{)/);
    if (open) {
      // find the matching close, honouring quotes
      let i = open[0].length, q = false, depth = 0;
      const closeFor = { "[[": "]]", "([": "])", "[(": ")]", "{{": "}}", "((": "))", "[": "]", "(": ")", "{": "}" }[open[0]];
      for (; i < rest.length; i++) {
        if (rest[i] === '"') q = !q;
        if (!q && rest.startsWith(closeFor, i) && depth === 0) break;
      }
      const raw = rest.slice(0, i + closeFor.length);
      for (const [re, shape] of SHAPES) {
        const mm = raw.match(re);
        if (mm) { n.label = clean(mm[1]); n.shape = shape; break; }
      }
      rest = rest.slice(raw.length);
    }
    const c = rest.match(/^:::(\w+)/);
    if (c) { n.cls = c[1]; rest = rest.slice(c[0].length); }
    return [n.id, rest];
  };
  const takeGroup = (s) => {
    const ids = [];
    let r = takeNode(s);
    if (!r) return null;
    ids.push(r[0]);
    let rest = r[1];
    for (;;) {
      const amp = rest.match(/^\s*&\s*/);
      if (!amp) break;
      r = takeNode(rest.slice(amp[0].length));
      if (!r) break;
      ids.push(r[0]);
      rest = r[1];
    }
    return [ids, rest];
  };
  const LINK = [
    [/^\s*-\.\s*"?([^"|]*?)"?\s*\.->\s*(?:\|"?([^"|]*)"?\|)?/, true],
    [/^\s*-\.->\s*(?:\|"?([^"|]*)"?\|)?/, true],
    [/^\s*(?:--|==)\s*"?([^"|>-][^"|]*?)"?\s*(?:--|==)>\s*/, false],
    [/^\s*(?:-->|==>|---|--o|--x)\s*(?:\|"?([^"|]*)"?\|)?/, false],
  ];
  for (const rawLine of text.split(/\r?\n/)) {
    const line = rawLine.replace(/%%.*$/, "").trim();
    if (!line) continue;
    let m;
    if (/^(flowchart|graph)\b/.test(line) || /^(classDef|style|linkStyle|click|direction)\b/.test(line)) continue;
    if ((m = line.match(/^class\s+([\w,\s.-]+?)\s+(\w+);?$/))) {
      for (const id of m[1].split(",").map((x) => x.trim())) if (nodes.has(id)) nodes.get(id).cls = m[2];
      continue;
    }
    if ((m = line.match(/^subgraph\s+([\w.-]+)?\s*(?:\["?(.*?)"?\])?\s*$/)) || (m = line.match(/^subgraph\s+"?(.*?)"?$/) && [null, null, line.replace(/^subgraph\s+/, "").replace(/"/g, "")])) {
      const id = m[1] || `g${groups.size}`;
      groups.set(id, { id, label: clean(m[2] ?? m[1] ?? ""), parent: stack.at(-1) ?? null });
      stack.push(id);
      continue;
    }
    if (line === "end") { stack.pop(); continue; }
    let r = takeGroup(line.replace(/;$/, ""));
    if (!r) { unread.push(rawLine); continue; }
    let [from, rest] = r;
    let any = false;
    while (rest.trim()) {
      let hit = null;
      for (const [re, dotted] of LINK) {
        const mm = rest.match(re);
        if (mm) { hit = { len: mm[0].length, label: clean(mm[1] || mm[2] || ""), dotted }; break; }
      }
      if (!hit) { unread.push(rawLine); break; }
      const r2 = takeGroup(rest.slice(hit.len));
      if (!r2) { unread.push(rawLine); break; }
      for (const a of from) for (const b of r2[0]) edges.push({ from: a, to: b, label: hit.label, dotted: hit.dotted });
      from = r2[0];
      rest = r2[1];
      any = true;
    }
    void any;
  }
  // a node id that is really a group id (an edge drawn to a subgraph)
  for (const [id] of groups) if (nodes.has(id)) nodes.delete(id);
  return { nodes, edges: edges.filter((e) => (nodes.has(e.from) || groups.has(e.from)) && (nodes.has(e.to) || groups.has(e.to))), groups, unread };
}

// ---- sizes -------------------------------------------------------------------
const F = 14, LH = 18, CW = 7.7;      // label size, line height, generous width of one character
const FE = 12.5, LHE = 15, CWE = 6.9;   // the same for a label on a line
const esc = (t) => t.replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;");
function wrap(text, max) {
  const out = [];
  for (const para of text.split("\n")) {
    let cur = "";
    for (const word of para.split(/\s+/).filter(Boolean)) {
      if (cur && (cur + " " + word).length > max) { out.push(cur); cur = word; }
      else cur = cur ? cur + " " + word : word;
    }
    if (cur) out.push(cur);
  }
  return out.length ? out : [""];
}
const textW = (lines, cw) => Math.ceil(Math.max(...lines.map((l) => l.length)) * cw);

const LOOK = {
  box: { fill: "#e8f3ef", stroke: "#2f7d6b" },
  round: { fill: "#eef2fb", stroke: "#4a5f8a" },
  store: { fill: "#fff4dc", stroke: "#8a6a1f" },
  gate: { fill: "#fde8e4", stroke: "#b4472f" },
  other: { fill: "#ffffff", stroke: "#7b8894", dash: "5 4" },
  part: { fill: "#e3ecfa", stroke: "#3d5a99" },
};

export async function draw(name, file, perRow = 4, opt = {}, write = true) {
  const g = opt.graph ?? parse(readFileSync(join(root, "diagrams/sources", file), "utf8"));
  if (g.unread.length) console.warn(`${name}: ${g.unread.length} line(s) not read:\n  ${g.unread.join("\n  ")}`);
  const wrapAt = opt.wrapAt ?? 22;
  const elkNode = (n) => {
    const lines = wrap(n.label, wrapAt);
    const pad = n.shape === "gate" ? 34 : n.shape === "store" ? 30 : 22;
    n.lines = lines;
    return { id: n.id, width: Math.max(96, textW(lines, CW) + pad), height: lines.length * LH + (n.shape === "gate" ? 22 : 16) };
  };
  const kids = (parent) => [
    ...[...g.groups.values()].filter((x) => x.parent === parent).map((x) => ({
      id: x.id,
      // The title is drawn by us in the top padding, wrapped so that a narrow group still shows all of it.
      layoutOptions: { "elk.padding": `[top=${28 + LH * wrap(x.label, 28).length},left=14,bottom=14,right=14]` },
      children: kids(x.id),
    })),
    ...[...g.nodes.values()].filter((n) => (n.group ?? null) === parent).map(elkNode),
  ];
  const graph = {
    id: "root",
    layoutOptions: {
      "elk.algorithm": "layered",
      "elk.direction": opt.dir ?? "DOWN",
      "elk.hierarchyHandling": "INCLUDE_CHILDREN",
      "elk.edgeRouting": "ORTHOGONAL",
      "elk.layered.layering.strategy": opt.layering ?? "COFFMAN_GRAHAM",
      "elk.layered.layering.coffmanGraham.layerBound": String(perRow),
      "elk.layered.nodePlacement.strategy": "BRANDES_KOEPF",
      "elk.layered.crossingMinimization.strategy": "LAYER_SWEEP",
      "elk.layered.thoroughness": "40",
      "elk.spacing.nodeNode": "22",
      "elk.layered.spacing.nodeNodeBetweenLayers": "34",
      "elk.spacing.edgeNode": "14",
      "elk.spacing.edgeEdge": "9",
      "elk.layered.spacing.edgeNodeBetweenLayers": "14",
      "elk.layered.spacing.edgeEdgeBetweenLayers": "9",
      "elk.spacing.edgeLabel": "3",
      "elk.spacing.labelLabel": "4",
      "elk.layered.edgeLabels.sideSelection": "SMART_DOWN",
      "elk.layered.mergeEdges": "false",
      "elk.layered.feedbackEdges": "true",
      "elk.padding": "[top=14,left=14,bottom=14,right=14]",
      ...(opt.elk ?? {}),
    },
    children: kids(null),
    edges: g.edges.map((e, i) => {
      const lines = e.label ? wrap(e.label, opt.edgeWrap ?? 20) : null;
      e.lines = lines;
      return { id: `e${i}`, sources: [e.from], targets: [e.to], labels: lines ? [{ text: e.label, width: textW(lines, CWE) + 8, height: lines.length * LHE + 4, layoutOptions: { "elk.edgeLabels.inline": "true" } }] : [] };
    }),
  };
  // A row that is too wide for the page is folded: an unseen link from each box in the
  // first half of the row to one in the second half pushes the second half down a row.
  const MAXW = opt.maxW ?? 1025;
  const elk = new ELK();
  let out = await elk.layout(structuredClone(graph));
  const hidden = [];
  for (let pass = 0; pass < (opt.folds ?? 8) && out.width > MAXW; pass++) {
    let widest = null;
    const rows = (node) => {
      const by = new Map();
      for (const c of node.children ?? []) {
        const k = Math.round(c.y / 8);
        if (!by.has(k)) by.set(k, []);
        by.get(k).push(c);
        rows(c);
      }
      for (const row of by.values()) {
        const span = row.reduce((a, c) => a + c.width, 0);
        if (row.length > 1 && (!widest || span > widest.span)) widest = { span, row };
      }
    };
    rows(out);
    if (!widest) break;
    const row = widest.row.sort((a, b) => a.x - b.x);
    const half = Math.ceil(row.length / 2);
    for (let i = half; i < row.length; i++) hidden.push({ id: `h${hidden.length}`, sources: [row[i - half].id], targets: [row[i].id] });
    const next = await elk.layout(structuredClone({ ...graph, edges: [...graph.edges, ...hidden] }));
    if (next.width >= out.width && pass > 1) { hidden.length -= row.length - half; break; }
    out = next;
  }

  // ELK gives positions relative to the parent; an edge is relative to the group that holds it.
  let body = "", titles = "";
  const groupBoxes = [], segs = [];
  const abs = new Map();
  const place = (node, ox, oy) => {
    for (const c of node.children ?? []) {
      const x = ox + c.x, y = oy + c.y;
      abs.set(c.id, { x, y });
      if (g.groups.has(c.id)) {
        body += `<rect x="${x}" y="${y}" width="${c.width}" height="${c.height}" rx="8" fill="#f6f8fa" stroke="#9aa7b2" stroke-dasharray="6 4"/>`;
        const title = g.groups.get(c.id).label;
        groupBoxes.push({ x, y, w: c.width, lines: wrap(g.groups.get(c.id).label, 28) });
        place(c, x, y);
      }
    }
  };
  place(out, 0, 0);
  // An edge's points are relative to the group that holds both of its ends.
  const chain = (id) => {
    const out = [];
    let p = g.nodes.has(id) ? g.nodes.get(id).group : g.groups.get(id)?.parent;
    while (p) { out.push(p); p = g.groups.get(p).parent; }
    return out;
  };
  const allEdges = (node, acc) => {
    for (const e of node.edges ?? []) acc.push(e);
    for (const c of node.children ?? []) allEdges(c, acc);
    return acc;
  };
  const edgeOrigin = () => allEdges(out, []).filter((e) => e.id[0] === "e").map((e) => {
    const src = g.edges[Number(e.id.slice(1))];
    const a = chain(src.from), b = chain(src.to);
    const holder = e.container && e.container !== "root" ? e.container : a.find((x) => b.includes(x));
    const o = holder ? abs.get(holder) : { x: 0, y: 0 };
    return [e, o.x, o.y];
  });
  let lines = "", labels = "";
  for (const [e, ox, oy] of edgeOrigin()) {
    const src = g.edges[Number(e.id.slice(1))];
    for (const s of e.sections ?? []) {
      const pts = [s.startPoint, ...(s.bendPoints ?? []), s.endPoint].map((p) => [p.x + ox, p.y + oy]);
      // Right angles only: a point a hair off its neighbour is pulled into line with it.
      for (let i = 1; i < pts.length; i++) {
        if (Math.abs(pts[i][0] - pts[i - 1][0]) < 4) pts[i][0] = pts[i - 1][0];
        else if (Math.abs(pts[i][1] - pts[i - 1][1]) < 4) pts[i][1] = pts[i - 1][1];
        segs.push([pts[i - 1], pts[i]]);
      }
      // rounded corners
      let d = `M${pts[0][0]} ${pts[0][1]}`;
      for (let i = 1; i < pts.length - 1; i++) {
        const [px, py] = pts[i - 1], [cx, cy] = pts[i], [nx, ny] = pts[i + 1];
        const r = Math.min(6, Math.hypot(cx - px, cy - py) / 2, Math.hypot(nx - cx, ny - cy) / 2);
        const a = [cx - Math.sign(cx - px) * r, cy - Math.sign(cy - py) * r];
        const b = [cx + Math.sign(nx - cx) * r, cy + Math.sign(ny - cy) * r];
        d += `L${a[0]} ${a[1]}Q${cx} ${cy} ${b[0]} ${b[1]}`;
      }
      d += `L${pts.at(-1)[0]} ${pts.at(-1)[1]}`;
      lines += `<path d="${d}" class="l${src.dotted ? " dot" : ""}" marker-end="url(#a)"/>`;
    }
    for (const l of e.labels ?? []) {
      const x = l.x + ox, y = l.y + oy;
      labels += `<rect x="${x}" y="${y}" width="${l.width}" height="${l.height}" rx="3" fill="#ffffff" stroke="#d5dde3"/>`;
      src.lines.forEach((t, i) => { labels += `<text class="e" x="${x + l.width / 2}" y="${y + 2 + LHE / 2 + i * LHE}" text-anchor="middle" dominant-baseline="central">${esc(t)}</text>`; });
    }
  }
  // A group's title sits where no line crosses it: left, then right, then centre.
  for (const gb of groupBoxes) {
    const tw = textW(gb.lines, CW + 0.6), th = gb.lines.length * LH;
    const hit = (tx) => segs.some(([a, b]) => Math.min(a[0], b[0]) <= tx + tw + 4 && Math.max(a[0], b[0]) >= tx - 4 && Math.min(a[1], b[1]) <= gb.y + 10 + th && Math.max(a[1], b[1]) >= gb.y + 6);
    const spots = [];
    for (let t = gb.x + 12; t <= gb.x + gb.w - tw - 8; t += 6) spots.push(t);
    if (!spots.length) spots.push(gb.x + 12);
    const free = spots.find((t) => !hit(t));
    const tx = free ?? spots[0];
    // Nowhere clear: the title keeps a patch of the group's colour, so the words stay whole and the line passes behind.
    if (free === undefined) titles += `<rect x="${tx - 3}" y="${gb.y + 8}" width="${Math.min(textW(gb.lines, 7.4) + 6, gb.w - 12)}" height="${th + 2}" fill="#f6f8fa"/>`;
    gb.lines.forEach((t, i) => { titles += `<text class="g" x="${tx}" y="${gb.y + 18 + i * LH}" dominant-baseline="central">${esc(t)}</text>`; });
  }
  let boxes = "";
  const walk = (node) => {
    for (const c of node.children ?? []) {
      const n = g.nodes.get(c.id);
      if (!n) { walk(c); continue; }
      const { x, y } = abs.get(c.id), w = c.width, h = c.height, k = LOOK[n.shape] ?? LOOK.box;
      if (n.shape === "gate") boxes += `<path d="M${x + 12} ${y}H${x + w - 12}L${x + w} ${y + h / 2}L${x + w - 12} ${y + h}H${x + 12}L${x} ${y + h / 2}Z" fill="${k.fill}" stroke="${k.stroke}" stroke-width="1.5"/>`;
      else if (n.shape === "store") boxes += `<rect x="${x}" y="${y}" width="${w}" height="${h}" fill="${k.fill}" stroke="${k.stroke}"/><path d="M${x + 6} ${y}V${y + h}M${x + w - 6} ${y}V${y + h}" stroke="${k.stroke}"/>`;
      else boxes += `<rect x="${x}" y="${y}" width="${w}" height="${h}" rx="${n.shape === "round" ? h / 2 > 16 ? 16 : h / 2 : 4}" fill="${k.fill}" stroke="${k.stroke}"${k.dash ? ` stroke-dasharray="${k.dash}"` : ""}${n.shape === "part" ? ' stroke-width="1.6"' : ""}/>`;
      const y0 = y + h / 2 - ((n.lines.length - 1) * LH) / 2;
      n.lines.forEach((t, i) => { boxes += `<text${n.shape === "part" && i < n.lines.length - 1 ? ' font-weight="600"' : ""} x="${x + w / 2}" y="${y0 + i * LH}" text-anchor="middle" dominant-baseline="central">${esc(t)}</text>`; });
    }
  };
  walk(out);
  const W = Math.ceil(out.width), H = Math.ceil(out.height);
  const svg =
    `<svg xmlns="http://www.w3.org/2000/svg" class="site-svg" viewBox="0 0 ${W} ${H}" width="${W}" height="${H}" role="img">` +
    `<style>text{font-family:"Segoe UI",Inter,Arial,sans-serif;font-size:${F}px;fill:#172334}.e{font-size:${FE}px;fill:#33424f}.g{font-size:${F}px;font-weight:600;fill:#52616c}.l{fill:none;stroke:#52616c;stroke-width:1.3}.dot{stroke-dasharray:5 4}</style>` +
    `<defs><marker id="a" viewBox="0 0 10 10" refX="9" refY="5" markerWidth="7" markerHeight="7" orient="auto"><path d="M0 0L10 5L0 10z" fill="#52616c"/></marker></defs>` +
    `<rect width="${W}" height="${H}" fill="#ffffff"/>` + body + lines + titles + boxes + labels + `</svg>\n`;
  const rel = `public/images/redrawn/${name}.svg`;
  if (!write) return { rel, W, H };
  mkdirSync(join(root, "public/images/redrawn"), { recursive: true });
  writeFileSync(join(root, rel), svg);
  console.log(`${name}: ${W} x ${H}, ${g.nodes.size} boxes, ${g.edges.length} lines`);
  return { rel, W, H };
}

// ---- an overview plus one drawing per part -----------------------------------
// A drawing with too many boxes and lines to read at page width is shown as an
// overview (one box per part, one line wherever any line runs between two
// parts) and one drawing per part. In a part, a box that belongs to another
// part is drawn with a dashed outline. Nothing is added: every box, line and
// label comes from the source. Only the part titles are written here.
//
// name: [source file, parts]; parts is "groups" (the source's own subgraphs)
// or a list of [slug, title, [box ids]].
export const SPLIT = {
  "help-message-selfdoc-level1-dfd": ["help_message_selfdoc_level1_dfd_v1.mmd", [
    ["messages-and-help", "P1 to P3: define behavior, build messages, assemble HELP", ["developer", "user", "p1", "p2", "p3", "d1", "d2", "d3", "d4", "g1"]],
    ["metadata-and-validation", "P4 and P5: collect metadata, validate identity and drift", ["reviewer", "p4", "p5", "d5", "d6", "g2", "g3"]],
    ["provenance-proof-curation", "P6 to P8: preserve provenance, capture proof, curate", ["assistant", "p6", "p7", "p8", "d7", "d8", "d9"]],
    ["manuals-and-publication", "P9 and P10: package manuals, promote and publish", ["p9", "p10", "d10", "d11", "d12", "g4", "g5"]],
    ["reader-feedback", "P11: reader feedback", ["reader", "p11", "d13"]],
  ]],
  "help-message-selfdoc-level2-runtime-dfd": ["help_message_selfdoc_level2_runtime_dfd_v1.mmd", [
    ["messages", "P2: messages, from source to the runtime user", ["maintainer", "translator", "p21", "p22", "p23", "p24", "p25", "p26", "p27", "d21", "d22", "d23", "d24", "d25", "d26", "resetGate"]],
    ["help", "P3: HELP DATA, routing and the identity check", ["runtimeUser", "p31", "p32", "p33", "p34", "p35", "d31", "d32", "d33", "d34", "validationGate"]],
  ]],
  "help-message-selfdoc-level2-promotion-dfd": ["help_message_selfdoc_level2_promotion_dfd_v1.mmd", [
    ["collect-and-prove", "P4.1 to P4.5: collect, classify, preserve, prove, crosswalk", ["developer", "ai", "p41", "p42", "p43", "p44", "p45", "d41", "d42", "d43", "d44", "d45", "nonmutation", "evidenceGate"]],
    ["review-and-publish", "P4.6 to P4.10: review, manualgen, promote, publish, feedback", ["reviewer", "educator", "reader", "p46", "p47", "p48", "p49", "p50", "d46", "d47", "d48", "d49", "d50", "reviewGate", "publicGate", "reverseGate"]],
  ]],
  "ai-portal-dfd": ["ai_portal_dfd_v1.mmd", [
    ["sources", "Sources: contracts, HELP, metadata and the manual", ["SRC", "HELP", "META", "MAN"]],
    ["registers", "Registers into the Portal tables", ["EXT", "AIF", "RR", "RUN", "TASK", "PROOF", "ID", "BBS", "IDMODEL", "TRACK"]],
    ["feed", "Feed, status and what readers see", ["FEED", "STATUS", "LOCAL", "SITE", "PUBLIC"]],
  ]],
  "x64base-dottalkpp-campus-relationship-map": ["x64base_dottalkpp_campus_relationship_map_v1.mmd", "groups"],
  "x64base-dottalkpp-public-sites-connection": ["x64base_dottalkpp_public_sites_connection_v1.mmd", "groups"],
  "database-ecology-schema-catalog": ["database_ecology_schema_catalog_v1.mmd", "groups"],
};
const slugOf = (t) => t.toLowerCase().replace(/[^a-z0-9]+/g, "-").replace(/^-|-$/g, "");

export async function drawSplit(name, file, parts) {
  const g = parse(readFileSync(join(root, "diagrams/sources", file), "utf8"));
  if (parts === "groups") {
    parts = [...g.groups.values()].filter((x) => !x.parent).map((x) => [slugOf(x.label), x.label, [...g.nodes.values()].filter((n) => n.group === x.id).map((n) => n.id)]);
  }
  const partOf = new Map();
  for (const [slug, , ids] of parts) for (const id of ids) {
    if (!g.nodes.has(id)) throw new Error(`${name}: part ${slug} names a box that is not in the source: ${id}`);
    if (partOf.has(id)) throw new Error(`${name}: ${id} is in two parts`);
    partOf.set(id, slug);
  }
  // an edge that ends at a group ends at that group's part
  const groupPart = new Map();
  for (const [slug, title] of parts) for (const x of g.groups.values()) if (x.label === title) groupPart.set(x.id, slug);
  const where = (id) => partOf.get(id) ?? groupPart.get(id) ?? null;
  const out = [];

  // The overview.
  const on = new Map();
  // In the order the source declares its boxes: a part takes the place of its first box.
  const byslug = new Map(parts.map((x) => [x[0], x]));
  for (const n of g.nodes.values()) {
    const slug = partOf.get(n.id);
    if (!slug) on.set(n.id, { ...n, group: null });
    else if (!on.has(`part:${slug}`)) on.set(`part:${slug}`, { id: `part:${slug}`, label: `${byslug.get(slug)[1]}\n${byslug.get(slug)[2].length} boxes`, shape: "part", group: null });
  }
  const seen = new Set(), oe = [];
  for (const e of g.edges) {
    const a = where(e.from) ? `part:${where(e.from)}` : e.from, b = where(e.to) ? `part:${where(e.to)}` : e.to;
    if (a === b || !on.has(a) || !on.has(b)) continue;
    const loose = !where(e.from) || !where(e.to);
    const key = `${a}>${b}>${loose ? e.label : ""}`;
    if (seen.has(key)) continue;
    seen.add(key);
    oe.push({ from: a, to: b, label: loose ? e.label : "", dotted: loose && e.dotted });
  }
  // The overview keeps the order the source declares, so the first part is at the top.
  out.push({ title: "Overview", ...(await draw(`${name}-overview`, file, 3, { graph: { nodes: on, edges: oe, groups: new Map(), unread: [] }, wrapAt: 26, elk: { "elk.layered.considerModelOrder.strategy": "NODES_AND_EDGES", "elk.layered.cycleBreaking.strategy": "MODEL_ORDER", "elk.layered.layering.strategy": "NETWORK_SIMPLEX" } })) });

  // One drawing per part.
  for (const [slug, title, ids] of parts) {
    const inside = new Set(ids);
    const pn = new Map(), pe = [];
    for (const id of ids) pn.set(id, { ...g.nodes.get(id), group: null });
    for (const e of g.edges) {
      const a = inside.has(e.from), b = inside.has(e.to);
      if (!a && !b) continue;
      for (const id of [e.from, e.to]) {
        if (pn.has(id)) continue;
        if (g.nodes.has(id)) pn.set(id, { ...g.nodes.get(id), shape: "other", group: null });
        else if (g.groups.has(id)) pn.set(id, { id, label: g.groups.get(id).label, shape: "other", group: null });
      }
      if (pn.has(e.from) && pn.has(e.to)) pe.push({ ...e });
    }
    // Try a few layouts and keep the one that best fits the page (916 px keeps the
    // smallest label at 11 px in the column; 1,400 px is the tallest a page shows).
    const graph = () => ({ nodes: new Map([...pn].map(([k, v]) => [k, { ...v }])), edges: pe.map((e) => ({ ...e })), groups: new Map(), unread: [] });
    let best = null;
    for (const wrapAt of [22, 18, 15]) for (const layering of ["COFFMAN_GRAHAM", "NETWORK_SIMPLEX", "LONGEST_PATH"]) for (const dir of ["DOWN", "RIGHT"]) {
      const opt = { wrapAt, edgeWrap: wrapAt < 20 ? 15 : 20, layering, dir, maxW: 916 };
      const r = await draw(`${name}-part-${slug}`, file, 3, { ...opt, graph: graph() }, false);
      const score = Math.max(r.W / 916, r.H / 1400, 1) * 1000 + (r.W * r.H) / 1e5 + (22 - wrapAt) * 3;
      if (!best || score < best.score) best = { score, opt };
    }
    out.push({ title, ...(await draw(`${name}-part-${slug}`, file, 3, { ...best.opt, graph: graph() })) });
  }
  return out;
}

if (process.argv[1] === fileURLToPath(import.meta.url)) {
  const only = process.argv[2];
  const written = [];
  const index = {};
  for (const [name, [file, perRow, opt]] of Object.entries(REDRAW)) {
    if (only && only !== name) continue;
    written.push((await draw(name, file, perRow, opt)).rel);
  }
  for (const [name, [file, parts]] of Object.entries(SPLIT)) {
    if (only && only !== name) continue;
    const set = await drawSplit(name, file, parts);
    for (const r of set) written.push(r.rel);
    index[name] = set.map((r) => ({ title: r.title, src: r.rel.replace(/^public/, ""), width: r.W, height: r.H }));
  }
  // The list of overviews and parts, for pages that show them.
  if (!only) writeFileSync(join(root, "diagrams/redrawn-parts.json"), JSON.stringify(index, null, 2) + "\n");
  const regPath = join(root, "diagrams/image-sources.json");
  try {
    const reg = JSON.parse(readFileSync(regPath, "utf8"));
    let added = 0;
    for (const p of written) if (!reg.entries.some((e) => e.path === p)) { reg.entries.push({ path: p, class: "site-svg" }); added++; }
    if (added) writeFileSync(regPath, JSON.stringify(reg, null, 2) + "\n");
  } catch (e) {
    console.warn(`picture list not updated: ${e.message}`);
  }
}
