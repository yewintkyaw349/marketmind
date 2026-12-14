import { apiRequest, clearSession } from './api.js';
const $ = id => document.getElementById(id);
const LOW_STOCK_THRESHOLD = 10;
let businesses = [], activeBusiness = null;
const number = n => Number(n || 0).toLocaleString();
function money(minor) {
  if (!activeBusiness) return '—';
  const digits = Number(activeBusiness.minor_unit_digits ?? 2);
  return new Intl.NumberFormat(undefined,{style:'currency',currency:activeBusiness.currency_code || 'THB',minimumFractionDigits:digits,maximumFractionDigits:digits}).format(Number(minor || 0)/Math.pow(10,digits));
}
function showError(message) { $('dashboardMessage').textContent = message; $('dashboardMessage').classList.add('visible'); }
function escapeHtml(value) { return String(value).replace(/[&<>"']/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c])); }
async function get(path) { const r=await apiRequest(path); if(r.status===401){clearSession();location.href='/login.html';throw new Error('Session expired');} if(!r.ok) throw new Error(r.data?.error || 'Unable to load business data.'); return r.data; }
async function loadBusinessData() {
  if (!activeBusiness) return;
  $('dashboardMessage').classList.remove('visible');
  const id=activeBusiness.id;
  try {
    const [finance, inventory] = await Promise.all([get(`/api/businesses/${id}/finance/summary`),get(`/api/businesses/${id}/products`)]);
    const s=finance.summary || {}, products=inventory.products || [];
    $('metricCapital').textContent=money(s.current_capital_minor_units);
    $('metricInventory').textContent=money(s.inventory_value_minor_units);
    $('metricProfit').textContent=money(s.potential_gross_profit_minor_units);
    $('metricProducts').textContent=number(s.total_products);
    $('metricStockCaption').textContent=`${number(s.total_stock_units)} units currently in stock`;
    renderStockChart(products); renderDistribution(products); renderAttention(products);
    $('lastUpdated').textContent=`Updated ${new Date().toLocaleTimeString([], {hour:'2-digit',minute:'2-digit'})}`;
  } catch(e) { showError(e.message); }
}
function renderStockChart(products) {
  const root=$('stockChart');
  const sorted=[...products].sort((a,b)=>b.stock_quantity-a.stock_quantity).slice(0,7);
  $('stockChartCount').textContent=`${number(products.length)} products`;
  if(!sorted.length){root.innerHTML='<div class="chart-empty">No products yet. Add your first item in Inventory.</div>';return;}
  const max=Math.max(1,...sorted.map(p=>p.stock_quantity));
  root.innerHTML=`<div class="chart-y-labels"><span>${number(max)}</span><span>${number(Math.round(max*.66))}</span><span>${number(Math.round(max*.33))}</span><span>0</span></div><div class="chart-bars">${sorted.map(p=>{const v=Number(p.stock_quantity);const h=Math.max(v>0?5:0,v/max*100);return `<div class="chart-bar-column"><div class="bar-value">${number(v)}</div><div class="bar-track"><i style="height:${h}%" class="${v<LOW_STOCK_THRESHOLD?'bar-low':''}"></i></div><span title="${escapeHtml(p.name)}">${escapeHtml(p.name.length>10?p.name.slice(0,9)+'…':p.name)}</span></div>`;}).join('')}</div>`;
}
function renderDistribution(products) {
  const out=products.filter(p=>Number(p.stock_quantity)===0).length;
  const low=products.filter(p=>Number(p.stock_quantity)>0 && Number(p.stock_quantity)<LOW_STOCK_THRESHOLD).length;
  const healthy=products.length-low-out;
  const total=products.length || 1, hp=Math.round(healthy/total*100), lp=Math.round(low/total*100), op=100-hp-lp;
  $('stockDonut').style.background=`conic-gradient(#6bd5ae 0 ${hp}%,#f4c96b ${hp}% ${hp+lp}%,#f08a91 ${hp+lp}% 100%)`;
  $('healthyPercent').textContent=`${hp}%`;
  $('healthyCount').textContent=healthy; $('lowCount').textContent=low; $('outCount').textContent=out;
}
function renderAttention(products) {
  const root=$('attentionList');
  const flagged=[...products].filter(p=>Number(p.stock_quantity)<LOW_STOCK_THRESHOLD).sort((a,b)=>a.stock_quantity-b.stock_quantity).slice(0,5);
  if(!flagged.length){root.innerHTML='<div class="all-good"><span>✓</span><div><strong>Stock levels look good</strong><small>No products are below the 10-unit threshold.</small></div></div>';return;}
  root.innerHTML=flagged.map(p=>`<div class="attention-row"><span class="product-avatar">${escapeHtml(p.name.slice(0,1).toUpperCase())}</span><span class="attention-name"><strong>${escapeHtml(p.name)}</strong><small>Product #${p.id}</small></span><span class="stock-quantity ${Number(p.stock_quantity)===0?'empty':''}">${number(p.stock_quantity)} <small>left</small></span><a href="/inventory.html" aria-label="Manage ${escapeHtml(p.name)}">↗</a></div>`).join('');
}
async function init() {
  const token=sessionStorage.getItem('marketmind_token');
  if(!token){location.href='/login.html';return;}
  try {
    const me=await get('/api/auth/me');
    $('welcomeMessage').textContent=`Welcome back, ${me.user.username}`;
    $('dashboardDate').textContent=new Date().toLocaleDateString(undefined,{weekday:'long',month:'long',day:'numeric',year:'numeric'});
    const data=await get('/api/businesses'); businesses=data.businesses || [];
    const select=$('dashboardBusinessSelect'); select.replaceChildren();
    if(!businesses.length){select.innerHTML='<option value="">No business yet</option>';showError('Create a business to see your dashboard analytics.');['metricCapital','metricInventory','metricProfit','metricProducts'].forEach(id=>$(id).textContent='—');return;}
    const saved=sessionStorage.getItem('marketmind_business_id');
    activeBusiness=businesses.find(b=>String(b.id)===saved)||businesses[0];
    businesses.forEach(b=>{const o=document.createElement('option');o.value=b.id;o.textContent=`${b.name} · ${b.currency_code}`;o.selected=Number(b.id)===Number(activeBusiness.id);select.append(o);});
    sessionStorage.setItem('marketmind_business_id',String(activeBusiness.id));
    await loadBusinessData();
    select.addEventListener('change',async()=>{activeBusiness=businesses.find(b=>String(b.id)===select.value);sessionStorage.setItem('marketmind_business_id',String(activeBusiness.id));await loadBusinessData();});
  } catch(e){showError(e.message);}
}
init();
