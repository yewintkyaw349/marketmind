/*
 * pricing.js - pricing simulator (uses simulation.c through the API).
 */
import { $, api, money, number, escapeHtml, toMinor } from './common.js';

let businesses = [];

function current() {
  const id = $('businessSelect').value || sessionStorage.getItem('marketmind_business_id');
  return businesses.find(b => String(b.id) === String(id)) || businesses[0];
}

async function loadProducts() {
  const business = current();
  const select = $('pricingProduct');
  if (!business) return;

  const data = await api(`/api/businesses/${business.id}/products`);
  const products = data.products || [];
  select.innerHTML = products.length
    ? products.map(p => `<option value="${p.id}">${escapeHtml(p.name)} · ${escapeHtml(money(p.selling_price_minor_units, business))}</option>`).join('')
    : '<option value="">No products yet</option>';
  $('pricingResult').innerHTML = '';
}

async function run(event) {
  event.preventDefault();
  const business = current();
  const box = $('pricingMessage');
  box.textContent = '';
  box.className = 'message';

  const body = {
    product_id: Number($('pricingProduct').value),
    elasticity: Number($('pricingElasticity').value)
  };
  if ($('pricingDemand').value) body.base_demand = Number($('pricingDemand').value);
  if ($('pricingCustom').value) body.custom_price_minor_units = toMinor($('pricingCustom').value, business);

  try {
    const data = await api(`/api/businesses/${business.id}/simulation/pricing`, {
      method: 'POST', body: JSON.stringify(body)
    });
    render(data, business);
  } catch (error) {
    box.textContent = error.message;
    box.className = 'message error';
  }
}

function render(data, business) {
  const best = data.strategies[data.best_index];
  const m = v => escapeHtml(money(v, business));

  $('pricingResult').innerHTML = `
    <div class="hero-strip" style="margin-top:16px">
      <div><small>Best strategy for ${escapeHtml(data.product.name)}</small><h2>${escapeHtml(best.label)} · ${m(best.price_minor_units)}</h2>
      <p>Base demand ${number(data.base_demand)} units (${escapeHtml(data.demand_source)}), elasticity ${data.elasticity}</p></div>
      <div><small>Expected profit</small><br><strong>${m(best.profit_minor_units)}</strong></div>
    </div>
    <div class="table-wrap">
      <table>
        <thead><tr><th>Strategy</th><th class="num">Price</th><th class="num">Demand</th><th class="num">Sold</th><th class="num">Short</th><th class="num">Unsold</th><th class="num">Revenue</th><th class="num">Profit</th><th class="num">Margin</th></tr></thead>
        <tbody>${data.strategies.map((s, i) => `<tr class="${i === data.best_index ? 'best' : ''}">
          <td><strong>${escapeHtml(s.label)}</strong></td><td class="num">${m(s.price_minor_units)}</td>
          <td class="num">${number(s.demand)}</td><td class="num">${number(s.units_sold)}</td>
          <td class="num">${number(s.shortage)}</td><td class="num">${number(s.surplus)}</td>
          <td class="num">${m(s.revenue_minor_units)}</td><td class="num amount ${s.profit_minor_units >= 0 ? 'green' : 'red'}">${m(s.profit_minor_units)}</td>
          <td class="num">${s.margin_percent.toFixed(1)}%</td></tr>`).join('')}</tbody>
      </table>
    </div>`;
}

async function init() {
  if (!sessionStorage.getItem('marketmind_token')) return;
  try {
    businesses = (await api('/api/businesses')).businesses || [];
    await loadProducts();
    $('businessSelect').addEventListener('change', () => loadProducts().catch(() => {}));
    $('pricingForm').addEventListener('submit', run);
    // Inflation or supply events change prices and stock: reload the list.
    document.addEventListener('submit', e => {
      if (e.target.id !== 'pricingForm') setTimeout(() => loadProducts().catch(() => {}), 800);
    });
  } catch (error) {
    $('pricingMessage').textContent = error.message;
    $('pricingMessage').className = 'message error';
  }
}

init();
