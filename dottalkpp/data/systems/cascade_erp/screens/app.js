// One day dial moves every page: each order from the day it was taken to the ledger. Reads data.js, changes nothing. Status: review-needed.
"use strict";
{
  const D = window.CASCADE, $ = id => document.getElementById(id), main = $("main"), DAY = 864e5;
  const esc = s => String(s ?? "").replace(/[&<>"']/g, c => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" })[c]);
  const usd = n => (n < 0 ? "-$" : "$") + Math.abs(n).toLocaleString("en-US", { minimumFractionDigits: 2, maximumFractionDigits: 2 }), sum = (list, f) => list.reduce((s, x) => s + f(x), 0);
  const word = s => s ? s[0] + s.slice(1).toLowerCase().replace(/_/g, " ") : "", utc = s => Date.parse(s) / DAY, dated = list => list.filter(x => x != null);
  const O = D.orders, ZERO = D.starts ? utc(D.starts) : Math.min(...O.flatMap(o => dated([o.day, ...o.works.map(w => w.start)])).map(utc)), at = s => s ? utc(s) - ZERO : null;
  const DAYS = D.ends ? utc(D.ends) - ZERO + 1 : Math.max(...O.flatMap(o => [o.wanted, ...o.invoices.map(i => i.due)]).map(at)) + 1;
  const show = (d, how) => new Date((d + ZERO) * DAY).toLocaleDateString("en-US", { timeZone: "UTC", ...how }), short = d => show(d, { month: "short", day: "numeric" }), long = d => show(d, { weekday: "short", month: "long", day: "numeric" });
  const JOURNAL = at(D.journal_ends);

  // -- one order as steps with a date ---------------------------------------------------------------------------------
  const SHIPPED = { PACKED: "Packed, not marked shipped", SHIPPED: "Shipped", DELIVERED: "Shipped, later marked delivered" };
  for (const o of O) {
    if (D.accounts) o.ledger = o.ledger.map(([id, day, account, about, debit, credit, ref]) => ({ id, day, account, name: D.accounts[account], about, debit, credit, ref }));       // the year is written short
    const pays = o.invoices.flatMap(i => i.payments.map(p => ({ ...p, no: i.no })));
    const posted = (ref, code, side, amount) => o.ledger.some(e => e.ref === ref && e.account === code && Math.abs(e[side] - amount) < .005);
    o.at = at(o.day); o.steps = [
      { row: "order", d: o.at, say: "Order taken", more: usd(o.total) },
      ...o.works.filter(w => w.start).map(w => ({ row: "work", d: at(w.start), say: "Work order started", more: w.no })),
      ...o.works.filter(w => w.completed).map(w => ({ row: "work", d: at(w.completed), say: "Work order finished", more: w.no })),
      ...o.ships.map(s => ({ row: "ship", d: at(s.day), say: SHIPPED[s.status] || word(s.status), more: s.carrier || "" })),
      ...o.invoices.map(i => ({ row: "invoice", d: at(i.day), say: "Invoice sent", more: `${i.no}, ${usd(i.total)}` })),
      ...pays.map(p => ({ row: "pay", d: at(p.day), say: "Payment came in", more: `${usd(p.amount)}, ${word(p.method).toLowerCase().replace("ach", "ACH")}` })),
      ...[...new Map(o.ledger.map(e => [e.day + e.ref, e])).values()].map(e => ({ row: "ledger", d: at(e.day), say: "Posted to the ledger", more: o.ledger.filter(x => x.day === e.day && x.ref === e.ref && x.debit).map(x => `${x.about}, ${usd(x.debit)}`).join("; ") })),
    ].sort((a, b) => a.d - b.d);
    // what the ledger should hold for these papers, and does not: the sale and the payment by their amounts, the cost of what was shipped by its account
    const sale = i => [o.no, i.no].some(ref => posted(ref, "1100", "debit", i.total) && posted(ref, "4000", "credit", i.total));
    o.gaps = [...o.invoices.filter(i => !sale(i)).map(i => ({ d: at(i.day), what: "The sale", more: `${i.no}, ${usd(i.total)}` })),
      ...o.ships.filter(s => s.lines.some(l => l.sku !== "SERV-CAL") && !o.ledger.some(e => e.account === "5000" && e.debit)).map(s => ({ d: at(s.day), what: "The cost of what was shipped", more: `shipment ${s.id}` })),
      ...pays.filter(p => !posted(p.no, "1100", "credit", p.amount) && !posted(p.no + "-2", "1100", "credit", p.amount)).map(p => ({ d: at(p.day), what: "The payment", more: usd(p.amount) }))].sort((a, b) => a.d - b.d);
    o.dues = [{ row: "order", d: at(o.wanted), say: "wanted" }, ...o.works.map(w => ({ row: "work", d: at(w.due), say: "due" })), ...o.invoices.map(i => ({ row: "invoice", d: at(i.due), say: "due" }))].filter(x => x.d != null);
    const all = [...o.steps, ...o.dues].map(x => x.d); [o.from, o.to] = D.ends ? [o.at - 4, Math.max(o.at + 30, ...all) + 4] : [0, DAYS - 1];       // the days its line of time shows
    o.changed = (o.changes || []).map(([day, status]) => [at(day), status]); o.stands = d => o.changed.filter(c => c[0] <= d).at(-1)?.[1];
    o.billed = d => sum(o.invoices.filter(i => at(i.day) <= d), i => i.total); o.paid = d => sum(pays.filter(p => at(p.day) <= d), p => p.amount); o.owes = d => o.billed(d) - o.paid(d);
  }
  const LAST = D.ends ? DAYS - 1 : Math.max(...O.flatMap(o => o.steps.map(s => s.d))), owed = Array.from({ length: DAYS }, (_, d) => sum(O, o => o.owes(d))), gapDays = new Set(O.flatMap(o => o.gaps.map(g => g.d)));
  const state = { page: "orders", t: LAST, playing: false, order: null, row: "order" }, today = () => Math.floor(state.t), missing = (o, d) => o.gaps.filter(g => g.d <= d);
  const setDay = d => { state.t = Math.max(0, Math.min(DAYS - 1, d)); state.playing = false; refresh(); };
  const latest = (o, row, d) => o.steps.filter(s => s.row === row && s.d <= d).at(-1);

  // -- all orders -----------------------------------------------------------------------------------------------------
  const COLS = [["order", "Ordered"], ["work", "Work begun"], ["ship", "Packed or shipped"], ["invoice", "Invoiced"], ["pay", "Paid"]];
  function ordersPage(d) {
    const seen = O.filter(o => o.at <= d), wrong = seen.filter(o => missing(o, d).length), late = sum(seen, o => o.invoices.some(i => at(i.due) < d) ? o.owes(d) : 0);
    const cell = (o, row) => { const s = latest(o, row, d); if (!s && row === "work" && o.works.length) return `<td class="no">Not begun</td>`; if (!s) return `<td class="no">${o.steps.some(x => x.row === row) ? "Not yet" : "None"}</td>`; const part = row === "pay" && o.owes(d) > .005; return `<td>${short(s.d)}${part ? `<small>${usd(o.paid(d))} so far</small>` : ""}</td>`; };
    return `<h1>${owed[d] > .005 ? `Customers owe ${usd(owed[d])}` : "Nobody owes anything"}${late > .005 ? `, ${usd(late)} of it late` : ""}</h1>
      <p class="lead">${seen.length === O.length ? `All ${O.length} orders are in.` : `${seen.length} of ${O.length} orders ${seen.length === 1 ? "is" : "are"} in by ${short(d)}.`} ${wrong.length ? `${wrong.length === O.length ? "Every one" : wrong.length} ${wrong.length === 1 || wrong.length === O.length ? "has" : "have"} something missing from the ledger. ` : ""}Choose an order to follow it, or press play and watch the papers come in.${after(d)}</p>
      <div class="sheet"><div class="scroll"><table class="orders"><thead><tr><th>Order</th>${COLS.map(c => `<th>${c[1]}</th>`).join("")}<th>Ledger</th><th class="n">Owes</th></tr></thead><tbody>
      ${O.map(o => { const g = missing(o, d).length; return `<tr data-go="order-${o.id}"><td><a href="#order-${o.id}">${esc(o.no)}</a><small>${esc(o.customer)}</small></td>${COLS.map(c => cell(o, c[0])).join("")}<td class="${g ? "hot" : latest(o, "ledger", d) ? "" : "no"}">${g ? `${g} missing` : latest(o, "ledger", d) ? "Complete so far" : "Nothing yet"}</td><td class="n">${o.at <= d ? usd(o.owes(d)) : ""}</td></tr>`; }).join("")}</tbody></table></div></div>`;
  }
  const after = d => d > LAST ? ` Nothing is recorded after ${short(LAST)}, so from there on you see only what falls due.` : "";

  // -- one order ------------------------------------------------------------------------------------------------------
  const ROWS = [["order", "Order"], ["work", "Work order"], ["ship", "Shipment"], ["invoice", "Invoice"], ["pay", "Payment"], ["ledger", "Ledger"]];
  function headline(o, d) {
    if (o.at > d) return `${o.no} is not ordered yet`; if (o.stands(d) === "CANCELLED") return `${o.no} is cancelled`; if (o.stands(d) === "NEW" && d > o.at + 4) return `${o.no} is on hold`;
    const owes = o.owes(d), late = o.invoices.find(i => at(i.due) < d), gone = latest(o, "ship", d);
    if (owes > .005) return `${o.customer} owes ${usd(owes)}${late ? `, due since ${short(at(late.due))}` : ""}`;
    if (o.billed(d)) return `${o.no} is paid in full`;
    return gone ? `${o.no} is ${gone.say === SHIPPED.PACKED ? "packed" : "shipped"} and not invoiced` : `${o.no} is taken, with nothing shipped yet`;
  }
  function news(o, d) {
    const g = missing(o, d), april = g.filter(x => x.d > JOURNAL).length, odd = o.invoices.some(i => at(i.day) <= d) && !latest(o, "ship", d);
    return `Order ${esc(o.no)} from ${esc(o.customer)}, ${esc(o.town)}: ${usd(o.total)}, wanted ${short(at(o.wanted))}.${o.stands(d) === "NEW" && d > o.at + 4 ? ` ${esc(o.customer)} owed more than its credit limit of ${usd(o.limit)} when this came in.` : ""}${odd ? ' <span class="hot">Invoiced, but the tables show no shipment.</span>' : ""}${g.length ? ` <span class="hot">Not in the ledger: ${esc(g.map(x => x.what.toLowerCase()).join(", "))}.</span>` : ""}${april ? ` The journal stops on ${short(JOURNAL)}, so papers after that day can't be in it.` : ""}${after(d)}`;
  }
  const under = (o, row, d) => {
    if (row === "ledger") { const n = o.ledger.filter(e => at(e.day) <= d).length, g = missing(o, d).length; return [n ? `${n} lines${g ? `, ${g} missing` : ""}` : g ? `${g} missing` : "Nothing yet", g > 0]; }
    const s = latest(o, row, d); return [s ? (row === "ship" ? s.say : s.more) : row === "work" && o.works.length ? (o.works[0].start ? "Not begun" : `${o.works[0].no}, no start date`) : o.steps.some(x => x.row === row) ? "Not yet" : D.ends ? (row === "work" ? "None: from stock" : "Not yet") : "None in the tables", false];
  };
  let X = () => 0, H = 0;
  function drawStory() {
    const svg = $("story"), o = state.order; if (!svg || !o) return; const W = svg.clientWidth; if (!W) return;
    const slim = W < 720, left = slim ? 26 : 268, right = 30, RH = slim ? 92 : 70, head = 30, mid = slim ? 58 : 36, Y = r => head + ROWS.findIndex(x => x[0] === r) * RH; H = head + ROWS.length * RH;
    X = d => left + (d - o.from) / (o.to - o.from) * (W - left - right); svg.setAttribute("viewBox", `0 0 ${W} ${H}`); svg.style.height = H + "px";
    const papers = o.steps.filter(s => s.row !== "ledger"), P = s => [X(s.d), Y(s.row) + mid];
    // a path leaves a paper downward and comes in to the next one from the side, so the date beside a paper stays clear of it
    let path = ""; papers.forEach((s, i) => { const [x, y] = P(s); if (!i) { path = `M${x} ${y}`; return; } const [a, b] = P(papers[i - 1]); path += Math.abs(x - a) < 2 ? `L${x} ${y}` : `C${a} ${y} ${a} ${y} ${x} ${y}`; });
    const tint = row => `data-r="${row}" class="${ROWS.findIndex(x => x[0] === row) % 2 ? "" : "green"}`, beside = (x, y, text, row, cls, flip) => `<text ${tint(row)} ${cls}${flip || x > W - 100 ? " e" : ""}" x="${flip || x > W - 100 ? x - 14 : x + 14}" y="${y + 5}">${text}</text>`;
    const mark = s => { const x = X(s.d), y = Y(s.row) + mid - (s.row === "ledger" ? 14 : 0), next = [...o.steps, ...o.dues].filter(z => z.row === s.row && z.d > s.d).some(z => X(z.d) - x < 60); return `<g data-d="${s.d}"><circle class="dot" cx="${x}" cy="${y}"/>${beside(x, y, short(s.d), s.row, "", next && s.row !== "work")}</g>`; };
    const due = s => { const x = X(s.d), y = Y(s.row) + mid, by = o.steps.some(z => z.row === s.row && Math.abs(X(z.d) - x) < 60); return `<path class="due" d="M${x} ${y - 7}l7 7l-7 7l-7-7z"/>${beside(x, y - (by ? 20 : 0), `${s.say} ${short(s.d)}`, s.row, "s")}`; };
    const gaps = [...new Set(o.gaps.map(g => g.d))].map(d => { const x = X(d), y = Y("ledger") + mid + 14, n = o.gaps.filter(g => g.d === d).length; return `<g class="gap" data-d="${d}"><path d="M${x} ${y - 9}l9 9l-9 9l-9-9z"/>${beside(x, y, n > 1 ? `${n} missing` : "missing", "ledger", "hot")}</g>`; }).join("");
    let ticks = "", names = ""; for (let d = o.from; d <= o.to; d++) { const w = new Date((d + ZERO) * DAY).getUTCDate(); if (w === 1 || w === 15) ticks += `<path class="axis" d="M${X(d)} ${head}V${H}"/>`; if (w === 1 || w === 15 && !slim) names += `<text class="s m" x="${X(d)}" y="20">${short(d)}</text>`; }
    svg.innerHTML = `<g>${ROWS.map(([r, name]) => `<g class="row" data-row="${r}" role="button" tabindex="0" aria-pressed="${r === state.row}" aria-label="${name}: open the record"><rect class="band" x="0" y="${Y(r)}" width="${W}" height="${RH}"/></g>`).join("")}</g>
      <g class="mark">${names}${ticks}<clipPath id="past"><rect id="pastbox" x="0" y="0" height="${H}" width="0"/></clipPath><path class="path" d="${path}"/><path class="path past" clip-path="url(#past)" d="${path}"/>
      ${ROWS.map(([r, name]) => `<text ${tint(r)} t" x="${slim ? 8 : 14}" y="${Y(r) + (slim ? 22 : 30)}">${name}</text><text ${tint(r)} s" data-under="${r}" x="${slim ? 104 : 14}" y="${Y(r) + (slim ? 22 : 50)}"></text>`).join("")}
      <path id="line" class="now" d="M0 ${head - 4}V${H}"/>${o.steps.map(mark).join("")}${o.dues.map(due).join("")}${gaps}</g>`;
    paint();
    tellStory();
  }
  const paint = () => { for (const e of document.querySelectorAll("#story [data-r]")) e.classList.toggle("picked", e.dataset.r === state.row); };
  function tellStory() {
    const svg = $("story"), o = state.order, d = today(); if (!svg || !o) return;
    for (const g of svg.querySelectorAll("[data-d]")) g.classList.toggle("later", +g.dataset.d > d);
    for (const e of svg.querySelectorAll("[data-under]")) { const [text, hot] = under(o, e.dataset.under, d); e.textContent = text; e.classList.toggle("hot", hot); e.classList.toggle("s", !hot); }
    moveStory();
  }
  const moveStory = () => { if (!$("line")) return; const o = state.order, x = X(Math.max(o.from, Math.min(o.to, state.t))); $("line").setAttribute("transform", `translate(${x} 0)`); $("pastbox").setAttribute("width", Math.max(0, x + .5)); };

  const facts = list => `<dl class="facts">${list.filter(x => x[1] != null && x[1] !== "").map(([k, v]) => `<dt>${k}</dt><dd>${esc(v)}</dd>`).join("")}</dl>`, day = s => s && short(at(s)).replace(" ", "\u00a0");
  const table = (heads, rows) => `<div class="scroll"><table><thead><tr>${heads.map(h => `<th class="${h[1] || ""}">${h[0]}</th>`).join("")}</tr></thead><tbody>${rows.map(r => `<tr>${r.map((v, i) => `<td class="${heads[i][1] || ""}">${v}</td>`).join("")}</tr>`).join("")}</tbody></table></div>`;
  const thing = x => `${esc(x.item)}<small>${esc(x.sku)}</small>`, none = s => `<p class="soft">${s}</p>`;
  const RECORD = {
    order: o => `<h2>Order ${esc(o.no)}</h2>${facts([["Customer", `${o.customer}, ${o.town}`], ["Terms", o.terms], ["Credit limit", usd(o.limit)], ["Status now", word(o.status)], ["Tax", usd(o.tax)], ["Total", usd(o.total)]])}<h3>What they ordered</h3>${table([["Item"], ["Ordered", "n"], ["Shipped", "n"], ["Price", "n"], ["Total", "n"]], o.lines.map(l => [thing(l), l.qty, l.shipped, usd(l.price) + (l.off ? `<small>${l.off}% off</small>` : ""), usd(l.total)]))}`,
    work: o => o.works.map(w => `<h2>Work order ${esc(w.no)}</h2>${facts([["Makes", `${w.item} (${w.sku})`], ["Finished", `${w.done} of ${w.qty}`], ["Started", day(w.start)], ["Due", day(w.due)], ["Done", day(w.completed)], ["Status now", word(w.status)]])}<h3>Steps</h3>${table([["Where"], ["Status now"], ["Hours", "n"], ["Good", "n"], ["Scrap", "n"]], w.steps.map(s => [`${s.step}. ${esc(s.center)}`, word(s.status), s.hours, s.good, s.scrap]))}`).join("") || `<h2>Work order</h2>${none(D.ends ? "No work order was made for this order. It is filled from stock." : "No work order names this order.")}`,
    ship: o => o.ships.map(s => `<h2>Shipment ${s.id}</h2>${facts([["Ship date", day(s.day)], ["Delivered", day(s.delivered)], ["Carrier", s.carrier], ["Tracking", s.tracking], ["Status now", word(s.status)]])}<h3>What is in it</h3>${table([["Item"], ["Quantity", "n"]], s.lines.map(l => [thing(l), l.qty]))}`).join("") || `<h2>Shipment</h2>${none(D.ends ? "Nothing has been shipped." : "The tables show no shipment for this order.")}`,
    invoice: o => o.invoices.map(i => `<h2>Invoice ${esc(i.no)}</h2>${facts([["Sent", day(i.day)], ["Due", day(i.due)], ["Total", usd(i.total)], ["Paid", usd(i.paid)], ["Status now", word(i.status)]])}`).join("") || `<h2>Invoice</h2>${none("Not invoiced.")}`,
    pay: o => { const all = o.invoices.flatMap(i => i.payments.map(p => [day(p.day), esc(i.no), esc(word(p.method).replace("Ach", "ACH")), esc(p.ref), usd(p.amount)])); return `<h2>Payments</h2>${all.length ? table([["Day"], ["Invoice"], ["How"], ["Reference"], ["Amount", "n"]], all) : none("No payment is recorded.")}`; },
    ledger: o => `<h2>Ledger</h2>${o.ledger.length ? table([["Day"], ["Account"], ["What"], ["Debit", "n"], ["Credit", "n"]], o.ledger.map(e => [day(e.day), `${esc(e.name)}<small>${esc(e.account)}</small>`, esc(e.about), e.debit ? usd(e.debit) : "", e.credit ? usd(e.credit) : ""])) : none("No ledger line names this order, its invoice or its work order.")}${o.gaps.length ? `<h3 class="hot">Not found in the ledger</h3>${table([["Day"], ["What"], ["Paper"]], o.gaps.map(g => [short(g.d), g.what, esc(g.more)]))}` : ""}`,
  };
  const log = (o, d) => [...o.steps, ...o.gaps.map(g => ({ d: g.d, say: "Missing from the ledger", more: `${g.what}: ${g.more}`, hot: 1 }))].sort((a, b) => a.d - b.d).map(s => `<li><button type="button" data-day="${s.d}" class="${s.d > d ? "later" : s.hot ? "hot" : ""}"><span>${short(s.d)}</span><span>${esc(s.say)}<small>${esc(s.more)}</small></span></button></li>`).join("");
  function orderPage(o, d) {
    return `<h1 id="head">${headline(o, d)}</h1><p class="lead" id="news">${news(o, d)}</p><div class="sheet"><svg id="story" role="group" aria-label="${esc(o.no)} through time. The list below says the same in words."></svg></div>
      <div class="pair"><section id="record">${RECORD[state.row](o)}</section><section><h2>What happened</h2><ol class="log" id="log">${log(o, d)}</ol><p class="soft" style="margin-top:8px">Choose a line to go to that day.</p></section></div>`;
  }

  // -- the dial: what customers owe each day, with a mark on each day a paper is missing from the ledger ------------------
  const dx = d => d / (DAYS - 1) * $("curve").clientWidth;
  function drawDial() {
    const w = $("curve").clientWidth, h = $("curve").clientHeight; if (!w) return; const base = h - 17, most = Math.max(...owed), Yy = n => base - n / most * (base - 10); let p = `M0 ${base}`; owed.forEach((n, d) => { p += `L${dx(d)} ${Yy(d ? owed[d - 1] : 0)}L${dx(d)} ${Yy(n)}`; }); p += `L${w} ${base}Z`;
    let months = ""; for (let d = 0; d < DAYS; d++) if (new Date((d + ZERO) * DAY).getUTCDate() === 1) months += `<text x="${dx(d)}" y="${h - 2}">${show(d, { month: w / DAYS * 30 < 75 ? "short" : "long" })}</text>`;
    $("curve").innerHTML = `<path d="${p}" fill="var(--edge)"/><clipPath id="gone"><rect id="gonebox" width="0" height="${h}"/></clipPath><path d="${p}" clip-path="url(#gone)" fill="var(--go)"/>${[...gapDays].map(d => `<circle cx="${dx(d)}" cy="4" r="4" fill="var(--flag)"/>`).join("")}${months}<g id="now"><path d="M0 0V${base}" stroke="var(--ink)" stroke-width="2.5"/><circle cy="${base}" r="6" fill="var(--ink)"/></g>`; moveDial();
  }
  const moveDial = () => { if (!$("now")) return; const x = dx(Math.min(DAYS - 1, state.t)); $("now").setAttribute("transform", `translate(${x} 0)`); $("gonebox").setAttribute("width", x); };

  // -- putting it together --------------------------------------------------------------------------------------------
  const pages = window.CASCADE_PAGES?.({ D, O, state, at, esc, usd, sum, short, long, show, owed, DAYS, main, $ });       // the year's own first pages, from board.js
  let drawn = null; const sized = new ResizeObserver(() => state.order ? drawStory() : pages?.[state.page].size());
  function refresh() {
    const d = today(), o = state.order, key = o ? o.id : pages ? state.page : 0;
    $("day").value = d; $("day").setAttribute("aria-valuetext", long(d)); $("date").textContent = long(d); $("said").textContent = `${usd(owed[d])} owed to us`;
    $("play").setAttribute("aria-label", state.playing ? "Pause" : "Play"); $("play").firstElementChild.innerHTML = state.playing ? '<path d="M6 4h4v16H6zM14 4h4v16h-4z"/>' : '<path d="M7 4l13 8-13 8z"/>';
    if (!o && pages) { if (key !== drawn) { sized.disconnect(); main.innerHTML = `<div class="wide">${pages[key].draw()}</div>`; pages[key].ready(); sized.observe(main.firstElementChild); } pages[key].tell(d); }
    else if (!o) { const side = main.querySelector(".scroll")?.scrollLeft || 0, was = document.activeElement?.closest?.("#main a")?.hash; main.innerHTML = `<div class="wide">${ordersPage(d)}</div>`; main.querySelector(".scroll").scrollLeft = drawn === 0 ? side : 0; if (was) main.querySelector(`a[href="${was}"]`)?.focus({ preventScroll: true }); }
    else if (key !== drawn) { sized.disconnect(); main.innerHTML = `<div class="wide">${orderPage(o, d)}</div>`; drawStory(); sized.observe($("story").parentElement); }
    else { const on = document.activeElement?.closest?.("#log li"), n = on && [...on.parentElement.children].indexOf(on); $("head").textContent = headline(o, d); $("news").innerHTML = news(o, d); $("log").innerHTML = log(o, d); if (on) $("log").children[n].firstElementChild.focus({ preventScroll: true }); tellStory(); }
    if (key !== drawn) main.scrollTop = 0; drawn = key; moveDial();
  }
  function open(row) { state.row = row; $("record").innerHTML = RECORD[row](state.order); for (const e of document.querySelectorAll("#story .row")) e.setAttribute("aria-pressed", e.dataset.row === row); paint(); }
  function route() {
    const m = /^order-(\d+)(?:-([a-z]+))?$/.exec(location.hash.slice(1)), o = m && O.find(x => x.id === +m[1]), row = m && RECORD[m[2]] ? m[2] : null; state.order = o || null;
    if (pages && !o) state.page = pages[location.hash.slice(1)] ? location.hash.slice(1) : "orders"; if (pages && o && drawn !== o.id && today() < o.at) state.t = o.at;
    for (const a of document.querySelectorAll("nav a")) if (a.hash === (pages ? "#" + (o ? "orders" : state.page) : o ? `#order-${o.id}` : "#orders")) { a.setAttribute("aria-current", "page"); a.scrollIntoView({ block: "nearest", inline: "nearest" }); } else a.removeAttribute("aria-current");
    if (row) state.row = row; refresh(); if (o) open(state.row);
  }
  $("nav").innerHTML = pages ? `${Object.entries(pages).map(([id, p]) => `<a href="#${id}">${p.name}</a>`).join("")}${window.ALONE ? "" : `<a href="index.html">The six orders of V1</a>`}` : `<a href="#orders">All orders</a>${O.map(o => `<a href="#order-${o.id}">${esc(o.no)}</a>`).join("")}${window.ALONE ? "" : `<a href="year.html">A made-up year</a>`}`;
  addEventListener("hashchange", route);
  main.addEventListener("click", e => { const b = e.target.closest("a, [data-row], [data-day], [data-go]"); if (!b || b.matches("a")) return; if (b.dataset.row) location.hash = `order-${state.order.id}-${b.dataset.row}`; else if (b.dataset.day) setDay(+b.dataset.day); else location.hash = b.dataset.go; });
  main.addEventListener("keydown", e => { const b = e.target.closest(".row"); if (b && (e.key === "Enter" || e.key === " ")) { e.preventDefault(); location.hash = `order-${state.order.id}-${b.dataset.row}`; } });
  $("day").max = DAYS - 1; $("day").addEventListener("input", e => setDay(+e.target.value));
  let then = 0; const tick = now => { if (!state.playing) return; const was = today(); state.t = Math.min(DAYS - 1, state.t + Math.min(.1, (now - then) / 1000) * 4); then = now; if (state.t >= DAYS - 1) state.playing = false; if (today() !== was || !state.playing) refresh(); moveDial(); moveStory(); requestAnimationFrame(tick); };
  $("play").addEventListener("click", () => { state.playing = !state.playing; if (state.playing) { if (today() >= LAST) state.t = 0; then = performance.now(); requestAnimationFrame(tick); } else state.t = today(); refresh(); });
  if (pages) { state.t = pages.orders.first; for (const d of pages.orders.marks) gapDays.add(d); }
  $("read").textContent = pages ? `So is this year of trade. Read from ${D.read} of its x64base tables when this page was made; it is a saved copy. Red on the line of days: more than ${pages.orders.many} orders were late.` : `Read from ${D.read} of Cascade's x64base tables when this page was made. It is a saved copy: work done in the app does not show here. A status has no date in the tables, so it is shown as it is now.`;
  new ResizeObserver(drawDial).observe($("curve")); window.FOLLOW = { state, setDay, O, owed, D, LAST, headline, missing };       // for the checks
  route();
}
