
const $ = (id) => document.getElementById(id);
let state = null;

const money = (n) => "฿" + Number(n).toLocaleString("en-US", {
  minimumFractionDigits: 2,
  maximumFractionDigits: 2
});

async function api(path, options = {}) {
  const res = await fetch(path, {
    headers: { "Content-Type": "application/json" },
    ...options
  });

  const data = await res.json().catch(() => ({
    error: "Invalid server response"
  }));

  if (!res.ok) {
    throw new Error(data.error || data.message || "Request failed");
  }

  return data;
}

function toast(message) {
  $("toast").textContent = message;
  $("toast").classList.add("show");
  setTimeout(() => $("toast").classList.remove("show"), 2600);
}

async function refresh() {
  try {
    state = await api("/api/state");
    render();
    document.querySelector(".live-dot").textContent = "● C backend connected";
  } catch (e) {
    document.querySelector(".live-dot").textContent = "● Backend unavailable";
    toast("Could not connect to the C backend.");
  }
}

function render() {
  const products = state.products || [];

  $("capital").textContent = money(state.business.capital);
  $("productCount").textContent = products.length;
  $("totalStock").textContent = state.totalStock;
  $("lowStock").textContent = state.lowStockCount;
  $("alertCount").textContent = state.lowStockCount;

  const q = $("search").value.toLowerCase();

  const shown = products.filter(p =>
    p.name.toLowerCase().includes(q) || String(p.id).includes(q)
  );

  $("productRows").innerHTML = shown.map(p => `
    <tr>
      <td>${escapeHtml(p.name)}</td>
      <td>#${p.id}</td>
      <td>${money(p.cost)}</td>
      <td>${money(p.price)}</td>
      <td>${p.stock}</td>
      <td>
        <span class="status ${p.status === "LOW" ? "low" : "ok"}">
          ${p.status === "LOW" ? "LOW STOCK" : "HEALTHY"}
        </span>
      </td>
      <td>
        <div class="row-actions">
          <button class="mini-btn" data-edit="${p.id}">Edit</button>
          <button class="mini-btn" data-delete="${p.id}">Delete</button>
        </div>
      </td>
    </tr>
  `).join("") || `<tr><td colspan="7">No matching products.</td></tr>`;

  $("showing").textContent = `Showing ${shown.length} of ${products.length} products`;

  const low = products.filter(p => p.status === "LOW");

  $("alerts").innerHTML = low.length
    ? low.map(p => `
      <div class="alert-item">
        <div>
          <strong>${escapeHtml(p.name)}</strong>
          <small>Restock recommended</small>
        </div>
        <span class="alert-stock">${p.stock} left</span>
      </div>
    `).join("")
    : `<p class="muted">All products are above the low-stock threshold.</p>`;

  $("restockProduct").innerHTML = products.map(p =>
    `<option value="${p.id}">${escapeHtml(p.name)} · ${p.stock} in stock</option>`
  ).join("");
}

function escapeHtml(s) {
  return String(s).replace(/[&<>"']/g, c => ({
    "&": "&amp;",
    "<": "&lt;",
    ">": "&gt;",
    '"': "&quot;",
    "'": "&#39;"
  }[c]));
}

function openAdd() {
  $("productForm").reset();
  $("editId").value = "";
  $("dialogTitle").textContent = "Add product";
  $("stockLabel").style.display = "block";
  $("productStock").required = true;
  $("productDialog").showModal();
}

function openEdit(id) {
  const p = state.products.find(x => x.id === id);
  if (!p) return;

  $("productForm").reset();
  $("editId").value = id;
  $("dialogTitle").textContent = "Edit product";
  $("productName").value = p.name;
  $("productCost").value = p.cost;
  $("productPrice").value = p.price;
  $("stockLabel").style.display = "none";
  $("productStock").required = false;
  $("productDialog").showModal();
}

$("addOpen").addEventListener("click", openAdd);
$("dialogClose").addEventListener("click", () => $("productDialog").close());
$("cancelDialog").addEventListener("click", () => $("productDialog").close());
$("search").addEventListener("input", render);

$("productRows").addEventListener("click", async e => {
  const edit = e.target.dataset.edit;
  const del = e.target.dataset.delete;

  if (edit) openEdit(Number(edit));

  if (del && confirm("Delete this product?")) {
    try {
      await api(`/api/products/${del}`, { method: "DELETE" });
      await refresh();
      toast("Product deleted.");
    } catch (err) {
      toast(err.message);
    }
  }
});

$("productForm").addEventListener("submit", async e => {
  e.preventDefault();

  const id = $("editId").value;

  const payload = {
    name: $("productName").value.trim(),
    cost: Number($("productCost").value),
    price: Number($("productPrice").value),
    stock: Number($("productStock").value || 0)
  };

  if (payload.name.includes(",")) {
    toast("Product names cannot contain commas.");
    return;
  }

  try {
    if (id) {
      await api(`/api/products/${id}`, {
        method: "PUT",
        body: JSON.stringify(payload)
      });
    } else {
      await api("/api/products", {
        method: "POST",
        body: JSON.stringify(payload)
      });
    }

    $("productDialog").close();
    await refresh();
    toast(id ? "Product updated." : "Product added.");
  } catch (err) {
    toast(err.message);
  }
});

$("restockForm").addEventListener("submit", async e => {
  e.preventDefault();

  const id = Number($("restockProduct").value);
  const units = Number($("restockUnits").value);

  try {
    await api("/api/restock", {
      method: "POST",
      body: JSON.stringify({ id, units })
    });

    $("restockUnits").value = "";
    await refresh();
    toast(`Successfully restocked ${units} units.`);
  } catch (err) {
    toast(err.message);
  }
});

refresh();

// Currency Exchange & Forecast Charts

async function loadCurrencyCharts() {
  const amount = Number($("importAmount").value);

  if (!Number.isFinite(amount) || amount < 0) {
    toast("Please enter a valid import amount.");
    return;
  }

  try {
    const data = await api("/api/currency", {
      method: "POST",
      body: JSON.stringify({ amount })
    });

    console.log("Currency API data:", data);

    drawHistoryChart(data.history);

    drawBarChart(
      "rateChart",
      ["Current Rate", "Forecast Rate"],
      [data.currentRate, data.forecastRate],
      "Exchange Rate (THB)"
    );

    drawBarChart(
      "costChart",
      ["Current Cost", "Forecast Cost"],
      [data.currentCost, data.forecastCost],
      "Import Cost (THB)"
    );

  } catch (err) {
    toast("Currency charts: " + err.message);
    console.error("Currency chart error:", err);
  }
}

function drawHistoryChart(history) {
  const canvas = $("historyChart");
  const ctx = canvas.getContext("2d");

  const width = canvas.clientWidth;
  const height = 280;
  const ratio = window.devicePixelRatio || 1;

  canvas.width = width * ratio;
  canvas.height = height * ratio;
  ctx.scale(ratio, ratio);

  ctx.clearRect(0, 0, width, height);

  if (!history || history.length < 2) return;

  const values = history.map(item => item.rate);
  const min = Math.min(...values) - 0.1;
  const max = Math.max(...values) + 0.1;

  const left = 55;
  const right = width - 15;
  const top = 15;
  const bottom = height - 35;

  ctx.font = "11px sans-serif";
  ctx.fillStyle = "#777";

  for (let i = 0; i <= 4; i++) {
    const y = top + (bottom - top) * i / 4;
    const value = max - (max - min) * i / 4;

    ctx.strokeStyle = "#e8ece9";
    ctx.beginPath();
    ctx.moveTo(left, y);
    ctx.lineTo(right, y);
    ctx.stroke();

    ctx.fillText(value.toFixed(2), 5, y + 4);
  }

  ctx.strokeStyle = "#18865b";
  ctx.lineWidth = 2.5;
  ctx.beginPath();

  values.forEach((value, i) => {
    const x = left + (right - left) * i / (values.length - 1);
    const y = bottom - (value - min) / (max - min) * (bottom - top);

    if (i === 0) ctx.moveTo(x, y);
    else ctx.lineTo(x, y);
  });

  ctx.stroke();

  ctx.fillStyle = "#18865b";

  values.forEach((value, i) => {
    const x = left + (right - left) * i / (values.length - 1);
    const y = bottom - (value - min) / (max - min) * (bottom - top);

    ctx.beginPath();
    ctx.arc(x, y, 3, 0, Math.PI * 2);
    ctx.fill();
  });

  ctx.fillStyle = "#777";
  ctx.fillText(history[0].date, left, height - 8);
  ctx.fillText(history[history.length - 1].date, right - 75, height - 8);
}

function drawBarChart(canvasId, labels, values, title) {
  const canvas = $(canvasId);
  const ctx = canvas.getContext("2d");

  const width = canvas.clientWidth;
  const height = 280;
  const ratio = window.devicePixelRatio || 1;

  canvas.width = width * ratio;
  canvas.height = height * ratio;
  ctx.scale(ratio, ratio);

  ctx.clearRect(0, 0, width, height);

  const max = canvasId === "costChart"
  ? Math.max(800000, Math.max(...values) * 1.2)
  : Math.max(...values) * 1.2;
  const left = 55;
  const right = width - 15;
  const top = 20;
  const bottom = height - 45;

  ctx.font = "11px sans-serif";
  ctx.fillStyle = "#777";

  for (let i = 0; i <= 4; i++) {
    const y = top + (bottom - top) * i / 4;
    const value = max * (1 - i / 4);

    ctx.strokeStyle = "#e8ece9";
    ctx.beginPath();
    ctx.moveTo(left, y);
    ctx.lineTo(right, y);
    ctx.stroke();

    ctx.fillText(value.toLocaleString("en-US", {
      maximumFractionDigits: 0
    }), 5, y + 4);
  }

  const barWidth = Math.min(70, (right - left) / 4);

  const positions = [
    left + (right - left) * 0.3,
    left + (right - left) * 0.7
  ];

  values.forEach((value, i) => {
    const barHeight = (value / max) * (bottom - top);
    const x = positions[i] - barWidth / 2;
    const y = bottom - barHeight;

    ctx.fillStyle = i === 0 ? "#18865b" : "#79b99b";
    ctx.fillRect(x, y, barWidth, barHeight);

    ctx.fillStyle = "#333";
    ctx.textAlign = "center";

    ctx.fillText(
      value.toLocaleString("en-US", {
        maximumFractionDigits: 2
      }),
      positions[i],
      y - 8
    );

    ctx.fillStyle = "#777";
    ctx.fillText(labels[i], positions[i], height - 18);
  });

  ctx.textAlign = "left";
}

$("loadCurrency").addEventListener("click", () => {
  console.log("Update Charts button clicked");
  loadCurrencyCharts();
});

window.addEventListener("resize", () => {
  if ($("historyChart").width > 0) {
    loadCurrencyCharts();
  }
});

loadCurrencyCharts();
