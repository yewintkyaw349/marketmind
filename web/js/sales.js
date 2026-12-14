/*
 * sales.js - point of sale page: cart, checkout, history, refunds, CSV.
 */
import { $, api, money, number, escapeHtml, toMinor, requireLogin,
         setupBusinessSelect, downloadCsv, shortDate } from './common.js';

let business = null;
let products = [];
let sales = [];
let cart = new Map(); // product_id -> quantity
let payment = 'CASH';
let statusFilter = 'ALL';
let openSaleId = 0;

function message(text, type = 'error') {
  const box = $('salesMessage');
  box.textContent = text;
  box.className = `message ${type}`;
  if (type === 'success') setTimeout(() => { if (box.textContent === text) box.textContent = ''; }, 5000);
}

async function load(active) {
  business = active;
  cart.clear();
  $('currencyLabel').textContent = business.currency_code;
  $('discount').step = business.minor_unit_digits > 0 ? (1 / Math.pow(10, business.minor_unit_digits)).toString() : '1';
  await refresh();
}

async function refresh() {
  try {
    const id = business.id;
    const [inventory, list, summary, finance] = await Promise.all([
      api(`/api/businesses/${id}/products`),
      api(`/api/businesses/${id}/sales`),
      api(`/api/businesses/${id}/sales/summary`),
      api(`/api/businesses/${id}/finance/summary`)
    ]);
    products = inventory.products || [];
    sales = list.sales || [];

    const s = summary.summary;
    $('kpiRevenue').textContent = money(s.today_revenue_minor_units, business);
    $('kpiRevenueSub').textContent = `Profit ${money(s.today_profit_minor_units, business)}`;
    $('kpiTransactions').textContent = number(s.today_transactions);
    $('kpiUnits').textContent = `${number(s.today_units)} units sold today`;
    $('kpiAverage').textContent = s.total_transactions
      ? money(Math.round(s.total_revenue_minor_units / s.total_transactions), business) : '—';
    $('kpiRefunds').textContent = number(s.refunded_transactions);
    $('cashBalance').textContent = `Cash ${money(finance.summary.current_capital_minor_units, business)}`;

    renderPicker();
    renderCart();
    renderSales();
  } catch (error) {
    message(error.message);
  }
}

function renderPicker() {
  const root = $('productPicker');
  const query = $('productSearch').value.trim().toLowerCase();
  const shown = products.filter(p => p.name.toLowerCase().includes(query));

  if (!products.length) {
    root.innerHTML = '<p class="chart-empty">No products yet. Add them on the Inventory page.</p>';
    return;
  }
  if (!shown.length) {
    root.innerHTML = '<p class="chart-empty">No product matches your search.</p>';
    return;
  }

  root.innerHTML = shown.map(p => {
    const left = p.stock_quantity - (cart.get(p.id) || 0);
    const badge = p.stock_quantity === 0 ? 'red' : p.stock_quantity < 10 ? 'amber' : 'green';
    return `<button type="button" class="pick" data-id="${p.id}" ${left <= 0 ? 'disabled' : ''}>
      <strong>${escapeHtml(p.name)}</strong>
      <span class="price">${escapeHtml(money(p.selling_price_minor_units, business))}</span>
      <small><span class="badge ${badge}">${number(left)} in stock</span></small>
    </button>`;
  }).join('');
}

function cartTotals() {
  let subtotal = 0;
  let cost = 0;
  for (const [id, qty] of cart) {
    const p = products.find(x => x.id === id);
    if (!p) continue;
    subtotal += p.selling_price_minor_units * qty;
    cost += p.cost_price_minor_units * qty;
  }
  const discountValue = toMinor($('discount').value || '0', business);
  const discount = Number.isNaN(discountValue) ? -1 : discountValue;
  return { subtotal, cost, discount, total: subtotal - Math.max(discount, 0) };
}

function renderCart() {
  const root = $('cartLines');

  if (!cart.size) {
    root.innerHTML = '<p class="chart-empty" style="min-height:90px">Cart is empty.</p>';
  } else {
    root.innerHTML = [...cart].map(([id, qty]) => {
      const p = products.find(x => x.id === id);
      return `<div class="cart-line">
        <span><strong>${escapeHtml(p.name)}</strong><small>${escapeHtml(money(p.selling_price_minor_units, business))} each</small></span>
        <span class="qty"><button type="button" data-dec="${id}" aria-label="Less">−</button><span>${qty}</span><button type="button" data-inc="${id}" aria-label="More">+</button></span>
        <span class="amount">${escapeHtml(money(p.selling_price_minor_units * qty, business))}</span>
      </div>`;
    }).join('');
  }

  const t = cartTotals();
  $('subtotal').textContent = money(t.subtotal, business);
  $('discountShown').textContent = t.discount < 0 ? 'Invalid' : `− ${money(t.discount, business)}`;
  $('profitShown').textContent = money(t.total - t.cost, business);
  $('total').textContent = money(Math.max(t.total, 0), business);
  $('checkoutButton').disabled = !cart.size || t.discount < 0 || t.discount > t.subtotal;
}

function changeQuantity(id, delta) {
  const p = products.find(x => x.id === id);
  if (!p) return;
  const next = (cart.get(id) || 0) + delta;
  if (next <= 0) cart.delete(id);
  else if (next <= p.stock_quantity) cart.set(id, next);
  else message(`Only ${p.stock_quantity} ${p.name} in stock.`);
  renderPicker();
  renderCart();
}

async function checkout() {
  const t = cartTotals();
  const button = $('checkoutButton');
  button.disabled = true;
  button.textContent = 'Saving…';

  try {
    const data = await api(`/api/businesses/${business.id}/sales`, {
      method: 'POST',
      body: JSON.stringify({
        items: [...cart].map(([product_id, quantity]) => ({ product_id, quantity })),
        discount_minor_units: t.discount,
        payment_method: payment,
        note: $('note').value.trim()
      })
    });
    cart.clear();
    $('discount').value = 0;
    $('note').value = '';
    message(`Sale #${data.sale.id} saved: ${money(data.sale.total_minor_units, business)} (${data.sale.unit_count} units).`, 'success');
    await refresh();
  } catch (error) {
    message(error.message);
  } finally {
    button.textContent = 'Complete sale';
    renderCart();
  }
}

function renderSales() {
  const rows = sales.filter(s => statusFilter === 'ALL' || s.status === statusFilter);
  const root = $('salesTable');

  if (!rows.length) {
    root.innerHTML = '<tr><td colspan="8" class="muted">No sales to show.</td></tr>';
    return;
  }

  root.innerHTML = rows.map(s => `<tr>
    <td><strong>#${s.id}</strong></td>
    <td>${escapeHtml(shortDate(s.created_at))}</td>
    <td class="num">${number(s.unit_count)}</td>
    <td>${escapeHtml(s.payment_method)}</td>
    <td class="num amount">${escapeHtml(money(s.total_minor_units, business))}</td>
    <td class="num">${escapeHtml(money(s.gross_profit_minor_units, business))}</td>
    <td><span class="badge ${s.status === 'COMPLETED' ? 'green' : 'red'}">${s.status === 'COMPLETED' ? 'Completed' : 'Refunded'}</span></td>
    <td><button class="mini-btn" type="button" data-open="${s.id}">View</button></td>
  </tr>`).join('');
}

async function openSale(id) {
  try {
    const data = await api(`/api/businesses/${business.id}/sales/${id}`);
    const s = data.sale;
    openSaleId = s.id;
    $('saleDialogTitle').textContent = `Sale #${s.id}`;
    $('saleDialogMeta').textContent = `${shortDate(s.created_at)} · ${s.payment_method} · ${s.status === 'COMPLETED' ? 'Completed' : 'Refunded'}${s.note ? ' · ' + s.note : ''}`;
    $('saleDialogItems').innerHTML = data.items.map(i => `
      <div class="receipt-row"><span>${i.quantity} × ${escapeHtml(i.product_name)}</span><span>${escapeHtml(money(i.line_total_minor_units, business))}</span></div>`).join('') + `
      <div class="receipt-row"><span>Discount</span><span>− ${escapeHtml(money(s.discount_minor_units, business))}</span></div>
      <div class="receipt-row"><span>Gross profit</span><span>${escapeHtml(money(s.gross_profit_minor_units, business))}</span></div>
      <div class="receipt-row total"><span>Total</span><span>${escapeHtml(money(s.total_minor_units, business))}</span></div>`;
    $('refundButton').hidden = s.status !== 'COMPLETED';
    $('saleDialog').showModal();
  } catch (error) {
    message(error.message);
  }
}

async function refund() {
  try {
    await api(`/api/businesses/${business.id}/sales/${openSaleId}/refund`, { method: 'POST' });
    $('saleDialog').close();
    message(`Sale #${openSaleId} refunded. Stock was put back.`, 'success');
    await refresh();
  } catch (error) {
    message(error.message);
  }
}

function bindEvents() {
  $('productPicker').addEventListener('click', e => {
    const pick = e.target.closest('[data-id]');
    if (pick) changeQuantity(Number(pick.dataset.id), 1);
  });
  $('cartLines').addEventListener('click', e => {
    const inc = e.target.closest('[data-inc]');
    const dec = e.target.closest('[data-dec]');
    if (inc) changeQuantity(Number(inc.dataset.inc), 1);
    if (dec) changeQuantity(Number(dec.dataset.dec), -1);
  });
  $('productSearch').addEventListener('input', renderPicker);
  $('discount').addEventListener('input', renderCart);
  $('clearCart').addEventListener('click', () => { cart.clear(); renderPicker(); renderCart(); });
  $('payMethods').addEventListener('click', e => {
    const button = e.target.closest('[data-method]');
    if (!button) return;
    payment = button.dataset.method;
    document.querySelectorAll('#payMethods button').forEach(b => b.classList.toggle('active', b === button));
  });
  $('checkoutButton').addEventListener('click', checkout);
  $('statusFilter').addEventListener('click', e => {
    const chip = e.target.closest('[data-status]');
    if (!chip) return;
    statusFilter = chip.dataset.status;
    document.querySelectorAll('#statusFilter .chip').forEach(c => c.classList.toggle('active', c === chip));
    renderSales();
  });
  $('salesTable').addEventListener('click', e => {
    const open = e.target.closest('[data-open]');
    if (open) openSale(Number(open.dataset.open));
  });
  $('closeDialog').addEventListener('click', () => $('saleDialog').close());
  $('refundButton').addEventListener('click', refund);
  $('exportSales').addEventListener('click', () => business && downloadCsv(business.id, 'sales').catch(e => message(e.message)));
  $('exportProducts').addEventListener('click', () => business && downloadCsv(business.id, 'products').catch(e => message(e.message)));
}

async function init() {
  if (!requireLogin()) return;
  bindEvents();
  try {
    const active = await setupBusinessSelect($('businessSelect'), load);
    if (!active) message('Create a business first on the Businesses page.');
  } catch (error) {
    message(error.message);
  }
}

init();
