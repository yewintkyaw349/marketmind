/*
 * dashboard.js - live overview built from real sales and stock data.
 */
import { $, api, money, number, escapeHtml, requireLogin, setupBusinessSelect,
         downloadCsv, shortDate, LOW_STOCK_THRESHOLD } from './common.js';

let business = null;

function showError(message) {
  $('dashboardMessage').textContent = message;
  $('dashboardMessage').classList.add('visible');
}

async function load(active) {
  business = active;
  $('dashboardMessage').classList.remove('visible');
  const id = business.id;

  try {
    const [salesData, finance, inventory, list] = await Promise.all([
      api(`/api/businesses/${id}/sales/summary`),
      api(`/api/businesses/${id}/finance/summary`),
      api(`/api/businesses/${id}/products`),
      api(`/api/businesses/${id}/sales`)
    ]);

    const s = salesData.summary;
    const f = finance.summary;
    const daily = salesData.daily || [];

    $('todayRevenue').textContent = money(s.today_revenue_minor_units, business);
    $('todayRevenueCaption').textContent = `${number(s.total_transactions)} sales all time · ${money(s.total_revenue_minor_units, business)}`;
    $('todayTransactions').textContent = number(s.today_transactions);
    $('todayUnits').textContent = `${number(s.today_units)} units sold today`;
    $('todayProfit').textContent = money(s.today_profit_minor_units, business);
    $('allTimeProfit').textContent = `${money(s.total_profit_minor_units, business)} all time`;
    $('capital').textContent = money(f.current_capital_minor_units, business);
    $('inventoryValue').textContent = `${money(f.inventory_value_minor_units, business)} in stock`;

    renderTrend(daily);
    renderChart(daily);
    renderRecent(list.sales || []);
    renderTop(salesData.top_products || []);
    renderDistribution(inventory.products || []);
    renderAttention(inventory.products || []);

    $('lastUpdated').textContent = `Updated ${new Date().toLocaleTimeString([], { hour: '2-digit', minute: '2-digit' })}`;
  } catch (error) {
    showError(error.message);
  }
}

function renderTrend(daily) {
  const trend = $('revenueTrend');
  const today = daily.at(-1)?.revenue_minor_units || 0;
  const yesterday = daily.at(-2)?.revenue_minor_units || 0;

  if (!yesterday) {
    trend.textContent = today ? 'New today' : 'No sales yet';
    return;
  }

  const change = Math.round((today - yesterday) / yesterday * 100);
  trend.textContent = `${change >= 0 ? '▲' : '▼'} ${Math.abs(change)}% vs yesterday`;
}

function renderChart(daily) {
  const root = $('revenueChart');
  const total = daily.reduce((sum, d) => sum + d.revenue_minor_units, 0);
  $('periodTotal').textContent = `${money(total, business)} from ${number(daily.reduce((n, d) => n + d.transactions, 0))} sales`;

  if (!total) {
    root.innerHTML = '<div class="chart-empty" style="width:100%">No sales in the last 14 days. Record one on the Sales page.</div>';
    return;
  }

  const max = Math.max(...daily.map(d => d.revenue_minor_units), 1);
  root.innerHTML = daily.map((d, i) => {
    const height = d.revenue_minor_units ? Math.max(4, d.revenue_minor_units / max * 100) : 2;
    const date = new Date(`${d.date}T00:00:00`);
    const label = date.toLocaleDateString([], { day: 'numeric', month: 'short' });
    return `<div class="bar ${i === daily.length - 1 ? 'today' : ''}" title="${escapeHtml(label)}: ${escapeHtml(money(d.revenue_minor_units, business))}">
      <em>${escapeHtml(money(d.revenue_minor_units, business))}</em>
      <i style="height:${height}%"></i><span>${escapeHtml(i % 2 === daily.length % 2 ? label : '')}</span></div>`;
  }).join('');
}

function renderRecent(sales) {
  const root = $('recentSales');
  if (!sales.length) {
    root.innerHTML = '<p class="chart-empty">No sales yet.</p>';
    return;
  }
  root.innerHTML = sales.slice(0, 5).map(sale => `
    <div class="list-row no-link">
      <span class="avatar">#${sale.id}</span>
      <span><strong>${number(sale.unit_count)} units · ${escapeHtml(sale.payment_method)}</strong><small>${escapeHtml(shortDate(sale.created_at))}</small></span>
      <span class="amount ${sale.status === 'REFUNDED' ? 'red' : ''}">${sale.status === 'REFUNDED' ? 'Refunded' : escapeHtml(money(sale.total_minor_units, business))}</span>
    </div>`).join('');
}

function renderTop(products) {
  const root = $('topProducts');
  if (!products.length) {
    root.innerHTML = '<p class="chart-empty">Your best sellers will show up here.</p>';
    return;
  }
  root.innerHTML = products.map((p, i) => `
    <div class="list-row no-link">
      <span class="avatar">${i + 1}</span>
      <span><strong>${escapeHtml(p.product_name)}</strong><small>${number(p.units)} sold · profit ${escapeHtml(money(p.profit_minor_units, business))}</small></span>
      <span class="amount green">${escapeHtml(money(p.revenue_minor_units, business))}</span>
    </div>`).join('');
}

function renderDistribution(products) {
  const out = products.filter(p => Number(p.stock_quantity) === 0).length;
  const low = products.filter(p => p.stock_quantity > 0 && p.stock_quantity < LOW_STOCK_THRESHOLD).length;
  const healthy = products.length - low - out;
  const total = products.length || 1;
  const hp = Math.round(healthy / total * 100);
  const lp = Math.round(low / total * 100);

  $('stockDonut').style.background = products.length
    ? `conic-gradient(var(--green) 0 ${hp}%, var(--amber) ${hp}% ${hp + lp}%, var(--red) ${hp + lp}% 100%)`
    : '';
  $('healthyPercent').textContent = products.length ? `${hp}%` : '—';
  $('healthyCount').textContent = healthy;
  $('lowCount').textContent = low;
  $('outCount').textContent = out;
}

function renderAttention(products) {
  const root = $('attentionList');
  const flagged = products.filter(p => p.stock_quantity < LOW_STOCK_THRESHOLD)
    .sort((a, b) => a.stock_quantity - b.stock_quantity).slice(0, 5);

  if (!products.length) {
    root.innerHTML = '<p class="chart-empty">No products yet. Add some in Inventory.</p>';
    return;
  }
  if (!flagged.length) {
    root.innerHTML = '<div class="all-good"><span>✓</span><div><strong>Stock levels look good</strong><small>Nothing is below 10 units.</small></div></div>';
    return;
  }
  root.innerHTML = flagged.map(p => `
    <div class="attention-row">
      <span class="product-avatar">${escapeHtml(p.name.slice(0, 1).toUpperCase())}</span>
      <span class="attention-name"><strong>${escapeHtml(p.name)}</strong><small>Product #${p.id}</small></span>
      <span class="stock-quantity ${p.stock_quantity === 0 ? 'empty' : ''}">${number(p.stock_quantity)} <small>left</small></span>
      <a href="/inventory.html" aria-label="Restock ${escapeHtml(p.name)}">↗</a>
    </div>`).join('');
}

async function init() {
  if (!requireLogin()) return;

  try {
    const me = await api('/api/auth/me');
    $('welcomeMessage').textContent = `Welcome back, ${me.user.username}`;
    $('dashboardDate').textContent = new Date().toLocaleDateString(undefined,
      { weekday: 'long', month: 'long', day: 'numeric', year: 'numeric' });

    const active = await setupBusinessSelect($('dashboardBusinessSelect'), load);
    if (!active) {
      showError('Create a business first (Businesses page) to see your dashboard.');
    }

    $('exportSales').addEventListener('click', () =>
      business && downloadCsv(business.id, 'sales').catch(e => showError(e.message)));
  } catch (error) {
    showError(error.message);
  }
}

init();
