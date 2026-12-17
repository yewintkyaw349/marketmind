/* MarketMind website: talks to the C server (src/server.c) through /api/... */

const $ = (id) => document.getElementById(id);
let state = null;          // last /api/state answer
let forecast = null;       // last /api/currency/forecast answer
let sortKey = "id", sortDesc = false, stockFilter = "all";

/* ================= Helpers ================= */

const homeCode = () => (state && state.business && state.business.currency) || "THB";

// "1,234.50 THB" style (uses the currency symbol when the browser knows it)
function money(n, code = homeCode()) {
  try {
    return Number(n).toLocaleString("en-US", { style: "currency", currency: code });
  } catch (e) {
    return Number(n).toLocaleString("en-US", { minimumFractionDigits: 2, maximumFractionDigits: 2 }) + " " + code;
  }
}
const num = (n, d = 2) => Number(n).toLocaleString("en-US", { minimumFractionDigits: d, maximumFractionDigits: d });
const rateFmt = (r) => num(r, r >= 100 ? 2 : 4);
const code3 = (s) => String(s || "").trim().toUpperCase();
const isCode = (s) => /^[A-Z]{3}$/.test(code3(s));
const css = (name) => getComputedStyle(document.documentElement).getPropertyValue(name).trim();

function escapeHtml(s) {
  return String(s).replace(/[&<>"']/g, c => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" }[c]));
}

async function api(path, options = {}) {
  const res = await fetch(path, { headers: { "Content-Type": "application/json" }, ...options });
  const data = await res.json().catch(() => ({ error: "Invalid server response" }));
  if (!res.ok) throw new Error(data.error || data.message || "Request failed");
  return data;
}

let toastTimer;
function toast(message) {
  $("toast").textContent = message;
  $("toast").classList.add("show");
  clearTimeout(toastTimer);
  toastTimer = setTimeout(() => $("toast").classList.remove("show"), 2600);
}

function debounce(fn, ms) {
  let t;
  return (...args) => { clearTimeout(t); t = setTimeout(() => fn(...args), ms); };
}

/* ================= Theme (light / dark) ================= */

function applyTheme(theme) {
  document.documentElement.dataset.theme = theme;
  localStorage.setItem("mm-theme", theme);
  $("themeIcon").textContent = theme === "dark" ? "☀" : "☾";
  $("themeLabel").textContent = theme === "dark" ? "Light mode" : "Dark mode";
  drawCharts();
}
$("themeToggle").addEventListener("click", () =>
  applyTheme(document.documentElement.dataset.theme === "dark" ? "light" : "dark"));
applyTheme(document.documentElement.dataset.theme || "light");

/* ================= Pages ================= */

const PAGES = {
  overview:  { eyebrow: "BUSINESS OVERVIEW", hint: "Here's what's happening with your business today." },
  inventory: { eyebrow: "INVENTORY", hint: "Add, edit, sort and restock your products." },
  currency:  { eyebrow: "CURRENCY EXCHANGE & FORECAST", hint: "Convert any currency and forecast what your imports will cost." }
};

function showPage() {
  const page = PAGES[location.hash.slice(1)] ? location.hash.slice(1) : "overview";
  document.querySelectorAll(".page").forEach(p => p.classList.toggle("active", p.id === "page-" + page));
  document.querySelectorAll(".nav-item").forEach(a => a.classList.toggle("active", a.dataset.page === page));
  const day = new Date().toLocaleDateString("en-US", { weekday: "long" }).toUpperCase();
  $("today").textContent = day + " · " + PAGES[page].eyebrow;
  $("pageHint").textContent = PAGES[page].hint;
  if (page === "currency") {
    if (!forecast) loadForecast(); else drawCharts();
  }
}
window.addEventListener("hashchange", showPage);

function setGreeting() {
  const h = new Date().getHours();
  $("greeting").textContent = h < 12 ? "Good morning" : h < 18 ? "Good afternoon" : "Good evening";
}
setGreeting();

/* ================= Business data ================= */

function setLive(ok) {
  $("liveDot").className = "live-dot " + (ok ? "ok" : "bad");
  $("liveDot").querySelector("span").textContent = ok ? "C backend connected" : "Backend unavailable";
}

let lastStateText = "";
async function refresh(quiet = false) {
  try {
    const next = await api("/api/state");
    setLive(true);
    const text = JSON.stringify(next);
    if (quiet && text === lastStateText) return;     // nothing changed
    lastStateText = text;
    state = next;
    render();
  } catch (e) {
    setLive(false);
    if (!quiet) toast("Could not connect to the C backend.");
  }
}

function render() {
  const b = state.business, products = state.products || [];
  const code = homeCode();

  $("bizName").textContent = b.name || "My business";
  $("bizOwner").textContent = b.owner ? "Owner: " + b.owner : "Business account";
  $("avatar").textContent = (b.name || "MM").split(/\s+/).map(w => w[0]).join("").slice(0, 2).toUpperCase();
  $("currencyIcon").textContent = code;
  $("capital").textContent = money(b.capital);
  const diff = b.capital - b.startingCapital;
  $("capitalFoot").innerHTML = b.startingCapital
    ? `<span class="${diff >= 0 ? "pos" : "neg"}">${diff >= 0 ? "▲" : "▼"} ${money(Math.abs(diff))}</span> since start`
    : "Current business funds";
  $("productCount").textContent = products.length;
  $("totalStock").textContent = state.totalStock;
  $("stockValue").textContent = money(products.reduce((t, p) => t + p.cost * p.stock, 0));
  $("lowStock").textContent = state.lowStockCount;
  $("alertCount").textContent = state.lowStockCount;

  // Currency page defaults: business currency
  if (!$("convTo").value) $("convTo").value = code;
  if (!$("fcHome").value) $("fcHome").value = code;
  $("homeLabel").textContent = code3($("fcHome").value) || code;

  renderStockBars(products);
  renderAlerts(products);
  renderTable(products);
  renderRestockOptions(products);
}

function renderStockBars(products) {
  if (!products.length) { $("stockBars").innerHTML = `<p class="empty">No products yet. Add one with “＋ Add product”.</p>`; return; }
  const max = Math.max(10, ...products.map(p => p.stock));
  $("stockBars").innerHTML = [...products].sort((a, b) => b.stock - a.stock).map(p => `
    <div class="bar-row" title="${escapeHtml(p.name)}: ${p.stock} units">
      <span class="name">${escapeHtml(p.name)}</span>
      <div class="bar-track"><div class="bar-fill ${p.status === "LOW" ? "low" : ""}" data-w="${(p.stock / max * 100).toFixed(1)}"></div></div>
      <span class="num">${p.stock}</span>
    </div>`).join("");
  requestAnimationFrame(() => document.querySelectorAll(".bar-fill").forEach(el => el.style.width = el.dataset.w + "%"));
}

function renderAlerts(products) {
  const low = products.filter(p => p.status === "LOW");
  $("alerts").innerHTML = low.length
    ? low.map(p => `<div class="alert-item"><div><strong>${escapeHtml(p.name)}</strong><small>${p.stock} left · restock recommended</small></div><button class="link-btn" data-restock="${p.id}" type="button">Restock</button></div>`).join("")
    : `<p class="muted">All products are above the low-stock threshold.</p>`;
}

function renderTable(products) {
  const q = $("search").value.toLowerCase();
  let shown = products.filter(p => (p.name.toLowerCase().includes(q) || String(p.id).includes(q)) &&
    (stockFilter === "all" || (stockFilter === "low") === (p.status === "LOW")));
  const value = (p) => sortKey === "margin" ? (p.price ? (p.price - p.cost) / p.price : 0) : p[sortKey];
  shown.sort((a, b) => {
    const x = value(a), y = value(b);
    const r = typeof x === "string" ? x.localeCompare(y) : x - y;
    return sortDesc ? -r : r;
  });
  document.querySelectorAll("th[data-sort]").forEach(th => {
    th.classList.toggle("sorted", th.dataset.sort === sortKey);
    th.classList.toggle("desc", th.dataset.sort === sortKey && sortDesc);
  });

  $("productRows").innerHTML = shown.map(p => {
    const margin = p.price ? (p.price - p.cost) / p.price * 100 : 0;
    return `<tr>
      <td>${escapeHtml(p.name)}</td><td>#${p.id}</td><td>${money(p.cost)}</td><td>${money(p.price)}</td>
      <td class="${margin >= 0 ? "pos" : "neg"}">${num(margin, 1)}%</td><td>${p.stock}</td>
      <td><span class="status ${p.status === "LOW" ? "low" : "ok"}">${p.status === "LOW" ? "LOW STOCK" : "HEALTHY"}</span></td>
      <td><div class="row-actions"><button class="mini-btn" data-restock="${p.id}">Restock</button><button class="mini-btn" data-edit="${p.id}">Edit</button><button class="mini-btn del" data-delete="${p.id}">Delete</button></div></td>
    </tr>`;
  }).join("") || `<tr><td colspan="8" class="empty">No matching products.</td></tr>`;
  $("showing").textContent = `Showing ${shown.length} of ${products.length} products`;
}

function renderRestockOptions(products) {
  const keep = $("restockProduct").value;
  $("restockProduct").innerHTML = products.map(p => `<option value="${p.id}">${escapeHtml(p.name)} · ${p.stock} in stock</option>`).join("");
  if (keep) $("restockProduct").value = keep;
  updateRestockCost();
}

function updateRestockCost() {
  const p = state && state.products.find(x => x.id === Number($("restockProduct").value));
  const units = Number($("restockUnits").value);
  $("restockCost").innerHTML = p && units > 0
    ? `Costs <b>${money(p.cost * units)}</b> · capital after: ${money(state.business.capital - p.cost * units)}`
    : "&nbsp;";
}

/* ================= Inventory actions ================= */

function openAdd() {
  $("productForm").reset(); $("editId").value = ""; $("dialogTitle").textContent = "Add product";
  $("stockLabel").style.display = "block"; $("productStock").required = true;
  updateMarginHint();
  $("productDialog").showModal();
}

function openEdit(id) {
  const p = state.products.find(x => x.id === id); if (!p) return;
  $("productForm").reset(); $("editId").value = id; $("dialogTitle").textContent = "Edit product";
  $("productName").value = p.name; $("productCost").value = p.cost; $("productPrice").value = p.price;
  $("stockLabel").style.display = "none"; $("productStock").required = false;
  updateMarginHint();
  $("productDialog").showModal();
}

function updateMarginHint() {
  const c = Number($("productCost").value), s = Number($("productPrice").value);
  $("marginHint").innerHTML = c > 0 && s > 0
    ? `Profit per unit: <b class="${s >= c ? "pos" : "neg"}">${money(s - c)}</b> (${num((s - c) / s * 100, 1)}% margin)`
    : "Prices must be at least 0.01. Product names cannot contain commas.";
}

function askConfirm(title, text) {
  return new Promise(resolve => {
    $("confirmTitle").textContent = title;
    $("confirmText").textContent = text;
    $("confirmDialog").returnValue = "";
    $("confirmDialog").showModal();
    $("confirmDialog").addEventListener("close", () => resolve($("confirmDialog").returnValue === "yes"), { once: true });
  });
}

function goRestock(id) {
  location.hash = "#overview";
  $("restockProduct").value = id;
  $("restockUnits").focus();
  updateRestockCost();
}

$("addOpen").addEventListener("click", openAdd);
$("dialogClose").addEventListener("click", () => $("productDialog").close());
$("cancelDialog").addEventListener("click", () => $("productDialog").close());
$("productCost").addEventListener("input", updateMarginHint);
$("productPrice").addEventListener("input", updateMarginHint);
$("search").addEventListener("input", () => renderTable(state.products));
$("restockProduct").addEventListener("change", updateRestockCost);
$("restockUnits").addEventListener("input", updateRestockCost);
$("alerts").addEventListener("click", e => { if (e.target.dataset.restock) goRestock(e.target.dataset.restock); });

document.querySelectorAll("th[data-sort]").forEach(th => th.addEventListener("click", () => {
  if (sortKey === th.dataset.sort) sortDesc = !sortDesc; else { sortKey = th.dataset.sort; sortDesc = false; }
  renderTable(state.products);
}));

$("stockFilter").addEventListener("click", e => {
  if (!e.target.dataset.filter) return;
  stockFilter = e.target.dataset.filter;
  document.querySelectorAll("#stockFilter .chip").forEach(c => c.classList.toggle("active", c === e.target));
  renderTable(state.products);
});

$("productRows").addEventListener("click", async e => {
  const { edit, delete: del, restock } = e.target.dataset;
  if (edit) openEdit(Number(edit));
  if (restock) goRestock(restock);
  if (del) {
    const p = state.products.find(x => x.id === Number(del));
    if (!(await askConfirm("Delete product?", `“${p ? p.name : "#" + del}” will be removed from your inventory.`))) return;
    try { await api(`/api/products/${del}`, { method: "DELETE" }); await refresh(); toast("Product deleted."); }
    catch (err) { toast(err.message); }
  }
});

$("productForm").addEventListener("submit", async e => {
  e.preventDefault();
  const id = $("editId").value;
  const payload = { name: $("productName").value.trim(), cost: Number($("productCost").value),
                    price: Number($("productPrice").value), stock: Number($("productStock").value || 0) };
  if (payload.name.includes(",")) { toast("Product names cannot contain commas."); return; }
  try {
    if (id) await api(`/api/products/${id}`, { method: "PUT", body: JSON.stringify(payload) });
    else await api("/api/products", { method: "POST", body: JSON.stringify(payload) });
    $("productDialog").close(); await refresh(); toast(id ? "Product updated." : "Product added.");
  } catch (err) { toast(err.message); }
});

$("restockForm").addEventListener("submit", async e => {
  e.preventDefault();
  const id = Number($("restockProduct").value), units = Number($("restockUnits").value);
  try {
    await api("/api/restock", { method: "POST", body: JSON.stringify({ id, units }) });
    $("restockUnits").value = ""; await refresh(); toast(`Restocked ${units} units.`);
  } catch (err) { toast(err.message); }
});

// "/" jumps to the product search
document.addEventListener("keydown", e => {
  if (e.key === "/" && !/INPUT|SELECT|TEXTAREA/.test(document.activeElement.tagName) && !document.querySelector("dialog[open]")) {
    e.preventDefault(); location.hash = "#inventory"; $("search").focus();
  }
});

/* ================= Currency: converter ================= */

async function loadCurrencies() {
  try {
    const data = await api("/api/currencies");
    $("currencyList").innerHTML = data.currencies.map(c => `<option value="${c.code}">${escapeHtml(c.name)}</option>`).join("");
  } catch (e) { /* the inputs still accept any 3-letter code */ }
}

async function convert() {
  const from = code3($("convFrom").value), to = code3($("convTo").value);
  const amount = Number($("convAmount").value);
  if (!isCode(from) || !isCode(to) || !(amount >= 0)) {
    $("convResult").textContent = "–"; $("convRate").textContent = "Enter an amount and two 3-letter codes, e.g. USD → THB."; return;
  }
  $("convResult").parentElement.classList.add("loading");
  try {
    const d = await api("/api/currency/convert", { method: "POST", body: JSON.stringify({ from, to, amount }) });
    $("convResult").textContent = money(d.result, to);
    $("convRate").textContent = `1 ${from} = ${rateFmt(d.rate)} ${to}   ·   1 ${to} = ${rateFmt(1 / d.rate)} ${from}`;
    setBadge("convertBadge", d.offline);
  } catch (err) {
    $("convResult").textContent = "–"; $("convRate").textContent = err.message; setBadge("convertBadge", null);
  }
  $("convResult").parentElement.classList.remove("loading");
}
const convertSoon = debounce(convert, 450);
["convAmount", "convFrom", "convTo"].forEach(id => $(id).addEventListener("input", convertSoon));
$("swapBtn").addEventListener("click", () => {
  [$("convFrom").value, $("convTo").value] = [$("convTo").value, $("convFrom").value];
  convert();
});

function setBadge(id, offline) {
  $(id).className = "badge " + (offline === null ? "" : offline ? "offline" : "live");
  $(id).textContent = offline === null ? "" : offline ? "OFFLINE · SAVED RATES" : "LIVE RATES";
}

/* ================= Currency: import forecast ================= */

let forecastDays = 60;

async function loadForecast() {
  const foreign = code3($("fcForeign").value), home = code3($("fcHome").value) || homeCode();
  const amount = Number($("fcAmount").value);
  $("amountCode").textContent = isCode(foreign) ? `(${foreign})` : "";
  $("homeLabel").textContent = home;
  if (!isCode(foreign) || !isCode(home) || !(amount >= 0)) return;
  if (foreign === home) { toast("Pick a supplier currency different from your business currency."); return; }

  document.querySelector("#page-currency .chart-grid").classList.add("loading");
  try {
    forecast = await api("/api/currency/forecast", {
      method: "POST", body: JSON.stringify({ foreign, home, amount, days: forecastDays })
    });
    renderForecast();
  } catch (err) {
    toast(err.message);
  }
  document.querySelector("#page-currency .chart-grid").classList.remove("loading");
}
const forecastSoon = debounce(loadForecast, 600);
["fcForeign", "fcHome", "fcAmount"].forEach(id => $(id).addEventListener("input", forecastSoon));
$("daysPicker").addEventListener("click", e => {
  if (!e.target.dataset.days) return;
  forecastDays = Number(e.target.dataset.days);
  document.querySelectorAll("#daysPicker .chip").forEach(c => c.classList.toggle("active", c === e.target));
  loadForecast();
});

function renderForecast() {
  const f = forecast;
  $("fcCurrent").textContent = rateFmt(f.currentRate);
  $("fcPair").textContent = `${f.home} per 1 ${f.foreign} · ${f.lastDate}`;
  $("fcForecast").textContent = rateFmt(f.forecastRate);
  $("fcPeriod").textContent = `${f.period}-day moving average`;
  $("fcChange").textContent = (f.changePct >= 0 ? "+" : "") + num(f.changePct) + "%";
  $("fcTrend").textContent = `${f.trend} since ${f.firstDate}`;
  $("fcTrendIcon").textContent = f.changePct > 0.5 ? "↗" : f.changePct < -0.5 ? "↘" : "→";
  $("fcImpact").textContent = (f.impact >= 0 ? "+" : "−") + money(Math.abs(f.impact), f.home);
  $("fcAdvice").textContent = f.impact > 0.005 ? "May get more expensive: consider buying now"
    : f.impact < -0.005 ? "May get cheaper: waiting could save money" : "No real change expected";
  $("fcImpactCard").className = "metric-card " + (f.impact > 0.005 ? "up" : f.impact < -0.005 ? "down" : "");
  $("historyNote").textContent = `${f.foreign} → ${f.home}, ${f.count} daily rates (${f.firstDate} to ${f.lastDate}). Hover to see each day.`;
  $("costNote").textContent = `${num(f.amount)} ${f.foreign} paid in ${f.home}`;
  setBadge("fcBadge", f.offline);

  const lo = Math.min(f.lowRate, f.forecastRate), hi = Math.max(f.highRate, f.forecastRate);
  const pos = (r) => hi > lo ? (r - lo) / (hi - lo) * 100 : 50;
  $("rateSummary").innerHTML = [
    ["Lowest", f.lowRate], ["Average", f.averageRate], ["Latest", f.currentRate],
    ["Highest", f.highRate], ["Forecast", f.forecastRate]
  ].map(([label, r]) => `<div class="rs-row"><span class="label">${label}</span>
      <div class="rs-track"><span class="rs-dot ${label === "Forecast" ? "forecast" : ""}" style="left:${pos(r)}%"></span></div>
      <span class="val">${rateFmt(r)}</span></div>`).join("");
  drawCharts();
}

/* ================= Charts (plain canvas, follow the theme) ================= */

function setupCanvas(canvas, height) {
  const ratio = window.devicePixelRatio || 1;
  const width = canvas.clientWidth;
  canvas.width = width * ratio; canvas.height = height * ratio;
  const ctx = canvas.getContext("2d");
  ctx.setTransform(ratio, 0, 0, ratio, 0, 0);
  ctx.clearRect(0, 0, width, height);
  ctx.font = "11px " + css("--font");
  return { ctx, width, height };
}

let historyPoints = [];   // for the hover tooltip

function drawHistoryChart() {
  const canvas = $("historyChart");
  if (!forecast || !canvas.clientWidth) return;
  const { ctx, width, height } = setupCanvas(canvas, 280);
  const h = forecast.history;
  const values = h.map(x => x.rate).concat(forecast.forecastRate);
  let min = Math.min(...values), max = Math.max(...values);
  const pad = (max - min) * 0.12 || max * 0.01;
  min -= pad; max += pad;

  const left = 62, right = width - 20, top = 14, bottom = height - 30;
  const n = h.length;                       // + 1 forecast point
  const x = (i) => left + (right - left) * i / n;
  const y = (v) => bottom - (v - min) / (max - min) * (bottom - top);

  // grid + labels
  ctx.fillStyle = css("--faint"); ctx.strokeStyle = css("--line"); ctx.lineWidth = 1;
  for (let i = 0; i <= 4; i++) {
    const v = max - (max - min) * i / 4, yy = y(v);
    ctx.beginPath(); ctx.moveTo(left, yy); ctx.lineTo(right, yy); ctx.stroke();
    ctx.textAlign = "right"; ctx.fillText(rateFmt(v), left - 8, yy + 4);
  }
  ctx.textAlign = "left"; ctx.fillText(h[0].date, left, height - 8);
  ctx.textAlign = "right"; ctx.fillText(h[n - 1].date + "  →  forecast", right, height - 8);

  // area under the line
  const accent = css("--accent");
  const grad = ctx.createLinearGradient(0, top, 0, bottom);
  grad.addColorStop(0, accent + "55"); grad.addColorStop(1, accent + "00");
  ctx.beginPath(); ctx.moveTo(x(0), bottom);
  h.forEach((p, i) => ctx.lineTo(x(i), y(p.rate)));
  ctx.lineTo(x(n - 1), bottom); ctx.closePath(); ctx.fillStyle = grad; ctx.fill();

  // rate line
  ctx.beginPath(); ctx.strokeStyle = accent; ctx.lineWidth = 2.2; ctx.lineJoin = "round";
  h.forEach((p, i) => i ? ctx.lineTo(x(i), y(p.rate)) : ctx.moveTo(x(i), y(p.rate)));
  ctx.stroke();

  // average line
  ctx.setLineDash([3, 4]); ctx.strokeStyle = css("--muted"); ctx.lineWidth = 1;
  ctx.beginPath(); ctx.moveTo(left, y(forecast.averageRate)); ctx.lineTo(right, y(forecast.averageRate)); ctx.stroke();
  ctx.fillStyle = css("--muted"); ctx.textAlign = "left"; ctx.fillText("avg", left + 4, y(forecast.averageRate) - 5);

  // dashed forecast step
  const warn = css("--warn");
  ctx.strokeStyle = warn; ctx.lineWidth = 2; ctx.setLineDash([5, 4]);
  ctx.beginPath(); ctx.moveTo(x(n - 1), y(h[n - 1].rate)); ctx.lineTo(x(n), y(forecast.forecastRate)); ctx.stroke();
  ctx.setLineDash([]);
  ctx.fillStyle = warn; ctx.beginPath(); ctx.arc(x(n), y(forecast.forecastRate), 4.5, 0, Math.PI * 2); ctx.fill();
  ctx.fillStyle = accent; ctx.beginPath(); ctx.arc(x(n - 1), y(h[n - 1].rate), 4, 0, Math.PI * 2); ctx.fill();

  historyPoints = h.map((p, i) => ({ x: x(i), y: y(p.rate), label: `${p.date}: ${rateFmt(p.rate)} ${forecast.home}` }))
    .concat({ x: x(n), y: y(forecast.forecastRate), label: `Forecast: ${rateFmt(forecast.forecastRate)} ${forecast.home}` });
}

function drawCostChart() {
  const canvas = $("costChart");
  if (!forecast || !canvas.clientWidth) return;
  const { ctx, width, height } = setupCanvas(canvas, 280);
  const vals = [forecast.currentCost, forecast.forecastCost];
  const labels = ["Cost today", "Forecast cost"];
  const max = Math.max(...vals) * 1.18 || 1;
  const left = 20, right = width - 20, top = 26, bottom = height - 34;
  const barW = Math.min(90, (right - left) / 4);
  const colours = [css("--accent"), forecast.impact > 0.005 ? css("--danger") : forecast.impact < -0.005 ? css("--good") : css("--warn")];

  ctx.strokeStyle = css("--line"); ctx.beginPath(); ctx.moveTo(left, bottom); ctx.lineTo(right, bottom); ctx.stroke();
  vals.forEach((v, i) => {
    const cx = left + (right - left) * (i === 0 ? 0.3 : 0.7);
    const bh = v / max * (bottom - top);
    ctx.fillStyle = colours[i];
    roundRect(ctx, cx - barW / 2, bottom - bh, barW, bh, 7);
    ctx.textAlign = "center";
    ctx.fillStyle = css("--ink"); ctx.font = "600 12px " + css("--font");
    ctx.fillText(money(v, forecast.home), cx, bottom - bh - 8);
    ctx.fillStyle = css("--muted"); ctx.font = "11px " + css("--font");
    ctx.fillText(labels[i], cx, height - 12);
  });
}

function roundRect(ctx, x, y, w, h, r) {
  r = Math.min(r, h / 2, w / 2);
  ctx.beginPath();
  ctx.moveTo(x, y + h); ctx.lineTo(x, y + r); ctx.quadraticCurveTo(x, y, x + r, y);
  ctx.lineTo(x + w - r, y); ctx.quadraticCurveTo(x + w, y, x + w, y + r); ctx.lineTo(x + w, y + h);
  ctx.closePath(); ctx.fill();
}

function drawCharts() { drawHistoryChart(); drawCostChart(); }

$("historyChart").addEventListener("mousemove", e => {
  if (!historyPoints.length) return;
  const r = e.target.getBoundingClientRect(), mx = e.clientX - r.left;
  let best = historyPoints[0];
  historyPoints.forEach(p => { if (Math.abs(p.x - mx) < Math.abs(best.x - mx)) best = p; });
  drawHistoryChart();
  const ctx = e.target.getContext("2d");
  ctx.strokeStyle = css("--faint"); ctx.lineWidth = 1;
  ctx.beginPath(); ctx.moveTo(best.x, 14); ctx.lineTo(best.x, 250); ctx.stroke();
  ctx.fillStyle = css("--surface"); ctx.strokeStyle = css("--accent"); ctx.lineWidth = 2;
  ctx.beginPath(); ctx.arc(best.x, best.y, 5, 0, Math.PI * 2); ctx.fill(); ctx.stroke();
  $("tooltip").textContent = best.label;
  $("tooltip").style.left = (r.left + best.x + 12) + "px";
  $("tooltip").style.top = (r.top + best.y - 34) + "px";
  $("tooltip").classList.add("show");
});
$("historyChart").addEventListener("mouseleave", () => { $("tooltip").classList.remove("show"); drawHistoryChart(); });
window.addEventListener("resize", debounce(drawCharts, 150));

/* ================= Start ================= */

(async function start() {
  await refresh();
  await loadCurrencies();
  showPage();
  convert();
  // pick up changes made in the terminal program (shared business.csv)
  setInterval(() => {
    if (!document.hidden && !document.querySelector("dialog[open]")) refresh(true);
  }, 5000);
})();
