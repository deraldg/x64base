// The screens: one day dial moves the whole company. Reads data.js and models.js, changes nothing. Status: review-needed.
"use strict";
{
  const D = window.ORF, DAYS = D.days, $ = id => document.getElementById(id), LAST = 9999;
  const esc = s => String(s).replace(/[&<>"']/g, c => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" })[c]);
  const usd = (n, cents) => (n < 0 ? "-$" : "$") + Math.abs(n).toLocaleString("en-US", { minimumFractionDigits: cents ? 2 : 0, maximumFractionDigits: cents ? 2 : 0 });
  const qty = n => n.toLocaleString("en-US", { maximumFractionDigits: 1 });
  const many = (n, one, more = one + "s") => `${n} ${n === 1 ? one : more}`;
  const dateOf = d => new Date(D.year, 0, 1 + d), short = d => dateOf(d).toLocaleDateString("en-US", { month: "short", day: "numeric" }) + (d < 0 ? `, ${D.year - 1}` : d >= DAYS ? `, ${D.year + 1}` : "");
  const long = d => dateOf(d).toLocaleDateString("en-US", { weekday: "short", month: "long", day: "numeric" });
  const PLANT = { 1000: "Medford", 1100: "Portland" }, UNIT = { EA: "", LB: "lb", FT: "ft", FT3: "cu ft", GLL: "gal", SHT: "sheets", BF: "board ft" };
  const calm = matchMedia("(prefers-reduced-motion: reduce)"), MOBILE = matchMedia("(max-width: 900px)");
  const nameOf = p => D.parts[p].name.replace(", complete", "");
  const PICTURE = { "OP-ANCHOR": "anchor-system", "OP-SEAT-BOX": "storage-seat", "OP-OARS": "oar-set", "OP-FISH-BOX": "fish-box", "OP-CRAB-PULL": "crab-puller", "TG-MTR-09": "motor-9.9", "TG-MTR-60": "motor-60", "TG-MTR-115J": "motor-115-jet", "TG-TRL-DB16": "trailer-drift-boat", "TG-TRL-LB14": "trailer-lake-boat", "TG-TRL-BS17": "trailer-bay-skiff", "TG-TRL-JS18": "trailer-jet-sled", "TG-VEST": "life-vest", "TG-BOTTLE": "bottle", "TG-CANTEEN": "canteen", "TG-DRY-BAG": "dry-bag", "TG-FIRST-AID": "first-aid-kit" };
  const picture = p => PICTURE[p] ? (window.ORF_PICTURES ? window.ORF_PICTURES[PICTURE[p]] : `../catalog/images/${PICTURE[p]}.jpg`) : null;

  // -- the company, on a day ------------------------------------------------------------------------------------------
  const orderOf = new Map(D.orders.map(o => [o.id, o])), personOf = new Map(D.people.map(p => [p.id, p])), ergOf = new Map(D.ergs.map(e => [e.id, e]));
  for (const p of D.people) { p.worked = new Map(p.hours); p.offDays = new Set(p.off); }
  for (const o of D.orders) { o.runs = []; o.boats = o.lines.filter(l => l[0].startsWith("FG-")); o.has = new Set(o.lines.map(l => l[0])); }
  for (const r of D.runs) { r.recipe = D.recipes[r.bom]; r.part = r.recipe.part; r.line = r.part.split("-")[1]; r.isBoat = r.part.startsWith("FG-"); r.isHull = r.part.endsWith("-HULL"); if (r.isBoat && orderOf.has(r.order)) orderOf.get(r.order).runs.push(r);
    let a = 0; const all = r.recipe.steps.reduce((s, x) => s + x.minutes, 0); r.until = r.recipe.steps.map(x => (a += x.minutes) / all); }
  const by = (day, d) => day != null && day <= d;
  // Where a run stands. The data has the first day and the last day; the steps between are spread by their planned minutes.
  // A wooden boat is weeks in the shop, so for it the data also has the day each step was done.
  function stand(r, t) {
    if (r.began == null || t < r.began + .1) return null;
    const end = (r.done ?? r.due + 30) + .55; if (t >= end) return null;
    const f = Math.max(0, Math.min(.9999, (t - r.began - .1) / (end - r.began - .1)));
    if (r.on && r.done != null) { const step = r.on.findIndex(x => t < x + .55), a = step ? r.on[step - 1] + .55 : r.began + .1; return { step, part: Math.min(.9999, (t - a) / (r.on[step] + .55 - a)), all: f, erg: r.recipe.steps[step].erg }; }
    const step = r.until.findIndex(u => f < u), from = step ? r.until[step - 1] : 0;
    return { step, part: (f - from) / (r.until[step] - from), all: f, erg: r.recipe.steps[step].erg };
  }
  const sums = {}; for (const [name, list] of Object.entries(D.books.days)) { const a = new Float64Array(DAYS); let s = 0, k = 0; for (let d = 0; d < DAYS; d++) { while (k < list.length && list[k][0] <= d) s += list[k++][1]; a[d] = s / 100; } sums[name] = a; }
  const total = (names, d) => names.reduce((s, n) => s + sums[n][d], 0), BOOK = D.books.statement;
  const costs = BOOK.profit.filter(n => !BOOK.income.includes(n)), profitOn = d => d < 0 ? 0 : total(BOOK.income, d) - total(costs, d);
  for (const s of Object.values(D.shelf)) { s.level = new Float64Array(DAYS); let q = 0, k = 0; for (let d = 0; d < DAYS; d++) { while (k < s.moves.length && s.moves[k][0] <= d) q += s.moves[k++][1]; s.level[d] = q; } }
  const coming = (key, d) => { const [part, plant] = key.split("/"); return D.purchases.filter(p => p.plant === plant && p.ordered <= d).flatMap(p => p.lines.filter(l => l[0] === part && !by(l[2], d)).map(l => ({ qty: l[1], due: p.due, from: p.supplier, id: p.id }))).sort((a, b) => a.due - b.due); };
  function shelfOn(key, d) { const s = D.shelf[key], from = Math.max(0, d - 27), out = s.out.reduce((a, [x, q]) => a + (x >= from && x <= d ? q : 0), 0), pace = out / Math.max(7, d - from + 1); return { have: s.level[d], pace, left: pace && s.source !== "ORDER" ? s.level[d] / pace : Infinity }; }
  const isLate = (o, d) => o.boats.length && !by(o.left, d) && o.wanted < d, isOpen = (o, d) => !by(o.left, d);
  function stageOf(o, d) {
    const n = o.boats.reduce((s, l) => s + l[1], 0), begun = o.runs.filter(r => by(r.began, d)).length, built = o.runs.filter(r => by(r.done, d)).length;
    const on = [true, !o.deposit || by(o.deposit[0], d), begun > 0 || by(o.left, d), n ? built >= n : by(o.left, d), by(o.left, d), !!o.invoice && by(o.invoice[2], d)];
    const say = on[5] ? "Paid" : on[4] ? "Delivered, not paid yet" : !n ? "Being packed" : on[3] ? "Ready to go" : on[2] ? "Being built" : !on[1] ? "Waiting for the deposit" : o.credit === "BLOCKED" ? "On hold, over its credit limit" : "Not started yet";
    return { on, say, n };
  }
  const what = o => o.boats.length ? o.boats.map(l => (l[1] > 1 ? l[1] + " × " : "") + nameOf(l[0])).join(", ") : many(o.lines.reduce((s, l) => s + l[1], 0), "item") + " of gear";

  // -- state ----------------------------------------------------------------------------------------------------------
  const REST = .6, state = { t: 126 + REST, playing: false, screen: "floor", order: null, erg: null, run: null, orders: "open", shown: 60, plant: "1000", part: null, build: null };
  const today = () => Math.min(DAYS - 1, Math.floor(state.t));
  function setDay(d) { state.t = Math.max(0, Math.min(DAYS - 1, d)) + REST; state.playing = false; refresh(); }

  // -- the dial: boats in the shop as the river's depth, a mark for each boat delivered --------------------------------
  const inShop = Array.from({ length: DAYS }, (_, d) => D.runs.filter(r => r.isBoat && by(r.began, d) && (r.done == null || r.done >= d)).length);
  const leaving = Array.from({ length: DAYS }, (_, d) => D.orders.reduce((s, o) => s + (o.left === d ? o.boats.reduce((a, l) => a + l[1], 0) : 0), 0));
  function drawDial() {
    const w = $("river").clientWidth, h = $("river").clientHeight; if (!w) return;
    const small = h < 60, base = h - 17, top = small ? 0 : 20, X = d => d / (DAYS - 1) * w, most = Math.max(...inShop), Y = n => base - n / most * (base - top);
    let s = `<path d="M0 ${base}${inShop.map((n, d) => `L${X(d).toFixed(1)} ${Y(n).toFixed(1)}`).join("")}L${w} ${base}Z" fill="#4f8486" opacity=".55"/>`;
    s += `<clipPath id="past"><rect id="pastbox" x="0" y="0" width="0" height="${h}"/></clipPath><path clip-path="url(#past)" d="M0 ${base}${inShop.map((n, d) => `L${X(d).toFixed(1)} ${Y(n).toFixed(1)}`).join("")}L${w} ${base}Z" fill="#7fc2ac"/>`;
    if (!small) leaving.forEach((n, d) => { for (let k = 0; k < Math.min(n, 4); k++) s += `<circle cx="${X(d).toFixed(1)}" cy="${15 - k * 4.6}" r="1.7" fill="#d9e8e2"/>`; });
    for (let m = 0; m < 12; m++) { const d = Math.round((new Date(D.year, m, 1) - new Date(D.year, 0, 1)) / 864e5); s += `<text x="${X(d) + (small ? 0 : 3)}" y="${h - 2}">${dateOf(d).toLocaleDateString("en-US", { month: w < 560 ? "narrow" : "short" })}</text>`; }
    $("river").innerHTML = s + `<g id="now"><line y1="0" y2="${base}" stroke="#ff8b52" stroke-width="2.5"/><circle cy="${base}" r="6" fill="#ff8b52"/></g>`; moveDial();
  }
  function moveDial() {
    const x = Math.min(1, (state.t - (state.playing ? 0 : REST)) / (DAYS - 1)) * $("river").clientWidth; if ($("now")) { $("now").setAttribute("transform", `translate(${x} 0)`); $("pastbox").setAttribute("width", x); }
  }

  // -- the scene ------------------------------------------------------------------------------------------------------
  const { place, mask, STOPS, DECK_Z } = window.Scene; let scene = null, broken = "";
  try { scene = window.Scene.create($("scene")); } catch (e) { broken = e.message; }
  if (!scene) { $("scene").hidden = true; $("labels").innerHTML = `<p class="tip" style="left:20px;top:20px;white-space:normal">This browser can't draw the 3D view${broken ? ": " + esc(broken) : ""}. The lists have everything it shows.</p>`; }
  const night = () => { const t = document.documentElement.dataset.theme; return t ? t === "dark" : matchMedia("(prefers-color-scheme: dark)").matches; };
  const BIG = 1.38, LEAN = 1.02;                                     // boats are drawn a little larger than the deck, to be seen
  const cams = { floor: { to: [0, -1, 0], turn: -.09, tilt: .36, away: 150, fov: .34 }, boat: { to: [0, 0, 1.0], turn: .66, tilt: .17, away: 14.5, fov: .42 } };
  const slots = new Map(), stopOf = (plant, kind, whole) => STOPS.find(s => s.plant === plant && s.kind === kind && (!s.what || s.what === (whole ? "boat" : "hull")));
  const LENGTH = { DB16: 4.88, LB14: 4.27, BS17: 5.18, JS18: 5.49, DE14: 4.27, SD20: 6.10 }, WOODEN = new Set(["DE14", "SD20"]), RACKS = { 1000: ["DB16", "LB14"], 1100: ["BS17", "JS18"] }, KIT = r => { const o = orderOf.get(r.order); return o ? o.has : new Set(); };
  const hasMotor = has => [...has].some(p => p.startsWith("TG-MTR"));
  function dressed(r, f) {                                           // which pieces are on, part way through fitting out
    const has = KIT(r), on = ["shell", "frame"], add = (at, ...g) => { if (f >= at) on.push(...g); };
    add(.10, "floor"); add(.28, "seat"); add(.42, "bench"); add(.54, "guard"); add(.64, "fit"); add(.72, "console");
    if (has.has("OP-ANCHOR")) add(.8, "anchor"); if (has.has("OP-OARS")) add(.88, "oars"); if (hasMotor(has)) add(.88, "motor"); return mask(...on);
  }
  function inWood(r, s) {                                            // a wooden boat: flat boards, frames, planks around them, seats, paint, fittings
    const look = (...on) => ({ mask: mask(...on), coat: 1 });
    if (s.step === 0) return { ...look("shell"), flat: 1 }; if (s.step === 1) return look("frame"); if (s.step === 2) return { ...look("shell", "frame"), flat: Math.max(0, 1 - s.part * 1.5) };
    if (s.step === 3) return look("shell", "frame", ...(s.part > .3 ? ["floor"] : []), ...(s.part > .6 ? ["bench"] : [])); if (s.step === 4) return look("shell", "frame", "floor", "bench"); return { mask: dressed(r, s.step === 5 ? .4 + s.part * .6 : 1), coat: 1 };
  }
  let live = [], glowing = false;
  function settle(id, x, y, z, turn, dt) {                           // things slide to where they belong
    let p = slots.get(id); if (!p || dt === Infinity) slots.set(id, p = { x, y, z, turn });
    const k = 1 - Math.exp(-dt * 7); p.x += (x - p.x) * k; p.y += (y - p.y) * k; p.z += (z - p.z) * k; p.turn += (turn - p.turn) * k; p.seen = true;
    if (Math.abs(p.x - x) + Math.abs(p.y - y) > .02) glowing = true; return p;
  }
  function floorItems(dt) {
    const t = state.t, d = today(), items = [{ mesh: "land" }, { mesh: "far" }, { mesh: "shop" }], at = new Map(STOPS.map(s => [s.id, []])), moored = { 1000: [], 1100: [] }; live = []; glowing = false;
    for (const p of slots.values()) p.seen = false;
    for (const r of D.runs) {
      const s = stand(r, t); if (s) { const kind = s.erg.split("-")[1], stop = stopOf(r.recipe.plant, kind, r.isBoat); at.get(stop.id).push({ r, s, stop }); continue; }
      if (r.isBoat && r.done != null && t >= r.done + .55) { const o = orderOf.get(r.order); if (o.left == null || t < o.left + 1.15) moored[r.recipe.plant].push({ r, o }); }
    }
    const weekday = dateOf(d).getDay() % 6 !== 0;
    for (const [id, list] of at) {
      const stop = STOPS.find(s => s.id === id), big = list.filter(x => x.r.isBoat || x.r.isHull), small = list.filter(x => !(x.r.isBoat || x.r.isHull)), cols = Math.max(1, Math.floor((stop.w - .8) / 4.0));
      big.forEach((x, i) => {
        const c = i % cols, row = i / cols | 0, inRow = Math.min(cols, big.length - row * cols), f = x.s.part, wet = stop.kind === "TEST", r = x.r;
        const p = settle(r.id, stop.x + (c - (inRow - 1) / 2) * 4.1, stop.y - 2.2 - (big.length > cols ? 1.6 : 0) + row * 5.6 - (wet ? -1 : 0), wet ? -.20 : DECK_Z + .16, LEAN, dt), len = LENGTH[r.line] * BIG / 2;
        const item = { mesh: r.line + "-far", at: place(p.x - Math.cos(p.turn) * len, p.y - Math.sin(p.turn) * len, p.z, p.turn, BIG), hi: state.run === r.id ? 1 : 0 };
        if (r.isHull) { item.mask = mask("shell", "frame"); item.coat = 0; if (stop.kind === "CUT") { item.mask = mask("shell"); item.flat = 1; } if (stop.kind === "WELD") { item.flat = Math.max(0, 1 - f * 1.5); if (f < .67) item.mask = mask("shell"); } }
        else if (WOODEN.has(r.line)) Object.assign(item, inWood(r, x.s));
        else { item.coat = stop.kind === "COAT" ? f : 1; item.mask = stop.kind === "COAT" ? mask("shell", "frame") : dressed(r, stop.kind === "FIT" ? f : 1); }
        items.push(item); live.push({ r, x: p.x, y: p.y, z: p.z + .8, stop });
        if (weekday) (r.crew[x.s.step] || []).filter(k => personOf.get(k).worked.has(d)).forEach((k, n) => items.push({ mesh: "worker" + (stop.plant === "1000" ? 0 : 1), at: place(p.x + 1.9 + n * .8, p.y - 1.9, stop.z + (wet ? 1.0 : .02), .4 + n, 1.2) }));
        if (stop.kind === "WELD" && weekday && f > .1) { items.push({ mesh: "arc", at: place(p.x + .9, p.y - 1.1, p.z + .75, 0, Math.sin(clock * 31 + i * 2) > -.2 ? 1.6 : .01) }); glowing = true; }
      });
      small.forEach((x, i) => items.push({ mesh: "crate", at: place(stop.x + (big.length ? stop.w / 2 - 1.2 : (i % 3 - 1) * 1.7), stop.y - 5.2 + (i / 3 | 0) * 1.6, DECK_Z + .02, .2) }));
      stop.count = big.length + small.length; stop.list = list;
    }
    for (const stop of STOPS.filter(s => s.kind === "RACK")) {        // welded hulls, stacked one in another
      const kinds = RACKS[stop.plant]; stop.count = 0; stop.stock = [];
      for (const [k, line] of kinds.entries()) { const n = Math.round(D.shelf[`SF-${line}-HULL/${stop.plant}`].level[d]), high = 5; stop.count += n; stop.stock.push([line, n]); const piles = Math.ceil(n / high);
        for (let i = 0; i < n; i++) { const pile = i / high | 0, x = stop.x + (kinds.length > 1 ? (pile % 2 - .5) * 4.4 : (pile % 3 - 1) * 3.7), y = stop.y + (kinds.length > 1 ? (k ? 3.6 : -3.4) : -1) + (pile > 1 && kinds.length > 1 ? 1.9 : 0), L = LENGTH[line] * BIG / 2;
          items.push({ mesh: line + "-far", mask: i % high && i % high < high - 1 && i < n - 1 ? mask("shell") : mask("shell", "frame"), coat: 0, at: place(x - Math.cos(LEAN) * L, y - Math.sin(LEAN) * L, DECK_Z + .12 + i % high * .42, LEAN, BIG) }); } }
    }
    for (const [plant, list] of Object.entries(moored)) {
      const side = plant === "1000" ? -1 : 1, still = list.filter(x => !(x.o.left != null && t >= x.o.left + .25));
      still.sort((a, b) => a.r.done - b.r.done || a.r.id - b.r.id).forEach((x, i) => { const p = settle(x.r.id, 38 - i * 7.0 - (side > 0 ? 14 : 0), side * 8.6, -.17, 0, dt), L = LENGTH[x.r.line] * BIG / 2; items.push({ mesh: x.r.line + "-far", mask: dressed(x.r, 1), at: place(p.x - L, p.y, p.z + Math.sin(clock * 1.1 + i) * .025, 0, BIG), hi: state.run === x.r.id ? 1 : 0 }); live.push({ r: x.r, x: p.x, y: p.y, z: .7, ready: true }); });
      list.filter(x => !still.includes(x)).forEach((x, i) => { const go = Math.min(1, (t - x.o.left - .25) / .9), p = settle(x.r.id, 24 + go * 66 + i * 6, side * (8.6 - 5.6 * Math.min(1, go * 2.4)), -.17, 0, dt), L = LENGTH[x.r.line] * BIG / 2; items.push({ mesh: x.r.line + "-far", mask: dressed(x.r, 1), at: place(p.x - L, p.y, p.z, 0, BIG), hi: state.run === x.r.id ? 1 : 0 }); live.push({ r: x.r, x: p.x, y: p.y, z: .7, going: true }); });
      state["moored" + plant] = list.length;
    }
    for (const [id, p] of slots) if (!p.seen) slots.delete(id);
    return items;
  }

  // one boat, on its dock: b runs from 0 (flat plates) to 6 (on the water)
  const STEPS = [["Cut", .0], ["Weld", 1.7], ["Coat", 2.7], ["Fit out", 3.6], ["Add options", 4.7], ["Launch", 6]];
  const BUILD_SAY = ["Flat plates, cut to shape", "The hull is bent up and welded", "The inside is coated", "Floor, seats and fittings go in", "This customer's options go on", "Checked, and ready for the water"];
  const WOOD_STEPS = [["Cut", .0], ["Build", 1.8], ["Paint", 2.7], ["Fittings", 3.6], ["Add options", 4.7], ["Launch", 6]];
  const WOOD_SAY = ["Plywood panels and frames, cut to shape", "Frames stand, and the sides are bent around them", "Sanded, painted and varnished", "Metal fittings and the numbered brass plate go on", ...BUILD_SAY.slice(4)];
  const lineOf = o => o.boats[0][0].split("-")[1], isWood = o => WOODEN.has(lineOf(o));
  const SPOTS = {                                                    // where each option sits in each boat: along, across, up
    DB16: { "OP-SEAT-BOX": [1.12, 0, .16] }, LB14: { "OP-SEAT-BOX": [3.05, 0, .17] }, BS17: { "OP-SEAT-BOX": [4.05, 0, .24], "OP-FISH-BOX": [2.62, .42, .2], "OP-CRAB-PULL": [2.3, .93, .80] },
    JS18: { "OP-SEAT-BOX": [3.78, 0, .16], "OP-FISH-BOX": [2.42, .48, .15] }, DE14: {}, SD20: { "OP-FISH-BOX": [3.42, 0, .09], "OP-CRAB-PULL": [2.3, .99, .80] },
  };
  const stepAt = b => b < .5 ? 0 : b < 2 ? 1 : b < 3 ? 2 : b < 4.2 ? 3 : b < 5.4 ? 4 : 5;
  function buildOn(o, r, d) { if (!r || !by(r.began, d)) return 1.7; const s = stand(r, d + REST); if (!s) return 6; const kind = s.erg.split("-")[1]; if (WOODEN.has(r.line)) return s.step < 4 ? [0, .6, .9, 1.65][s.step] + s.part * [.3, .2, .6, .3][s.step] : s.step === 4 ? 2 + s.part : s.step === 5 ? 3 + s.part * 1.9 : 5; return kind === "COAT" ? 2 + s.part : kind === "FIT" ? 3 + s.part * 1.9 : 5; }
  function boatItems(o, r, b) {
    const line = r ? r.line : lineOf(o), wood = WOODEN.has(line), has = o.has, L = LENGTH[line], wet = Math.max(0, Math.min(1, (b - 5.1) / .8)), ease = wet * wet * (3 - 2 * wet), on = ["shell"], add = (at, ...g) => { if (b >= at) on.push(...g); };
    if (wood) { add(.6, "frame"); add(1.7, "floor"); add(1.8, "bench"); }
    add(1.5, "frame"); add(3.15, "floor"); add(3.35, "seat"); add(3.5, "bench"); add(3.65, "guard"); add(3.8, "fit"); add(3.95, "console"); if (has.has("OP-ANCHOR")) add(4.4, "anchor"); if (has.has("OP-OARS")) add(4.55, "oars"); if (hasMotor(has)) add(4.6, "motor");
    const y = -5.4 * ease, z = .62 + .4 * Math.sin(ease * Math.PI) - .82 * ease, x = -L / 2, items = [{ mesh: "dock" }, { mesh: "far" }, { mesh: "land", at: place(0, 16, 0) }];
    const flat = Math.max(0, Math.min(1, 1 - (b - .25) / 1.15));
    items.push({ mesh: line, mask: mask(...on), flat, coat: Math.max(0, Math.min(1, b - 2)), at: place(x, y, flat > 0 ? .44 + (z - .44) * (1 - flat) : z) });
    if (b > 1.2 && b < 5.2) items.push({ mesh: "cradle", at: place(0, 0, .42) });
    const thing = (part, at, turn) => { const [px, py, pz] = SPOTS[line][part] || []; if (px && has.has(part) && b >= at) items.push({ mesh: part, at: place(x + px, y + py, z + pz, turn) }); };
    thing("OP-SEAT-BOX", 4.35, 0); thing("OP-FISH-BOX", 4.5, 1.571); thing("OP-CRAB-PULL", 4.65, 1.571);
    const trailer = o.lines.find(l => l[0].startsWith("TG-TRL")); if (trailer && b >= 5.75) items.push({ mesh: trailer[0], at: place(-2.9, .3, .42, .06) });
    return items;
  }

  // -- drawing loop ---------------------------------------------------------------------------------------------------
  let clock = 0, then = 0, dirty = true, slow = 0, quality = 2, auto = null, lastDay = -1, jump = true;
  function frame(now) {
    requestAnimationFrame(frame);
    const dt = Math.min(.1, (now - then) / 1000); if (!state.playing && !dirty && now - then < (slow ? 1e9 : 33)) return; then = now;
    if (state.playing) { state.t += dt * 2.2; if (state.t >= DAYS - 1 + REST) { state.t = DAYS - 1 + REST; state.playing = false; } moveDial(); dirty = true; if (today() !== lastDay) refresh(true); }
    if (auto != null) { auto += dt * .55; state.build = Math.min(6, auto); if (auto >= 6) auto = null; tellBuild(); dirty = true; }
    if (!scene || $("stage").hidden || document.hidden || !$("scene").clientWidth) { dirty = false; return; }
    if (calm.matches && !dirty) return;
    clock += dt; const start = performance.now(), boat = state.screen === "order", cam = boat ? cams.boat : cams.floor; scene.fit(quality);
    const W = $("scene").clientWidth, H = $("scene").clientHeight, a = W / H;
    if (boat) { const o = orderOf.get(state.order), r = o.runs[state.which || 0], out = Math.max(0, Math.min(1, (state.build - 5.1) / .8)); scene.render({ items: boatItems(o, r, state.build), cam: { ...cam, to: [0, -4.4 * out, 1 - .5 * out], away: cam.away * (1 + .06 * out) * Math.max(1, 1.25 / a), shiftY: .10 }, night: night(), reach: 11, mid: [0, 1], fog: 55, ripple: .55, time: clock }); dirty = auto != null; }
    else {
      const side = MOBILE.matches ? 0 : 346 / W, span = Math.max(.62, (1 - side)), room = a * span;
      const c = { ...cam, away: cam.away * Math.max(.62, Math.min(MOBILE.matches ? 1.25 : 9, 2.08 / room)), shiftX: side, shiftY: MOBILE.matches ? .16 : .24 };
      const items = floorItems(jump ? Infinity : dt); jump = false;
      scene.render({ items, cam: c, night: night(), reach: 60, mid: [0, 0], fog: c.away * 1.12, ripple: 1, time: clock }); putLabels(); dirty = glowing && !calm.matches && slow < 2;
    }
    const took = performance.now() - start; if (took > 55) { slow++; if (slow > 3 && quality > .75) quality = Math.max(.75, quality - .5); } else if (slow && took < 25) slow--;
  }
  const NAMES = { CUT: "Cutting", WELD: "Welding", RACK: "Hulls", SEAT: "Seat shop", WOOD: "Wood bay", COAT: "Coating", FIT: "Fitting out", TEST: "Water test" }, stopName = s => NAMES[s.kind] || (s.what === "hull" ? "Leak test" : "Final check");
  const tags = new Map();
  if (scene) { for (const s of STOPS) { const b = document.createElement("button"); b.type = "button"; b.onclick = () => { state.erg = state.erg === s.id ? null : s.id; state.run = null; refresh(); }; $("labels").append(b); tags.set(s.id, b); }
    for (const [p, y] of [["1000", -11], ["1100", 27]]) { const e = document.createElement("div"); e.className = "plant"; $("labels").append(e); tags.set(p, e); }
    const e = document.createElement("div"); e.className = "tip"; e.hidden = true; $("labels").append(e); tags.set("tip", e); }
  const put = (e, x, y) => { e.style.transform = `translate(${x.toFixed(1)}px, ${y.toFixed(1)}px) translate(-50%, -50%)`; };
  function putLabels() {
    const boxes = [];
    for (const s of [...STOPS].sort((a, b) => a.y - b.y)) { const b = tags.get(s.id), p = scene.spot(s.x, s.y - (s.kind === "TEST" ? 3 : 7.9), s.kind === "TEST" ? 0 : .5), text = `${stopName(s)}${s.count ? `<b>${s.count}</b>` : ""}`;
      if (b.dataset.text !== text) { b.innerHTML = b.dataset.text = text; b.w = b.offsetWidth; } b.className = s.count ? "" : "idle"; b.setAttribute("aria-pressed", state.erg === s.id);
      const box = p && { l: p[0] - b.w / 2 - 3, r: p[0] + b.w / 2 + 3, y: p[1] + 8 }; if (box) while (boxes.some(o => Math.abs(o.y - box.y) < 27 && o.l < box.r && o.r > box.l)) box.y += 9;
      b.hidden = !p; if (p) { boxes.push(box); put(b, p[0], box.y); } }
    for (const [p, at] of [["1000", [-46, MOBILE.matches ? -44 : -35, 0]], ["1100", [-43, 30, 11]]]) { const e = tags.get(p), n = D.runs.filter(r => r.recipe.plant === p && r.isBoat && stand(r, state.t)).length, m = state["moored" + p], text = `${PLANT[p]}<small>${many(n, "boat")} being built${m ? `, ${m} ready` : ""}</small>`, q = scene.spot(...at); if (e.dataset.text !== text) { e.innerHTML = e.dataset.text = text; e.w = e.offsetWidth; } e.hidden = !q; if (q) put(e, Math.max(e.w / 2 + 16, q[0] + e.w / 2 - 20), q[1]); }
    const s = live.find(x => x.r.id === (hover || state.run)), tip = tags.get("tip"), q = s && scene.spot(s.x, s.y, s.z + 2.6); tip.hidden = !q; if (q) { const o = orderOf.get(s.r.order), text = o ? `${esc(o.who)}, ${esc(nameOf(s.r.part))}${s.going ? ", leaving today" : s.ready ? ", ready" : ""}` : esc(nameOf(s.r.part)); if (tip.dataset.text !== text) tip.innerHTML = tip.dataset.text = text; put(tip, q[0], q[1]); }
  }
  // drag to look around, click a boat
  let hover = null, drag = null; const canvas = $("scene");
  const nearest = e => { const b = canvas.getBoundingClientRect(), x = e.clientX - b.left, y = e.clientY - b.top; let best = null, far = 34; for (const s of live) { const p = scene.spot(s.x, s.y, s.z); if (!p) continue; const d = Math.hypot(p[0] - x, (p[1] - y) * 1.3); if (d < far) { far = d; best = s.r.id; } } return best; };
  canvas.addEventListener("pointerdown", e => { drag = { x: e.clientX, y: e.clientY, far: 0 }; canvas.setPointerCapture(e.pointerId); canvas.classList.add("grab"); });
  canvas.addEventListener("pointermove", e => {
    const boat = state.screen === "order", cam = boat ? cams.boat : cams.floor;
    if (drag) { const dx = e.clientX - drag.x, dy = e.clientY - drag.y; drag.far += Math.abs(dx) + Math.abs(dy); drag.x = e.clientX; drag.y = e.clientY;
      if (boat) { cam.turn -= dx * .008; cam.tilt = Math.max(.05, Math.min(1.2, cam.tilt + dy * .005)); } else { cam.to[0] = Math.max(-46, Math.min(46, cam.to[0] - dx * cam.away / canvas.clientWidth * .55)); cam.tilt = Math.max(.2, Math.min(.9, cam.tilt + dy * .002)); } dirty = true; }
    else if (!boat) { const h = nearest(e); if (h !== hover) { hover = h; canvas.classList.toggle("over", !!h); dirty = true; } }
  });
  const drop = () => { drag = null; canvas.classList.remove("grab"); };
  canvas.addEventListener("pointerup", e => { const tap = drag && drag.far < 7; drop(); if (tap && state.screen === "floor") { const r = nearest(e); state.run = r; state.erg = null; refresh(); } }); canvas.addEventListener("pointercancel", drop);
  canvas.addEventListener("wheel", e => { const cam = state.screen === "order" ? cams.boat : cams.floor, k = Math.exp(e.deltaY * .001); cam.away = state.screen === "order" ? Math.max(7, Math.min(24, cam.away * k)) : Math.max(48, Math.min(165, cam.away * k)); dirty = true; e.preventDefault(); }, { passive: false });
  canvas.addEventListener("keydown", e => { const cam = state.screen === "order" ? cams.boat : cams.floor, k = { ArrowLeft: -1, ArrowRight: 1 }[e.key]; if (!k) return; if (state.screen === "order") cam.turn += k * .12; else cam.to[0] = Math.max(-46, Math.min(46, cam.to[0] + k * 5)); dirty = true; e.preventDefault(); });

  // -- screens --------------------------------------------------------------------------------------------------------
  const page = $("page"), stage = $("stage");
  const orderRow = (o, d, right, hot) => `<li><a href="#order-${o.id}"><span>${esc(o.who)}</span><span class="${hot ? "hot" : "soft"}">${right}</span><small>${esc(what(o))}, ${stageOf(o, d).say.toLowerCase()}</small></a></li>`;
  function floorPage(d) {
    const close = `<button class="close" type="button" data-close aria-label="Close">×</button>`;
    if (state.run) { const r = D.runs.find(x => x.id === state.run), o = orderOf.get(r.order), s = stand(r, d + REST), k = s && r.recipe.steps[s.step];
      return `<section class="today">${close}<h1>${esc(nameOf(r.part))}</h1><p>${s ? `${esc(k.work)}, in ${PLANT[r.recipe.plant]}.` : by(r.done, d) ? "Finished." : "Not started."}</p>
        <dl class="facts">${o ? `<dt>For</dt><dd>${esc(o.who)}</dd><dt>Wanted</dt><dd class="${isLate(o, d) ? "hot" : ""}">${short(o.wanted)}${isLate(o, d) ? ", late" : ""}</dd>` : `<dt>For</dt><dd>The shelf</dd>`}<dt>Started</dt><dd>${short(r.began)}</dd>${s ? `<dt>Due</dt><dd>${short(r.due)}</dd><dt>Crew</dt><dd>${r.crew[s.step].map(p => esc(personOf.get(p).name)).join(", ") || "Not set"}</dd>` : ""}<dt>Run</dt><dd>${r.id}</dd></dl>${o ? `<p style="margin-top:14px"><a href="#order-${o.id}">Open the order and see the boat</a></p>` : ""}</section>`; }
    if (state.erg) { const s = STOPS.find(x => x.id === state.erg), e = D.ergs.find(x => x.plant === s.plant && x.kind === s.kind), list = D.runs.map(r => ({ r, s: stand(r, d + REST) })).filter(x => x.s && stopOf(x.r.recipe.plant, x.s.erg.split("-")[1], x.r.isBoat).id === s.id);
      if (s.kind === "RACK") { const lines = RACKS[s.plant]; return `<section class="today">${close}<h1>Hulls on the shelf, ${PLANT[s.plant]}</h1><p>Hulls are welded at a steady pace all year, so the busy season has a head start.</p><ul>${lines.map(l => { const n = D.shelf[`SF-${l}-HULL/${s.plant}`].level[d]; return `<li><button type="button" data-part="SF-${l}-HULL/${s.plant}"><span>${esc(nameOf(`SF-${l}-HULL`))}</span><b>${n}</b></button></li>`; }).join("")}</ul></section>`; }
      return `<section class="today">${close}<h1>${stopName(s)}, ${PLANT[s.plant]}</h1><p>${esc(e.skill)}. ${many(e.spots, "spot")}, open ${e.hours} hours a day.</p><p class="soft">${esc(e.tools)}.</p><h2>${list.length ? "Here now" : "Nothing here today"}</h2><ul>${list.map(({ r, s }) => { const o = orderOf.get(r.order); return `<li><button type="button" data-run="${r.id}"><span>${o ? esc(o.who) : "For the shelf"}</span><span class="soft">${Math.round(s.part * 100)}%</span><small>${r.qty > 1 ? r.qty + " × " : ""}${esc(nameOf(r.part))}</small></button></li>`; }).join("")}</ul></section>`; }
    const seen = D.orders.filter(o => o.boats.length && o.ordered <= d && isOpen(o, d)), late = seen.filter(o => isLate(o, d)).sort((a, b) => a.wanted - b.wanted), soon = seen.filter(o => !isLate(o, d) && o.wanted <= d + 7).sort((a, b) => a.wanted - b.wanted), gone = D.orders.filter(o => o.boats.length && o.left === d);
    const thinParts = Object.keys(D.shelf).filter(k => D.shelf[k].source === "BUY").map(k => ({ k, ...shelfOn(k, d), c: coming(k, d)[0] })).filter(x => x.pace && x.left < 6).sort((a, b) => a.left - b.left).slice(0, 4);
    const head = late.length ? `${many(late.length, "boat order")} running late` : soon.length ? `${many(soon.length, "boat order")} due in the next week` : seen.length ? "Nothing is late today" : "A quiet day";
    return `<section class="today"><h1>${head}</h1>${late.length ? `<ul>${late.slice(0, 4).map(o => orderRow(o, d, many(d - o.wanted, "day"), true)).join("")}</ul>${late.length > 4 ? `<p><a href="#orders" data-orders="late">See all ${late.length}</a></p>` : ""}` : ""}
      ${gone.length ? `<h2>Leaving today</h2><ul>${gone.slice(0, 3).map(o => orderRow(o, d, usd(o.net))).join("")}</ul>` : ""}
      ${soon.length ? `<h2>Due this week</h2><ul>${soon.slice(0, late.length ? 3 : 5).map(o => orderRow(o, d, short(o.wanted))).join("")}</ul>` : ""}
      ${thinParts.length ? `<h2>Parts running low</h2><ul>${thinParts.map(x => { const [p, w] = x.k.split("/"); return `<li><button type="button" data-part="${x.k}"><span>${esc(nameOf(p))}</span><span class="hot">${x.have <= 0 ? "None left" : `${Math.max(1, Math.floor(x.left))} day${x.left < 2 ? "" : "s"}`}</span><small>${PLANT[w]}. ${x.c ? `${qty(x.c.qty)} ${UNIT[D.parts[p].unit]} due ${short(x.c.due)}` : "None on order"}</small></button></li>`; }).join("")}</ul>` : ""}
      <p><small>Click a boat to see whose it is. Between its first and last day, a boat's place is worked out from the hours each step takes.</small></p></section>`;
  }
  function ordersPage(d) {
    const seen = D.orders.filter(o => o.ordered <= d), sets = { open: seen.filter(o => o.boats.length && isOpen(o, d)).sort((a, b) => a.wanted - b.wanted), late: seen.filter(o => isLate(o, d)).sort((a, b) => a.wanted - b.wanted), owed: seen.filter(o => o.invoice && by(o.invoice[0], d) && !by(o.invoice[2], d)).sort((a, b) => a.invoice[0] - b.invoice[0]), gone: seen.filter(o => o.boats.length && by(o.left, d)).sort((a, b) => b.left - a.left), gear: seen.filter(o => !o.boats.length).sort((a, b) => b.ordered - a.ordered) };
    const names = { open: "Boats to deliver", late: "Late", owed: "Not paid yet", gone: "Delivered boats", gear: "Gear only" }, list = sets[state.orders], boats = sets.open.reduce((s, o) => s + o.boats.reduce((a, l) => a + l[1], 0), 0);
    return `<div class="wide"><h1>${many(boats, "boat")} to deliver${sets.late.length ? `, ${many(sets.late.length, "order")} late` : ", none late"}</h1><p class="lead">Every order written up by ${long(d)}. The bar shows how far each one has come: ordered, deposit, started, built, delivered, paid.</p>
      <div class="pick">${Object.entries(names).map(([k, n]) => `<button type="button" data-orders="${k}" aria-pressed="${k === state.orders}">${n} ${sets[k].length}</button>`).join("")}</div>
      ${list.length ? `<table><thead><tr><th>Customer</th><th class="hide">Order</th><th>${state.orders === "gone" ? "Delivered" : state.orders === "gear" ? "Ordered" : "Wanted"}</th><th>How far</th><th class="n hide">Total</th></tr></thead><tbody>${list.slice(0, state.shown).map(o => { const s = stageOf(o, d), late = isLate(o, d); return `<tr data-go="#order-${o.id}"><td><a href="#order-${o.id}">${esc(o.who)}</a><small>${esc(what(o))}</small></td><td class="hide">${o.id}<small>${esc(o.office)}</small></td><td class="${late ? "hot" : ""}">${short(state.orders === "gone" ? o.left : state.orders === "gear" ? o.ordered : o.wanted)}${late ? `<small class="hot">${many(d - o.wanted, "day")} late</small>` : ""}</td><td><span class="track">${s.on.map((x, i) => `<i class="${x ? (late && s.on.lastIndexOf(true) === i ? "late" : "on") : ""}"></i>`).join("")}</span><small>${s.say}</small></td><td class="n hide">${usd(o.net)}</td></tr>`; }).join("")}</tbody></table>${list.length > state.shown ? `<button class="more" type="button" data-more>Show ${Math.min(60, list.length - state.shown)} more</button>` : ""}` : `<p class="empty">None on ${long(d)}. Move the dial to another day.</p>`}</div>`;
  }
  function orderPage(d) {
    const o = orderOf.get(state.order), s = stageOf(o, d), r = o.runs[state.which || 0], boat = o.boats[state.boatLine || 0];
    const events = [[o.ordered, "Ordered", o.office], ...(o.deposit ? [[o.deposit[0], o.boats.length ? "Deposit paid" : "Paid in full", usd(o.deposit[1], 1)]] : []), ...o.runs.flatMap((x, i) => { const n = o.runs.length > 1 ? `Boat ${i + 1}: ` : ""; return [...(x.began != null ? [[x.began, n + "building started", `Run ${x.id}`]] : []), ...(x.done != null ? [[x.done, n + "passed its final check", x.hull ? `Hull number ${x.hull}` : ""]] : [])]; }), ...(o.left != null ? [[o.left, o.boats.length ? "Delivered" : "Sent", o.wanted < o.left && o.boats.length ? `${many(o.left - o.wanted, "day")} after the day wanted` : ""]] : []), ...(o.invoice ? [[o.invoice[0], "Invoiced", usd(o.invoice[1], 1) + (Math.abs(o.invoice[1] - o.net) > .005 ? " with sales tax" : "")]] : []), ...(o.invoice && o.invoice[2] != null ? [[o.invoice[2], "Paid", ""]] : [])].sort((a, b) => a[0] - b[0]);
    const cap = x => x.charAt(0).toUpperCase() + x.slice(1);
    const aside = `<h1>${esc(o.who)}</h1><p class="soft">${esc(o.town)}</p><dl class="facts"><dt>Now</dt><dd class="${isLate(o, d) ? "hot" : ""}">${o.ordered > d ? `Not ordered until ${short(o.ordered)}` : s.say}</dd><dt>Wanted</dt><dd>${short(o.wanted)}</dd><dt>Order</dt><dd>${o.id}, ${esc(o.office.toLowerCase())}</dd>${r && r.hull && by(r.done, d) ? `<dt>Hull number</dt><dd>${r.hull}</dd>` : ""}${o.limit && o.channel === "WHOLESALE" ? `<dt>Credit limit</dt><dd>${usd(o.limit)}</dd>` : ""}</dl>
      ${o.credit === "RELEASED" ? `<p class="soft" style="margin-top:8px">This order was held for a while because it went over the credit limit.</p>` : ""}
      <h2>What happened</h2><ol class="log">${events.map(([x, a, b]) => `<li><button type="button" data-day="${x}" class="${x > d ? "later" : ""}"><span>${short(x)}</span><span>${esc(cap(a))}${b ? `<small>${esc(b)}</small>` : ""}</span></button></li>`).join("")}</ol><small>Choose one to move the whole company to that day.</small>
      <h2>What they bought</h2><ul class="goods">${o.lines.map(l => { const p = picture(l[0]); return `<li>${p ? `<img src="${p}" alt="">` : "<i></i>"}<span>${l[1] > 1 ? l[1] + " × " : ""}${esc(nameOf(l[0]))}</span><span>${usd(l[2], l[2] % 1)}</span></li>`; }).join("")}${o.shipping ? `<li><i></i><span>Shipping</span><span>${usd(o.shipping, o.shipping % 1)}</span></li>` : ""}<li class="sum"><span></span><span>Total before tax</span><span>${usd(o.net, o.net % 1)}</span></li></ul>
      ${r ? `<h2>Who built it</h2><table><thead><tr><th>Step</th><th class="n">Planned</th><th class="n">Took</th></tr></thead><tbody>${r.recipe.steps.map((k, i) => `<tr><td>${esc(k.work)}<small>${by(r.done, d) ? r.crew[i].map(p => esc(personOf.get(p).name)).join(", ") : esc(ergOf.get(k.erg).name)}</small></td><td class="n">${qty(k.minutes / 60)} h</td><td class="n">${by(r.done, d) && r.minutes[i] != null ? qty(r.minutes[i] / 60) + " h" : "Not yet"}</td></tr>`).join("")}</tbody></table>
      <h2>What goes into it</h2><table><tbody>${r.recipe.takes.map(([p, q]) => `<tr><td>${esc(nameOf(p))}</td><td class="n">${qty(q)} ${UNIT[D.parts[p].unit]}</td></tr>`).join("")}</tbody></table>` : ""}`;
    if (!boat) return `<div class="wide" style="max-width:640px">${aside}</div>`;
    return `<div class="boat"><div class="view"><div class="what">${esc(nameOf(boat[0]))}<small id="buildsay"></small></div>${scene ? `<div class="steps"><button type="button" class="go" data-build="go">Watch it being built</button>${(isWood(o) ? WOOD_STEPS : STEPS).map(([n, b], i) => `<button type="button" data-build="${b}" data-step="${i}">${n}</button>`).join("")}</div>` : ""}</div><aside>${o.runs.length > 1 ? `<div class="pick" style="margin-top:0">${o.runs.map((_, i) => `<button type="button" data-which="${i}" aria-pressed="${i === (state.which || 0)}">Boat ${i + 1}</button>`).join("")}</div>` : ""}${aside}</aside></div>`;
  }
  function tellBuild() { const k = stepAt(state.build); if ($("buildsay")) $("buildsay").textContent = (isWood(orderOf.get(state.order)) ? WOOD_SAY : BUILD_SAY)[k]; for (const b of page.querySelectorAll("[data-step]")) b.setAttribute("aria-pressed", +b.dataset.step === k); }
  function curve(level, d, w, h, whole) { const most = Math.max(...level, 1e-9), X = i => i / (DAYS - 1) * w, Y = v => h - 2 - v / most * (h - 5), path = (a, b) => { let s = `M${X(a).toFixed(1)} ${Y(level[a]).toFixed(1)}`; for (let i = a + 1; i <= b; i++) if (level[i] !== level[i - 1]) s += `H${X(i).toFixed(1)}V${Y(level[i]).toFixed(1)}`; return s + `H${X(b).toFixed(1)}`; }; return `${whole ? `<path d="${path(0, DAYS - 1)}" fill="none" stroke="var(--line)" stroke-width="1.5"/>` : ""}<path d="${path(0, d)}V${h - 1}H0Z" fill="var(--water)" opacity=".28"/><path d="${path(0, d)}" fill="none" stroke="var(--leaf)" stroke-width="2"/><circle cx="${X(d)}" cy="${Y(level[d])}" r="3.4" fill="var(--flag)"/>`; }
  function shelfPage(d) {
    const keys = Object.keys(D.shelf).filter(k => k.endsWith(state.plant) && !k.startsWith("FG-")), kinds = [["PART", "To build with"], ["MADEPART", "Made here"], ["PRODUCT", "Options we make"], ["GOODS", "To resell"]];
    if (!keys.includes(state.part)) state.part = keys.map(k => [k, shelfOn(k, d).left]).sort((a, b) => a[1] - b[1])[0][0];
    const worth = keys.reduce((s, k) => s + D.shelf[k].level[d] * D.shelf[k].cost, 0), low = keys.filter(k => D.shelf[k].source === "BUY" && shelfOn(k, d).left < 6).length, left = x => D.shelf[x.k].source === "ORDER" ? "Bought for each order" : x.left === Infinity ? "Not used lately" : x.have <= 0 ? "None left" : x.left > 90 ? "Over 90 days" : many(Math.floor(x.left), "day");
    const rows = kinds.map(([kind, n]) => { const mine = keys.filter(k => D.parts[k.split("/")[0]].kind === kind).map(k => ({ k, ...shelfOn(k, d) })).sort((a, b) => a.left - b.left); return mine.length ? `<tr><th colspan="5"><h2>${n}</h2></th></tr>${mine.map(x => { const p = x.k.split("/")[0], c = coming(x.k, d)[0]; return `<tr data-part="${x.k}" aria-selected="${x.k === state.part}"><td><a href="#shelf" data-part="${x.k}">${esc(nameOf(p))}</a></td><td class="n">${qty(x.have)} ${UNIT[D.parts[p].unit]}</td><td class="hide"><svg class="spark" viewBox="0 0 130 30" aria-hidden="true">${curve(D.shelf[x.k].level, d, 130, 30)}</svg></td><td class="${x.left < 6 ? "hot" : ""}">${left(x)}</td><td class="hide">${c ? `${qty(c.qty)} on ${short(c.due)}` : ""}</td></tr>`; }).join("")}` : ""; }).join("");
    const [p, w] = state.part.split("/"), s = D.shelf[state.part], x = { k: state.part, ...shelfOn(state.part, d) }, c = coming(state.part, d), into = Object.values(D.recipes).filter(r => r.plant === w).flatMap(r => r.takes.filter(t => t[0] === p).map(t => [r.part, t[1]])), img = picture(p);
    return `<div class="wide"><h1>${low ? `${many(low, "bought part")} will run out within 6 days` : "No bought part will run out this week"}</h1><p class="lead">What ${PLANT[state.plant]} has on ${long(d)}, worth ${usd(worth)} at cost. Days left are at the pace of the last four weeks, before anything on order comes in.</p><div class="pick">${Object.entries(PLANT).map(([k, n]) => `<button type="button" data-plant="${k}" aria-pressed="${k === state.plant}">${n}</button>`).join("")}</div>
      <div class="split"><table><thead><tr><th>Part</th><th class="n">On the shelf</th><th class="hide">Since January</th><th>Lasts</th><th class="hide">Next delivery</th></tr></thead><tbody>${rows}</tbody></table>
      <aside>${img ? `<img src="${img}" alt="">` : ""}<h2>${esc(nameOf(p))}</h2><p class="soft">${p}, ${PLANT[w]}</p><svg class="chart" viewBox="0 0 400 170" preserveAspectRatio="none" aria-hidden="true">${curve(s.level, d, 400, 170, true)}</svg><small>The whole year, with ${short(d)} marked.</small>
      <dl class="facts"><dt>On the shelf</dt><dd>${qty(x.have)} ${UNIT[D.parts[p].unit]}</dd><dt>Lasts</dt><dd>${left(x)}</dd><dt>Costs us</dt><dd>${usd(s.cost, 1)} each${UNIT[D.parts[p].unit] ? " " + UNIT[D.parts[p].unit] : ""}</dd><dt>Comes from</dt><dd>${{ BUY: "A supplier", MAKE: "Our own shop", TRUCK: "Medford, by truck" }[s.source]}</dd></dl>
      ${c.length ? `<h2 style="margin-top:20px">On order</h2><ul class="goods">${c.slice(0, 4).map(y => `<li style="grid-template-columns:1fr auto"><span>${esc(y.from)}<br><small>Purchase ${y.id}</small></span><span>${qty(y.qty)} ${UNIT[D.parts[p].unit]}, ${short(y.due)}</span></li>`).join("")}</ul>` : ""}${into.length ? `<h2 style="margin-top:20px">Goes into</h2><ul class="goods">${into.map(([m, q]) => `<li style="grid-template-columns:1fr auto"><span>${esc(nameOf(m))}</span><span>${qty(q)} ${UNIT[D.parts[p].unit]}</span></li>`).join("")}</ul>` : ""}</aside></div></div>`;
  }
  const PEOPLE = ["Pay for hours worked", "Paid days off", "Payroll taxes and required insurance", "Health insurance"], GOODS = ["Cost of what we sold", "Paid above or below the planned part price", "Built above or below the planned cost", "Wages already counted in the boats"], SHOP = costs.filter(n => !PEOPLE.includes(n) && !GOODS.includes(n));
  function flow(d) {                                                  // sales come in on the left and split like a river
    const slim = MOBILE.matches, sales = total(BOOK.income, d), out = [["Parts, motors and trailers", total(GOODS, d), "#5c8a8c"], ["The people who work here", total(PEOPLE, d), "#1f5a49"], [slim ? "Rent and shop costs" : "Rent, power and running the shop", total(SHOP, d), "#7c8f7a"]], kept = profitOn(d), W = slim ? 360 : 1100, H = 440, x1_ = slim ? 62 : 330, x2_ = slim ? 142 : 720, tx = slim ? 156 : 756, all = Math.max(sales, out.reduce((s, x) => s + x[1], 0), 1), k = (H - 130) / all, short_ = kept < -.5;
    if (kept > .5) out.push(["Left for the owners", kept, "#b8430f"]);
    let y0 = 20 + (all - sales) * k * .5, y1 = 6, s = "", low = H; const band = (x0, a, x1, b, h, c) => { const m = (x0 + x1) / 2; return `<path d="M${x0} ${a}C${m} ${a} ${m} ${b} ${x1} ${b}V${b + h}C${m} ${b + h} ${m} ${a + h} ${x0} ${a + h}Z" fill="${c}"/>`; };
    let a = y0; const gap = 100 / Math.max(1, out.length - 1);
    if (short_) { const h = -kept * k; s += band(0, y0 + sales * k + 26, x1_, y0 + sales * k, h, "#b8430f"); }
    s += `<rect x="0" y="${y0}" width="${x1_ + 1}" height="${sales * k}" fill="#7fb0ae"/>`;
    for (const [n, v, c] of out) { const h = Math.max(0, v * k); s += band(x1_, a, x2_, y1, h, c) + `<rect x="${x2_ - 1}" y="${y1}" width="${slim ? 6 : 22}" height="${h}" fill="${c}"/><text x="${tx}" y="${Math.max(y1 + h / 2 - 2, 17)}" class="big">${usd(v)}</text><text x="${tx}" y="${Math.max(y1 + h / 2 + 18, 37)}">${n}${sales > 0 && !slim ? `, ${Math.round(v / sales * 100)}¢ of each dollar` : ""}</text>`; a += h; y1 += h + gap; }
    s += sales * k > 60 && !slim ? `<text x="18" y="${y0 + sales * k / 2}" class="big" style="fill:#0f2a24">${usd(sales)}</text><text x="18" y="${y0 + sales * k / 2 + 21}" style="fill:#0f2a24">from customers</text>` : `<text x="0" y="${slim ? H - 6 : Math.max(14, y0 - 6)}">${usd(sales)} from customers</text>`;
    if (short_) { const h = -kept * k, y = y0 + sales * k + 26, inside = h > 60 && !slim; s += `<text x="${inside ? 18 : 0}" y="${inside ? y + h / 2 + 4 : y + h + 24}" class="big${inside ? " on" : ""}">${usd(-kept)}${inside ? `</text><text x="18" y="${y + h / 2 + 25}" class="on">` : " "}short, from savings</text>`; low = Math.max(low, y + h + (inside ? 8 : 32)); }
    return `<svg class="flow" viewBox="0 0 ${W} ${Math.ceil(low)}" role="img" aria-label="${usd(sales)} of sales: ${out.map(x => `${usd(x[1])} ${x[0].toLowerCase()}`).join(", ")}">${s}</svg>`;
  }
  function moneyPage(d) {
    const p = profitOn(d), months = Array.from({ length: 12 }, (_, m) => { const a = Math.round((new Date(D.year, m, 1) - new Date(D.year, 0, 1)) / 864e5), b = Math.round((new Date(D.year, m + 1, 1) - new Date(D.year, 0, 1)) / 864e5) - 1; return a > d ? null : profitOn(Math.min(b, d)) - profitOn(a - 1); }), size = Math.max(...months.map(x => Math.abs(x || 0)), 1);
    const list = (names, cls) => { const v = names.map(n => [n, sums[n][d]]).filter(x => Math.abs(x[1]) > .5).sort((a, b) => b[1] - a[1]), most = Math.max(total(BOOK.own, d), 1); return `<div class="bars">${v.map(([n, x]) => `<div class="${cls}"><span>${esc(n)}</span><span>${usd(x)}</span><i style="width:${Math.max(0, x / most * 100)}%"></i></div>`).join("")}`; };
    const own = total(BOOK.own, d), owe = total(BOOK.owe, d), slim = MOBILE.matches, w = slim ? 360 : 1100, bar = w / 12, pad = slim ? 1 : 6;
    return `<div class="wide"><h1>${p >= 0 ? `The company has earned ${usd(p)} this year` : `The company is ${usd(-p)} behind this year`}</h1><p class="lead">Where each dollar went, from January 1 to ${long(d)}. Pay, rent and other monthly bills are booked on their own days, so the figures move in steps.</p>${flow(d)}
      <h2 style="margin-top:30px">Month by month${MOBILE.matches ? ", in thousands" : ""}</h2><svg class="flow" style="height:auto;margin-top:6px" viewBox="0 0 ${w} 210" role="img" aria-label="Profit by month">${months.map((v, m) => { const x = m * bar, h = Math.abs(v || 0) / size * 78, name = new Date(D.year, m, 1).toLocaleDateString("en-US", { month: slim ? "narrow" : "short" }); return `<text x="${x + pad}" y="206">${name}</text>${v == null ? "" : `<rect x="${x + pad}" y="${v >= 0 ? 100 - h : 100}" width="${bar - (slim ? 4 : 14)}" height="${Math.max(1, h)}" fill="var(--${v >= 0 ? "leaf" : "flag"})"/><text x="${x + pad}" y="${v >= 0 ? 93 - h : 118 + h}">${v < 0 ? "-" : ""}${slim ? "" : "$"}${Math.round(Math.abs(v) / 1000)}${slim ? "" : "k"}</text>`}`; }).join("")}<line x1="0" x2="${w}" y1="100" y2="100" stroke="var(--ink)"/></svg>
      <div class="pair"><section><h2>What the company has</h2>${list(BOOK.own, "own")}<div class="total"><span>In all</span><span>${usd(own)}</span></div></div></section><section><h2>Whose it is</h2>${list(BOOK.owe, "owe")}<div class="own"><span>The owners' share</span><span>${usd(own - owe)}</span><i style="width:${Math.max(0, (own - owe) / own * 100)}%"></i></div><div class="total"><span>In all</span><span>${usd(own)}</span></div></div></section></div></div>`;
  }
  function crewPage(d) {
    const at = new Map(); for (const r of D.runs) { const s = stand(r, d + REST); if (s) for (const p of r.crew[s.step] || []) (at.get(p) || at.set(p, []).get(p)).push([r, s]); }
    const here = D.people.filter(p => p.first <= d && (p.last == null || p.last >= d)), working = here.filter(p => p.worked.has(d)), KIND = { CUT: "cutting", WELD: "welding", SEAT: "seats", WOOD: "wooden boats", COAT: "coating", FIT: "fitting", CHECK: "checking", TEST: "water test" };
    const weeks = p => { const a = Array(53).fill(0); for (const [x, h] of p.hours) if (x <= d) a[x / 7 | 0] += h; return `<svg viewBox="0 0 318 34" preserveAspectRatio="none" role="img" aria-label="Hours each week this year">${a.map((h, i) => h ? `<rect x="${i * 6}" y="${34 - h / 56 * 32}" width="4.6" height="${h / 56 * 32}" fill="var(--${h > 40.01 ? "flag" : "leaf"})"/>` : "").join("")}<line x1="0" x2="318" y1="${34 - 40 / 56 * 32}" y2="${34 - 40 / 56 * 32}" stroke="var(--line)"/></svg>`; };
    const row = p => { const h = p.worked.get(d), jobs = h ? (at.get(p.id) || []) : []; return `<div class="person"><div><h3>${esc(p.name)}</h3><small>${esc(p.job)}</small></div><div class="${h ? "" : "off"}">${h ? `${qty(h)} hours today` : p.offDays.has(d) ? "Day off" : "Not at work today"}${jobs.length ? `<br><small>${jobs.slice(0, 2).map(([r, s]) => { const o = orderOf.get(r.order); return `${esc(r.recipe.steps[s.step].work)}${o ? ` for <a href="#order-${o.id}">${esc(o.who)}</a>` : ", for the shelf"}`; }).join("<br>")}</small>` : p.skills.length ? `<br><small>Can do ${p.skills.filter(k => k[1] <= d).map(k => KIND[k[0]] || k[0].toLowerCase()).join(", ")}</small>` : ""}</div>${weeks(p)}</div>`; };
    const groups = [["Medford", here.filter(p => p.plant === "1000")], ["Portland", here.filter(p => p.plant === "1100")], ["Office", here.filter(p => !p.plant)]];
    return `<div class="wide crew"><h1>${working.length ? `${working.length} of ${here.length} people are at work` : "The shop is closed today"}</h1><p class="lead">The bars are hours a week, and turn orange above 40. You are looking as the general manager: a time card is seen by the person, their boss, the controller and the general manager. Nobody's pay is on these screens.</p>${groups.map(([n, l]) => l.length ? `<h2>${n}</h2>${l.map(row).join("")}` : "").join("")}<p style="margin-top:18px"><small>Who is on which job is worked out from the hours each step takes. The days worked come from the time cards.</small></p></div>`;
  }
  const PAGES = { floor: floorPage, orders: ordersPage, order: orderPage, shelf: shelfPage, money: moneyPage, crew: crewPage };

  // -- putting it together --------------------------------------------------------------------------------------------
  let drawn = "";
  function refresh(playing) {
    const d = today(); lastDay = d; $("day").value = d; $("day").setAttribute("aria-valuetext", long(d)); $("date").textContent = long(d);
    const n = leaving[d]; $("said").textContent = n ? `${many(n, "boat")} leaving` : `${many(inShop[d], "boat")} in the shop`;
    $("play").setAttribute("aria-label", state.playing ? "Pause" : "Play the year"); $("play").firstElementChild.innerHTML = state.playing ? '<path d="M6 4h4v16H6zM14 4h4v16h-4z"/>' : '<path d="M7 4l13 8-13 8z"/>';
    const key = state.screen + state.order, top = key === drawn ? page.scrollTop : 0, inner = key === drawn && page.querySelector(".today")?.scrollTop, focus = document.activeElement, mark = focus && page.contains(focus) && ["data-orders", "data-plant", "data-build", "data-which", "data-day", "data-part", "data-run"].map(a => focus.hasAttribute(a) && `[${a}="${focus.getAttribute(a)}"]`).find(Boolean);
    if (state.screen === "order" && key !== drawn) { state.which = 0; auto = null; } if (state.screen === "order" && auto == null && !(key === drawn && state.held)) { const o = orderOf.get(state.order); state.build = buildOn(o, o.runs[state.which || 0], d); if (key !== drawn) state.held = false; }
    if (page.contains(stage)) $("main").prepend(stage);
    page.innerHTML = PAGES[state.screen](d); drawn = key; page.scrollTop = top; if (inner) page.querySelector(".today").scrollTop = inner; if (mark) page.querySelector(mark)?.focus({ preventScroll: true });
    const view = page.querySelector(".view"); if (view) { view.prepend(stage); tellBuild(); } stage.hidden = !(state.screen === "floor" || view); $("labels").hidden = state.screen !== "floor";
    moveDial(); dirty = true;
  }
  function route() {
    const h = location.hash.slice(1), m = /^order-(\d+)$/.exec(h), was = state.screen + state.order;
    if (m && orderOf.has(+m[1])) { state.screen = "order"; state.order = +m[1]; } else { state.screen = PAGES[h] && h !== "order" ? h : "floor"; state.order = null; }
    if (was !== state.screen + state.order) { state.held = false; if (state.screen === "floor") jump = true; if (MOBILE.matches) scrollTo(0, 0); }
    document.body.className = state.screen; for (const a of document.querySelectorAll("nav a")) { if (a.hash === "#" + (state.screen === "order" ? "orders" : state.screen)) a.setAttribute("aria-current", "page"); else a.removeAttribute("aria-current"); }
    refresh();
  }
  addEventListener("hashchange", route);
  page.addEventListener("click", e => {
    const b = e.target.closest("[data-close],[data-run],[data-part],[data-orders],[data-more],[data-plant],[data-day],[data-build],[data-which],[data-go]"); if (!b) return; const x = b.dataset;
    if ("close" in x) state.run = state.erg = null; else if (x.run) { state.run = +x.run; state.erg = null; }
    else if (x.part) { e.preventDefault(); state.part = x.part; state.plant = x.part.split("/")[1]; if (state.screen !== "shelf") { location.hash = "shelf"; return; } if (MOBILE.matches) page.querySelector(".split").scrollIntoView(); }
    else if (x.orders) { state.orders = x.orders; state.shown = 60; if (b.tagName === "A") return; } else if ("more" in x) state.shown += 60; else if (x.plant) { state.plant = x.plant; state.part = null; }
    else if (x.day) { state.held = false; auto = null; setDay(+x.day); return; } else if (x.which) { state.which = +x.which; state.held = false; auto = null; }
    else if (x.build) { state.held = true; if (x.build === "go") { if (calm.matches) state.build = 6; else auto = state.build = 0; } else { auto = null; state.build = +x.build; } tellBuild(); dirty = true; return; }
    else if (x.go) { if (!e.target.closest("a")) location.hash = x.go; return; }
    refresh();
  });
  $("day").addEventListener("input", e => setDay(+e.target.value));
  $("play").addEventListener("click", () => { state.playing = !state.playing; if (state.playing && today() >= DAYS - 1) { state.t = REST; jump = true; } if (!state.playing) state.t = today() + REST; state.held = false; refresh(); });
  // find
  const q = $("q"), found = $("found");
  function search() {
    const s = q.value.trim().toLowerCase(); if (s.length < 2) { found.hidden = true; return; }
    const hits = []; for (const o of D.orders) { if (hits.length > 7) break; const hull = o.runs.find(r => r.hull && r.hull.toLowerCase().includes(s)); if (String(o.id) === s || o.who.toLowerCase().includes(s) || hull) hits.push(`<li><a href="#order-${o.id}">${esc(o.who)}<small>Order ${o.id}, ${short(o.ordered)}, ${esc(what(o))}${hull ? `, hull ${hull.hull}` : ""}</small></a></li>`); }
    for (const k of Object.keys(D.shelf)) { if (hits.length > 11) break; const [p, w] = k.split("/"); if (!p.startsWith("FG-") && (nameOf(p).toLowerCase().includes(s) || p.toLowerCase().includes(s))) hits.push(`<li><a href="#shelf" data-key="${k}">${esc(nameOf(p))}<small>Part ${p}, ${PLANT[w]}</small></a></li>`); }
    found.innerHTML = hits.join("") || "<li><p>Nothing found. Try a last name, an order number or a part.</p></li>"; found.hidden = false;
  }
  q.addEventListener("input", search); q.addEventListener("focus", search); $("find").addEventListener("submit", e => { e.preventDefault(); found.querySelector("a")?.click(); });
  found.addEventListener("click", e => { const a = e.target.closest("a"); if (!a) return; if (a.dataset.key) { state.part = a.dataset.key; state.plant = a.dataset.key.split("/")[1]; if (state.screen === "shelf") refresh(); } found.hidden = true; q.value = ""; q.blur(); });
  document.addEventListener("pointerdown", e => { if (!$("find").contains(e.target)) found.hidden = true; }); addEventListener("keydown", e => { if (e.key === "Escape") { found.hidden = true; if (state.run || state.erg) { state.run = state.erg = null; refresh(); } } });
  new ResizeObserver(() => { drawDial(); dirty = true; }).observe($("river")); new ResizeObserver(() => { dirty = true; }).observe($("scene")); new MutationObserver(() => { dirty = true; }).observe(document.documentElement, { attributes: true }); matchMedia("(prefers-color-scheme: dark)").addEventListener("change", () => { dirty = true; });
  $("scene").addEventListener("webglcontextlost", e => { e.preventDefault(); }); $("scene").addEventListener("webglcontextrestored", () => location.reload());
  document.fonts?.ready.then(() => { for (const b of tags.values()) b.dataset.text = ""; dirty = true; });
  window.PSAP = { state, setDay, profitOn, today, cams };              // for the checks
  $("read").textContent = `Read from ${D.read} of the company's x64base tables when this page was made. It is a saved copy: work done in the app does not show here.`;
  window.claude?.hot?.snapshot(() => ({ t: state.t }));
  const start = d => { if (d?.t) state.t = d.t; route(); requestAnimationFrame(frame); };
  window.claude?.hot?.ready ? window.claude.hot.ready(start) : start(window.claude?.hot?.data);
}
