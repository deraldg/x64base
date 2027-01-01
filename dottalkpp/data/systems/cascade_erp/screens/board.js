// The first pages of the year: a board where each order moves from taken to paid, and the shelf of every item by day. app.js calls these. Status: review-needed.
"use strict";
window.CASCADE_PAGES = ({ D, O, state, at, esc, usd, sum, short, long, show, owed, DAYS, main, $ }) => {
  const money = n => "$" + Math.round(n).toLocaleString("en-US"), many = (n, one, more) => `${n.toLocaleString("en-US")} ${n === 1 ? one : more || one + "s"}`, MANY = 5;
  const workdays = (a, b) => { let n = 0; for (let d = a + 1; d <= b; d++) { const w = new Date(Date.parse(D.ends) - (DAYS - 1 - d) * 864e5).getUTCDay(); if (w && w < 6) n++; } return n; };

  // -- where each order is on each day --------------------------------------------------------------------------------
  const COLS = [{ id: "fill", name: "To fill", wide: 3 }, { id: "shop", name: "In the shop", wide: 2 }, { id: "pack", name: "Packed", wide: 1 }, { id: "paid", name: "Shipped, waiting for the money", wide: 4 }];
  const GONE = new Set(["SHIPPED", "INVOICED", "CLOSED"]);
  function place(o, d) {
    const s = o.stands(d); if (!s || s === "CANCELLED") return null;
    if (GONE.has(s)) return s === "CLOSED" ? null : "paid";
    if (o.works.some(w => w.start && at(w.start) <= d && !(w.completed && at(w.completed) <= d))) return "shop";
    return s === "PICKING" && !o.ships.some(x => at(x.day) <= d) ? "pack" : "fill";
  }
  const filling = (o, d) => { const p = place(o, d); return p && p !== "paid"; };
  const lateBy = (o, d) => { const p = place(o, d); return !p ? 0 : p === "paid" ? Math.max(0, ...o.invoices.filter(i => at(i.day) <= d && o.owes(d) > .005).map(i => d - at(i.due))) : Math.max(0, d - at(o.wanted)); };
  const word = (o, d) => { const late = lateBy(o, d), n = `${late} ${late === 1 ? "day" : "days"} late`; if (late) return n; if (o.stands(d) === "NEW" && d > o.at + 4) return "on hold"; return o.ships.some(x => at(x.day) <= d) && place(o, d) !== "paid" ? "part sent" : money(o.total); };
  // A slip keeps its place in a column until it moves on, so the only thing that moves is news. Worked out once, so the dial can jump to any day.
  const SPOTS = [], tall = {}; { const held = {}; for (const c of COLS) { held[c.id] = []; tall[c.id] = 0; }
    for (let d = 0; d < DAYS; d++) { const now = new Map(O.map(o => [o.id, place(o, d)])), day = new Map();
      for (const c of COLS) { const h = held[c.id]; h.forEach((id, i) => { if (id && now.get(id) !== c.id) h[i] = null; });
        for (const o of O) if (now.get(o.id) === c.id && !h.includes(o.id)) { let i = h.indexOf(null); if (i < 0) i = h.length; h[i] = o.id; }
        h.forEach((id, i) => { if (id) { day.set(id, [c.id, i]); tall[c.id] = Math.max(tall[c.id], i + 1); } }); }
      SPOTS.push(day); } }
  const late = Array.from({ length: DAYS }, (_, d) => O.filter(o => filling(o, d) && lateBy(o, d)).length);

  // -- what happened on a day -----------------------------------------------------------------------------------------
  const EVENTS = Array.from({ length: DAYS }, () => ({ taken: [], sent: [], money: [], goods: [], made: [] }));
  for (const o of O) { EVENTS[o.at].taken.push(o); for (const s of o.ships) EVENTS[at(s.day)].sent.push([o, s]); for (const i of o.invoices) for (const p of i.payments) EVENTS[at(p.day)].money.push([o, p]); }
  for (const s of D.stock) for (const [paper, , due, qty, from, came] of s.coming) for (const [day, good, bad] of came) { const shop = paper.startsWith("WO"); EVENTS[at(day)][shop ? "made" : "goods"].push({ s, due: at(due), d: at(day), good, bad, from }); }
  const names = list => { const n = [...new Set(list)]; return n.length > 3 ? `${n.slice(0, 2).join(", ")} and ${n.length - 2} more` : n.length > 1 ? `${n.slice(0, -1).join(", ")} and ${n.at(-1)}` : n[0]; };
  const thing = s => s.item.replace(/^Precision (Drive Unit|Valve) |^Rotary Pump /, "");
  function happened(d) {
    const e = EVENTS[d], none = `<span class="soft">Nothing</span>`, who = o => o.customer;
    const goods = e.goods.map(g => { const days = workdays(g.due, g.d); return `${g.good} \u00d7 ${esc(thing(g.s))}${days > 4 ? `, <span class="hot">${days} workdays late</span>` : ""}${g.bad ? `, <span class="hot">${g.bad} turned away</span>` : ""}`; });
    return [["Orders taken", e.taken.length ? `${many(e.taken.length, "order")} for ${money(sum(e.taken, o => o.total))}, from ${esc(names(e.taken.map(who)))}` : none],
      ["Goods in", goods.join("; ") || none], ["Made", e.made.map(m => `${m.good} \u00d7 ${esc(thing(m.s))}`).join("; ") || none],
      ["Sent", e.sent.length ? `${many(e.sent.length, "shipment")} to ${esc(names(e.sent.map(x => who(x[0]))))}` : none],
      ["Money in", e.money.length ? `${money(sum(e.money, x => x[1].amount))} from ${esc(names(e.money.map(x => who(x[0]))))}` : none]].map(([k, v]) => `<dt>${k}</dt><dd>${v}</dd>`).join("");
  }

  // -- the board ------------------------------------------------------------------------------------------------------
  const first = late.indexOf(Math.max(...late)), marks = late.flatMap((n, d) => n > MANY ? [d] : []); let slips = new Map(), spot = () => [0, 0], out = 0;
  const orders = {
    name: "Orders", first, marks, many: MANY,
    draw: () => `<h1 id="head"></h1><p class="lead" id="news"></p><div class="sheet"><div id="board">${COLS.map(c => `<div class="col" data-col="${c.id}"><h2>${c.name}</h2><p class="soft"></p></div>`).join("")}</div></div><h2 class="then">On <span id="that"></span></h2><dl class="facts day" id="happened"></dl>`,
    ready() { slips = new Map(O.map(o => { const a = document.createElement("a"); a.className = "slip off"; a.href = `#order-${o.id}`; a.innerHTML = `<b>${esc(o.customer.split(" ").slice(0, /^(Blue|Field)/.test(o.customer) ? 2 : 1).join(" "))}</b><span></span>`; $("board").append(a); return [o.id, a]; })); this.size(); },
    size() { // columns side by side on a wide screen, one under the other on a phone
      const board = $("board"); if (!board) return; const W = board.clientWidth, slim = W < 760, gap = slim ? 4 : 5, head = slim ? 58 : 74, h = slim ? 38 : 44, heads = board.querySelectorAll(".col");
      board.classList.toggle("slim", slim); const box = {}; let H = 0;
      if (slim) { const per = Math.floor((W + gap) / 76), w = (W + gap) / per - gap; for (const [i, c] of COLS.entries()) { box[c.id] = { x: 0, y: H + head, per, w }; heads[i].style.cssText = `left:0;top:${H}px;width:100%`; H += head + Math.ceil(tall[c.id] / per) * (h + gap) + 14; } }
      else { const lane = 22, units = sum(COLS, c => c.wide), w = (W - lane * (COLS.length + 1)) / units - gap; let x = lane; for (const [i, c] of COLS.entries()) { const wide = c.wide * (w + gap); box[c.id] = { x, y: head, per: c.wide, w }; heads[i].style.cssText = `left:${x}px;top:0;width:${wide - gap}px`; H = Math.max(H, head + Math.ceil(tall[c.id] / c.wide) * (h + gap)); x += wide + lane; } H += 16; }
      board.style.height = H + "px"; out = W; spot = (col, i) => { const b = box[col]; return [b.x + i % b.per * (b.w + gap), b.y + Math.floor(i / b.per) * (h + gap), b.w]; };
      for (const a of slips.values()) a.style.height = h + "px"; board.classList.add("still"); this.tell(Math.floor(state.t)); board.offsetWidth; board.classList.remove("still");
    },
    tell(d) {
      const day = SPOTS[d], open = O.filter(o => filling(o, d)), n = late[d], due = sum(O, o => o.invoices.some(i => at(i.day) <= d && at(i.due) < d) ? o.owes(d) : 0);
      $("head").textContent = open.length ? `${many(open.length, "order")} to fill${n ? `, ${n === open.length ? "all" : n} of them late` : ""}` : "No orders to fill";
      $("news").innerHTML = `Customers owe ${money(owed[d])}${due > .5 ? `, <span class="hot">${money(due)} of it past due</span>` : ""}. Each slip is one order: press play and watch them cross, or choose one to follow it.`;
      for (const o of O) { const a = slips.get(o.id), s = day.get(o.id), was = !a.classList.contains("off");
        if (s) { const [x, y, w] = spot(...s); a.style.width = w + "px"; a.style.transform = `translate(${x}px, ${y}px)`; a.lastChild.textContent = word(o, d); a.classList.toggle("bad", lateBy(o, d) > 0); a.classList.remove("off"); a.tabIndex = 0; a.title = `${o.no}, ${o.customer}, ${money(o.total)}, wanted ${short(at(o.wanted))}`; }
        else { if (was || !a.style.transform) { const [x, y] = spot(o.at > d ? "fill" : "paid", 0); a.style.transform = was && o.at <= d ? `${a.style.transform.split(" scale")[0]} scale(.7)` : `translate(${x - 30}px, ${y}px)`; } a.classList.add("off"); a.tabIndex = -1; } }
      for (const c of COLS) { const here = O.filter(o => day.get(o.id)?.[0] === c.id); main.querySelector(`[data-col=${c.id}] p`).textContent = here.length ? `${here.length}, ${money(sum(here, o => c.id === "paid" ? o.owes(d) || o.total : o.total))}` : "None"; }
      $("that").textContent = long(d); $("happened").innerHTML = happened(d);
    },
  };

  // -- the shelf ------------------------------------------------------------------------------------------------------
  const KIND = { FINISHED: "We sell it", WIP: "We make it", RAW: "We buy it", MRO: "We buy it" };
  const S = D.stock.map(s => { const hand = Array(DAYS).fill(0), used = Array(DAYS).fill(0); for (const [day, q] of s.moves) { hand[at(day)] += q; if (q < 0) used[at(day)] -= q; } for (let d = 1; d < DAYS; d++) hand[d] += hand[d - 1];
    return { ...s, hand, used, most: Math.max(...hand), coming: s.coming.map(([paper, made, due, qty, from, came]) => ({ paper, made: at(made), due: at(due), qty, from, came: came.map(([d, good]) => [at(d), good]) })) }; });
  function look(s, d) { // how long it lasts at the pace of the last 30 days, and what is on its way
    const pace = sum(s.used.slice(Math.max(0, d - 29), d + 1), x => x) / Math.min(30, d + 1), days = pace ? s.hand[d] / pace : Infinity;
    const open = s.coming.map(c => ({ ...c, left: c.qty - sum(c.came.filter(x => x[0] <= d), x => x[1]) })).filter(c => c.made <= d && c.left > 0 && (c.came.length ? c.came.at(-1)[0] > d : true)).sort((a, b) => a.due - b.due);
    return { days, open, coming: sum(open, c => c.left), next: open[0], short: !s.hand[d] || s.kind !== "MRO" && days < (open[0] && open[0].due > d ? open[0].due - d : 5) };
  }
  const stock = {
    name: "Stock",
    draw: () => `<h1 id="head"></h1><p class="lead">What is on the shelf of each item, by day. The dashed line is the level where we order or make more.</p><div class="sheet"><div id="shelf">${S.map((s, i) => `<div class="item" data-i="${i}"><div><b>${esc(thing(s))}</b><small>${s.kind === "FINISHED" ? "" : `${esc(s.sku)}. `}${KIND[s.kind]}</small></div><div class="year"><svg preserveAspectRatio="none" aria-hidden="true"></svg><i></i></div><div class="n"><strong></strong></div><div class="lasts"></div></div>`).join("")}</div></div>`,
    ready() {
      for (const e of main.querySelectorAll(".item")) { const s = S[+e.dataset.i], top = Math.max(s.most, s.least) * 1.05, y = q => (100 - q / top * 100).toFixed(1); let p = "M0 100"; s.hand.forEach((q, d) => { p += `V${y(q)}H${d + 1}`; });
        const svg = e.querySelector("svg"); svg.setAttribute("viewBox", `0 0 ${DAYS} 100`); svg.innerHTML = `<path class="later" d="${p}V100Z"/><clipPath id="clip${e.dataset.i}"><rect width="0" height="100"/></clipPath><path class="sofar" clip-path="url(#clip${e.dataset.i})" d="${p}V100Z"/><path class="least" vector-effect="non-scaling-stroke" d="M0 ${y(s.least)}H${DAYS}"/>`; }
    },
    size() {},
    tell(d) {
      const all = S.map(s => look(s, d)), bad = S.filter((s, i) => all[i].short), none = S.filter(s => !s.hand[d]);
      $("head").textContent = none.length ? `${none.length === 1 ? `${thing(none[0])}: none left` : `${none.length} items have run out`}` : bad.length ? `${bad.length === 1 ? `${thing(bad[0])} may` : `${bad.length} items may`} run out before more comes` : "Nothing is about to run out";
      for (const e of main.querySelectorAll(".item")) { const i = +e.dataset.i, s = S[i], l = all[i]; e.classList.toggle("bad", l.short); e.querySelector("rect").setAttribute("width", d + 1); e.querySelector("i").style.left = (d + 1) / DAYS * 100 + "%"; e.querySelector("strong").textContent = s.hand[d].toLocaleString("en-US");
        const n = l.next, verb = s.kind === "WIP" || s.kind === "FINISHED" ? "being made" : "on order", lasts = !s.hand[d] ? "None left" : l.days < 200 ? `Lasts about ${many(Math.max(1, Math.round(l.days)), "day")}` : "Hardly used"; e.querySelector(".lasts").innerHTML = `${lasts}<small>${n ? `${l.coming} ${verb}, ${n.due < d ? `<span class="hot">due since ${short(n.due)}</span>` : `due ${short(n.due)}`}` : `None ${verb}`}</small>`; }
    },
  };
  return { orders, stock };
};
