/*
 * common.js - helpers shared by the dashboard, sales and pricing pages.
 */
import { apiRequest, clearSession } from './api.js';

export const $ = id => document.getElementById(id);
export const BUSINESS_KEY = 'marketmind_business_id';
export const LOW_STOCK_THRESHOLD = 10;

export function escapeHtml(value) {
  return String(value ?? '').replace(/[&<>"']/g, c =>
    ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' }[c]));
}

export const number = n => Number(n || 0).toLocaleString();

/* Money is stored in minor units (satang, cents). */
export function digitsOf(business) {
  return Number(business?.minor_unit_digits ?? 2);
}

export function money(minor, business) {
  const digits = digitsOf(business);
  const value = Number(minor || 0) / Math.pow(10, digits);
  try {
    return new Intl.NumberFormat(undefined, {
      style: 'currency', currency: business?.currency_code || 'THB',
      minimumFractionDigits: digits, maximumFractionDigits: digits
    }).format(value);
  } catch {
    return `${value.toFixed(digits)} ${business?.currency_code || ''}`;
  }
}

export function toMinor(text, business) {
  const value = Number(text);
  if (!Number.isFinite(value) || value < 0) return NaN;
  return Math.round(value * Math.pow(10, digitsOf(business)));
}

/* GET/POST that sends the user to login when the session ends. */
export async function api(path, options = {}) {
  const result = await apiRequest(path, options);
  if (result.status === 401) {
    clearSession();
    location.href = '/login.html';
    throw new Error('Session expired');
  }
  if (!result.ok) throw new Error(result.data?.error || 'Request failed.');
  return result.data;
}

export function requireLogin() {
  if (!sessionStorage.getItem('marketmind_token')) {
    location.href = '/login.html';
    return false;
  }
  return true;
}

/*
 * Fill a <select> with the user's businesses and remember the choice.
 * Calls onChange(business) now and whenever the selection changes.
 */
export async function setupBusinessSelect(select, onChange) {
  const data = await api('/api/businesses');
  const businesses = data.businesses || [];
  select.replaceChildren();

  if (!businesses.length) {
    select.innerHTML = '<option value="">No business yet</option>';
    return null;
  }

  const saved = sessionStorage.getItem(BUSINESS_KEY);
  let active = businesses.find(b => String(b.id) === saved) || businesses[0];

  for (const b of businesses) {
    const option = document.createElement('option');
    option.value = b.id;
    option.textContent = `${b.name} · ${b.currency_code}`;
    option.selected = b.id === active.id;
    select.append(option);
  }

  sessionStorage.setItem(BUSINESS_KEY, String(active.id));
  select.addEventListener('change', () => {
    active = businesses.find(b => String(b.id) === select.value);
    sessionStorage.setItem(BUSINESS_KEY, String(active.id));
    onChange(active);
  });

  await onChange(active);
  return active;
}

/* Download a CSV export (the request needs the login token). */
export async function downloadCsv(businessId, kind) {
  const token = sessionStorage.getItem('marketmind_token');
  const response = await fetch(`/api/businesses/${businessId}/export/${kind}.csv`, {
    headers: { Authorization: `Bearer ${token}` }
  });
  if (!response.ok) throw new Error('Export failed.');
  const blob = await response.blob();
  const url = URL.createObjectURL(blob);
  const link = document.createElement('a');
  link.href = url;
  link.download = `marketmind_${kind}_${new Date().toISOString().slice(0, 10)}.csv`;
  document.body.append(link);
  link.click();
  link.remove();
  setTimeout(() => URL.revokeObjectURL(url), 1000);
}

export function shortDate(text) {
  const d = new Date(String(text).replace(' ', 'T'));
  if (Number.isNaN(d.getTime())) return text;
  return d.toLocaleString([], { month: 'short', day: 'numeric', hour: '2-digit', minute: '2-digit' });
}
