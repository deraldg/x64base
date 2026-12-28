// SANDBOX. Two door pictures drawn as plain SVG, sized to the 832 px page
// column so nothing is shrunk, cut off or scrolled:
//   doors-map.svg      the eight doors and what each answers, from config/site-map.json
//   built-chain.svg    the seven-link chain quoted from /docs/dev/recursive-co-development
// The files are their own source (class site-svg). Re-run after the doors change.
//
//   node scripts/sandbox-door-diagrams.mjs
import { readFileSync, writeFileSync, mkdirSync } from "node:fs";
import { join, dirname } from "node:path";
import { fileURLToPath } from "node:url";

const root = join(dirname(fileURLToPath(import.meta.url)), "..");
const outDir = join(root, "public/images/site");
mkdirSync(outDir, { recursive: true });
const esc = (s) => s.replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;");
const FONT = "Segoe UI, Inter, Arial, sans-serif";
const INK = "#172334", MUTED = "#53626e";
const TINTS = [
  ["#e8f4ef", "#26705a"], ["#eef3fb", "#416c9e"], ["#fff4dc", "#a46a12"], ["#f3eef8", "#765694"],
  ["#fdecea", "#a8473c"], ["#e6f4f6", "#1f7a86"], ["#eef1e4", "#5d7228"], ["#eceff3", "#4a5868"],
];
// Wrap to a width in characters; 14 px text averages about 7.2 px a character.
const wrap = (text, chars) => {
  const lines = [""];
  for (const w of text.split(/\s+/)) {
    const cur = lines[lines.length - 1];
    if (cur && (cur + " " + w).length > chars) lines.push(w);
    else lines[lines.length - 1] = cur ? cur + " " + w : w;
  }
  return lines;
};
const svg = (w, h, title, body) =>
  `<svg xmlns="http://www.w3.org/2000/svg" width="${w}" height="${h}" viewBox="0 0 ${w} ${h}" role="img" font-family="${FONT}" font-size="14">\n` +
  `  <title>${esc(title)}</title>\n  <rect width="${w}" height="${h}" fill="#ffffff"/>\n${body}</svg>\n`;
const written = [];
const save = (name, text) => {
  writeFileSync(join(outDir, name), text);
  written.push(`public/images/site/${name}`);
};

// ---- the eight doors
{
  const doors = JSON.parse(readFileSync(join(root, "config/site-map.json"), "utf8")).doors;
  const W = 800, cols = 4, gap = 14, pad = 16, cw = (W - 2 * pad - (cols - 1) * gap) / cols;
  const cards = doors.map((d) => ({ d, lines: wrap(d.blurb, Math.floor((cw - 24) / 7.7)) }));
  const ch = 58 + Math.max(...cards.map((c) => c.lines.length)) * 19;
  const rows = Math.ceil(doors.length / cols);
  const H = 54 + rows * ch + (rows - 1) * gap + pad;
  let body = `  <text x="${pad}" y="32" font-size="17" font-weight="700" fill="${INK}">Eight doors into one system</text>\n`;
  cards.forEach(({ d, lines }, i) => {
    const x = pad + (i % cols) * (cw + gap), y = 54 + Math.floor(i / cols) * (ch + gap);
    const [fill, edge] = TINTS[i % TINTS.length];
    body += `  <rect x="${x}" y="${y}" width="${cw}" height="${ch}" rx="8" fill="${fill}" stroke="${edge}" stroke-width="1.5"/>\n`;
    body += `  <text x="${x + 12}" y="${y + 20}" font-size="14" font-weight="700" fill="${edge}">${i + 1}</text>\n`;
    body += `  <text x="${x + 12}" y="${y + 42}" font-size="16" font-weight="700" fill="${INK}">${esc(d.label)}</text>\n`;
    lines.forEach((l, k) => {
      body += `  <text x="${x + 12}" y="${y + 64 + k * 19}" font-size="14" fill="${MUTED}">${esc(l)}</text>\n`;
    });
  });
  save("doors-map.svg", svg(W, H, "The eight doors of the site and what each one answers", body));
}

// ---- the chain: "Runtime proves, source defines, HELP explains, metadata
// organizes, SelfDoc preserves, MDO curates, and reviewed publication teaches."
{
  const links = [
    ["Runtime", "proves"], ["Source", "defines"], ["HELP", "explains"], ["Metadata", "organizes"],
    ["SelfDoc", "preserves"], ["MDO", "curates"], ["Reviewed publication", "teaches"],
  ];
  const W = 800, pad = 34, gap = 28, perRow = 4, bw = (W - 2 * pad - (perRow - 1) * gap) / perRow, bh = 74;
  const rowY = [58, 58 + bh + 44];
  const H = rowY[1] + bh + 62;
  let body =
    `  <defs><marker id="a" markerWidth="10" markerHeight="10" refX="8" refY="5" orient="auto"><path d="M1,1 L9,5 L1,9 Z" fill="${MUTED}"/></marker><marker id="r" markerWidth="10" markerHeight="10" refX="8" refY="5" orient="auto"><path d="M1,1 L9,5 L1,9 Z" fill="#a8473c"/></marker></defs>\n` +
    `  <text x="16" y="32" font-size="17" font-weight="700" fill="${INK}">One chain of evidence, built together</text>\n`;
  const pos = links.map((_, i) => {
    const r = i < perRow ? 0 : 1, c = r === 0 ? i : i - perRow;
    return { x: pad + c * (bw + gap), y: rowY[r] };
  });
  links.forEach(([what, does], i) => {
    const { x, y } = pos[i];
    const [fill, edge] = TINTS[i % TINTS.length];
    const wide = what.length > 14;
    body += `  <rect x="${x}" y="${y}" width="${bw}" height="${bh}" rx="8" fill="${fill}" stroke="${edge}" stroke-width="1.5"/>\n`;
    body += `  <text x="${x + bw / 2}" y="${y + 31}" text-anchor="middle" font-size="${wide ? 14 : 17}" font-weight="700" fill="${INK}">${esc(what)}</text>\n`;
    body += `  <text x="${x + bw / 2}" y="${y + 54}" text-anchor="middle" font-size="14" fill="${edge}">${esc(does)}</text>\n`;
    if (i < links.length - 1 && i !== perRow - 1) {
      body += `  <path d="M${x + bw + 3} ${y + bh / 2} H${x + bw + gap - 4}" stroke="${MUTED}" stroke-width="1.8" fill="none" marker-end="url(#a)"/>\n`;
    }
  });
  // row 1 end, down and back to the start of row 2 (clear of every box)
  const a = pos[perRow - 1], b = pos[perRow];
  const midY = a.y + bh + 22;
  body += `  <path d="M${a.x + bw / 2} ${a.y + bh + 3} V${midY} H${b.x + bw / 2} V${b.y - 4}" stroke="${MUTED}" stroke-width="1.8" fill="none" marker-end="url(#a)"/>\n`;
  // what is learned goes back to the start
  const last = pos[links.length - 1], first = pos[0];
  const backY = rowY[1] + bh + 26;
  body += `  <path d="M${last.x + bw + 3} ${last.y + bh / 2} H${W - 14} V${backY} H${12} V${first.y + bh / 2} H${first.x - 4}" stroke="#a8473c" stroke-width="1.8" stroke-dasharray="6 5" fill="none" marker-end="url(#r)"/>\n`;
  body += `  <text x="${W / 2}" y="${backY + 22}" text-anchor="middle" font-size="14" fill="#a8473c">What review finds starts the next pass</text>\n`;
  save("built-chain.svg", svg(W, H, "Runtime proves, source defines, HELP explains, metadata organizes, SelfDoc preserves, MDO curates, reviewed publication teaches", body));
}

const regPath = join(root, "diagrams/image-sources.json");
const reg = JSON.parse(readFileSync(regPath, "utf8"));
for (const p of written) if (!reg.entries.some((e) => e.path === p)) reg.entries.push({ path: p, class: "site-svg" });
reg.entries.sort((a, b) => a.path.localeCompare(b.path));
writeFileSync(regPath, JSON.stringify(reg, null, 2) + "\n");
console.log(`drew ${written.join(", ")}`);
