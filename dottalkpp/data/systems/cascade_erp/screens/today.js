// The work of today: what is to be done, what a button will write, and the button. cascade_today.py answers. Status: review-needed.
// A recorded day (window.TAPE, made by cascade_today.py --record) plays the same page with no program behind it.
"use strict";
{
  const $ = id => document.getElementById(id), esc = s => String(s ?? "").replace(/[&<>"']/g, c => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" })[c]);
  const usd = n => n.toLocaleString("en-US", { style: "currency", currency: "USD" }), day = (s, how = { month: "short", day: "numeric" }) => new Date(s + "T12:00Z").toLocaleDateString("en-US", { timeZone: "UTC", ...how });
  const many = (n, one) => `${n} ${one}${n === 1 ? "" : "s"}`, word = s => /^[A-Z_]+$/.test(s ?? "") ? s[0] + s.slice(1).toLowerCase().replace(/_/g, " ") : s;
  const PLACES = ["Warehouse", "Shop", "Office"], calm = matchMedia("(prefers-reduced-motion: reduce)");
  let D = null, now = null, seal = null, asked = 0, busy = false;

  // -- who answers: the program on this computer, or the recorded day --------------------------------------------------
  async function call(path, body) {
    let r, got; try { r = await fetch(path, body ? { method: "POST", headers: { "Content-Type": "application/json" }, body: JSON.stringify(body) } : {}); got = await r.json(); } catch { throw Error("The program behind this page does not answer. Is it still running?"); }
    if (!r.ok) throw Error(got.no || "Something went wrong"); return got;
  }
  const live = { today: () => call("/today"), look: (task, answers) => call("/look", { task, answers }), press: (task, answers, seal) => call("/do", { task, answers, seal }), next: () => call("/next", {}) };
  const tape = T => {
    const shelf = { ...T.shelf }; let d = structuredClone(T.start); const moved = s => s.shelf.map(x => ({ ...x, was: shelf[x.item], now: shelf[x.item] + x.now - x.was }));
    return { today: async () => d, look: async id => ({ ...T.steps[id].look, shelf: moved(T.steps[id].look) }), press: async id => {
      const s = T.steps[id]; for (const x of moved(s.look)) shelf[x.item] = x.now; const ids = new Set([id, ...s.adds.map(t => t.id)]), gone = new Set(s.gone);
      d = { ...d, tasks: [...d.tasks.filter(t => !ids.has(t.id) && !gone.has(t.id)), ...s.adds.filter(t => !done.has(t.id))], owed: d.owed + s.owed, owing: d.owing + s.owing, done: s.entry ? [{ ...s.entry, entry: (d.done[0]?.entry || T.first) + 1 }, ...d.done] : d.done }; done.add(id); return d; } };
  }, done = new Set(), ask = window.TAPE ? tape(window.TAPE) : live;

  // -- the list -------------------------------------------------------------------------------------------------------
  const since = t => t.late ? `<span class="hot">${many(t.late, "day")} late</span>` : t.due === D.day ? "Today" : `By ${day(t.due)}`;
  const job = t => `<li><button type="button" class="job${t.late ? " late" : ""}" data-id="${t.id}"><b>${esc(t.title)}</b><small>${esc(t.about)}</small><span class="foot"><span class="verb">${esc(t.verb)}</span><span>${since(t)}</span></span></button></li>`;
  function show(fresh) {
    const ready = D.tasks.filter(t => !t.wait), waits = D.tasks.filter(t => t.wait), late = ready.filter(t => t.late).length, had = new Set([...document.querySelectorAll(".job")].map(b => b.dataset.id));
    $("date").textContent = day(D.day, { weekday: "long", month: "long", day: "numeric", year: "numeric" });
    $("head").textContent = ready.length ? `${many(ready.length, "thing")} to do today${late ? `, ${late === ready.length ? "all" : late} of them late` : ""}` : "Everything for today is done";
    $("news").textContent = `Customers owe ${usd(D.owed)}, and we owe vendors ${usd(D.owing)}. Choose a job to see what it will change before you do it.`;
    $("desk").innerHTML = PLACES.map(p => { const mine = ready.filter(t => t.who === p); return `<div class="who"><h2>${p}<small>${mine.length || "Done"}</small></h2>${mine.length ? `<ul>${mine.map(job).join("")}</ul>` : `<p class="empty">Nothing left to do here today.</p>`}</div>`; }).join("");
    for (const b of document.querySelectorAll(".job")) if (had.has(b.dataset.id)) b.style.animation = "none";
    $("later").hidden = !waits.length; $("waits").innerHTML = waits.map(t => `<li>${t.kind === "ship" ? "Ship" : t.kind === "start" ? "Start" : "Receive"} ${esc(t.title)}<small>${esc(t.about)}</small><small class="${t.late ? "hot" : ""}">${t.late ? `${many(t.late, "day")} late. ` : ""}${esc(t.wait)}</small></li>`).join("");
    $("done").innerHTML = D.done.length ? D.done.map((e, i) => `<li class="${fresh && !i ? "new" : ""}"><small>Entry ${e.entry}</small><span>${esc(e.about)}</span><small>${esc(e.ref)}</small><span class="n">${usd(e.amount)}</span></li>`).join("") : `<li class="empty">Nothing yet. What you do shows here with its number in the ledger.</li>`;
    $("posted").textContent = D.done.length ? `Posted today: ${D.done.length === 1 ? "1 entry" : `${D.done.length} entries`}` : "Posted today"; $("next").hidden = !!window.TAPE || D.last;
  }
  let quiet = 0; function say(text) { $("word").textContent = text; $("word").classList.add("up"); clearTimeout(quiet); quiet = setTimeout(() => $("word").classList.remove("up"), 5000); }

  // -- one job: what it will write, then the button ----------------------------------------------------------------------
  const answers = () => Object.fromEntries([...document.querySelectorAll("#look [name]")].map(e => [e.name, e.value]));
  const field = a => `<label><span>${esc(a.label)}</span>${a.choices ? `<select name="${a.name}"${window.TAPE ? " disabled" : ""}>${a.choices.map(c => `<option${c === a.value ? " selected" : ""}>${esc(c)}</option>`).join("")}</select>` : `<input name="${a.name}" inputmode="decimal" autocomplete="off" value="${a.name === "amount" ? a.value.toFixed(2) : a.value}"${window.TAPE ? " disabled" : ""}>`}</label>`;
  function open(t) {
    now = t; seal = null; const asks = t.ask.filter(a => !a.choices || a.choices.length > 1);
    $("look").innerHTML = `<form method="dialog"><h2 id="what">${esc(t.title)}</h2><p class="soft">${esc(t.about)}${t.part ? ". Not all of it is on the shelf; the rest can follow" : ""}</p>${asks.length ? `<div class="asks">${asks.map(field).join("")}</div>` : ""}<div id="will" aria-live="polite"></div><div class="go"><button value="do" disabled>${esc(t.verb)}</button><button value="no" type="button">Not now</button></div></form>`;
    $("look").showModal(); look();
  }
  const most = x => Math.max(x.was, x.now, x.least || 0) * 1.05 || 1, wide = (x, q) => `${Math.max(0, Math.min(100, q / most(x) * 100))}%`;
  async function look() {
    const mine = ++asked, press = document.querySelector("#look [value=do]"); press.disabled = true;
    let s; try { s = await ask.look(now.id, answers()); } catch (e) { if (mine === asked) $("will").innerHTML = `<p class="no">${esc(e.message)}</p>`; return; }
    if (mine !== asked || !$("look").open) return; seal = s.seal; press.disabled = false;
    $("will").innerHTML = `${s.shelf.length ? `<h3>On the shelf <small>The dashed line: order or make more</small></h3>${s.shelf.map(x => `<div class="bin"><span>${esc(x.item)}</span><span class="n">${x.was} to ${x.now}</span><div class="tray"><i style="width:${wide(x, x.was)}"></i>${x.least ? `<u style="left:${wide(x, x.least)}" title="We order more at ${x.least}"></u>` : ""}</div></div>`).join("")}` : ""}
      ${s.papers.length ? `<h3>Papers</h3><ul class="turns">${s.papers.map(([p, was, to]) => `<li>${esc(p)}: ${was ? `<span class="was">${esc(word(was))}</span> ` : ""}<strong>${esc(word(to))}</strong></li>`).join("")}</ul>` : ""}
      <h3>In the ledger${s.ref ? `, as ${esc(s.ref)}` : ""}</h3>${s.ledger.length ? `<table><thead><tr><th>Account</th><th class="n">Debit</th><th class="n">Credit</th></tr></thead><tbody>${s.ledger.map(l => `<tr><td>${esc(l.name)}</td><td class="n">${l.debit ? usd(l.debit) : ""}</td><td class="n">${l.credit ? usd(l.credit) : ""}</td></tr>`).join("")}</tbody></table>` : `<p class="soft">Nothing. This has no cost.</p>`}`;
    const bars = [...document.querySelectorAll(".tray i")]; bars[0]?.offsetWidth; s.shelf.forEach((x, i) => { bars[i].style.width = wide(x, x.now); });
  }
  async function press() {
    if (busy || !seal) return; busy = true; const t = now, button = document.querySelector("#look [value=do]"); button.disabled = true; button.textContent = "Writing";
    try {
      const got = await ask.press(t.id, answers(), seal), from = document.querySelector(`.job[data-id="${t.id}"]`), box = from?.getBoundingClientRect(), copy = from?.cloneNode(true), count = D.done.length;
      $("look").close(); D = got; show(D.done.length > count); const e = D.done.length > count && D.done[0]; say(e ? `Done. ${usd(e.amount)} is in the ledger as entry ${e.entry}.` : "Done.");
      if (copy && !calm.matches) { // the slip goes to what is posted
        const to = $("posted").getBoundingClientRect(); copy.classList.add("flies"); copy.removeAttribute("data-id"); copy.style.cssText = `left:${box.left}px;top:${box.top}px;width:${box.width}px`; document.body.append(copy); copy.offsetWidth;
        copy.style.transform = `translate(${to.left - box.left}px, ${Math.min(to.top, innerHeight) - box.top}px) scale(.6)`; copy.style.opacity = "0"; setTimeout(() => copy.remove(), 700);
      }
      (document.querySelector(".job") || $("main")).focus({ preventScroll: true });
    } catch (e) { button.textContent = t.verb; $("will").innerHTML = `<p class="no">${esc(e.message)}</p>`; seal = null; if (!window.TAPE) again(); }
    busy = false;
  }
  async function again() { try { D = await ask.today(); show(); } catch (e) { $("head").textContent = "The list could not be read"; $("news").textContent = e.message; } }

  $("desk").addEventListener("click", e => { const b = e.target.closest(".job"); if (b) open(D.tasks.find(t => t.id === b.dataset.id)); });
  $("look").addEventListener("click", e => { if (e.target.value === "no" || e.target === $("look")) $("look").close(); });
  $("look").addEventListener("submit", e => { e.preventDefault(); press(); });
  let typing = 0; $("look").addEventListener("input", () => { document.querySelector("#look [value=do]").disabled = true; seal = null; asked++; clearTimeout(typing); typing = setTimeout(look, 250); });
  $("next").addEventListener("click", async () => { if (busy) return; busy = true; $("next").disabled = true; try { D = await ask.next(); show(); say(`It is ${day(D.day, { weekday: "long", month: "long", day: "numeric" })}.`); $("main").scrollTop = 0; } catch (e) { say(e.message); } $("next").disabled = false; busy = false; });
  addEventListener("focus", () => { if (!window.TAPE && !busy && !$("look").open) again(); });       // somebody may have worked in another window
  $("read").textContent = window.TAPE ? "This is a recorded day: the buttons play what x64base answered when it was made, and write nothing." : "Every button writes in the practice copy of its x64base tables on this computer.";
  again();
}
